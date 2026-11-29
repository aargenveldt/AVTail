#include "ConfigFile.h"

#include <knownfolders.h>
#include <shlobj.h>

#include <cstdint>
#include <cwchar>

#include "ChoiceDialog.h"
#include "ConfigExchange.h"
#include "ConfigMerge.h"
#include "ConfigTransfer.h"
#include "FilterLibraryRegistry.h"
#include "LogText.h"
#include "Logging.h"
#include "RegistryValues.h"
#include "SettingsCatalog.h"
#include "Strings.h"
#include "TomlFormat.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kPointerValue[] = L"ConfigFile";
constexpr wchar_t kConfigSuffix[] = L".config.toml";
// Wartezeit auf eine andere Instanz, die gerade liest oder schreibt.
constexpr DWORD kLockTimeoutMs = 10000;

std::wstring ModuleFilePath() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0) {
            return {};
        }
        if (length < path.size()) {
            path.resize(length);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

std::wstring DirectoryOf(const std::wstring& path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

std::wstring FileNameOf(const std::wstring& path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

bool FileExists(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirectoryExists(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool SamePath(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()),
                                TRUE) == CSTR_EQUAL;
}

// Beschreibbar = die Datei (falls vorhanden) laesst sich zum Schreiben
// oeffnen, und im Verzeichnis laesst sich eine Datei anlegen (atomares
// Schreiben ueber eine temporaere Datei). `reason`: was nicht geht.
bool IsWritableLocation(const std::wstring& path, std::wstring& reason) {
    if (FileExists(path)) {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            reason = L"file not writable: " + log::ErrorText(GetLastError());
            return false;
        }
        CloseHandle(file);
    }
    const std::wstring probe = path + L".probe" + std::to_wstring(GetCurrentProcessId());
    HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        reason = L"folder not writable: " + log::ErrorText(GetLastError());
        return false;
    }
    CloseHandle(file);
    return true;
}

// Benannter Mutex je Datei (normalisierter Pfad, ohne Gross-/Kleinschreibung).
std::wstring MutexName(const std::wstring& path) {
    std::wstring upper = path;
    if (!upper.empty()) {
        CharUpperBuffW(upper.data(), static_cast<DWORD>(upper.size()));
    }
    std::uint64_t hash = 14695981039346656037ull;
    for (const wchar_t ch : upper) {
        hash ^= static_cast<std::uint16_t>(ch);
        hash *= 1099511628211ull;
    }
    wchar_t text[32];
    std::swprintf(text, std::size(text), L"%016llx", static_cast<unsigned long long>(hash));
    return std::wstring(L"Local\\AVTail.Config.") + text;
}

class MutexLock {
public:
    explicit MutexLock(HANDLE mutex) : mutex_(mutex) {
        if (!mutex_) {
            return;
        }
        const DWORD result = WaitForSingleObject(mutex_, kLockTimeoutMs);
        owned_ = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
        if (!owned_) {
            AVTAIL_LOG_WRN(L"Configuration file lock not acquired within " + std::to_wstring(kLockTimeoutMs) +
                           L" ms - continuing without it");
        }
    }
    ~MutexLock() {
        if (owned_) {
            ReleaseMutex(mutex_);
        }
    }
    MutexLock(const MutexLock&) = delete;
    MutexLock& operator=(const MutexLock&) = delete;

private:
    HANDLE mutex_ = nullptr;
    bool owned_ = false;
};

// Zeitstempel und Groesse - erkennt Aenderungen von aussen.
struct FileStamp {
    bool exists = false;
    FILETIME lastWrite{};
    std::uint64_t size = 0;

    bool operator==(const FileStamp& other) const {
        return exists == other.exists && size == other.size &&
               CompareFileTime(&lastWrite, &other.lastWrite) == 0;
    }
    bool operator!=(const FileStamp& other) const { return !(*this == other); }
};

FileStamp StampOf(const std::wstring& path) {
    FileStamp stamp;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) &&
        (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        stamp.exists = true;
        stamp.lastWrite = data.ftLastWriteTime;
        stamp.size = (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    }
    return stamp;
}

std::optional<DWORD> DwordOf(const SettingsValues& values, const wchar_t* key) {
    const auto it = values.find(key);
    if (it == values.end()) {
        return std::nullopt;
    }
    return static_cast<DWORD>(std::wcstoul(it->second.c_str(), nullptr, 10));
}

std::optional<std::wstring> TextOf(const SettingsValues& values, const wchar_t* key) {
    const auto it = values.find(key);
    if (it == values.end()) {
        return std::nullopt;
    }
    return it->second;
}

const wchar_t kFileNote[] =
    L"This file is AVTail's active configuration ([15] phase 2). AVTail rewrites it completely on\n"
    L"every change: your own comments and order are lost (the previous version is kept as .bak).";

class FileConfigStore final : public ConfigStore {
public:
    FileConfigStore(std::wstring path, bool readOnly)
        : path_(std::move(path)), statePath_(StatePathFor(path_)), readOnly_(readOnly) {
        mutex_ = CreateMutexW(nullptr, FALSE, MutexName(path_).c_str());
    }
    ~FileConfigStore() override {
        if (mutex_) {
            CloseHandle(mutex_);
        }
    }
    FileConfigStore(const FileConfigStore&) = delete;
    FileConfigStore& operator=(const FileConfigStore&) = delete;

    // Erstes Lesen (bzw. Anlegen). false: `result.error`.
    bool Initialize(bool create, const FileInitialContent* initial, FileOpenResult& result) {
        MutexLock lock(mutex_);
        if (!FileExists(path_)) {
            if (!create) {
                result.error = FormatStr(IDS_CX_READ_FAILED, path_) + L"\n\n" + log::ErrorText(ERROR_FILE_NOT_FOUND);
                return false;
            }
            const std::wstring folder = DirectoryOf(path_);
            if (folder.empty() || !DirectoryExists(folder)) {
                result.error = FormatStr(IDS_CF_FOLDER_MISSING, folder.empty() ? path_ : folder);
                return false;
            }
            if (initial) {
                options_ = initial->options;
                sets_ = initial->configSets;
                groups_ = initial->fastOpen;
            } else {
                options_ = DefaultSettingsValues();
                sets_ = {MakeDefaultConfigSet()};
            }
            fileOptions_ = options_;
            std::wstring error;
            if (!WriteConfigLocked(error, /*backup=*/false)) {
                result.error = FormatStr(IDS_CF_CREATE_FAILED, path_) + L"\n\n" + error;
                return false;
            }
            result.created = true;
            AVTAIL_LOG_INF(L"Configuration file created: " + log::Quote(path_));
        } else {
            exchange::ImportData data;
            if (!ReadConfigurationFile(path_, L"Configuration file", data, result.error)) {
                return false;
            }
            result.warnings = data.warnings.size();
            Take(data);
            configStamp_ = StampOf(path_);
        }
        RefreshStateLocked();
        baseOptions_ = options_;
        baseSets_ = sets_;
        baseGroups_ = groups_;
        result.readOnly = readOnly_;
        result.ok = true;
        return true;
    }

    ConfigSnapshot ReadSnapshot() override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        return ConfigSnapshot{options_, sets_, groups_};
    }

    ExternalChange CheckExternalChange() override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        return ExternalChange{generation_, errorGeneration_, lastError_};
    }

    ConfigStoreInfo Info() const override {
        ConfigStoreInfo info;
        info.file = true;
        info.configPath = path_;
        info.statePath = statePath_;
        info.readOnly = readOnly_;
        return info;
    }

    SettingsValues LoadOptions() override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        baseOptions_ = options_;
        return options_;
    }
    bool SaveOptions(const SettingsValues& values) override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        std::vector<std::wstring> conflicts;
        options_ = merge::MergeOptions(baseOptions_, values, options_, conflicts);
        LogConflicts(conflicts);
        fileOptions_ = options_;
        baseOptions_ = values;
        SaveConfigLocked();
        return true;  // Nur-Lesen bzw. Schreibfehler meldet ein Toast.
    }
    log::RegistryValues LoadLogging() override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        // Nur die Werte aus der Datei - fehlende gelten wie in der Registry
        // als nicht gesetzt (Prioritaet Kommandozeile > Datei > Standard).
        log::RegistryValues values;
        values.enabled = DwordOf(fileOptions_, L"Enabled");
        values.level = TextOf(fileOptions_, L"Level");
        values.file = TextOf(fileOptions_, L"File");
        values.generations = DwordOf(fileOptions_, L"Generations");
        values.maxSize = TextOf(fileOptions_, L"MaxSize");
        values.overwrite = DwordOf(fileOptions_, L"Overwrite");
        values.openErrorNotice = TextOf(fileOptions_, L"OpenErrorNotice");
        return values;
    }

    std::vector<ConfigSet> LoadConfigSets() override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        baseSets_ = sets_;
        return sets_;
    }
    void SaveConfigSets(const std::vector<ConfigSet>& sets) override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        std::vector<std::wstring> conflicts;
        sets_ = merge::MergeConfigSets(baseSets_, sets, sets_, conflicts);
        LogConflicts(conflicts);
        baseSets_ = sets;
        SaveConfigLocked();
    }
    void SaveConfigSetRules(const std::wstring& setId, const std::vector<HighlightRuleEntry>& rules) override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        if (ConfigSet* base = FindSet(baseSets_, setId)) {
            base->rules = rules;  // das Programm hat diesen Stand.
        }
        if (ConfigSet* set = FindSet(sets_, setId)) {
            set->rules = rules;
            SaveConfigLocked();
        } else {
            AVTAIL_LOG_WRN(L"Config set " + log::Quote(setId) + L" no longer in the configuration file - rules not saved");
        }
    }
    void SaveConfigSetFavorites(const std::wstring& setId, const std::vector<FilterGroup>& favorites) override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        if (ConfigSet* base = FindSet(baseSets_, setId)) {
            base->favorites = favorites;
        }
        if (ConfigSet* set = FindSet(sets_, setId)) {
            set->favorites = favorites;
            SaveConfigLocked();
        } else {
            AVTAIL_LOG_WRN(L"Config set " + log::Quote(setId) +
                           L" no longer in the configuration file - favorites not saved");
        }
    }

    std::vector<FastOpenGroup> LoadFastOpenGroups() override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        baseGroups_ = groups_;
        return groups_;
    }
    void SaveFastOpenGroups(const std::vector<FastOpenGroup>& groups) override {
        MutexLock lock(mutex_);
        RefreshConfigLocked();
        std::vector<std::wstring> conflicts;
        groups_ = merge::MergeFastOpenGroups(baseGroups_, groups, groups_, conflicts);
        LogConflicts(conflicts);
        baseGroups_ = groups;
        SaveConfigLocked();
    }

    std::vector<std::wstring> LoadRecentFiles() override {
        MutexLock lock(mutex_);
        RefreshStateLocked();
        return state_.recentFiles;
    }
    void SaveRecentFiles(const std::vector<std::wstring>& paths) override {
        MutexLock lock(mutex_);
        RefreshStateLocked();
        state_.recentFiles = paths;
        SaveStateLocked();
    }
    std::vector<FilterGroup> LoadFilterHistory() override {
        MutexLock lock(mutex_);
        RefreshStateLocked();
        return Capped(state_.filterHistory, FilterHistoryCapacity());
    }
    void SaveFilterHistory(const std::vector<FilterGroup>& groups) override {
        MutexLock lock(mutex_);
        RefreshStateLocked();
        state_.filterHistory = groups;
        SaveStateLocked();
    }
    std::vector<FilterGroup> LoadHighlightHistory() override {
        MutexLock lock(mutex_);
        RefreshStateLocked();
        return Capped(state_.highlightHistory, HighlightHistoryCapacity());
    }
    void SaveHighlightHistory(const std::vector<FilterGroup>& groups) override {
        MutexLock lock(mutex_);
        RefreshStateLocked();
        state_.highlightHistory = groups;
        SaveStateLocked();
    }
    DialogSearchState LoadDialogSearchState() override {
        MutexLock lock(mutex_);
        RefreshStateLocked();
        return DialogSearchState{state_.searchMode, state_.hideNonMatches};
    }
    void SaveDialogSearchState(const DialogSearchState& state) override {
        MutexLock lock(mutex_);
        RefreshStateLocked();
        state_.searchMode = state.mode;
        state_.hideNonMatches = state.hideNonMatches;
        SaveStateLocked();
    }

private:
    static std::vector<FilterGroup> Capped(std::vector<FilterGroup> groups, std::size_t capacity) {
        if (groups.size() > capacity) {
            groups.resize(capacity);
        }
        return groups;
    }

    static ConfigSet* FindSet(std::vector<ConfigSet>& sets, const std::wstring& id) {
        for (ConfigSet& set : sets) {
            if (set.id == id) {
                return &set;
            }
        }
        return nullptr;
    }

    static void LogConflicts(const std::vector<std::wstring>& conflicts) {
        for (const std::wstring& conflict : conflicts) {
            AVTAIL_LOG_WRN(L"Configuration file merge: " + conflict);
        }
    }

    // Uebernimmt den gelesenen Stand; fehlende Bereiche ergeben Standardwerte.
    void Take(const exchange::ImportData& data) {
        options_ = DefaultSettingsValues();
        exchange::ApplyOptions(options_, data.options);
        fileOptions_ = data.options;
        sets_ = data.configSets;
        if (sets_.empty() || !sets_.front().IsDefault()) {
            sets_.insert(sets_.begin(), MakeDefaultConfigSet());
        }
        groups_ = data.fastOpen;
    }

    // Vor jedem Zugriff: wurde die Datei inzwischen (von einer anderen
    // Instanz oder von Hand) geaendert, wird sie neu gelesen.
    void RefreshConfigLocked() {
        const FileStamp stamp = StampOf(path_);
        if (stamp == configStamp_ || !stamp.exists) {
            return;
        }
        exchange::ImportData data;
        std::wstring error;
        if (!ReadConfigurationFile(path_, L"Configuration file", data, error)) {
            AVTAIL_LOG_WRN(L"Configuration file changed but could not be read again - previous state kept: " + error);
            configStamp_ = stamp;  // nicht bei jedem Zugriff erneut.
            lastError_ = error;
            ++errorGeneration_;
            return;
        }
        AVTAIL_LOG_INF(L"Configuration file changed outside this instance - read again");
        Take(data);
        configStamp_ = stamp;
        lastError_.clear();
        ++generation_;
    }

    void RefreshStateLocked() {
        const FileStamp stamp = StampOf(statePath_);
        if (stamp == stateStamp_) {
            return;
        }
        stateStamp_ = stamp;
        state_ = exchange::StateData{};
        if (!stamp.exists) {
            return;  // Verlaeufe und Recent-Liste beginnen leer.
        }
        std::string text;
        std::wstring error;
        cfg::Node root;
        cfg::ReadError syntax;
        if (!ReadTextFile(statePath_, text, error)) {
            AVTAIL_LOG_WRN(L"State file " + log::Quote(statePath_) + L" could not be read: " + error);
            return;
        }
        if (!cfg::ReadToml(text, root, syntax)) {
            AVTAIL_LOG_WRN(L"State file " + log::Quote(statePath_) + L": syntax error at line " +
                           std::to_wstring(syntax.position.line) + L" - histories start empty");
            return;
        }
        exchange::StateData data;
        if (!exchange::ParseState(root, data, error)) {
            AVTAIL_LOG_WRN(L"State file " + log::Quote(statePath_) + L" not used: " + error);
            return;
        }
        if (!data.warnings.empty()) {
            AVTAIL_LOG_WRN(L"State file: " + std::to_wstring(data.warnings.size()) + L" warning(s) (details at level Dbg)");
            for (const std::wstring& warning : data.warnings) {
                AVTAIL_LOG_DBG(L"  " + warning);
            }
        }
        state_ = std::move(data);
    }

    // Nur-Lesen: einmal je Sitzung ein Hinweis.
    bool CheckWritable() {
        if (!readOnly_) {
            return true;
        }
        if (!readOnlyNoticeShown_) {
            readOnlyNoticeShown_ = true;
            NotifyConfig(LoadStr(IDS_TOAST_CF_NOT_SAVED), {path_, LoadStr(IDS_CF_SESSION_ONLY)});
        }
        return false;
    }

    void EnterReadOnly(const std::wstring& path, const std::wstring& error) {
        readOnly_ = true;
        readOnlyNoticeShown_ = true;
        AVTAIL_LOG_ERR(log::Quote(path) + L" could not be written (" + error + L") - read-only for this session");
        NotifyConfig(LoadStr(IDS_TOAST_CF_WRITE_FAILED), {path, error, LoadStr(IDS_CF_SESSION_ONLY)});
    }

    void SaveConfigLocked() {
        if (!CheckWritable()) {
            return;
        }
        std::wstring error;
        if (!WriteConfigLocked(error, /*backup=*/true)) {
            EnterReadOnly(path_, error);
        }
    }

    bool WriteConfigLocked(std::wstring& error, bool backup) {
        ExchangeSelection selection;
        selection.options = true;
        selection.configSets = true;
        selection.fastOpen = true;
        for (const ConfigSet& set : sets_) {
            selection.setIds.insert(set.id);
        }
        for (const FastOpenGroup& group : groups_) {
            selection.groupIds.insert(group.id);
        }
        selection.comments = true;  // [15]: immer mit Erlaeuterungen.
        selection.note = kFileNote;
        const std::string text = BuildExportText(options_, sets_, groups_, selection);
        if (backup && FileExists(path_)) {
            const std::wstring bak = path_ + L".bak";
            if (!CopyFileW(path_.c_str(), bak.c_str(), FALSE)) {
                AVTAIL_LOG_WRN(L"Backup " + log::Quote(bak) + L" not written: " + log::ErrorText(GetLastError()));
            }
        }
        if (!WriteTextFileAtomic(path_, text, error)) {
            return false;
        }
        configStamp_ = StampOf(path_);
        AVTAIL_LOG_DBG(L"Configuration file written: " + log::Quote(path_));
        return true;
    }

    void SaveStateLocked() {
        if (!CheckWritable()) {
            return;
        }
        exchange::StateData data = state_;
        data.hasRecentFiles = true;
        data.hasFilterHistory = true;
        data.hasHighlightHistory = true;
        data.hasOptionsDialog = true;
        exchange::ExportHeader header;
        header.program = ProgramText();
        header.timestamp = UtcTimestamp();
        const std::string text = cfg::WriteToml(exchange::BuildStateTree(data, header));
        std::wstring error;
        if (!WriteTextFileAtomic(statePath_, text, error)) {
            EnterReadOnly(statePath_, error);
            return;
        }
        stateStamp_ = StampOf(statePath_);
    }

    std::wstring path_;
    std::wstring statePath_;
    HANDLE mutex_ = nullptr;
    bool readOnly_ = false;
    bool readOnlyNoticeShown_ = false;
    FileStamp configStamp_;
    FileStamp stateStamp_;
    SettingsValues options_;      // vollstaendig (Standard + Datei).
    SettingsValues fileOptions_;  // nur die in der Datei enthaltenen.
    std::vector<ConfigSet> sets_;
    std::vector<FastOpenGroup> groups_;
    exchange::StateData state_;
    // [15] Phase 3: Basis des Zusammenfuehrens je Bereich (der Stand, den das
    // Programm zuletzt geladen bzw. gespeichert hat) und Zaehler der von
    // aussen gelesenen Staende.
    SettingsValues baseOptions_;
    std::vector<ConfigSet> baseSets_;
    std::vector<FastOpenGroup> baseGroups_;
    std::uint64_t generation_ = 0;
    std::uint64_t errorGeneration_ = 0;
    std::wstring lastError_;
};

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw)) && raw) {
        path = raw;
    }
    CoTaskMemFree(raw);
    return path;
}

}  // namespace

std::wstring ExeBaseName() {
    std::wstring name = FileNameOf(ModuleFilePath());
    const std::size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) {
        name.resize(dot);
    }
    return name.empty() ? std::wstring(L"AVTail") : name;
}

std::wstring ExeFolderConfigPath() {
    const std::wstring folder = DirectoryOf(ModuleFilePath());
    return folder.empty() ? std::wstring() : folder + L"\\" + ExeBaseName() + kConfigSuffix;
}

std::wstring AppDataConfigPath() {
    const std::wstring appData = KnownFolder(FOLDERID_RoamingAppData);
    return appData.empty() ? std::wstring() : appData + L"\\Aargenveldt\\AVTail\\" + ExeBaseName() + kConfigSuffix;
}

bool IsImplicitConfigPath(const std::wstring& path) {
    const std::wstring full = AbsolutePath(path, L"");
    for (const std::wstring& implicit : {ExeFolderConfigPath(), AppDataConfigPath()}) {
        if (!implicit.empty() && SamePath(full, AbsolutePath(implicit, L""))) {
            return true;
        }
    }
    return false;
}

std::wstring StatePathFor(const std::wstring& configPath) {
    const std::size_t nameStart = configPath.find_last_of(L"\\/") == std::wstring::npos
                                      ? 0
                                      : configPath.find_last_of(L"\\/") + 1;
    std::wstring name = configPath.substr(nameStart);
    std::wstring lower = name;
    CharLowerBuffW(lower.data(), static_cast<DWORD>(lower.size()));
    const std::size_t config = lower.rfind(L".config");
    if (config != std::wstring::npos &&
        (config + 7 == lower.size() || lower[config + 7] == L'.')) {
        name.replace(config, 7, L".state");
    } else {
        const std::size_t dot = name.find_last_of(L'.');
        if (dot != std::wstring::npos && dot > 0) {
            name.insert(dot, L".state");
        } else {
            name += L".state";
        }
    }
    return configPath.substr(0, nameStart) + name;
}

std::optional<std::wstring> ReadConfigFilePointer() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegistryRootKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    std::wstring value;
    if (ValueExists(key, kPointerValue)) {
        value = ReadString(key, kPointerValue);
    }
    RegCloseKey(key);
    if (value.empty()) {
        return std::nullopt;
    }
    return value;
}

void WriteConfigFilePointer(const std::wstring& path) {
    const HKEY key = CreateSub(HKEY_CURRENT_USER, kRegistryRootKey);
    if (key) {
        WriteString(key, kPointerValue, path);
        RegCloseKey(key);
    }
}

void ClearConfigFilePointer() {
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kRegistryRootKey, kPointerValue);
}

std::unique_ptr<ConfigStore> OpenFileConfigStore(const std::wstring& path, bool create,
                                                 const FileInitialContent* initial, FileOpenResult& result) {
    result = FileOpenResult{};
    std::wstring reason;
    bool readOnly = false;
    if (FileExists(path) || DirectoryExists(DirectoryOf(path))) {
        readOnly = !IsWritableLocation(path, reason);
    }
    if (readOnly && !FileExists(path)) {
        result.error = FormatStr(IDS_CF_CREATE_FAILED, path) + L"\n\n" + reason;
        return nullptr;
    }
    auto store = std::make_unique<FileConfigStore>(path, readOnly);
    if (!store->Initialize(create, initial, result)) {
        return nullptr;
    }
    if (readOnly) {
        AVTAIL_LOG_WRN(L"Configuration file " + log::Quote(path) + L" is used read-only (" + reason +
                       L"): changes apply to this session only");
    }
    return store;
}

ExportOffer OfferExport(HWND owner, ConfigStore& store, const std::wstring& title, const std::wstring& instruction,
                        const std::wstring& content, UINT continueTextId) {
    constexpr int kExport = 100;
    constexpr int kContinue = 101;
    const int choice = ShowChoiceDialog(owner, title, instruction, content,
                                        {{kExport, LoadStr(IDS_CF_EXPORT_FIRST)},
                                         {kContinue, LoadStr(continueTextId)},
                                         {IDCANCEL, LoadStr(IDS_CF_CANCEL)}},
                                        kExport, IDCANCEL, /*warning=*/true);
    if (choice == kContinue) {
        return ExportOffer::Skipped;
    }
    if (choice != kExport) {
        return ExportOffer::Cancelled;
    }
    const std::optional<std::wstring> path = ShowConfigSaveDialog(owner, LoadStr(IDS_CX_DEFAULT_NAME));
    if (!path) {
        return ExportOffer::Cancelled;
    }
    std::wstring error;
    if (!ExportCompleteConfiguration(store, *path, error)) {
        ShowChoiceDialog(owner, title, FormatStr(IDS_CX_WRITE_FAILED, *path), error, {{IDOK, LoadStr(IDS_HL_OK)}},
                         IDOK, IDOK, /*warning=*/true);
        return ExportOffer::Cancelled;
    }
    return ExportOffer::Exported;
}

ClearResult ClearConfigurationFromRegistry(HWND owner) {
    const std::wstring title = LoadStr(IDS_CF_CLEAR_TITLE);
    const ConfigStoreInfo info = ActiveConfigStore().Info();
    const std::wstring content = LoadStr(IDS_CF_CLEAR_CONTENT) + L"\n\n" +
                                 (info.file ? FormatStr(IDS_CF_CLEAR_FILE_MODE, info.configPath)
                                            : LoadStr(IDS_CF_CLEAR_REGISTRY_MODE));
    auto report = [&](const std::wstring& text, bool warning) {
        ShowChoiceDialog(owner, title, text, std::wstring(), {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, warning);
    };
    // Exportiert wird, was geloescht wird: der Stand in der Registry.
    std::unique_ptr<ConfigStore> registry = CreateRegistryConfigStore();
    const ExportOffer offer = OfferExport(owner, *registry, title, LoadStr(IDS_CF_CLEAR_Q), content, IDS_CF_DELETE);
    if (offer == ExportOffer::Exported && !ConfirmWarning(owner, title, LoadStr(IDS_CF_CLEAR_Q), content)) {
        AVTAIL_LOG_INF(L"Clear configuration from registry: cancelled after the export");
        report(LoadStr(IDS_CF_CLEAR_CANCELLED), false);
        return ClearResult::Cancelled;
    }
    if (offer == ExportOffer::Cancelled) {
        AVTAIL_LOG_INF(L"Clear configuration from registry: cancelled");
        report(LoadStr(IDS_CF_CLEAR_CANCELLED), false);
        return ClearResult::Cancelled;
    }
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegistryRootKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        AVTAIL_LOG_INF(L"Clear configuration from registry: no entries");
        report(LoadStr(IDS_CF_CLEAR_NOTHING), false);
        return ClearResult::Nothing;
    }
    RegCloseKey(key);
    // RegDeleteTreeW mit Unterschluessel loescht auch den Schluessel selbst
    // (ein weiteres RegDeleteKeyW faende ihn nicht mehr: Fehler 2).
    const LSTATUS status = RegDeleteTreeW(HKEY_CURRENT_USER, kRegistryRootKey);
    if (status != ERROR_SUCCESS) {
        const std::wstring error = log::ErrorText(static_cast<DWORD>(status));
        AVTAIL_LOG_ERR(L"Clear configuration from registry failed: " + error);
        report(FormatStr(IDS_CF_CLEAR_FAILED, error), true);
        return ClearResult::Failed;
    }
    AVTAIL_LOG_INF(L"Configuration cleared from the registry (HKCU\\" + std::wstring(kRegistryRootKey) + L")");
    report(LoadStr(IDS_CF_CLEARED), false);
    return ClearResult::Deleted;
}

ConfigStartup InitializeConfiguration(const CommandLineOptions& commandLine, const std::wstring& startDirectory) {
    ConfigStartup startup;
    std::wstring path;
    ConfigSource source = ConfigSource::Registry;
    bool create = false;
    const std::wstring exeFile = ExeFolderConfigPath();
    const std::wstring appDataFile = AppDataConfigPath();
    AVTAIL_LOG_DBG(L"Configuration file candidates: " + log::Quote(exeFile) + L", " + log::Quote(appDataFile));
    if (commandLine.configFile) {
        path = AbsolutePath(*commandLine.configFile, startDirectory);
        source = ConfigSource::CommandLine;
        create = true;
    } else if (!exeFile.empty() && FileExists(exeFile)) {
        path = exeFile;
        source = ConfigSource::ExeFolder;
        if (!appDataFile.empty() && FileExists(appDataFile)) {
            AVTAIL_LOG_WRN(L"Configuration files next to the executable and in AppData - " + log::Quote(appDataFile) +
                           L" is ignored");
            startup.toasts.push_back({LoadStr(IDS_TOAST_CF_TWO_FILES),
                                      {FormatStr(IDS_CF_USED, exeFile), FormatStr(IDS_CF_IGNORED, appDataFile)}});
        }
    } else if (!appDataFile.empty() && FileExists(appDataFile)) {
        path = appDataFile;
        source = ConfigSource::AppData;
    } else if (const std::optional<std::wstring> pointer = ReadConfigFilePointer()) {
        path = AbsolutePath(*pointer, L"");
        source = ConfigSource::RegistryPointer;
    }
    if (path.empty()) {
        AVTAIL_LOG_INF(L"Configuration: registry (no configuration file found)");
        return startup;
    }
    AVTAIL_LOG_INF(L"Configuration file " + log::Quote(path) + L" (" + ConfigSourceText(source) + L")");

    FileOpenResult result;
    std::unique_ptr<ConfigStore> store = OpenFileConfigStore(path, create, nullptr, result);
    if (!store) {
        AVTAIL_LOG_ERR(L"Configuration file " + log::Quote(path) + L" could not be loaded");
        const int chosen = ShowChoiceDialog(nullptr, LoadStr(IDS_CF_TITLE), LoadStr(IDS_CF_LOAD_FAILED),
                                            result.error + L"\n\n" + LoadStr(IDS_CF_LOAD_CHOICE),
                                            {{IDCANCEL, LoadStr(IDS_CF_EXIT)}, {IDRETRY, LoadStr(IDS_CF_USE_REGISTRY)}},
                                            IDCANCEL, IDCANCEL, /*warning=*/true);
        if (chosen != IDRETRY) {
            AVTAIL_LOG_INF(L"Exit chosen after the configuration file error");
            startup.exit = true;
        } else {
            AVTAIL_LOG_INF(L"Registry chosen for this session after the configuration file error");
        }
        return startup;
    }
    if (result.created) {
        startup.toasts.push_back({LoadStr(IDS_TOAST_CF_CREATED), {path}});
    }
    if (result.readOnly) {
        startup.toasts.push_back({LoadStr(IDS_TOAST_CF_READ_ONLY), {path, LoadStr(IDS_CF_SESSION_ONLY)}});
    }
    if (result.warnings > 0) {
        startup.toasts.push_back(
            {LoadStr(IDS_TOAST_CF_WARNINGS), {path, FormatStr(IDS_CF_WARNING_COUNT, std::to_wstring(result.warnings))}});
    }
    AVTAIL_LOG_INF(L"State file " + log::Quote(StatePathFor(path)));
    SetActiveConfigStore(std::move(store), source);
    return startup;
}

}  // namespace avtail
