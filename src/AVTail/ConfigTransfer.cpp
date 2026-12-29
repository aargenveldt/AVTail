#include "ConfigTransfer.h"

#include <shobjidl.h>
#include <wrl/client.h>

#include "AVTailVersion.h"
#include "ConfigSetReferences.h"
#include "ConfigStore.h"
#include "FilterLibraryRegistry.h"
#include "LogText.h"
#include "Logging.h"
#include "SettingsCatalog.h"
#include "Strings.h"
#include "TomlFormat.h"
#include "resource.h"

using Microsoft::WRL::ComPtr;

namespace avtail {

namespace {

constexpr std::size_t kMaxFileBytes = 64u * 1024u * 1024u;
constexpr std::size_t kCommentWidth = 100;

// Bricht einen Absatz an Leerzeichen um (Kommentarzeilen).
std::wstring Wrap(const std::wstring& text) {
    std::wstring out;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find(L'\n', start);
        if (end == std::wstring::npos) {
            end = text.size();
        }
        std::wstring line = text.substr(start, end - start);
        if (!line.empty() && line.back() == L'\r') {
            line.pop_back();
        }
        while (line.size() > kCommentWidth) {
            std::size_t cut = line.rfind(L' ', kCommentWidth);
            if (cut == std::wstring::npos || cut == 0) {
                cut = kCommentWidth;
            }
            out += line.substr(0, cut) + L"\n";
            line = line.substr(cut + (line[cut] == L' ' ? 1 : 0));
        }
        out += line;
        if (end < text.size()) {
            out += L"\n";
        }
        start = end + 1;
    }
    return out;
}

// Ein Wert in der Schreibweise der Datei (fuer "Default: ...").
std::wstring FileValue(const OptionDef& option, const std::wstring& value) {
    switch (option.kind) {
        case OptionKind::Bool:
            return value == L"1" ? L"true" : L"false";
        case OptionKind::Int:
            return value;
        default:
            return L"\"" + value + L"\"";
    }
}

std::wstring OptionComment(const OptionDef& option) {
    std::wstring text = LoadStr(option.titleId) + L": " + LoadStr(option.helpId);
    text += L"\n" + FormatStr(IDS_SET_DEFAULT_IS, FileValue(option, option.defaultValue));
    if (const std::wstring range = OptionRangeText(option); !range.empty()) {
        text += L"\n" + FormatStr(IDS_SET_RANGE_IS, range);
    }
    if (option.kind == OptionKind::Choice) {
        std::wstring values;
        for (const OptionChoice& choice : option.choices) {
            values += (values.empty() ? L"\"" : L", \"") + std::wstring(choice.value) + L"\"";
        }
        text += L"\n" + FormatStr(IDS_CX_ALLOWED, values);
    } else if (option.kind == OptionKind::Color || option.kind == OptionKind::OptColor) {
        text += L"\n" + LoadStr(option.kind == OptionKind::Color ? IDS_CX_COLOR_FORMAT : IDS_CX_OPT_COLOR_FORMAT);
    }
    return Wrap(text);
}

std::wstring SystemError(DWORD error) { return log::ErrorText(error); }

}  // namespace

const std::vector<exchange::OptionSpec>& CatalogOptionSpecs() {
    static const std::vector<exchange::OptionSpec> specs = [] {
        std::vector<exchange::OptionSpec> result;
        for (const OptionDef& option : SettingsCatalog()) {
            exchange::OptionSpec spec;
            spec.key = option.key;
            spec.subkey = option.subkey ? option.subkey : L"";
            spec.legacyKey = option.legacyKey ? option.legacyKey : L"";
            spec.defaultValue = option.defaultValue;
            spec.minValue = option.minValue;
            spec.maxValue = option.maxValue;
            spec.comment = OptionComment(option);
            switch (option.kind) {
                case OptionKind::Bool:
                    spec.type = exchange::OptionSpec::Type::Bool;
                    break;
                case OptionKind::Int:
                    spec.type = exchange::OptionSpec::Type::Int;
                    // Weitere Pruefung (z.B. Codepage) wie im Dialog.
                    break;
                default:
                    spec.type = exchange::OptionSpec::Type::Text;
                    break;
            }
            const OptionDef* def = &option;
            spec.validate = [def](const std::wstring& value) { return ValidateOptionValue(*def, value); };
            spec.normalize = [def](const std::wstring& value) { return NormalizeOptionValue(*def, value); };
            result.push_back(std::move(spec));
        }
        return result;
    }();
    return specs;
}

std::wstring ProgramText() { return std::wstring(L"AVTail ") + AVTAIL_VERSION_WSTRING; }

std::wstring UtcTimestamp() {
    SYSTEMTIME now{};
    GetSystemTime(&now);
    wchar_t text[32]{};
    swprintf_s(text, L"%04u-%02u-%02uT%02u:%02u:%02uZ", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
               now.wSecond);
    return text;
}

std::string BuildExportText(const SettingsValues& options, const std::vector<ConfigSet>& sets,
                            const std::vector<FastOpenGroup>& groups, const ExchangeSelection& selection) {
    std::vector<ConfigSet> chosenSets;
    for (const ConfigSet& set : sets) {
        if (selection.setIds.count(set.id) != 0) {
            chosenSets.push_back(set);
        }
    }
    std::vector<FastOpenGroup> chosenGroups;
    for (const FastOpenGroup& group : groups) {
        if (selection.groupIds.count(group.id) != 0) {
            chosenGroups.push_back(group);
        }
    }
    exchange::ExportContent content;
    content.options = selection.options ? &options : nullptr;
    content.configSets = selection.configSets ? &chosenSets : nullptr;
    content.fastOpen = selection.fastOpen ? &chosenGroups : nullptr;
    exchange::ExportHeader header;
    header.program = ProgramText();
    header.timestamp = UtcTimestamp();
    header.comments = selection.comments;
    header.note = selection.note;
    return cfg::WriteToml(exchange::BuildExportTree(content, CatalogOptionSpecs(), header));
}

bool WriteTextFileAtomic(const std::wstring& path, const std::string& utf8, std::wstring& error) {
    const std::wstring temp = path + L".tmp" + std::to_wstring(GetCurrentProcessId());
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = SystemError(GetLastError());
        return false;
    }
    std::size_t written = 0;
    bool ok = true;
    while (written < utf8.size()) {
        const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(utf8.size() - written, 1u << 20));
        DWORD done = 0;
        if (!WriteFile(file, utf8.data() + written, chunk, &done, nullptr) || done == 0) {
            ok = false;
            break;
        }
        written += done;
    }
    if (ok && !FlushFileBuffers(file)) {
        ok = false;
    }
    const DWORD writeError = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(file);
    if (!ok) {
        DeleteFileW(temp.c_str());
        error = SystemError(writeError);
        return false;
    }
    if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD moveError = GetLastError();
        DeleteFileW(temp.c_str());
        error = SystemError(moveError);
        return false;
    }
    return true;
}

bool ReadTextFile(const std::wstring& path, std::string& utf8, std::wstring& error) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = SystemError(GetLastError());
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size)) {
        error = SystemError(GetLastError());
        CloseHandle(file);
        return false;
    }
    if (static_cast<unsigned long long>(size.QuadPart) > kMaxFileBytes) {
        CloseHandle(file);
        error = LoadStr(IDS_CX_FILE_TOO_LARGE);
        return false;
    }
    utf8.assign(static_cast<std::size_t>(size.QuadPart), '\0');
    std::size_t read = 0;
    while (read < utf8.size()) {
        DWORD done = 0;
        const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(utf8.size() - read, 1u << 20));
        if (!ReadFile(file, utf8.data() + read, chunk, &done, nullptr)) {
            error = SystemError(GetLastError());
            CloseHandle(file);
            return false;
        }
        if (done == 0) {
            break;
        }
        read += done;
    }
    utf8.resize(read);
    CloseHandle(file);
    return true;
}

std::wstring AbsolutePath(const std::wstring& path, const std::wstring& base) {
    std::wstring combined = path;
    const auto separator = [](wchar_t c) { return c == L'\\' || c == L'/'; };
    const bool absolute =
        (path.size() >= 2 && path[1] == L':') || (path.size() >= 2 && separator(path[0]) && separator(path[1]));
    if (!absolute && !base.empty()) {
        if (!path.empty() && separator(path[0])) {
            combined = base.substr(0, 2) + path;  // "\x" bezieht sich auf das Laufwerk.
        } else {
            combined = base;
            if (!separator(combined.back())) {
                combined += L'\\';
            }
            combined += path;
        }
    }
    const DWORD size = GetFullPathNameW(combined.c_str(), 0, nullptr, nullptr);
    if (size == 0) {
        return combined;
    }
    std::wstring full(size, L'\0');
    const DWORD length = GetFullPathNameW(combined.c_str(), size, full.data(), nullptr);
    full.resize(length);
    return full;
}

namespace {

// "Remember this file" im Dialog "Configuration from File..." ([15] Phase 2):
// beim Markieren einer Datei, die ohnehin implizit geladen wird, gesperrt.
constexpr DWORD kRememberControl = 1;

class RememberEvents final : public IFileDialogEvents {
public:
    explicit RememberEvents(std::function<bool(const std::wstring&)> isImplicit)
        : isImplicit_(std::move(isImplicit)) {}

    IFACEMETHODIMP QueryInterface(REFIID riid, void** object) override {
        if (!object) {
            return E_POINTER;
        }
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IFileDialogEvents)) {
            *object = static_cast<IFileDialogEvents*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return ++references_; }
    IFACEMETHODIMP_(ULONG) Release() override {
        const ULONG count = --references_;
        if (count == 0) {
            delete this;
        }
        return count;
    }
    IFACEMETHODIMP OnFileOk(IFileDialog*) override { return S_OK; }
    IFACEMETHODIMP OnFolderChanging(IFileDialog*, IShellItem*) override { return S_OK; }
    IFACEMETHODIMP OnFolderChange(IFileDialog*) override { return S_OK; }
    IFACEMETHODIMP OnSelectionChange(IFileDialog* dialog) override {
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        if (FAILED(dialog->GetCurrentSelection(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            return S_OK;
        }
        const bool implicit = isImplicit_(path);
        CoTaskMemFree(path);
        ComPtr<IFileDialogCustomize> customize;
        if (SUCCEEDED(dialog->QueryInterface(IID_PPV_ARGS(&customize)))) {
            customize->SetControlState(kRememberControl, implicit ? CDCS_VISIBLE : CDCS_ENABLEDVISIBLE);
        }
        return S_OK;
    }
    IFACEMETHODIMP OnShareViolation(IFileDialog*, IShellItem*, FDE_SHAREVIOLATION_RESPONSE*) override { return S_OK; }
    IFACEMETHODIMP OnTypeChange(IFileDialog*) override { return S_OK; }
    IFACEMETHODIMP OnOverwrite(IFileDialog*, IShellItem*, FDE_OVERWRITE_RESPONSE*) override { return S_OK; }

private:
    ~RememberEvents() = default;
    std::function<bool(const std::wstring&)> isImplicit_;
    ULONG references_ = 1;
};

std::optional<std::wstring> RunFileDialog(IFileDialog* dialog, HWND owner) {
    const std::wstring configFiles = LoadStr(IDS_CX_FILTER_CONFIG);
    const std::wstring allFiles = LoadStr(IDS_FILTER_ALL_FILES);
    const COMDLG_FILTERSPEC filters[] = {
        {configFiles.c_str(), L"*.toml"},
        {allFiles.c_str(), L"*.*"},
    };
    dialog->SetFileTypes(ARRAYSIZE(filters), filters);
    dialog->SetFileTypeIndex(1);
    dialog->SetDefaultExtension(L"toml");
    if (FAILED(dialog->Show(owner))) {
        return std::nullopt;
    }
    ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        return std::nullopt;
    }
    std::wstring result(path);
    CoTaskMemFree(path);
    return result;
}

}  // namespace

std::optional<std::wstring> ShowConfigSaveDialog(HWND owner, const std::wstring& initialName) {
    ComPtr<IFileSaveDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return std::nullopt;
    }
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_OVERWRITEPROMPT);
    dialog->SetTitle(LoadStr(IDS_CX_EXPORT_TITLE).c_str());
    dialog->SetFileName(initialName.c_str());
    return RunFileDialog(dialog.Get(), owner);
}

std::optional<std::wstring> ShowConfigFileDialog(HWND owner, const std::wstring& current,
                                                 const std::function<bool(const std::wstring&)>& isImplicit,
                                                 bool& remember) {
    remember = false;
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return std::nullopt;
    }
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    // Ohne FOS_FILEMUSTEXIST: ein neuer Name legt die Datei an.
    dialog->SetOptions((options & ~FOS_FILEMUSTEXIST) | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dialog->SetTitle(LoadStr(IDS_CF_DIALOG_TITLE).c_str());
    dialog->SetOkButtonLabel(LoadStr(IDS_CF_DIALOG_OK).c_str());
    if (!current.empty()) {
        const std::size_t slash = current.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            ComPtr<IShellItem> folder;
            if (SUCCEEDED(SHCreateItemFromParsingName(current.substr(0, slash).c_str(), nullptr,
                                                      IID_PPV_ARGS(&folder)))) {
                dialog->SetFolder(folder.Get());
            }
        }
        dialog->SetFileName(current.substr(slash == std::wstring::npos ? 0 : slash + 1).c_str());
    }
    ComPtr<IFileDialogCustomize> customize;
    if (SUCCEEDED(dialog.As(&customize))) {
        customize->AddCheckButton(kRememberControl, LoadStr(IDS_CF_REMEMBER).c_str(), FALSE);
        if (!current.empty() && isImplicit(current)) {
            customize->SetControlState(kRememberControl, CDCS_VISIBLE);
        }
    }
    RememberEvents* events = new RememberEvents(isImplicit);
    DWORD cookie = 0;
    const bool advised = SUCCEEDED(dialog->Advise(events, &cookie));
    events->Release();
    std::optional<std::wstring> result = RunFileDialog(dialog.Get(), owner);
    if (advised) {
        dialog->Unadvise(cookie);
    }
    if (result && customize) {
        BOOL checked = FALSE;
        customize->GetCheckButtonState(kRememberControl, &checked);
        remember = checked != FALSE;
        if (remember && isImplicit(*result)) {
            // Nur eingetippt - die Sperre beim Markieren griff nicht.
            AVTAIL_LOG_INF(L"\"Remember this file\" ignored: " + log::Quote(*result) + L" is found automatically");
            remember = false;
        }
    }
    return result;
}

std::optional<std::wstring> ShowConfigOpenDialog(HWND owner, UINT titleId) {
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return std::nullopt;
    }
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
    dialog->SetTitle(LoadStr(titleId).c_str());
    return RunFileDialog(dialog.Get(), owner);
}

bool ExportCompleteConfiguration(ConfigStore& store, const std::wstring& path, std::wstring& error) {
    // ReadSnapshot(): die Basis des Zusammenfuehrens bleibt ([15] Phase 3).
    ConfigSnapshot snapshot = store.ReadSnapshot();
    const SettingsValues& options = snapshot.options;
    std::vector<ConfigSet>& sets = snapshot.configSets;
    DeduplicateEntryIds(sets, NewFilterGroupId);
    RefreshReferences(sets);
    const std::vector<FastOpenGroup>& groups = snapshot.fastOpen;
    ExchangeSelection selection;
    selection.options = true;
    selection.configSets = true;
    selection.fastOpen = true;
    for (const ConfigSet& set : sets) {
        selection.setIds.insert(set.id);
    }
    for (const FastOpenGroup& group : groups) {
        selection.groupIds.insert(group.id);
    }
    const std::string text = BuildExportText(options, sets, groups, selection);
    if (!WriteTextFileAtomic(path, text, error)) {
        AVTAIL_LOG_ERR(L"Configuration export to " + log::Quote(path) + L" failed: " + error);
        return false;
    }
    AVTAIL_LOG_INF(L"Complete configuration exported to " + log::Quote(path) + L": all options, " +
                   std::to_wstring(sets.size()) + L" config set(s), " + std::to_wstring(groups.size()) +
                   L" Fast Open group(s), " + log::Bytes(text.size()));
    return true;
}

bool ReadConfigurationFile(const std::wstring& path, const std::wstring& what, exchange::ImportData& data,
                           std::wstring& error) {
    std::string text;
    std::wstring readError;
    if (!ReadTextFile(path, text, readError)) {
        error = FormatStr(IDS_CX_READ_FAILED, path) + L"\n\n" + readError;
        AVTAIL_LOG_ERR(what + L": " + log::Quote(path) + L" could not be read: " + readError);
        return false;
    }
    cfg::Node root;
    cfg::ReadError syntax;
    if (!cfg::ReadToml(text, root, syntax)) {
        wchar_t position[64]{};
        swprintf_s(position, LoadStr(IDS_CX_POSITION).c_str(), syntax.position.line, syntax.position.column);
        error = FormatStr(IDS_CX_SYNTAX, path) + L"\n\n" + position + L" " + syntax.message;
        AVTAIL_LOG_ERR(what + L": syntax error in " + log::Quote(path) + L" at line " +
                       std::to_wstring(syntax.position.line) + L", column " + std::to_wstring(syntax.position.column) +
                       L": " + syntax.message);
        return false;
    }
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    std::wstring problem;
    if (!exchange::ParseImport(root, CatalogOptionSpecs(), NewFilterGroupId, now, data, problem)) {
        error = FormatStr(IDS_CX_INVALID, path) + L"\n\n" + problem;
        AVTAIL_LOG_ERR(what + L": " + log::Quote(path) + L" rejected: " + problem);
        return false;
    }
    AVTAIL_LOG_INF(what + L": read " + log::Quote(path) + L", format version " +
                   std::to_wstring(data.formatVersion) + L", written by " + log::Quote(data.program) + L" at " +
                   log::Quote(data.exported) + L"; " + std::to_wstring(data.options.size()) + L" option(s), " +
                   std::to_wstring(data.configSets.size()) + L" config set(s), " +
                   std::to_wstring(data.fastOpen.size()) + L" Fast Open group(s), " +
                   std::to_wstring(data.warnings.size()) + L" warning(s)");
    // Die Warnungen nennen Inhalte der Datei (Muster, Pfade) - im Einzelnen
    // nur ab Level Dbg ([15] "Validierung und Fehlertoleranz").
    if (!data.warnings.empty()) {
        AVTAIL_LOG_WRN(what + L": " + std::to_wstring(data.warnings.size()) +
                       L" warning(s) in " + log::Quote(path) + L" (details at level Dbg)");
    }
    for (const std::wstring& warning : data.warnings) {
        AVTAIL_LOG_DBG(L"  " + warning);
    }
    return true;
}

bool LoadImportFile(const std::wstring& path, exchange::ImportData& data, std::wstring& error) {
    return ReadConfigurationFile(path, L"Configuration import", data, error);
}

}  // namespace avtail
