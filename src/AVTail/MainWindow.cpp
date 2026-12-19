#include "MainWindow.h"

#include <commctrl.h>
#include <commdlg.h>
#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <vector>

#include "AboutDialog.h"
#include "AppSettings.h"
#include "ChoiceDialog.h"
#include "CrashHandler.h"
#include "DisplayText.h"
#include "FilterGroupDialog.h"
#include "FindDialog.h"
#include "LogText.h"
#include "Logging.h"
#include "LongPath.h"
#include "OpenFileDialog.h"
#include "ConfigSetReferences.h"
#include "ConfigStore.h"
#include "ConfigExchangeDialog.h"
#include "ConfigFile.h"
#include "ConfigSetsDialog.h"
#include "ConfigTransfer.h"
#include "OptionsDialog.h"
#include "FastOpenDialog.h"
#include "FavoriteList.h"
#include "FilterExportDialog.h"
#include "FilterLibraryRegistry.h"
#include "HighlightRulesDialog.h"
#include "SearchProgress.h"
#include "SettingsCatalog.h"
#include "Startup.h"
#include "ShellActions.h"
#include "Strings.h"
#include "TextViewBase.h"
#include "ContextHelp.h"
#include "HelpContent.h"
#include "HelpWindow.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kWindowClassName[] = L"AVTailMainWindow";

// [12] "Open...": ob "Follow Tail" beim Oeffnen gesetzt ist; "Open Recent
// Files": Anzahl gemerkter Dateien und Laenge, ab der ein Pfad im Menue
// gekuerzt wird; Laenge der Dateinamen auf den Reitern - alles
// Konfigurationsoptionen ([14], AppSettings).
bool DefaultFollowTail() { return CurrentSettings().followTailOnOpen; }
// Die ersten zehn Eintraege sind mit 0..9 nummeriert und darueber direkt
// anwaehlbar ([12]).
constexpr std::size_t kRecentNumberedEntries = 10;

// Takt, in dem die Reiter-Anzeigen (Aktivitaet, Filtersymbol) aktualisiert
// werden. Neu gezeichnet werden nur Reiter, deren Anzeige sich geaendert hat.
// [15] --import-config: der Import-Dialog nach dem Start.
constexpr UINT kImportConfigMessage = WM_APP + 40;
// [15] Phase 3: Aenderung im Verzeichnis der Konfigurationsdatei
// (ConfigFileWatcher), danach entprellt ueber kConfigReloadTimerId.
constexpr UINT kConfigFolderChangedMessage = WM_APP + 41;
constexpr UINT_PTR kConfigReloadTimerId = 2;

constexpr UINT_PTR kIndicatorTimerId = 1;

// [17] Trenner zwischen den Ansichten, Mindestbreite je Ansicht, Rahmen der
// fokussierten Ansicht und Abstand der Haelften einer senkrechten Leiste.
constexpr int kViewSplitterPx = 6;
constexpr int kMinViewPx = 150;
constexpr int kViewFramePx = 2;
constexpr int kSharedStripGapPx = 12;  // mit sichtbarem Trenner in der Mitte.
constexpr int kSharedStripBarPx = 4;

// Die Schrift, die Windows selbst fuer Dialoge/Meldungen verwendet
// (Segoe UI unter Windows 7+) - DEFAULT_GUI_FONT waere das veraltete MS
// Shell Dlg. Muss vom Aufrufer per DeleteObject() freigegeben werden.
HFONT CreateUiFont() {
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0)) {
        return nullptr;
    }
    return CreateFontIndirectW(&metrics.lfMessageFont);
}

// Absoluter, normalisierter Pfad (".."/"." aufgeloest, relative Pfade gegen
// das aktuelle Verzeichnis) - Grundlage fuer "ist diese Datei schon offen?"
// und fuer die Recent-Liste. Bei Fehler unveraendert.
std::wstring FullPath(const std::wstring& path) {
    const DWORD needed = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (needed == 0) {
        return path;
    }
    std::wstring full(needed, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), needed, full.data(), nullptr);
    if (written == 0 || written >= needed) {
        return path;
    }
    full.resize(written);
    return full;
}

// Ob ein Recent-Eintrag angezeigt wird ([12]: "Es werden nur Dateien
// angezeigt, die noch existieren"). Netzwerkpfade (UNC und verbundene
// Netzlaufwerke) werden NICHT geprueft und immer angezeigt ([12]-Rueckfrage
// 7): eine nicht erreichbare Freigabe kann GetFileAttributesW sekundenlang
// blockieren - hier im UI-Thread, beim Aufklappen des Menues.
bool IsRecentFileAvailable(const std::wstring& path) {
    if (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\') {
        return true;
    }
    if (path.size() >= 3 && path[1] == L':') {
        const wchar_t root[] = {path[0], L':', L'\\', L'\0'};
        if (GetDriveTypeW(root) == DRIVE_REMOTE) {
            return true;
        }
    }
    const DWORD attributes = GetFileAttributesW(ToExtendedLengthPath(path).c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

// '&' leitet in Menuetexten ein Kuerzel ein - als Zeichen verdoppeln.
std::wstring EscapeMenuText(const std::wstring& text) {
    std::wstring escaped;
    escaped.reserve(text.size());
    for (wchar_t c : text) {
        if (c == L'&') {
            escaped += L'&';
        }
        escaped += c;
    }
    return escaped;
}

}  // namespace

MainWindow::MainWindow() : recentFiles_(15) {}  // Kapazitaet laut Einstellung: ApplyListCapacities().

namespace {

std::vector<HighlightRule> RulesOf(const std::vector<HighlightRuleEntry>& entries) {
    HighlightRuleList list;
    list.Reset(entries);
    return list.Rules();
}

// Gleiche Eintraege (Id und Inhalt; eine Referenz zaehlt ohne ihren Inhalt)?
template <typename Entry, typename Same>
bool SameEntries(const std::vector<Entry>& a, const std::vector<Entry>& b, Same same) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || !same(a[i], b[i])) {
            return false;
        }
    }
    return true;
}

bool SameRuleList(const std::vector<HighlightRule>& a, const std::vector<HighlightRule>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (!SameHighlightRule(a[i], b[i])) {
            return false;
        }
    }
    return true;
}

// Logmeldung: alle Optionen, die vom Standard abweichen.
void LogSettings(const wchar_t* what, const SettingsValues& values) {
    int changed = 0;
    for (const OptionDef& option : SettingsCatalog()) {
        const auto it = values.find(option.key);
        if (it != values.end() && it->second != option.defaultValue) {
            ++changed;
            AVTAIL_LOG_DBG(std::wstring(L"Setting ") + option.key + L" = \"" + it->second + L"\"");
        }
    }
    AVTAIL_LOG_INF(L"Settings " + std::wstring(what) + L": " + std::to_wstring(changed) + L" differ from the defaults");
}

}  // namespace

ConfigSet& MainWindow::ConfigSetById(const std::wstring& id) {
    const int index = FindConfigSet(configSets_, id);
    if (index >= 0) {
        return configSets_[static_cast<std::size_t>(index)];
    }
    if (configSets_.empty() || !configSets_.front().IsDefault()) {
        configSets_.insert(configSets_.begin(), MakeDefaultConfigSet());
    }
    return configSets_.front();
}

std::wstring MainWindow::ActiveConfigSetId() const {
    const FileTab* tab = ActiveTab();
    return tab ? tab->ConfigSetId() : std::wstring(kDefaultConfigSetId);
}

std::shared_ptr<CompiledHighlightRules> MainWindow::CompiledRulesFor(const std::wstring& setId) {
    const std::wstring id = ConfigSetById(setId).id;
    auto it = compiledRules_.find(id);
    if (it == compiledRules_.end()) {
        std::vector<HighlightRule> rules = RulesOf(ConfigSetById(id).rules);
        it = compiledRules_.emplace(id, std::make_shared<CompiledHighlightRules>(rules, CurrentSettings().wordBoundaries)).first;
        compiledSource_[id] = std::move(rules);
    }
    return it->second;
}

void MainWindow::ApplyRulesOf(const std::vector<ConfigSet>& sets) {
    for (const ConfigSet& set : sets) {
        if (FindConfigSet(configSets_, set.id) < 0) {
            continue;
        }
        std::vector<HighlightRule> rules = RulesOf(set.rules);
        const auto it = compiledSource_.find(set.id);
        if (it != compiledSource_.end() && SameRuleList(it->second, rules)) {
            continue;
        }
        ApplyHighlightRules(set.id, rules);
    }
}

void MainWindow::ApplyHighlightRules(const std::wstring& setId, const std::vector<HighlightRule>& rules) {
    // Nur ein vorhandener Satz: ein im Dialog neu angelegter hat noch keine
    // Tabs (frueher fiel er auf [default] zurueck und ueberschrieb dessen
    // Vorschau).
    if (FindConfigSet(configSets_, setId) < 0) {
        return;
    }
    const std::wstring& id = setId;
    auto compiled = std::make_shared<CompiledHighlightRules>(rules, CurrentSettings().wordBoundaries);
    compiledRules_[id] = compiled;
    compiledSource_[id] = rules;
    for (FileTab* tab : AllTabs()) {
        if (tab->ConfigSetId() == id) {
            tab->SetHighlightRules(compiled);
        }
    }
}

void MainWindow::SetTabConfigSet(FileTab& tab, const std::wstring& id) {
    const std::wstring setId = ConfigSetById(id).id;
    if (tab.ConfigSetId() == setId) {
        return;
    }
    AVTAIL_LOG_INF(tab.LogTag() + L"Config set changed by the user: " + log::Quote(ConfigSetById(tab.ConfigSetId()).name) +
                   L" -> " + log::Quote(ConfigSetById(setId).name));
    tab.SetConfigSetId(setId);
    tab.SetHighlightRules(CompiledRulesFor(setId));
    ApplyDisplayDefaults(tab, tab.ExtraLineSpacingPx());
    if (&tab == ActiveTab()) {
        SyncActiveConfigSet();
    }
}

void MainWindow::ApplyDisplayDefaults(FileTab& tab, int spacing) {
    ApplyDisplayDefaults(tab, spacing, ConfigSetById(tab.ConfigSetId()).display);
}

void MainWindow::ApplyDisplayDefaults(FileTab& tab, int spacing, const DisplayDefaults& display) {
    // Nicht gesetzt: der Programmstandard ([14] Display, Encoding).
    const AppSettings& settings = CurrentSettings();
    std::wstring face = display.fontFace.value_or(settings.fontFace);
    if (face == TextViewBase::DefaultFontFace()) {
        face.clear();  // die Standardschrift wird als "Standard" (leer) gemerkt.
    }
    // Ohne Einstellung die Windows-Fensterfarben (auch im Hochkontrast).
    tab.SetBaseStyle(display.foreground.value_or(settings.textColor.value_or(GetSysColor(COLOR_WINDOWTEXT))),
                     display.background.value_or(settings.backgroundColor.value_or(GetSysColor(COLOR_WINDOW))),
                     display.decoration.value_or(Decoration::None));
    ApplyFont(tab, face, display.fontPointSize.value_or(settings.fontPointSize), spacing);
    const EncodingChoice encoding = display.encoding.value_or(settings.defaultEncoding);
    if (tab.CurrentEncodingChoice() != encoding) {
        tab.SetEncodingChoice(encoding);
    }
    // [24] Phase 2: Sonderzeichen; die Wahl im View-Menue bleibt davor.
    FileTab::SpecialCharChoice special;
    special.mode = display.controlChars;
    special.replacement = display.controlCharReplacement;
    special.formatChars = display.showUnicodeFormatChars;
    special.tabArrows = display.showTabArrows;
    special.lineEnds = display.showLineEnds;
    tab.SetSpecialCharDefaults(special);
}

void MainWindow::SyncActiveConfigSet() {
    const std::wstring id = ActiveConfigSetId();
    // Zuerst die Dialoge: ihr commit gilt noch dem bisherigen Satz.
    if (highlightDialog_.IsOpen() && highlightDialogSet_ != id) {
        const std::wstring previousName = ConfigSetById(highlightDialogSet_).name;
        highlightDialog_.SwitchConfigSet(previousName, ConfigSetById(id).id);
        highlightDialogSet_ = id;
        highlightDialog_.SetConfigSetName(ConfigSetById(id).name);
    }
    if (favoritesDialog_.IsOpen() && favoritesDialogSet_ != id) {
        const std::wstring previousName = ConfigSetById(favoritesDialogSet_).name;
        favoritesDialog_.SwitchConfigSet(previousName, ConfigSetById(id).id);
        favoritesDialogSet_ = id;
        favoritesDialog_.SetConfigSetName(ConfigSetById(id).name);
    }
    if (activeConfigSet_ != id) {
        activeConfigSet_ = id;
        filterLibrary_.favorites = ConfigSetById(id).favorites;
        if (FileTab* tab = ActiveTab()) {
            tab->RefreshFilterList();
        }
    }
}

void MainWindow::ShowHighlightDialog() {
    // [12] Phase 10: bestueckt mit den Regeln des aktiven Satzes; jede
    // Aenderung sofort als Vorschau in dessen Tabs, endgueltig erst mit OK.
    highlightHistory_.history.SetEntries(ActiveConfigStore().LoadHighlightHistory());
    if (!highlightDialog_.IsOpen()) {
        highlightDialogSet_ = ActiveConfigSetId();
    }
    // Phase 14: der Dialog arbeitet auf allen Saetzen (Referenzen) - die
    // Vorschau gilt allen betroffenen Tabs, OK/Apply speichert jeden
    // geaenderten Satz.
    HighlightRulesDialog::Callbacks callbacks;
    callbacks.sets = [this]() { return configSets_; };
    callbacks.preview = [this](const std::vector<ConfigSet>& sets) { ApplyRulesOf(sets); };
    callbacks.commit = [this](const std::vector<ConfigSet>& sets) {
        for (const ConfigSet& changed : sets) {
            const int index = FindConfigSet(configSets_, changed.id);
            if (index < 0) {
                continue;
            }
            ConfigSet& set = configSets_[static_cast<std::size_t>(index)];
            if (SameEntries(set.rules, changed.rules,
                            [](const HighlightRuleEntry& a, const HighlightRuleEntry& b) { return a.SameContent(b); })) {
                continue;
            }
            set.rules = changed.rules;
            ActiveConfigStore().SaveConfigSetRules(set.id, set.rules);
            AVTAIL_LOG_INF(L"Highlighting rules of config set " + log::Quote(set.name) + L" saved: " +
                           std::to_wstring(set.rules.size()) + L" rule(s)");
            for (std::size_t i = 0; i < set.rules.size(); ++i) {
                const HighlightRuleEntry& entry = set.rules[i];
                AVTAIL_LOG_DBG(L"  rule #" + std::to_wstring(i + 1) + L" " +
                               DescribeSearchPattern(entry.rule.ToSearchPattern()) +
                               (entry.rule.invert ? L", invert" : L"") +
                               (entry.refSet.empty() ? L"" : L", reference to set " + entry.refSet));
            }
        }
        RefreshReferences(configSets_);
        ApplyRulesOf(configSets_);
    };
    callbacks.revert = [this]() { ApplyRulesOf(configSets_); };
    HFONT uiFont = uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    highlightDialog_.Show(instance_, hwnd_, uiFont, filterInputFont_ ? filterInputFont_ : uiFont, &highlightHistory_,
                          ConfigSetById(highlightDialogSet_).id, std::move(callbacks));
    highlightDialog_.SetConfigSetName(ConfigSetById(highlightDialogSet_).name);
}

void MainWindow::ShowFavoritesDialog() {
    favoritesHistory_.history.SetEntries(filterLibrary_.history.Entries());
    if (!favoritesDialog_.IsOpen()) {
        favoritesDialogSet_ = ActiveConfigSetId();
    }
    FavoritesDialog::Callbacks callbacks;
    callbacks.sets = [this]() { return configSets_; };
    callbacks.commit = [this](const std::vector<ConfigSet>& sets) {
        // Phase 14: jeder geaenderte Satz (Referenzen).
        for (const ConfigSet& changed : sets) {
            const int index = FindConfigSet(configSets_, changed.id);
            if (index < 0) {
                continue;
            }
            ConfigSet& set = configSets_[static_cast<std::size_t>(index)];
            if (SameEntries(set.favorites, changed.favorites, SameFavorite)) {
                continue;
            }
            set.favorites = changed.favorites;
            ActiveConfigStore().SaveConfigSetFavorites(set.id, set.favorites);
            AVTAIL_LOG_INF(L"Filter favorites of config set " + log::Quote(set.name) + L" saved: " +
                           std::to_wstring(set.favorites.size()) + L" favorite(s)");
        }
        RefreshReferences(configSets_);
        // Auch ein anderer aktiver Satz kann die Favoriten referenzieren.
        filterLibrary_.favorites = ConfigSetById(activeConfigSet_).favorites;
        if (FileTab* tab = ActiveTab()) {
            tab->RefreshFilterList();
        }
    };
    HFONT uiFont = uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    favoritesDialog_.Show(instance_, hwnd_, uiFont, filterInputFont_ ? filterInputFont_ : uiFont, &favoritesHistory_,
                          ConfigSetById(favoritesDialogSet_).id, std::move(callbacks));
    favoritesDialog_.SetConfigSetName(ConfigSetById(favoritesDialogSet_).name);
}

MainWindow::~MainWindow() {
    // Normalfall: alles schon in WM_DESTROY abgebaut.
    for (const std::unique_ptr<TabView>& view : views_) {
        if (view) {
            view->DestroyTabs();
        }
    }
    if (filterInputFont_) {
        DeleteObject(filterInputFont_);
    }
    if (uiFont_) {
        DeleteObject(uiFont_);
    }
    if (uiBoldFont_) {
        DeleteObject(uiBoldFont_);
    }
    // Eingehaengt zerstoert es das Menue des Fensters mit.
    if (fastOpenMenu_ && !fastOpenMenuAttached_) {
        DestroyMenu(fastOpenMenu_);
    }
}

bool MainWindow::Create(HINSTANCE instance, int showCommand) {
    instance_ = instance;
    // [14] Einstellungen des Konfigurationsdialogs - vor allem anderen, die
    // Fenster lesen sie beim Aufbau.
    SetCurrentSettings(ActiveConfigStore().LoadOptions());
    LogSettings(L"loaded", CurrentSettingsValues());
    ApplyListCapacities();
    SetCrashDumpEnabled(CurrentSettings().crashDump);
    // Konfigurationssaetze ([12] Phase 13; migriert die Schluessel von
    // vorher) und der Filter-Verlauf ([12] Phase 9); die Favoriten sind die
    // des aktiven Satzes.
    configSets_ = ActiveConfigStore().LoadConfigSets();
    bool repaired = DeduplicateEntryIds(configSets_, NewFilterGroupId);
    if (repaired) {
        AVTAIL_LOG_WRN(L"Duplicate entry ids in the config sets replaced by new ones");
    }
    // Phase 14: Inhalt der Referenzen; solche ohne Original entfallen.
    if (const int dropped = RefreshReferences(configSets_); dropped > 0) {
        AVTAIL_LOG_WRN(std::to_wstring(dropped) + L" reference(s) without an original removed");
        repaired = true;
    }
    if (repaired) {
        ActiveConfigStore().SaveConfigSets(configSets_);  // die neuen Ids bleiben.
    }
    AVTAIL_LOG_INF(std::to_wstring(configSets_.size()) + L" config set(s) loaded");
    for (const ConfigSet& set : configSets_) {
        AVTAIL_LOG_DBG(L"Config set " + DescribeConfigSet(set));
    }
    filterLibrary_.history.SetEntries(ActiveConfigStore().LoadFilterHistory());
    filterLibrary_.favorites = ConfigSetById(kDefaultConfigSetId).favorites;
    AVTAIL_LOG_DBG(L"Filter history: " + std::to_wstring(filterLibrary_.history.Entries().size()) + L" entries");
    fastOpenGroups_ = ActiveConfigStore().LoadFastOpenGroups();
    LogFastOpenGroups(L"loaded");
    fastOpenMenu_ = CreatePopupMenu();

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_TAB_CLASSES | ICC_STANDARD_CLASSES | ICC_LINK_CLASS;  // SysLink: About
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &MainWindow::StaticWndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kWindowClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    // Explicit sizes instead of LoadIcon(): LoadIcon() always picks the
    // SM_CXICON frame and lets Windows downscale it for the title bar, which
    // looks blurry next to the dedicated small frame in AVTail.ico.
    wc.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                             GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.style = CS_DBLCLKS;  // [17] Doppelklick auf den Trenner der Ansichten.
    wc.lpszMenuName = MAKEINTRESOURCEW(IDR_MAINMENU);
    RegisterClassExW(&wc);

    accelerators_ = LoadAcceleratorsW(instance, MAKEINTRESOURCEW(IDR_ACCELERATORS));

    CreateWindowExW(0, kWindowClassName, LoadStr(IDS_APP_NAME).c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                    CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700, nullptr, nullptr, instance, this);
    if (!hwnd_) {
        AVTAIL_LOG_ERR(L"Main window could not be created: " + log::LastErrorText());
        return false;
    }
    ShowWindow(hwnd_, showCommand);
    UpdateWindow(hwnd_);
    return true;
}

bool MainWindow::OpenFile(const std::wstring& requestedPath, bool followTail, bool askIfOpen, int view) {
    const std::wstring path = FullPath(requestedPath);
    const int target = ResolveTargetView(view);

    // [17] Ein Tab derselben Datei in der anderen Ansicht ist gewollt - nur
    // die Zielansicht zaehlt.
    const int existing = View(target).FindTab(path);
    if (existing >= 0 && askIfOpen) {
        const int answer = MessageBoxW(hwnd_, FormatStr(IDS_ALREADY_OPEN, FileNameOf(path)).c_str(),
                                       LoadStr(IDS_APP_NAME).c_str(), MB_YESNO | MB_ICONQUESTION);
        if (answer != IDYES) {
            SetFocusedView(target, false);
            ActivateTab(target, existing);
            return true;
        }
    }
    return CreateTab(path, followTail, target, -1, existing >= 0 ? L" (additional view)" : L"") != nullptr;
}

FileTab* MainWindow::CreateTab(const std::wstring& path, bool followTail, int target, int slot, const wchar_t* note) {
    // [12] Phase 13: der erste Satz mit passendem Namensmuster, sonst
    // [default].
    const ConfigSet& chosenSet = configSets_[static_cast<std::size_t>(ChooseConfigSet(configSets_, path))];
    const std::wstring setId = chosenSet.id;
    const std::wstring setReason = chosenSet.IsDefault() ? std::wstring(L"no name pattern matched")
                                                         : DescribeConfigSetPattern(chosenSet) + L" matched";
    const std::wstring setName = chosenSet.name;
    auto tab = std::make_unique<FileTab>(path, followTail, CompiledRulesFor(setId));
    tab->SetConfigSetId(setId);
    tab->SetChangeCallback([this](FileTab& changed) { OnTabChanged(changed); });
    tab->SetViewContextMenuCallback([this](FileTab& owner, FileTab::View view, POINT screen) {
        ShowViewContextMenu(owner, view, screen);
    });
    tab->SetFilterResources(uiFont_, filterInputFont_, &filterLibrary_);
    tab->SetFavoritesDialogCallback([this]() { ShowFavoritesDialog(); });
    tab->SetSpoolStoppedCallback(
        [this](FileTab& stopped, const FilterSpoolStatus& status) { OnSpoolStopped(stopped, status); });
    tab->SetToastCallback(
        [this](const std::wstring& title, const std::vector<std::wstring>& lines) { ShowToast(title, lines); });
    FileTab* const owner = tab.get();
    tab->SetFavoriteUpdatedCallback([this, owner]() {
        // [20] Der Gruppendialog hat einen Favoriten des Satzes geaendert.
        ConfigSet& set = ConfigSetById(owner->ConfigSetId());
        set.favorites = filterLibrary_.favorites;
    });
    tab->SetFavoriteAddedCallback([this, owner](const FilterGroup& group) {
        // Strg+D hat in den Satz des Tabs gespeichert (filterLibrary_ haelt
        // dessen Favoriten samt dem neuen).
        ConfigSet& set = ConfigSetById(owner->ConfigSetId());
        set.favorites = filterLibrary_.favorites;
        if (favoritesDialog_.IsOpen()) {
            favoritesDialog_.AppendSavedFavorite(set.id, group);
        }
    });
    if (!tab->Open(hwnd_, instance_)) {
        AVTAIL_LOG_WRN(tab->LogTag() + L"Cannot open " + path + L": " + log::LastErrorText());
        MessageBoxW(hwnd_, FormatStr(IDS_ERROR_OPEN_FILE, path).c_str(), LoadStr(IDS_APP_NAME).c_str(),
                    MB_OK | MB_ICONERROR);
        return nullptr;
    }
    AVTAIL_LOG_INF(tab->LogTag() + L"Opened " + path + note + L" in view " + std::to_wstring(target + 1) +
                   L", follow tail " + log::OnOff(followTail) + L", config set " + log::Quote(setName) + L" (" +
                   setReason + L")");
    ApplyDisplayDefaults(*tab, CurrentSettings().lineSpacingPx);  // Standards des Satzes (Phase 13).

    TabView& view = View(target);
    const int index = view.InsertTab(slot < 0 ? view.Count() : slot, std::move(tab));
    RenumberViews();
    // Der erste Reiter blendet die Leiste ein.
    LayoutChildren();
    SetFocusedView(target, false);
    ActivateTab(target, index);
    AddToRecentFiles(path);
    return owner;
}

void MainWindow::OpenFiles(const std::vector<OpenSpec>& specs, bool followTail) {
    if (specs.empty()) {
        return;
    }
    CollectResult result;
    auto collect = [&](SearchState* state) {
        CollectOptions options;
        if (state) {
            options.cancelled = [state]() { return state->cancel.load(); };
            options.progress = [state](std::size_t directories, std::size_t files) {
                state->directories = directories;
                state->files = files;
            };
        }
        options.unreadable = [](const std::wstring& directory, DWORD error) {
            AVTAIL_LOG_WRN(L"Folder not readable, skipped: " + directory + L" - " + log::ErrorText(error));
        };
        result = CollectFiles(specs, options);
    };
    for (const OpenSpec& spec : specs) {
        AVTAIL_LOG_DBG(L"Open request: " + DescribeOpenSpec(spec));
    }
    const auto searchStart = std::chrono::steady_clock::now();
    const bool search = std::any_of(specs.begin(), specs.end(),
                                    [](const OpenSpec& spec) { return spec.kind != OpenSpec::Kind::Path; });
    if (search) {
        // Wartecursor, ab einer spuerbaren Dauer ein Dialog mit Abbrechen.
        if (!RunSearchWithProgress(hwnd_, instance_, [&](SearchState& state) { collect(&state); })) {
            AVTAIL_LOG_INF(L"File search cancelled by the user");
            return;
        }
        AVTAIL_LOG_INF(L"File search: " + std::to_wstring(specs.size()) + L" request(s), " +
                       std::to_wstring(result.files.size()) + L" file(s) found, " +
                       std::to_wstring(result.patternsWithoutHits.size()) + L" pattern(s) without hits, " +
                       log::Millis(std::chrono::steady_clock::now() - searchStart));
    } else {
        collect(nullptr);
    }

    for (const std::wstring& duplicate : result.duplicates) {
        AVTAIL_LOG_DBG(L"Requested more than once, opened once: " + duplicate);
    }
    for (const std::wstring& pattern : result.patternsWithoutHits) {
        AVTAIL_LOG_WRN(L"No file matches " + log::Quote(pattern));
    }

    // Bereits geoeffnete Treffer eines Musters (Fast Open: nie erneut).
    // Ausdruecklich genannte Dateien fragt OpenFile() wie bisher einzeln.
    struct Planned {
        const CollectedFile* file;
        bool alreadyOpen;
    };
    const AppSettings& settings = CurrentSettings();
    std::vector<Planned> planned;
    std::size_t alreadyOpenCount = 0;
    // Fast Open: fehlende Dateien kommen in den gemeinsamen Hinweis mit den
    // Mustern ohne Treffer statt in je eine Fehlermeldung ([13]).
    std::vector<std::wstring> missing;
    for (const CollectedFile& file : result.files) {
        // [17] Nur die Zielansicht zaehlt.
        const int target = file.view == 0 ? focused_ : std::clamp(file.view - 1, 0, 1);
        const bool alreadyOpen = (file.fromPattern || file.neverReopen) && View(target).FindTab(file.path) >= 0;
        if (alreadyOpen && (file.neverReopen || !settings.askForDuplicates)) {
            AVTAIL_LOG_DBG(L"Already open, skipped: " + file.path);
            continue;
        }
        if (file.neverReopen && !file.fromPattern && !alreadyOpen) {
            const DWORD attributes = GetFileAttributesW(ToExtendedLengthPath(file.path).c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                AVTAIL_LOG_WRN(L"File not found: " + file.path);
                missing.push_back(file.path);
                continue;
            }
        }
        alreadyOpenCount += alreadyOpen ? 1 : 0;
        planned.push_back({&file, alreadyOpen});
    }
    if (!result.patternsWithoutHits.empty() || !missing.empty()) {
        std::vector<std::wstring> lines = result.patternsWithoutHits;
        lines.insert(lines.end(), missing.begin(), missing.end());
        const UINT title = !missing.empty()                           ? IDS_TOAST_NOT_FOUND
                           : result.patternsWithoutHits.size() == 1 ? IDS_TOAST_NO_MATCH
                                                                    : IDS_TOAST_NO_MATCHES;
        ShowToast(LoadStr(title), lines);
    }
    if (alreadyOpenCount > 0) {
        // Eine gemeinsame Rueckfrage statt einer je Datei.
        wchar_t text[512]{};
        swprintf_s(text, LoadStr(IDS_ALREADY_OPEN_MANY).c_str(), static_cast<unsigned>(alreadyOpenCount));
        const bool reopen = MessageBoxW(hwnd_, text, LoadStr(IDS_APP_NAME).c_str(), MB_YESNO | MB_ICONQUESTION) == IDYES;
        AVTAIL_LOG_INF(std::to_wstring(alreadyOpenCount) + L" matching file(s) already open, user chose " +
                       (reopen ? L"to open them again" : L"to skip them"));
        if (!reopen) {
            planned.erase(std::remove_if(planned.begin(), planned.end(),
                                         [](const Planned& entry) { return entry.alreadyOpen; }),
                          planned.end());
        }
    }

    // Schutz vor versehentlich grossen Mengen.
    if (settings.confirmThreshold > 0 && planned.size() > settings.confirmThreshold) {
        enum { kAll = 100, kFirst = 101 };
        wchar_t instruction[256]{};
        swprintf_s(instruction, LoadStr(IDS_OPEN_MANY_INSTRUCTION).c_str(), static_cast<unsigned>(planned.size()));
        wchar_t all[128]{};
        swprintf_s(all, LoadStr(IDS_OPEN_MANY_ALL).c_str(), static_cast<unsigned>(planned.size()));
        wchar_t first[128]{};
        swprintf_s(first, LoadStr(IDS_OPEN_MANY_FIRST).c_str(), settings.confirmThreshold);
        const int choice =
            ShowChoiceDialog(hwnd_, LoadStr(IDS_APP_NAME), instruction, LoadStr(IDS_OPEN_MANY_CONTENT),
                             {{kAll, all}, {kFirst, first}, {IDCANCEL, LoadStr(IDS_OPEN_MANY_NONE)}}, kFirst, IDCANCEL);
        if (choice == IDCANCEL) {
            AVTAIL_LOG_INF(L"Opening " + std::to_wstring(planned.size()) + L" files declined by the user");
            return;
        }
        AVTAIL_LOG_INF(std::to_wstring(planned.size()) + L" files to open (threshold " +
                       std::to_wstring(settings.confirmThreshold) + L"), user chose " +
                       (choice == kFirst ? L"the first " + std::to_wstring(settings.confirmThreshold) : L"all"));
        if (choice == kFirst) {
            planned.resize(settings.confirmThreshold);
        }
    }

    for (const Planned& entry : planned) {
        const CollectedFile& file = *entry.file;
        OpenFile(file.path, followTail, /*askIfOpen=*/!file.fromPattern && !file.neverReopen, file.view);
    }
}

void MainWindow::ShowToast(const std::wstring& title, const std::vector<std::wstring>& lines) {
    toast_.Show(hwnd_, instance_, uiFont_, uiBoldFont_, title, lines);
}

FileTab* MainWindow::ActiveTab() const {
    return views_[static_cast<std::size_t>(focused_)] ? FocusedView().ActiveTab() : nullptr;
}

bool MainWindow::PreTranslateMessage(MSG& msg) {
    // [23] Hilfe- und Cheat-Sheet-Fenster verarbeiten ihre Tasten selbst
    // (unterklassierte Steuerelemente) - keine Beschleuniger/Hotkeys hier.
    if (OwnsHelpWindowMessage(msg.hwnd)) {
        return false;
    }
    // [17] Fokuswechsel: ein Klick in eine Ansicht (Reiter, Haupt- und
    // Filteransicht, Kopf-/Eingabebereich, Platzhalter) fokussiert sie -
    // bevor die Ansicht den Klick verarbeitet. Tastatur: die Ansicht mit dem
    // Tastaturfokus (z.B. nach Tab oder einem Dialog).
    if (secondVisible_) {
        if (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN || msg.message == WM_MBUTTONDOWN ||
            msg.message == WM_LBUTTONDBLCLK) {
            const int view = ViewOwning(msg.hwnd);
            if (view >= 0) {
                SetFocusedView(view, false);
            }
        } else if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
            const int view = ViewOwning(GetFocus());
            if (view >= 0 && view != focused_) {
                SetFocusedView(view, false);
            }
        }
    }
    // Der Highlighting-Dialog (Phase 10) bekommt seine Tastatur selbst -
    // weder Beschleuniger noch Hotkeys des Hauptfensters.
    if (highlightDialog_.IsOpen() &&
        (msg.hwnd == highlightDialog_.Handle() || IsChild(highlightDialog_.Handle(), msg.hwnd))) {
        return highlightDialog_.PreTranslateMessage(msg);
    }
    if (favoritesDialog_.IsOpen() &&
        (msg.hwnd == favoritesDialog_.Handle() || IsChild(favoritesDialog_.Handle(), msg.hwnd))) {
        return favoritesDialog_.PreTranslateMessage(msg);
    }
    // [20] Nachtrag: der nicht modale Gruppendialog ebenso.
    if (FilterGroupDialog::Owns(msg.hwnd)) {
        return FilterGroupDialog::PreTranslateMessage(msg);
    }
    // Strg+C/Strg+Einfg in einem Eingabefeld (Comboboxen, Pfadfeld der
    // Symbolleiste, Suchfeld der Filteransicht) kopieren dessen Text - nicht
    // die markierten Zeilen. Ebenso markiert Strg+A ([18] "Select All") dort
    // den Text des Felds.
    if (msg.message == WM_KEYDOWN && (msg.wParam == 'C' || msg.wParam == VK_INSERT || msg.wParam == 'A') &&
        (GetKeyState(VK_CONTROL) & 0x8000) != 0) {
        wchar_t className[16] = {};
        GetClassNameW(GetFocus(), className, static_cast<int>(std::size(className)));
        if (_wcsicmp(className, L"Edit") == 0) {
            return false;
        }
    }
    // ESC bricht einen laufenden "Goto Line" der Hauptansicht ab ([12]
    // Rueckfrage 6).
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
        FileTab* tab = ActiveTab();
        if (tab && tab->IsGotoRunning()) {
            tab->CancelGoto();
            return true;
        }
        // [22] ESC bricht eine laufende Suche ab (und verwirft den Cache).
        if (tab && tab->IsFindRunning()) {
            tab->CancelFind();
            return true;
        }
    }
    if (accelerators_ && TranslateAcceleratorW(hwnd_, accelerators_, &msg)) {
        return true;
    }
    // Hotkeys der Filteransicht ([12] Phase 9) gelten fuer den aktiven Tab,
    // egal welches seiner Kind-Fenster den Fokus hat.
    if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
        FileTab* tab = ActiveTab();
        if (tab && tab->HandleFilterHotkey(msg)) {
            return true;
        }
    }
    return false;
}

LRESULT CALLBACK MainWindow::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* created = reinterpret_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        created->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT MainWindow::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case kImportConfigMessage:
            ImportConfiguration(std::move(pendingImport_));
            pendingImport_.clear();
            return 0;
        case kConfigFolderChangedMessage:
            // Nicht verlaengern: im selben Verzeichnis kann laufend eine
            // Logdatei wachsen - die Pruefung kaeme sonst nie.
            configWatcher_.Acknowledge();
            if (!configReloadTimerArmed_) {
                configReloadTimerArmed_ = true;
                SetTimer(hwnd_, kConfigReloadTimerId,
                         static_cast<UINT>(std::max(CurrentSettings().configReloadDelayMs, 10)), nullptr);
            }
            return 0;
        case WM_ACTIVATEAPP:
            // Auch fuer Laufwerke ohne verlaessliche Benachrichtigung.
            if (wParam) {
                CheckConfigReload();
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        case WM_ACTIVATE:
            // Z.B. nach dem Schliessen des Highlighting-Dialogs.
            if (LOWORD(wParam) != WA_INACTIVE) {
                ApplyPendingConfigReload();
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        case WM_CREATE:
            CreateUiFonts();
            CreateViews();
            // Symbolleiste (Phase 4).
            if (toolbar_.Create(hwnd_, instance_, uiFont_)) {
                toolbar_.SetEventCallback([this](const MainToolbar::Event& event) { OnToolbarEvent(event); });
            }
            // Das ganze Fenster ist Ablageziel fuer Dateien aus dem Explorer:
            // WM_DROPFILES geht an das naechste Fenster der Elternkette mit
            // WS_EX_ACCEPTFILES - die Kindfenster haben es nicht, also landet
            // jede Ablage (Reiter, Ansichten, Filterbereich) hier.
            DragAcceptFiles(hwnd_, TRUE);
            // [23] Hilfe und Kontexthilfe (F1, Shift+F1).
            InitHelpWindows(instance_, hwnd_, uiFont_);
            InstallContextHelp(instance_, hwnd_, [](const std::wstring& topic) { ShowHelpTopic(topic); });
            return 0;
        case WM_DROPFILES:
            OnDropFiles(reinterpret_cast<HDROP>(wParam));
            return 0;
        case WM_SIZE:
            LayoutChildren();
            toast_.Reposition();
            return 0;
        case WM_MOVE:
            toast_.Reposition();
            return 0;
        case WM_SETFOCUS:
            // The main frame window itself has no use for keyboard input -
            // without this, it receives focus (e.g. right after
            // ShowWindow(), on alt-tab back into the app or a click on its
            // title bar) and silently swallows every keystroke. Hand it on
            // to the active tab's main view.
            FocusViewContent(focused_);
            return 0;
        case WM_ERASEBKGND:
            // [17] WM_PAINT fuellt den Hintergrund selbst (doppelt gepuffert):
            // kein Flackern von Rahmen und Trenner beim Ziehen.
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd_, &ps);
            RECT client{};
            GetClientRect(hwnd_, &client);
            if (client.right > 0 && client.bottom > 0) {
                HDC buffer = CreateCompatibleDC(dc);
                HBITMAP bitmap = CreateCompatibleBitmap(dc, client.right, client.bottom);
                HGDIOBJ old = SelectObject(buffer, bitmap);
                FillRect(buffer, &ps.rcPaint, GetSysColorBrush(COLOR_BTNFACE));
                PaintViewFrames(buffer);  // [17]
                BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
                       ps.rcPaint.bottom - ps.rcPaint.top, buffer, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
                SelectObject(buffer, old);
                DeleteObject(bitmap);
                DeleteDC(buffer);
            }
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_SETCURSOR:
            if (reinterpret_cast<HWND>(wParam) == hwnd_ && LOWORD(lParam) == HTCLIENT) {
                POINT point{};
                GetCursorPos(&point);
                ScreenToClient(hwnd_, &point);
                if (IsOverViewSplitter(point)) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                    return TRUE;
                }
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        case WM_LBUTTONDOWN:
            if (IsOverViewSplitter(POINT{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))})) {
                viewSplitDragging_ = true;
                SetCapture(hwnd_);
            }
            return 0;
        case WM_LBUTTONDBLCLK:
            // [17] Doppelklick setzt den Trenner auf die Mitte zurueck.
            if (IsOverViewSplitter(POINT{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))})) {
                viewSplitRatio_ = 0.5;
                LayoutChildren();
                RedrawWindow(hwnd_, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (viewSplitDragging_ && viewSplitArea_ > 0) {
                const int x = static_cast<short>(LOWORD(lParam)) - kViewSplitterPx / 2 - viewSplitLeft_;
                const double ratio = std::clamp(static_cast<double>(x) / viewSplitArea_, 0.0, 1.0);
                if (ratio != viewSplitRatio_) {
                    viewSplitRatio_ = ratio;
                    LayoutChildren();
                    // Sofort zeichnen - wie der Trenner der Filteransicht (#37).
                    // Nur, was das Verschieben ungueltig gemacht hat: alles neu
                    // zu zeichnen (mit Loeschen) liess die Anzeige flackern.
                    RedrawWindow(hwnd_, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
                }
            }
            return 0;
        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
            if (viewSplitDragging_) {
                viewSplitDragging_ = false;
                // Die Mindestbreiten begrenzen: der Anteil folgt der Anzeige.
                const int left = viewRects_[0].right - viewSplitLeft_;
                if (viewSplitArea_ > 0) {
                    viewSplitRatio_ = static_cast<double>(left) / viewSplitArea_;
                }
                if (msg == WM_LBUTTONUP) {
                    ReleaseCapture();
                }
            }
            return 0;
        case WM_COMMAND:
            // HIWORD 1: Beschleuniger (fuer das Log, z.B. Ctrl+T statt Menue).
            commandFromAccelerator_ = HIWORD(wParam) == 1 && lParam == 0;
            OnCommand(LOWORD(wParam));
            commandFromAccelerator_ = false;
            return 0;
        case WM_INITMENUPOPUP:
            OnInitMenuPopup(reinterpret_cast<HMENU>(wParam));
            return 0;
        case WM_HELP:
            // [23] F1 bei geoeffnetem Menue (HELPINFO_MENUITEM).
            HandleHelpMessage(lParam);
            return TRUE;
        case WM_MENUSELECT:
            NoteMenuSelect(wParam, lParam);
            OnMenuSelect(reinterpret_cast<HMENU>(lParam), LOWORD(wParam), HIWORD(wParam));
            return 0;
        case WM_EXITMENULOOP:
            HideMenuTip();
            return 0;
        case WM_SETTINGCHANGE:
            // [14]: Hochkontrast ein/aus - eigene Farben entfallen dort.
            if (wParam == SPI_SETHIGHCONTRAST) {
                RefreshAppearance();
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        case WM_SYSCOLORCHANGE:
            RefreshAppearance();
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        case WM_TIMER:
            if (wParam == kIndicatorTimerId) {
                // Reiter-Anzeigen (Aktivitaet, Filtersymbol) - z.B. das
                // Grauwerden nach 10 s ohne Aenderung, das ohne eigenes
                // Ereignis eintritt.
                for (const std::unique_ptr<TabView>& view : views_) {
                    view->Strip().RefreshIndicators();
                }
            } else if (wParam == kConfigReloadTimerId) {
                KillTimer(hwnd_, kConfigReloadTimerId);
                configReloadTimerArmed_ = false;
                CheckConfigReload();
            }
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd_, kIndicatorTimerId);
            KillTimer(hwnd_, kConfigReloadTimerId);
            configWatcher_.Stop();
            toast_.Close();
            UninstallContextHelp();
            CloseHelpWindows();
            // Joins every tab's background threads (FileTab::Close()). Die
            // Ansichten selbst bleiben bis zum Destruktor (ihre Fenster
            // bekommen noch WM_DESTROY).
            for (const std::unique_ptr<TabView>& view : views_) {
                view->DestroyTabs();
            }
            PostQuitMessage(0);
            return 0;
        case WM_DPICHANGED: {
            // Only reached on Windows 10 1607+, where the manifest (see
            // resources/app.manifest) opts us into PerMonitorV2: Windows
            // does not rescale the window for us, it just suggests a new
            // size/position via lParam that keeps the window's on-screen
            // extent visually consistent across the DPI change. Windows 7
            // never sends this message (it only ever grants System DPI
            // Aware), so this handler is inert there.
            //
            // This only repositions the window frame. Rescaling fonts and
            // metrics is still open - see docs/Decisions.md #7.
            const RECT* suggested = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                         suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

void MainWindow::CreateUiFonts() {
    uiFont_ = CreateUiFont();
    // Der aktive Reiter steht in Fettschrift (TabStrip).
    if (uiFont_) {
        LOGFONTW bold{};
        GetObjectW(uiFont_, sizeof(bold), &bold);
        bold.lfWeight = FW_BOLD;
        uiBoldFont_ = CreateFontIndirectW(&bold);
        // Eingabezeile der Filteransicht ([12] Phase 9): Monospace gemaess
        // der automatischen Wahl der Anwendung, so hoch wie die UI-Schrift.
        LOGFONTW mono = bold;
        mono.lfWeight = FW_NORMAL;
        mono.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
        wcsncpy_s(mono.lfFaceName, TextViewBase::DefaultFontFace().c_str(), LF_FACESIZE - 1);
        filterInputFont_ = CreateFontIndirectW(&mono);
    }
}

// Die Reiterleiste (Phase 5, docs/Decisions.md #28) - Bedienungen kommen als
// Callbacks; die Lage stammt aus den gespeicherten Einstellungen.
void MainWindow::CreateViews() {
    const HFONT font = uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    const auto position = static_cast<TabStrip::Position>(std::clamp(CurrentSettings().tabPosition, 0, 3));
    for (std::unique_ptr<TabView>& slot : views_) {
        slot = std::make_unique<TabView>();
        TabView* view = slot.get();
        view->Create(hwnd_, instance_, font, uiBoldFont_);
        // Der Index einer Ansicht kann wechseln (Ausblenden der ersten) - die
        // Callbacks fragen ihn jedes Mal neu.
        TabStrip::Callbacks callbacks;
        callbacks.select = [this, view](int index) { ActivateTab(ViewIndex(*view), index); };
        callbacks.close = [this, view](int index) { CloseTab(ViewIndex(*view), index); };
        callbacks.contextMenu = [this, view](int index, POINT screen) {
            ShowTabContextMenu(ViewIndex(*view), index, screen);
        };
        callbacks.emptyContextMenu = [this, view](POINT screen) { ShowViewAreaMenu(ViewIndex(*view), screen); };
        callbacks.moved = [view](int from, int to) { view->MoveTab(from, to); };
        callbacks.layoutChanged = [this]() { LayoutChildren(); };
        callbacks.indicators = [view](int index, std::int64_t now) {
            FileTab* tab = view->Tab(index);
            return tab ? tab->Indicators(now) : TabIndicators{};
        };
        callbacks.dragOutside = [this, view](int index, POINT screen, bool copy, bool drop) {
            return OnTabDragOutside(ViewIndex(*view), index, screen, copy, drop);
        };
        callbacks.dragCancelled = [this]() { ClearDropMarks(); };
        view->Strip().SetCallbacks(std::move(callbacks));
        view->Strip().SetPosition(position);
        view->SetPlaceholderMenuCallback([this, view](POINT screen) { ShowViewAreaMenu(ViewIndex(*view), screen); });
    }
    SetTimer(hwnd_, kIndicatorTimerId, static_cast<UINT>(CurrentSettings().indicatorRefreshMs), nullptr);
    SyncConfigGeneration();
    UpdateConfigWatcher();
}

// Layout (Phasen 4/5): ganz oben die Symbolleiste in voller Breite, darunter
// die Flaeche fuer Tab-Leiste und Inhalte. Die Leiste liegt je nach
// Einstellung oben, unten, links oder rechts an dieser Flaeche (Dicke laut
// TabStrip::PreferredThickness()); die Inhalte der Tabs fuellen den Rest.
// Ohne Tabs ist die Leiste ausgeblendet.
void MainWindow::LayoutChildren() {
    if (!views_[0] || !views_[1]) {
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int toolbarHeight = toolbar_.Handle() ? toolbar_.Height() : 0;
    if (toolbar_.Handle()) {
        toolbar_.SetBounds(0, 0, client.right);
    }
    RECT area = client;
    area.top = std::min(client.bottom, static_cast<LONG>(toolbarHeight));

    TabStrip& first = View(0).Strip();
    const TabStrip::Position position = first.GetPosition();
    const bool horizontal = first.IsHorizontal();
    auto stripOf = [&](RECT outer, int thickness, RECT& content) {
        thickness = std::min(thickness, static_cast<int>(horizontal ? outer.bottom - outer.top : outer.right - outer.left));
        RECT strip = outer;
        content = outer;
        switch (position) {
            case TabStrip::Position::Top: strip.bottom = strip.top + thickness; content.top = strip.bottom; break;
            case TabStrip::Position::Bottom: strip.top = strip.bottom - thickness; content.bottom = strip.top; break;
            case TabStrip::Position::Left: strip.right = strip.left + thickness; content.left = strip.right; break;
            case TabStrip::Position::Right: strip.left = strip.right - thickness; content.right = strip.left; break;
        }
        return strip;
    };

    if (!secondVisible_) {
        // Eine Ansicht: wie bisher - ohne Tabs ist die Leiste ausgeblendet.
        View(1).Hide();
        viewSplitter_ = RECT{};
        sharedStripGap_ = RECT{};
        viewRects_[0] = area;
        viewRects_[1] = RECT{};
        TabView& view = View(0);
        if (view.Empty()) {
            view.Layout(nullptr, area, /*placeholder=*/false);
            return;
        }
        RECT content{};
        const RECT strip = stripOf(area, view.Strip().PreferredThickness(), content);
        view.Layout(&strip, content, false);
        return;
    }

    // [17] Zwei Ansichten nebeneinander. Links/rechts: eine gemeinsame
    // senkrechte Leiste, oben die Reiter der ersten, unten die der zweiten.
    RECT rest = area;
    RECT shared{};
    sharedStripGap_ = RECT{};
    if (!horizontal) {
        const int thickness = std::max(View(0).Strip().PreferredThickness(), View(1).Strip().PreferredThickness());
        shared = stripOf(area, thickness, rest);
    }
    const int width = std::max(0, static_cast<int>(rest.right - rest.left) - kViewSplitterPx);
    int left = static_cast<int>(std::lround(viewSplitRatio_ * width));
    if (width >= 2 * kMinViewPx) {
        left = std::clamp(left, kMinViewPx, width - kMinViewPx);
    } else {
        left = width / 2;
    }
    viewSplitArea_ = width;
    viewSplitLeft_ = rest.left;
    viewRects_[0] = RECT{rest.left, rest.top, rest.left + left, rest.bottom};
    viewSplitter_ = RECT{viewRects_[0].right, rest.top, viewRects_[0].right + kViewSplitterPx, rest.bottom};
    viewRects_[1] = RECT{viewSplitter_.right, rest.top, rest.right, rest.bottom};
    for (int i = 0; i < 2; ++i) {
        RECT inner = viewRects_[static_cast<std::size_t>(i)];
        InflateRect(&inner, -kViewFramePx, -kViewFramePx);
        inner.right = std::max(inner.left, inner.right);
        inner.bottom = std::max(inner.top, inner.bottom);
        RECT content{};
        RECT strip{};
        if (horizontal) {
            strip = stripOf(inner, View(i).Strip().PreferredThickness(), content);
        } else {
            const int height = shared.bottom - shared.top;
            strip = shared;
            if (i == 0) {
                strip.bottom = shared.top + std::max(0, (height - kSharedStripGapPx) / 2);
                sharedStripGap_ = RECT{shared.left, strip.bottom, shared.right, strip.bottom};
            } else {
                strip.top = shared.top + std::min(height, (height + kSharedStripGapPx) / 2);
                sharedStripGap_.bottom = strip.top;
            }
            content = inner;
        }
        View(i).Layout(&strip, content, /*placeholder=*/true);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);  // Rahmen und Trenner (WM_PAINT fuellt selbst).
}

int MainWindow::ViewIndex(const TabView& view) const {
    return views_[1].get() == &view ? 1 : 0;
}

std::vector<FileTab*> MainWindow::AllTabs() const {
    std::vector<FileTab*> tabs;
    for (const std::unique_ptr<TabView>& view : views_) {
        if (!view) {
            continue;
        }
        for (const std::unique_ptr<FileTab>& tab : view->Tabs()) {
            tabs.push_back(tab.get());
        }
    }
    return tabs;
}

bool MainWindow::LocateTab(const FileTab* tab, int& view, int& index) const {
    for (int i = 0; i < 2; ++i) {
        const int found = views_[static_cast<std::size_t>(i)] ? View(i).IndexOf(tab) : -1;
        if (found >= 0) {
            view = i;
            index = found;
            return true;
        }
    }
    return false;
}

int MainWindow::ViewOwning(HWND window) const {
    for (int i = 0; i < 2; ++i) {
        if (views_[static_cast<std::size_t>(i)] && View(i).Owns(window)) {
            return i;
        }
    }
    return -1;
}

int MainWindow::ViewAt(POINT client) const {
    if (!secondVisible_) {
        return 0;
    }
    for (int i = 0; i < 2; ++i) {
        if (PtInRect(&viewRects_[static_cast<std::size_t>(i)], client)) {
            return i;
        }
        POINT screen = client;
        ClientToScreen(hwnd_, &screen);
        if (View(i).Strip().ContainsScreenPoint(screen)) {
            return i;
        }
    }
    return focused_;
}

int MainWindow::ResolveTargetView(int view) {
    if (view == 2) {
        ShowSecondView();
        return 1;
    }
    if (view == 1) {
        return 0;
    }
    return focused_;
}

void MainWindow::SetFocusedView(int index, bool moveKeyboardFocus) {
    if (index < 0 || index > 1 || (index == 1 && !secondVisible_)) {
        return;
    }
    if (index != focused_) {
        AVTAIL_LOG_DBG(L"View " + std::to_wstring(index + 1) + L" focused");
        focused_ = index;
        UpdateViewDecorations();
        // Wie ein Tabwechsel: Dialoge und Favoriten folgen dem aktiven Tab.
        SyncActiveConfigSet();
        UpdateWindowTitle();
        UpdateToolbar();
    }
    if (moveKeyboardFocus) {
        FocusViewContent(index);
    }
}

void MainWindow::FocusViewContent(int index) {
    if (!views_[static_cast<std::size_t>(index)]) {
        return;
    }
    TabView& view = View(index);
    if (FileTab* tab = view.ActiveTab()) {
        tab->Focus();
    } else if (view.Placeholder() && IsWindowVisible(view.Placeholder())) {
        SetFocus(view.Placeholder());
    }
}

void MainWindow::UpdateViewDecorations() {
    for (int i = 0; i < 2; ++i) {
        View(i).Strip().SetDimmed(secondVisible_ && i != focused_);
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
}

// [17] Rahmen der fokussierten Ansicht - nur mit zwei Ansichten.
void MainWindow::PaintViewFrames(HDC dc) {
    if (!secondVisible_) {
        return;
    }
    COLORREF color = CurrentSettings().focusFrameColor;
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0) {
        color = GetSysColor(COLOR_HIGHLIGHT);
    }
    auto frame = [&](int view, COLORREF frameColor) {
        HBRUSH brush = CreateSolidBrush(frameColor);
        RECT rect = viewRects_[static_cast<std::size_t>(view)];
        for (int i = 0; i < kViewFramePx; ++i) {
            FrameRect(dc, &rect, brush);
            InflateRect(&rect, -1, -1);
        }
        DeleteObject(brush);
    };
    frame(focused_, color);
    if (dropTargetView_ >= 0 && dropTargetView_ != focused_) {
        // Ziel eines gezogenen Reiters: Rahmen in halber Staerke der Farbe.
        const COLORREF face = GetSysColor(COLOR_BTNFACE);
        frame(dropTargetView_, RGB((GetRValue(color) + GetRValue(face)) / 2, (GetGValue(color) + GetGValue(face)) / 2,
                                   (GetBValue(color) + GetBValue(face)) / 2));
    }
    // Trenner zwischen den Haelften der gemeinsamen senkrechten Leiste.
    if (sharedStripGap_.bottom > sharedStripGap_.top && sharedStripGap_.right > sharedStripGap_.left) {
        const int middle = (sharedStripGap_.top + sharedStripGap_.bottom) / 2;
        const int bar = std::min<int>(kSharedStripBarPx, sharedStripGap_.bottom - sharedStripGap_.top);
        RECT line{sharedStripGap_.left, middle - bar / 2, sharedStripGap_.right, middle - bar / 2 + bar};
        FillRect(dc, &line, GetSysColorBrush(COLOR_3DSHADOW));
    }
}

bool MainWindow::IsOverViewSplitter(POINT client) const {
    return secondVisible_ && PtInRect(&viewSplitter_, client) != FALSE;
}

void MainWindow::ShowSecondView() {
    if (secondVisible_) {
        return;
    }
    AVTAIL_LOG_INF(L"Second view shown");
    secondVisible_ = true;
    viewSplitRatio_ = 0.5;  // Beim Einblenden steht der Trenner in der Mitte.
    LayoutChildren();
    UpdateViewDecorations();
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

bool MainWindow::HideView(int index) {
    if (!secondVisible_ || index < 0 || index > 1 || !View(index).Empty()) {
        return false;
    }
    AVTAIL_LOG_INF(L"View " + std::to_wstring(index + 1) + L" hidden");
    if (index == 0) {
        // Die verbleibende Ansicht ist danach die erste.
        std::swap(views_[0], views_[1]);
    }
    secondVisible_ = false;
    View(1).Hide();
    focused_ = 0;
    View(0).Activate(View(0).ActiveIndex());
    LayoutChildren();
    UpdateViewDecorations();
    SyncActiveConfigSet();
    UpdateWindowTitle();
    UpdateToolbar();
    if (GetForegroundWindow() == hwnd_) {
        FocusViewContent(0);
    }
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    return true;
}

void MainWindow::MaybeAutoHideView(int index) {
    if (secondVisible_ && View(index).Empty() && CurrentSettings().autoHideEmptyView) {
        HideView(index);
    }
}

void MainWindow::CloseAllAndHideView(int index) {
    if (!secondVisible_) {
        return;
    }
    CloseTabs(index, 0, View(index).Count(), -1, /*autoHide=*/false);
    HideView(index);
}

void MainWindow::MoveAllAndHideView(int index) {
    if (!secondVisible_) {
        return;
    }
    const int other = 1 - index;
    TabView& source = View(index);
    FileTab* const active = source.ActiveTab();
    AVTAIL_LOG_INF(L"All " + std::to_wstring(source.Count()) + L" tab(s) of view " + std::to_wstring(index + 1) +
                   L" moved to view " + std::to_wstring(other + 1));
    // In ihrer Reihenfolge hinter die Tabs der anderen Ansicht.
    while (!source.Empty()) {
        MoveTabToView(index, 0, other, -1, /*autoHide=*/false);
    }
    int view = 0;
    int at = -1;
    if (active && LocateTab(active, view, at)) {
        ActivateTab(view, at);
    }
    HideView(index);
}

void MainWindow::MoveTabToView(int from, int index, int to, int slot, bool autoHide) {
    if (from == to || index < 0 || index >= View(from).Count()) {
        return;
    }
    if (to == 1) {
        ShowSecondView();
    }
    TabView& source = View(from);
    const bool wasActive = source.ActiveIndex() == index;
    std::unique_ptr<FileTab> tab = source.RemoveTab(index);
    AVTAIL_LOG_INF(tab->LogTag() + L"Moved from view " + std::to_wstring(from + 1) + L" to view " +
                   std::to_wstring(to + 1));
    TabView& target = View(to);
    const int at = target.InsertTab(slot < 0 ? target.Count() : slot, std::move(tab));
    // In der Quelle wie beim Schliessen: der rechte Nachbar, sonst der linke.
    if (!source.Empty()) {
        source.Activate(wasActive ? std::min(index, source.Count() - 1) : source.ActiveIndex());
    } else {
        source.Activate(-1);
    }
    RenumberViews();
    LayoutChildren();
    // In der Zielansicht wird er der aktive Tab, die Zielansicht fokussiert.
    SetFocusedView(to, false);
    ActivateTab(to, at);
    if (autoHide) {
        MaybeAutoHideView(from);
    }
}

void MainWindow::DuplicateTabToView(int from, int index, int to, int slot) {
    FileTab* source = View(from).Tab(index);
    if (!source || from == to) {
        return;
    }
    // Kopien vorab: das Oeffnen kann Meldungen zeigen.
    const std::wstring path = source->Path();
    const std::wstring setId = source->ConfigSetId();
    const bool following = source->IsFollowing();
    const std::optional<std::int64_t> position = source->ScrollPosition();
    const FilterGroup input = source->FilterInput();
    const bool tail = source->FilterTailChecked();
    const bool filterVisible = source->IsFilterViewVisible();
    const double filterSplit = source->FilterSplitRatio();
    const std::wstring sourceTag = source->LogTag();
    if (to == 1) {
        ShowSecondView();
    }
    FileTab* duplicate = CreateTab(path, following, to, slot, L" (duplicate)");
    if (!duplicate) {
        return;
    }
    AVTAIL_LOG_INF(duplicate->LogTag() + L"Duplicate of " + sourceTag.substr(0, sourceTag.size() - 1) +
                   (position ? L", position " + std::to_wstring(*position) : std::wstring(L", at the end")));
    // Uebernommen: Konfigurationssatz, Follow Tail, Scroll-Position und die
    // Filtereingabe - eine laufende Filterung wird nicht gestartet.
    if (duplicate->ConfigSetId() != setId) {
        SetTabConfigSet(*duplicate, setId);
    }
    if (position) {
        duplicate->SetStartPosition(*position);
    }
    duplicate->PresetFilterInput(input, tail);
    // Filteransicht wie in der Quelle aus-/eingeklappt, Trenner am selben Anteil.
    duplicate->PresetFilterLayout(filterVisible, filterSplit);
    UpdateToolbar();
}

bool MainWindow::OnTabDragOutside(int from, int index, POINT screen, bool copy, bool drop) {
    if (!secondVisible_) {
        return false;
    }
    const int to = 1 - from;
    TabView& target = View(to);
    int slot = target.Strip().ShowExternalDropMark(screen);
    if (slot < 0) {
        // Auf die Flaeche der Ansicht (Inhalt, Rahmen, leere Ansicht): der
        // Reiter kommt ans Ende.
        POINT client = screen;
        ScreenToClient(hwnd_, &client);
        if (PtInRect(&viewRects_[static_cast<std::size_t>(to)], client)) {
            slot = target.Count();
            target.Strip().ShowExternalDropSlot(slot);
        }
    }
    if (slot < 0) {
        ClearDropMarks();
        return false;
    }
    if (dropTargetView_ != to) {
        dropTargetView_ = to;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    if (!drop) {
        return true;
    }
    ClearDropMarks();
    AVTAIL_LOG_DBG(std::wstring(L"Tab dropped on view ") + std::to_wstring(to + 1) + (copy ? L" with Ctrl" : L""));
    if (copy) {
        DuplicateTabToView(from, index, to, slot);
    } else {
        MoveTabToView(from, index, to, slot);
    }
    return true;
}

void MainWindow::ClearDropMarks() {
    for (const std::unique_ptr<TabView>& view : views_) {
        view->Strip().HideExternalDropMark();
    }
    if (dropTargetView_ >= 0) {
        dropTargetView_ = -1;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void MainWindow::ShowViewAreaMenu(int view, POINT screen) {
    if (!secondVisible_) {
        return;
    }
    HMENU menuBar = LoadMenuW(instance_, MAKEINTRESOURCEW(IDR_VIEW_AREA_MENU));
    HMENU menu = GetSubMenu(menuBar, 0);
    const bool empty = View(view).Empty();
    EnableMenuItem(menu, ID_VIEW_HIDE_VIEW, MF_BYCOMMAND | (empty ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(menu, ID_VIEW_MOVE_ALL_HIDE, MF_BYCOMMAND | (empty ? MF_GRAYED : MF_ENABLED));
    const int command = static_cast<int>(
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, hwnd_, nullptr));
    DestroyMenu(menuBar);
    if (command != 0) {
        ExecuteViewCommand(command, view);
    }
}

void MainWindow::ExecuteViewCommand(int id, int view) {
    switch (id) {
        case ID_VIEW_HIDE_VIEW:
            HideView(view);
            break;
        case ID_VIEW_CLOSE_ALL_HIDE:
            CloseAllAndHideView(view);
            break;
        case ID_VIEW_MOVE_ALL_HIDE:
            MoveAllAndHideView(view);
            break;
        default:
            break;
    }
}



// View -> Tab Position (Phase 5): wirkt sofort und wird gespeichert - als
// Einstellung TabPosition des Konfigurationsdialogs ([14]).
void MainWindow::SetTabPosition(TabStrip::Position position) {
    static const wchar_t* const kNames[] = {L"Top", L"Bottom", L"Left", L"Right"};
    SettingsValues values = CurrentSettingsValues();
    values[L"TabPosition"] = kNames[std::clamp(static_cast<int>(position), 0, 3)];
    if (!ActiveConfigStore().SaveOptions(values)) {
        AVTAIL_LOG_WRN(L"Tab position could not be saved");
    }
    SetCurrentSettings(values);
    ApplyTabPosition(position);
}

void MainWindow::ApplyTabPosition(TabStrip::Position position) {
    if (position == View(0).Strip().GetPosition()) {
        return;
    }
    for (const std::unique_ptr<TabView>& view : views_) {
        view->Strip().SetPosition(position);
    }
    LayoutChildren();
    // Nach dem Lagewechsel steht die Leiste wieder am Anfang - den aktiven
    // Reiter (mit der neuen Laenge der Leiste) wieder in Sicht rollen.
    for (const std::unique_ptr<TabView>& view : views_) {
        view->Strip().SetActive(view->ActiveIndex());
    }
    // Leiste und Inhalte haben ihre Plaetze getauscht: alles neu zeichnen,
    // sonst blieben an frei gewordenen Stellen Bildreste der alten Lage stehen.
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}



void MainWindow::OnCommand(int id) {
    const int count = FocusedView().Count();
    const int activeIndex = FocusedView().ActiveIndex();
    if (id >= ID_HELP_CHEAT_FIRST && id <= ID_HELP_CHEAT_LAST) {
        // Reihenfolge wie im Menue (UpdateCheatSheetMenu): die Cheat-Sheets der Inhalte.
        const help::Document& doc = GetHelpDocument(instance_);
        const std::vector<int> sheets = doc.CheatSheets();
        const std::size_t index = static_cast<std::size_t>(id - ID_HELP_CHEAT_FIRST);
        if (index < sheets.size()) {
            ShowCheatSheet(doc.topics[static_cast<std::size_t>(sheets[index])].id);
        }
        return;
    }
    switch (id) {
        case ID_FILE_OPEN:
            ShowOpenDialog();
            break;
        case ID_FILE_CLOSE:
        case ID_FILE_CLOSE_OTHERS:
        case ID_FILE_CLOSE_RIGHT:
        case ID_FILE_CLOSE_LEFT:
            ExecuteCloseCommand(focused_, id, activeIndex);
            break;
        case ID_FILE_CLOSE_ALL:
            CloseTabs(focused_, 0, count, -1);
            break;
        // [17] Zweite Ansicht.
        case ID_VIEW_SHOW_SECOND:
            ShowSecondView();
            SetFocusedView(1, true);
            break;
        case ID_VIEW_SWITCH_VIEW:
            if (secondVisible_) {
                SetFocusedView(1 - focused_, true);
            }
            break;
        case ID_VIEW_HIDE_VIEW:
        case ID_VIEW_CLOSE_ALL_HIDE:
        case ID_VIEW_MOVE_ALL_HIDE:
            ExecuteViewCommand(id, focused_);
            break;
        case ID_FILE_EXIT:
            SendMessageW(hwnd_, WM_CLOSE, 0, 0);
            break;
        case ID_EDIT_COPY:
        case ID_EDIT_COPY_HIGHLIGHTING:
        case ID_EDIT_COPY_TEXT_ONLY:
        case ID_EDIT_SELECT_ALL:
        case ID_EDIT_GOTO_LINE:
        case ID_EDIT_FIND:
        case ID_EDIT_FIND_NEXT:
        case ID_EDIT_FIND_PREVIOUS:
            if (FileTab* tab = ActiveTab()) {
                ExecuteEditCommand(id, *tab, tab->TargetView());
            }
            break;
        case ID_FILE_SAVE_FILTER_RESULTS:
            if (FileTab* tab = ActiveTab(); tab && tab->HasFilterRun()) {
                SaveFilterResults(*tab);
            }
            break;
        case ID_FILE_SPOOL:
            if (FileTab* tab = ActiveTab()) {
                ToggleSpool(*tab);
            }
            break;
        case ID_HELP_ABOUT:
            ShowAboutDialog(instance_, hwnd_);
            break;
        case ID_HELP_CONTENTS:
            ShowHelpTopic(std::wstring());
            break;
        case ID_HELP_SEARCH:
            ShowHelpTopic(std::wstring(), true);
            break;
        case ID_HELP_CONTEXT:
            StartHelpMode();
            break;
        case ID_HELP_LICENSES:
            ShowThirdPartyNotices(instance_, hwnd_);
            break;
        case ID_TOOLS_OPTIONS:
            ShowOptionsDialog();
            break;
        case ID_TOOLS_EXPORT_CONFIG:
            ExportConfiguration();
            break;
        case ID_TOOLS_IMPORT_CONFIG:
            ImportConfiguration(std::wstring());
            break;
        case ID_TOOLS_RELOAD_CONFIG:
            ReloadConfigurationByHand();
            break;
        case ID_TOOLS_CONFIG_FROM_FILE: {
            ConfigBusy busy(*this, kConfigAll);
            ConfigurationFromFile();
            break;
        }
        case ID_TOOLS_CONFIG_FROM_REGISTRY: {
            ConfigBusy busy(*this, kConfigAll);
            ConfigurationFromRegistry();
            break;
        }
        case ID_TOOLS_CLEAR_REGISTRY: {
            ConfigBusy busy(*this, kConfigAll);
            if (ClearConfigurationFromRegistry(hwnd_) == ClearResult::Deleted && !ActiveConfigStore().Info().file) {
                // Auf der Registry: zurueck auf die Standardwerte.
                ReloadConfiguration();
            }
            break;
        }
        case ID_HELP_DIAGNOSTIC_STATE:
            WriteDiagnosticState();
            break;
        case ID_VIEW_TABS_TOP:
        case ID_VIEW_TABS_BOTTOM:
        case ID_VIEW_TABS_LEFT:
        case ID_VIEW_TABS_RIGHT:
            SetTabPosition(static_cast<TabStrip::Position>(id - ID_VIEW_TABS_TOP));
            break;
        // [12] GUI, Phase 6: Umbruch des aktiven Tabs, Haupt- und
        // Trefferansicht getrennt (der Schalter der Trefferansicht wandert
        // spaeter in deren eigene Kopfleiste).
        // [14]: Follow Tail des aktiven Tabs umschalten (Ctrl+T, View-Menue).
        case ID_VIEW_FOLLOW_TAIL:
            if (FileTab* tab = ActiveTab()) {
                tab->SetFollowing(!tab->IsFollowing(), commandFromAccelerator_ ? L"Ctrl+T" : L"menu");
            }
            break;
        case ID_VIEW_WORD_WRAP:
            if (FileTab* tab = ActiveTab()) {
                tab->SetWordWrap(!tab->IsWordWrap());
            }
            break;
        case ID_VIEW_FILTER_TEXT_ONLY:
            // [16] "Nur Fundtext": nur bei Fokus in der Trefferansicht bzw.
            // im Kopf-/Eingabebereich.
            if (FileTab* tab = ActiveTab(); tab && tab->FilterAreaHasFocus()) {
                tab->ToggleFilterTextOnly();
            }
            break;
        case ID_VIEW_FILTER_WORD_WRAP:
            if (FileTab* tab = ActiveTab()) {
                tab->SetFilterViewWordWrap(!tab->IsFilterViewWordWrap());
            }
            break;
        // [24] Sonderzeichen des aktiven Tabs.
        case ID_VIEW_SPECIAL_OFF:
        case ID_VIEW_SPECIAL_REPLACEMENT:
        case ID_VIEW_SPECIAL_ABBREVIATIONS:
            if (FileTab* tab = ActiveTab()) {
                tab->SetSpecialCharMode(static_cast<specialchars::Mode>(id - ID_VIEW_SPECIAL_OFF));
                UpdateToolbar();
            }
            break;
        case ID_VIEW_SPECIAL_FORMAT:
            if (FileTab* tab = ActiveTab()) {
                tab->SetShowUnicodeFormatChars(!tab->ShowsUnicodeFormatChars());
            }
            break;
        case ID_VIEW_SPECIAL_TAB_ARROWS:
            if (FileTab* tab = ActiveTab()) {
                tab->SetShowTabArrows(!tab->ShowsTabArrows());
            }
            break;
        case ID_VIEW_SPECIAL_LINE_ENDS:
            if (FileTab* tab = ActiveTab()) {
                tab->SetShowLineEnds(!tab->ShowsLineEnds());
            }
            break;
        case ID_VIEW_SPECIAL_RESET:
            if (FileTab* tab = ActiveTab()) {
                tab->ResetSpecialChars();
                UpdateToolbar();
            }
            break;
        // Gegenstuecke der Symbolleiste (sie ist frei belegbar, das Menue
        // bleibt vollstaendig). Ctrl+Plus/Ctrl+Minus: Schrift groesser/kleiner.
        case ID_VIEW_FILTER_VIEW:
            if (FileTab* tab = ActiveTab()) {
                MainToolbar::Event event;
                event.kind = MainToolbar::Event::Kind::Filter;
                event.flag = !tab->IsFilterViewVisible();
                OnToolbarEvent(event, /*fromToolbar=*/false);
            }
            break;
        case ID_VIEW_FONT_BIGGER:
            FireDisplayCommand(MainToolbar::Event::Kind::FontBigger);
            break;
        case ID_VIEW_FONT_SMALLER:
            FireDisplayCommand(MainToolbar::Event::Kind::FontSmaller);
            break;
        case ID_VIEW_SPACING_BIGGER:
            FireDisplayCommand(MainToolbar::Event::Kind::SpacingBigger);
            break;
        case ID_VIEW_SPACING_SMALLER:
            FireDisplayCommand(MainToolbar::Event::Kind::SpacingSmaller);
            break;
        case ID_VIEW_RESET_DISPLAY:
            FireDisplayCommand(MainToolbar::Event::Kind::Reset);
            break;
        case ID_VIEW_FONT_FACE:
            if (FileTab* tab = ActiveTab()) {
                ChooseTabFont(*tab);
            }
            break;
        case ID_VIEW_CODE_PAGE:
            if (FileTab* tab = ActiveTab()) {
                ChooseCodePage(*tab);
            }
            break;
        case ID_EDIT_COPY_PATH:
            if (FileTab* tab = ActiveTab()) {
                if (!CopyTextToClipboard(hwnd_, tab->Path())) {
                    MessageBoxW(hwnd_, FormatStr(IDS_ERROR_TAB_ACTION, tab->Path()).c_str(),
                                LoadStr(IDS_APP_NAME).c_str(), MB_OK | MB_ICONERROR);
                }
            }
            break;
        case ID_VIEW_HIGHLIGHTING:
            ShowHighlightDialog();
            break;
        case ID_VIEW_FILTER_FAVORITES:
            ShowFavoritesDialog();
            break;
        case ID_VIEW_CONFIG_SETS:
            ShowConfigSetsDialog();
            break;
        case ID_FILE_FAST_OPEN_GROUPS:
            ShowFastOpenDialog();
            break;
        case ID_TAB_NEXT:
        case ID_TAB_PREVIOUS:
            if (count > 1) {
                const int step = id == ID_TAB_NEXT ? 1 : count - 1;
                ActivateTab(focused_, (activeIndex + step) % count);
            }
            break;
        default:
            if (id >= ID_VIEW_ENCODING_FIRST && id <= ID_VIEW_ENCODING_LAST) {
                const auto kinds = MainToolbar::EncodingKinds();
                const std::size_t index = static_cast<std::size_t>(id - ID_VIEW_ENCODING_FIRST);
                if (index < kinds.size()) {
                    MainToolbar::Event event;
                    event.kind = MainToolbar::Event::Kind::Encoding;
                    event.encoding = EncodingChoice{kinds[index], 0};
                    OnToolbarEvent(event, /*fromToolbar=*/false);
                }
                break;
            }
            if (id >= ID_VIEW_FONT_SIZE_FIRST && id <= ID_VIEW_FONT_SIZE_LAST) {
                const auto sizes = MainToolbar::FontSizes();
                const std::size_t index = static_cast<std::size_t>(id - ID_VIEW_FONT_SIZE_FIRST);
                if (index < sizes.size()) {
                    MainToolbar::Event event;
                    event.kind = MainToolbar::Event::Kind::FontSize;
                    event.value = sizes[index];
                    OnToolbarEvent(event, /*fromToolbar=*/false);
                }
                break;
            }
            if (id >= ID_VIEW_CONFIG_SET_FIRST && id <= ID_VIEW_CONFIG_SET_LAST) {
                const std::size_t index = static_cast<std::size_t>(id - ID_VIEW_CONFIG_SET_FIRST);
                if (FileTab* tab = ActiveTab(); tab && index < configSetMenuIds_.size()) {
                    SetTabConfigSet(*tab, configSetMenuIds_[index]);
                    UpdateToolbar();
                }
                break;
            }
            if (id >= ID_FILE_FAST_OPEN_FIRST && id <= ID_FILE_FAST_OPEN_LAST) {
                const std::size_t index = static_cast<std::size_t>(id - ID_FILE_FAST_OPEN_FIRST);
                if (index < fastOpenMenuIds_.size()) {
                    const std::wstring groupId = fastOpenMenuIds_[index];
                    OpenFastOpenGroup(groupId);
                }
                break;
            }
            if (id >= ID_FILE_RECENT_FIRST && id <= ID_FILE_RECENT_LAST) {
                const std::size_t index = static_cast<std::size_t>(id - ID_FILE_RECENT_FIRST);
                if (index < recentShown_.size()) {
                    // Kopie: OpenFile() aendert recentFiles_, und ein neues
                    // Aufklappen des Menues baut recentShown_ neu auf.
                    const std::wstring path = recentShown_[index];
                    OpenFile(path, DefaultFollowTail());
                }
            }
            break;
    }
}

// Close / Close other / right / left bezogen auf den Tab `index` - aus dem
// Hauptmenue der aktive Tab, aus dem Kontextmenue der angeklickte
// ([12] Phase 2: "Die Close Funktionen entsprechen ihren Pendants aus dem
// Hauptmenue").
void MainWindow::ExecuteCloseCommand(int view, int id, int index) {
    const int count = View(view).Count();
    if (index < 0 || index >= count) {
        return;
    }
    switch (id) {
        case ID_FILE_CLOSE:
            CloseTab(view, index);
            break;
        case ID_FILE_CLOSE_OTHERS:
            CloseTabs(view, 0, count, index);
            break;
        case ID_FILE_CLOSE_RIGHT:
            CloseTabs(view, index + 1, count, -1);
            break;
        case ID_FILE_CLOSE_LEFT:
            CloseTabs(view, 0, index, -1);
            break;
        default:
            break;
    }
}

// Kontextmenue eines Reiters ([12] GUI, Phase 2) - wirkt auf den
// angeklickten Tab, ohne ihn vorher zu aktivieren.
void MainWindow::ShowViewContextMenu(FileTab& tab, FileTab::View view, POINT screen) {
    HMENU menuBar = LoadMenuW(instance_, MAKEINTRESOURCEW(IDR_VIEW_CONTEXT_MENU));
    HMENU menu = GetSubMenu(menuBar, 0);
    const UINT copyState = MF_BYCOMMAND | (tab.HasSelection(view) ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(menu, ID_EDIT_COPY, copyState);
    EnableMenuItem(menu, ID_EDIT_COPY_HIGHLIGHTING, copyState);
    // [16]: zeigt die Trefferansicht Spalten, zusaetzlich "Copy Text Only".
    if (view == FileTab::View::Filter && tab.FilterViewHasColumns()) {
        InsertMenuW(menu, 2, MF_BYPOSITION | MF_STRING | (tab.HasSelection(view) ? MF_ENABLED : MF_GRAYED),
                    ID_EDIT_COPY_TEXT_ONLY, LoadStr(IDS_FC_COPY_TEXT_ONLY).c_str());
    }
    // Rechtsklick auf eine Spalte (Line, Time, Gruppe): deren Inhalt in
    // dieser Zeile kopieren - unabhaengig von der Markierung.
    std::wstring cellValue;
    if (view == FileTab::View::Filter) {
        if (const std::optional<FilterResultView::CellHit> cell = tab.FilterCellAt(screen)) {
            cellValue = cell->value;
            std::wstring title;  // '&' im Spaltentitel nicht als Zugriffstaste.
            for (wchar_t c : cell->title) {
                title += c;
                if (c == L'&') {
                    title += L'&';
                }
            }
            const int position = tab.FilterViewHasColumns() ? 3 : 2;
            InsertMenuW(menu, position, MF_BYPOSITION | MF_STRING | (cellValue.empty() ? MF_GRAYED : MF_ENABLED),
                        ID_EDIT_COPY_CELL, FormatStr(IDS_FC_COPY_CELL, title).c_str());
        }
    }
    // [18]: in der Trefferansicht zusaetzlich "Save Filter Results...".
    if (view == FileTab::View::Filter) {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (tab.HasFilterRun() ? MF_ENABLED : MF_GRAYED), ID_FILE_SAVE_FILTER_RESULTS,
                    LoadStr(IDS_FX_MENU_SAVE).c_str());
        AppendMenuW(menu, MF_STRING | (tab.HasFilterRun() || tab.IsSpooling() ? MF_ENABLED : MF_GRAYED), ID_FILE_SPOOL,
                    SpoolMenuText(&tab).c_str());
    }
    const int command = static_cast<int>(
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, hwnd_, nullptr));
    DestroyMenu(menuBar);
    // Der Tab kann waehrend des Menues geschlossen worden sein (z.B. per
    // Tastenkuerzel) - nur ausfuehren, wenn er noch existiert.
    if (command == ID_EDIT_COPY_CELL) {
        // Der Wert stammt von vor dem Menue - auch wenn der Tab inzwischen zu ist.
        if (!CopyTextToClipboard(hwnd_, cellValue)) {
            MessageBoxW(hwnd_, LoadStr(IDS_COPY_FAILED).c_str(), LoadStr(IDS_APP_NAME).c_str(), MB_OK | MB_ICONERROR);
        }
        return;
    }
    for (FileTab* existing : AllTabs()) {
        if (existing == &tab && command != 0) {
            ExecuteEditCommand(command, tab, view);
            break;
        }
    }
}

void MainWindow::ExecuteEditCommand(int id, FileTab& tab, FileTab::View view) {
    switch (id) {
        case ID_EDIT_COPY:
        case ID_EDIT_COPY_HIGHLIGHTING:
            tab.CopySelection(view, /*withHighlighting=*/id == ID_EDIT_COPY_HIGHLIGHTING, hwnd_);
            break;
        case ID_EDIT_COPY_TEXT_ONLY:
            tab.CopySelection(view, /*withHighlighting=*/false, hwnd_, /*textOnly=*/true);
            break;
        case ID_EDIT_SELECT_ALL:
            tab.SelectAll(view);
            break;
        case ID_FILE_SAVE_FILTER_RESULTS:
            SaveFilterResults(tab);
            break;
        case ID_FILE_SPOOL:
            ToggleSpool(tab);
            break;
        case ID_EDIT_GOTO_LINE: {
            // Zentriert ueber der Ansicht, auf die sich der Sprung bezieht.
            RECT viewRect{};
            GetWindowRect(tab.ViewHandle(view), &viewRect);
            const std::optional<GotoLineRequest> request =
                ShowGotoLineDialog(instance_, hwnd_, viewRect, gotoMemory_);
            // Beim Schliessen des Dialogs bekommt das Hauptfenster den Fokus
            // zurueck und gibt ihn an die Hauptansicht weiter - zurueck an die
            // Ansicht, auf die sich der Sprung bezieht (sonst waere Copy
            // danach auf die falsche Ansicht gerichtet, TargetView()).
            SetFocus(tab.ViewHandle(view));
            if (request) {
                tab.GotoLine(view, *request);
            }
            break;
        }
        case ID_EDIT_FIND:
            ShowFindDialog(tab, view);
            break;
        case ID_EDIT_FIND_NEXT:
        case ID_EDIT_FIND_PREVIOUS: {
            // [22] F3 / Shift+F3; ohne vorherige Suche in der Ansicht der
            // Dialog, mit der Richtung vorgewaehlt.
            const FindDirection direction = id == ID_EDIT_FIND_NEXT ? FindDirection::Forward : FindDirection::Backward;
            if (!tab.FindAgain(view, direction)) {
                ShowFindDialog(tab, view,
                               direction == FindDirection::Forward ? FindOrigin::ForwardFromCurrent
                                                                   : FindOrigin::BackwardFromCurrent);
            }
            break;
        }
        default:
            break;
    }
}

void MainWindow::ShowFindDialog(FileTab& tab, FileTab::View view, std::optional<FindOrigin> origin) {
    FindDialogParams params;
    params.instance = instance_;
    params.owner = hwnd_;
    params.uiFont = uiFont_;
    params.inputFont = filterInputFont_;
    params.library = &filterLibrary_;
    GetWindowRect(tab.ViewHandle(view), &params.centerOn);
    params.filterView = view == FileTab::View::Filter;
    params.hasCurrentLine = tab.HasCurrentLine(view);
    std::optional<FilterEntry> initial = tab.LastFindEntry(view);
    if (!initial) {
        initial = lastFindEntry_;
    }
    if (initial) {
        params.initial = *initial;
    } else {
        params.initial.mode = SearchMode::PlainText;  // Vorgabe fuer eine erste Suche.
    }
    params.origin = origin.value_or(tab.LastFindOrigin(view));
    const std::optional<FindDialogResult> result = avtail::ShowFindDialog(params);
    // Wie bei "Goto Line": der Fokus zurueck an die durchsuchte Ansicht.
    SetFocus(tab.ViewHandle(view));
    if (!result) {
        return;
    }
    // Der Tab kann waehrend des Dialogs geschlossen worden sein.
    for (FileTab* existing : AllTabs()) {
        if (existing == &tab) {
            lastFindEntry_ = result->entry;
            tab.StartFind(view, result->entry, result->origin);
            break;
        }
    }
}

void MainWindow::ShowTabContextMenu(int view, int index, POINT screen) {
    if (index < 0 || index >= View(view).Count()) {
        return;
    }

    HMENU menuBar = LoadMenuW(instance_, MAKEINTRESOURCEW(IDR_TAB_CONTEXT_MENU));
    HMENU menu = GetSubMenu(menuBar, 0);
    const int count = View(view).Count();
    auto enable = [menu](UINT id, bool enabled) {
        EnableMenuItem(menu, id, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
    };
    enable(ID_FILE_CLOSE_OTHERS, count > 1);
    enable(ID_FILE_CLOSE_RIGHT, index < count - 1);
    enable(ID_FILE_CLOSE_LEFT, index > 0);
    // [17] Mit sichtbarer zweiter Ansicht "... in andere Ansicht" und die
    // beiden Ausblende-Operationen; sonst "... in zweite Ansicht".
    ModifyMenuW(menu, ID_TAB_MOVE_OTHER, MF_BYCOMMAND | MF_STRING, ID_TAB_MOVE_OTHER,
                LoadStr(secondVisible_ ? IDS_TAB_MOVE_OTHER : IDS_TAB_MOVE_SECOND).c_str());
    ModifyMenuW(menu, ID_TAB_DUPLICATE_OTHER, MF_BYCOMMAND | MF_STRING, ID_TAB_DUPLICATE_OTHER,
                LoadStr(secondVisible_ ? IDS_TAB_DUPLICATE_OTHER : IDS_TAB_DUPLICATE_SECOND).c_str());
    if (!secondVisible_) {
        DeleteMenu(menu, ID_VIEW_CLOSE_ALL_HIDE, MF_BYCOMMAND);
        DeleteMenu(menu, ID_VIEW_MOVE_ALL_HIDE, MF_BYCOMMAND);
        const int last = GetMenuItemCount(menu) - 1;
        if (last >= 0 && (GetMenuState(menu, static_cast<UINT>(last), MF_BYPOSITION) & MF_SEPARATOR) != 0) {
            DeleteMenu(menu, static_cast<UINT>(last), MF_BYPOSITION);
        }
    }
    // [12]: "ist Windows Terminal nicht verfuegbar, dann erscheint der
    // Menuepunkt nicht" - bei jedem Oeffnen neu geprueft (billig), so wirkt
    // eine Installation waehrend der Laufzeit sofort.
    const std::wstring terminal = FindWindowsTerminal();
    if (terminal.empty()) {
        DeleteMenu(menu, ID_TAB_OPEN_TERMINAL, MF_BYCOMMAND);
    }

    // Der Tab, nicht sein Index: waehrend des Menues kann sich die Leiste
    // aendern (Tastenkuerzel, Ausblenden der ersten Ansicht).
    FileTab* const clicked = View(view).Tab(index);
    const int command = static_cast<int>(
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0, hwnd_, nullptr));
    DestroyMenu(menuBar);
    if (command == 0 || !LocateTab(clicked, view, index)) {
        return;
    }

    // Kopie: die Close-Befehle zerstoeren den Tab.
    const std::wstring path = clicked->Path();
    bool ok = true;
    switch (command) {
        case ID_FILE_CLOSE:
        case ID_FILE_CLOSE_OTHERS:
        case ID_FILE_CLOSE_RIGHT:
        case ID_FILE_CLOSE_LEFT:
            ExecuteCloseCommand(view, command, index);
            break;
        case ID_TAB_MOVE_OTHER:
            MoveTabToView(view, index, secondVisible_ ? 1 - view : 1, -1);
            break;
        case ID_TAB_DUPLICATE_OTHER:
            DuplicateTabToView(view, index, secondVisible_ ? 1 - view : 1, -1);
            break;
        case ID_VIEW_CLOSE_ALL_HIDE:
        case ID_VIEW_MOVE_ALL_HIDE:
            ExecuteViewCommand(command, view);
            break;
        case ID_TAB_COPY_NAME:
            ok = CopyTextToClipboard(hwnd_, FileNameOf(path));
            break;
        case ID_TAB_COPY_FOLDER:
            ok = CopyTextToClipboard(hwnd_, FolderOf(path));
            break;
        case ID_TAB_COPY_PATH:
            ok = CopyTextToClipboard(hwnd_, path);
            break;
        case ID_TAB_OPEN_LOCATION:
            ok = OpenFileLocation(path);
            break;
        case ID_TAB_OPEN_CONSOLE:
            ok = OpenConsole(FolderOf(path));
            break;
        case ID_TAB_OPEN_TERMINAL:
            ok = OpenTerminal(terminal, FolderOf(path));
            break;
        default:
            break;
    }
    if (!ok) {
        MessageBoxW(hwnd_, FormatStr(IDS_ERROR_TAB_ACTION, path).c_str(), LoadStr(IDS_APP_NAME).c_str(),
                    MB_OK | MB_ICONERROR);
    }
}

// Graut Menuepunkte aus, die gerade nichts bewirken wuerden, und baut das
// Untermenue "Open Recent Files" neu auf.
//
// Nur fuer das File-Menue: auch das Kontextmenue der Reiter enthaelt die
// Close-Befehle und loest (ueber TrackPopupMenu mit diesem Fenster als
// Besitzer) WM_INITMENUPOPUP aus - dort beziehen sie sich aber auf den
// angeklickten, nicht den aktiven Tab (ShowTabContextMenu()).
void MainWindow::UpdateCheatSheetMenu(HMENU menu) {
    // [23] Help -> Cheat Sheets: aus den Inhalten (docs/help/<Sprache>/cheatsheets).
    while (GetMenuItemCount(menu) > 0) {
        DeleteMenu(menu, 0, MF_BYPOSITION);
    }
    int count = 0;
    const help::Document& doc = GetHelpDocument(instance_);
    for (int topic : doc.CheatSheets()) {
        const UINT id = ID_HELP_CHEAT_FIRST + static_cast<UINT>(count);
        if (id > ID_HELP_CHEAT_LAST) {
            break;
        }
        ++count;
        std::wstring title = doc.topics[static_cast<std::size_t>(topic)].title;
        // '&' im Titel nicht als Zugriffstaste.
        std::wstring escaped;
        for (wchar_t c : title) {
            escaped += c;
            if (c == L'&') {
                escaped += L'&';
            }
        }
        AppendMenuW(menu, MF_STRING, id, escaped.c_str());
    }
    if (count == 0) {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, ID_HELP_CHEAT_FIRST, LoadStr(IDS_HELP_MISSING).c_str());
    }
}

void MainWindow::OnInitMenuPopup(HMENU menu) {
    // View -> Tab Position: die aktuelle Lage als Optionspunkt markieren.
    const HMENU editMenu = GetSubMenu(GetMenu(hwnd_), 1);
    if (menu == editMenu) {
        // Edit: bezogen auf die Zielansicht des aktiven Tabs.
        const FileTab* tab = ActiveTab();
        const bool hasSelection = tab && tab->HasSelection(tab->TargetView());
        EnableMenuItem(menu, ID_EDIT_COPY, MF_BYCOMMAND | (hasSelection ? MF_ENABLED : MF_GRAYED));
        EnableMenuItem(menu, ID_EDIT_COPY_HIGHLIGHTING, MF_BYCOMMAND | (hasSelection ? MF_ENABLED : MF_GRAYED));
        EnableMenuItem(menu, ID_EDIT_SELECT_ALL, MF_BYCOMMAND | (tab ? MF_ENABLED : MF_GRAYED));
        EnableMenuItem(menu, ID_EDIT_GOTO_LINE, MF_BYCOMMAND | (tab ? MF_ENABLED : MF_GRAYED));
        EnableMenuItem(menu, ID_EDIT_FIND, MF_BYCOMMAND | (tab ? MF_ENABLED : MF_GRAYED));
        EnableMenuItem(menu, ID_EDIT_FIND_NEXT, MF_BYCOMMAND | (tab ? MF_ENABLED : MF_GRAYED));
        EnableMenuItem(menu, ID_EDIT_FIND_PREVIOUS, MF_BYCOMMAND | (tab ? MF_ENABLED : MF_GRAYED));
        EnableMenuItem(menu, ID_EDIT_COPY_PATH, MF_BYCOMMAND | (tab ? MF_ENABLED : MF_GRAYED));
        return;
    }
    // Untermenues von View (am ersten Eintrag erkannt - WM_INITMENUPOPUP
    // kommt fuer jedes aufklappende Untermenue).
    const UINT firstId = GetMenuItemCount(menu) > 0 ? GetMenuItemID(menu, 0) : 0;
    if (firstId >= ID_HELP_CHEAT_FIRST && firstId <= ID_HELP_CHEAT_LAST) {
        UpdateCheatSheetMenu(menu);
        return;
    }
    if (firstId >= ID_VIEW_ENCODING_FIRST && firstId <= ID_VIEW_ENCODING_LAST) {
        UpdateEncodingMenu(menu);
        return;
    }
    if (firstId >= ID_VIEW_FONT_SIZE_FIRST && firstId <= ID_VIEW_FONT_SIZE_LAST) {
        UpdateFontSizeMenu(menu);
        return;
    }
    if (firstId == ID_VIEW_FONT_BIGGER) {
        UpdateFontMenu(menu);
        return;
    }
    const HMENU toolsMenu = GetSubMenu(GetMenu(hwnd_), 3);
    if (menu == toolsMenu) {
        // [15] Phase 2: die aktive Quelle der Konfiguration.
        CheckMenuRadioItem(menu, ID_TOOLS_CONFIG_FROM_FILE, ID_TOOLS_CONFIG_FROM_REGISTRY,
                           ActiveConfigStore().Info().file ? ID_TOOLS_CONFIG_FROM_FILE : ID_TOOLS_CONFIG_FROM_REGISTRY,
                           MF_BYCOMMAND);
        return;
    }
    const HMENU helpMenu = GetSubMenu(GetMenu(hwnd_), 4);  // File, Edit, View, Tools, Help.
    if (menu == helpMenu) {
        // Ohne laufendes Logging gibt es kein Ziel.
        EnableMenuItem(menu, ID_HELP_DIAGNOSTIC_STATE, MF_BYCOMMAND | (log::IsActive() ? MF_ENABLED : MF_GRAYED));
        return;
    }
    const HMENU viewMenu = GetSubMenu(GetMenu(hwnd_), 2);
    const HMENU tabPositionMenu = GetSubMenu(viewMenu, 0);
    if (menu == tabPositionMenu) {
        CheckMenuRadioItem(menu, ID_VIEW_TABS_TOP, ID_VIEW_TABS_RIGHT,
                           ID_VIEW_TABS_TOP + static_cast<UINT>(View(0).Strip().GetPosition()), MF_BYCOMMAND);
        return;
    }
    if (menu == viewMenu) {
        // Umbruch: Haken nach dem aktiven Tab, ohne Tab ausgegraut.
        const FileTab* tab = ActiveTab();
        auto setItem = [menu, tab](UINT id, bool checked) {
            EnableMenuItem(menu, id, MF_BYCOMMAND | (tab ? MF_ENABLED : MF_GRAYED));
            CheckMenuItem(menu, id, MF_BYCOMMAND | (tab && checked ? MF_CHECKED : MF_UNCHECKED));
        };
        setItem(ID_VIEW_FOLLOW_TAIL, tab && tab->IsFollowing());
        setItem(ID_VIEW_WORD_WRAP, tab && tab->IsWordWrap());
        setItem(ID_VIEW_FILTER_WORD_WRAP, tab && tab->IsFilterViewWordWrap());
        setItem(ID_VIEW_FILTER_VIEW, tab && tab->IsFilterViewVisible());
        setItem(ID_VIEW_RESET_DISPLAY, false);
        // [24] Untermenue "Special Characters" (die Haken per Befehls-ID).
        const specialchars::Mode mode = tab ? tab->SpecialCharMode() : specialchars::Mode::Off;
        for (UINT item = ID_VIEW_SPECIAL_OFF; item <= ID_VIEW_SPECIAL_ABBREVIATIONS; ++item) {
            EnableMenuItem(menu, item, MF_BYCOMMAND | (tab ? MF_ENABLED : MF_GRAYED));
        }
        if (tab) {
            CheckMenuRadioItem(menu, ID_VIEW_SPECIAL_OFF, ID_VIEW_SPECIAL_ABBREVIATIONS,
                               ID_VIEW_SPECIAL_OFF + static_cast<UINT>(mode), MF_BYCOMMAND);
        }
        setItem(ID_VIEW_SPECIAL_FORMAT, tab && tab->ShowsUnicodeFormatChars());
        if (tab && mode == specialchars::Mode::Off) {
            EnableMenuItem(menu, ID_VIEW_SPECIAL_FORMAT, MF_BYCOMMAND | MF_GRAYED);
        }
        setItem(ID_VIEW_SPECIAL_TAB_ARROWS, tab && tab->ShowsTabArrows());
        setItem(ID_VIEW_SPECIAL_LINE_ENDS, tab && tab->ShowsLineEnds());
        EnableMenuItem(menu, ID_VIEW_SPECIAL_RESET,
                       MF_BYCOMMAND | (tab && tab->HasSpecialCharOverride() ? MF_ENABLED : MF_GRAYED));
        // [17] Ansichten.
        auto enableItem = [menu](UINT id, bool enabled) {
            EnableMenuItem(menu, id, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
        };
        enableItem(ID_VIEW_SHOW_SECOND, !secondVisible_);
        enableItem(ID_VIEW_SWITCH_VIEW, secondVisible_);
        enableItem(ID_VIEW_HIDE_VIEW, secondVisible_ && FocusedView().Empty());
        enableItem(ID_VIEW_CLOSE_ALL_HIDE, secondVisible_);
        enableItem(ID_VIEW_MOVE_ALL_HIDE, secondVisible_ && !FocusedView().Empty());
        RebuildConfigSetMenu(menu);
        return;
    }
    const HMENU fileMenu = GetSubMenu(GetMenu(hwnd_), 0);
    if (menu != fileMenu) {
        return;
    }
    RebuildRecentFilesMenu(fileMenu);
    RebuildFastOpenMenu(fileMenu);
    // Bezogen auf die fokussierte Ansicht ([17]).
    const int count = FocusedView().Count();
    const int activeIndex = FocusedView().ActiveIndex();
    auto enable = [menu](UINT id, bool enabled) {
        EnableMenuItem(menu, id, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
    };
    enable(ID_FILE_CLOSE, activeIndex >= 0);
    enable(ID_FILE_CLOSE_OTHERS, count > 1);
    enable(ID_FILE_CLOSE_RIGHT, activeIndex >= 0 && activeIndex < count - 1);
    enable(ID_FILE_CLOSE_LEFT, activeIndex > 0);
    enable(ID_FILE_CLOSE_ALL, count > 0);
    const FileTab* tab = ActiveTab();
    enable(ID_FILE_SAVE_FILTER_RESULTS, tab && tab->HasFilterRun());
    // [18] "Stop Spooling (name)" waehrend eines Spools.
    ModifyMenuW(menu, ID_FILE_SPOOL,
                MF_BYCOMMAND | MF_STRING | (tab && (tab->HasFilterRun() || tab->IsSpooling()) ? MF_ENABLED : MF_GRAYED),
                ID_FILE_SPOOL, SpoolMenuText(tab).c_str());
}

// View -> Encoding: die Eintraege der Kodierungsauswahl der Symbolleiste,
// dahinter "Code Page..."; die Wahl des aktiven Tabs mit Optionspunkt.
void MainWindow::UpdateEncodingMenu(HMENU menu) {
    while (GetMenuItemCount(menu) > 0) {
        DeleteMenu(menu, 0, MF_BYPOSITION);
    }
    const FileTab* tab = ActiveTab();
    const UINT enabled = MF_STRING | (tab ? MF_ENABLED : MF_GRAYED);
    const auto kinds = MainToolbar::EncodingKinds();
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        AppendMenuW(menu, enabled, ID_VIEW_ENCODING_FIRST + static_cast<UINT>(i),
                    EscapeMenuText(EncodingChoiceLabel(EncodingChoice{kinds[i], 0})).c_str());
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    std::wstring codePage = LoadStr(IDS_MENU_CODE_PAGE);
    if (tab && tab->CurrentEncodingChoice().kind == EncodingChoice::Kind::CodePage) {
        codePage += L" (" + EncodingChoiceLabel(tab->CurrentEncodingChoice()) + L")";
    }
    AppendMenuW(menu, enabled, ID_VIEW_CODE_PAGE, codePage.c_str());
    if (!tab) {
        return;
    }
    const EncodingChoice current = tab->CurrentEncodingChoice();
    if (current.kind == EncodingChoice::Kind::CodePage) {
        CheckMenuRadioItem(menu, ID_VIEW_CODE_PAGE, ID_VIEW_CODE_PAGE, ID_VIEW_CODE_PAGE, MF_BYCOMMAND);
        return;
    }
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        if (kinds[i] == current.kind) {
            CheckMenuRadioItem(menu, ID_VIEW_ENCODING_FIRST,
                               ID_VIEW_ENCODING_FIRST + static_cast<UINT>(kinds.size()) - 1,
                               ID_VIEW_ENCODING_FIRST + static_cast<UINT>(i), MF_BYCOMMAND);
        }
    }
}

void MainWindow::UpdateFontMenu(HMENU menu) {
    const bool tab = ActiveTab() != nullptr;
    for (UINT id : {ID_VIEW_FONT_BIGGER, ID_VIEW_FONT_SMALLER, ID_VIEW_FONT_FACE, ID_VIEW_SPACING_BIGGER,
                    ID_VIEW_SPACING_SMALLER}) {
        EnableMenuItem(menu, id, MF_BYCOMMAND | (tab ? MF_ENABLED : MF_GRAYED));
    }
}

// View -> Font -> Font Size: die Groessen der Auswahl der Symbolleiste, die
// des aktiven Tabs mit Optionspunkt (eine andere, getippte Groesse: keiner).
void MainWindow::UpdateFontSizeMenu(HMENU menu) {
    while (GetMenuItemCount(menu) > 0) {
        DeleteMenu(menu, 0, MF_BYPOSITION);
    }
    const FileTab* tab = ActiveTab();
    const auto sizes = MainToolbar::FontSizes();
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        AppendMenuW(menu, MF_STRING | (tab ? MF_ENABLED : MF_GRAYED), ID_VIEW_FONT_SIZE_FIRST + static_cast<UINT>(i),
                    std::to_wstring(sizes[i]).c_str());
        if (tab && tab->FontPointSize() == sizes[i]) {
            CheckMenuRadioItem(menu, ID_VIEW_FONT_SIZE_FIRST,
                               ID_VIEW_FONT_SIZE_FIRST + static_cast<UINT>(sizes.size()) - 1,
                               ID_VIEW_FONT_SIZE_FIRST + static_cast<UINT>(i), MF_BYCOMMAND);
        }
    }
}

// [12] Phase 13: View -> Configuration Set - die Saetze wie in der Auswahl
// der Symbolleiste, der des aktiven Tabs mit Optionspunkt; ohne Tab
// ausgegraut.
void MainWindow::RebuildConfigSetMenu(HMENU viewMenu) {
    HMENU menu = nullptr;
    for (int i = 0; i < GetMenuItemCount(viewMenu); ++i) {
        HMENU sub = GetSubMenu(viewMenu, i);
        if (sub && GetMenuItemID(sub, 0) >= ID_VIEW_CONFIG_SET_FIRST &&
            GetMenuItemID(sub, 0) <= ID_VIEW_CONFIG_SET_LAST) {
            menu = sub;
            break;
        }
    }
    if (!menu) {
        return;
    }
    while (GetMenuItemCount(menu) > 0) {
        DeleteMenu(menu, 0, MF_BYPOSITION);
    }
    const FileTab* tab = ActiveTab();
    const std::wstring current = ActiveConfigSetId();
    configSetMenuIds_.clear();
    int checked = -1;
    for (int index : ConfigSetSelectionOrder(configSets_, current)) {
        const std::size_t i = configSetMenuIds_.size();
        if (ID_VIEW_CONFIG_SET_FIRST + i > ID_VIEW_CONFIG_SET_LAST) {
            break;
        }
        const ConfigSet& set = configSets_[static_cast<std::size_t>(index)];
        configSetMenuIds_.push_back(set.id);
        AppendMenuW(menu, MF_STRING | (tab ? MF_ENABLED : MF_GRAYED), ID_VIEW_CONFIG_SET_FIRST + i,
                    EscapeMenuText(set.name).c_str());
        if (set.id == current) {
            checked = static_cast<int>(i);
        }
    }
    if (checked >= 0) {
        CheckMenuRadioItem(menu, ID_VIEW_CONFIG_SET_FIRST,
                           ID_VIEW_CONFIG_SET_FIRST + static_cast<UINT>(configSetMenuIds_.size()) - 1,
                           ID_VIEW_CONFIG_SET_FIRST + static_cast<UINT>(checked), MF_BYCOMMAND);
    }
}

// Uebernimmt neue Konfigurationssaetze (Dialog, Import [15]): speichern,
// Tabs und Symbolleiste auf den neuen Stand.
void MainWindow::CommitConfigSets(const std::vector<ConfigSet>& sets, bool save) {
    const std::vector<ConfigSet> previous = configSets_;
    configSets_ = sets;
    RefreshReferences(configSets_);
    if (save) {
        ActiveConfigStore().SaveConfigSets(configSets_);
        AVTAIL_LOG_INF(L"Config sets saved: " + std::to_wstring(configSets_.size()) + L" set(s)");
    } else {
        AVTAIL_LOG_INF(L"Config sets loaded: " + std::to_wstring(configSets_.size()) + L" set(s)");
    }
    for (const ConfigSet& set : configSets_) {
        const int old = FindConfigSet(previous, set.id);
        if (old < 0) {
            AVTAIL_LOG_DBG(L"  new set " + DescribeConfigSet(set));
        } else if (!previous[static_cast<std::size_t>(old)].SameContent(set)) {
            AVTAIL_LOG_DBG(L"  changed set " + DescribeConfigSet(set));
        }
    }
    for (const ConfigSet& set : previous) {
        if (FindConfigSet(configSets_, set.id) < 0) {
            AVTAIL_LOG_DBG(L"  deleted set " + log::Quote(set.name) + L" (id " + set.id + L")");
        }
    }
    compiledRules_.clear();
    compiledSource_.clear();
    for (FileTab* tab : AllTabs()) {
        // Tabs geloeschter Saetze wechseln zu [default].
        const int before = FindConfigSet(previous, tab->ConfigSetId());
        if (FindConfigSet(configSets_, tab->ConfigSetId()) < 0) {
            AVTAIL_LOG_INF(tab->LogTag() + L"Config set deleted, view switches to the default set");
            tab->SetConfigSetId(kDefaultConfigSetId);
        }
        const ConfigSet& set = ConfigSetById(tab->ConfigSetId());
        tab->SetHighlightRules(CompiledRulesFor(set.id));
        const int now = FindConfigSet(previous, set.id);
        if (before < 0 || now < 0 || previous[static_cast<std::size_t>(before)].id != set.id ||
            previous[static_cast<std::size_t>(now)].display != set.display) {
            ApplyDisplayDefaults(*tab, tab->ExtraLineSpacingPx());
        }
    }
    // Favoriten der Filteransicht, Satz-Auswahl der Symbolleiste.
    activeConfigSet_ = ActiveConfigSetId();
    filterLibrary_.favorites = ConfigSetById(activeConfigSet_).favorites;
    if (FileTab* tab = ActiveTab()) {
        tab->RefreshFilterList();
    }
    UpdateToolbar();
}

void MainWindow::ShowConfigSetsDialog() {
    // Modal (Rueckfrage zu Phase 13): offene Highlighting-/Favoriten-Dialoge
    // fragen nach ihren Aenderungen und schliessen sich - so arbeiten nie
    // zwei Dialoge auf denselben Daten.
    if (highlightDialog_.IsOpen() && !highlightDialog_.CloseForConfigSets()) {
        return;
    }
    if (favoritesDialog_.IsOpen() && !favoritesDialog_.CloseForConfigSets()) {
        return;
    }
    highlightHistory_.history.SetEntries(ActiveConfigStore().LoadHighlightHistory());
    favoritesHistory_.history.SetEntries(filterLibrary_.history.Entries());

    ConfigSetsDialog::Callbacks callbacks;
    callbacks.previewRules = [this](const std::vector<ConfigSet>& sets) { ApplyRulesOf(sets); };
    callbacks.previewDisplay = [this](const std::wstring& id, const DisplayDefaults& display) {
        for (FileTab* tab : AllTabs()) {
            if (tab->ConfigSetId() == id) {
                ApplyDisplayDefaults(*tab, tab->ExtraLineSpacingPx(), display);
            }
        }
    };
    callbacks.revert = [this](const std::set<std::wstring>& ids) {
        // Der gespeicherte Stand der Saetze mit Vorschau.
        ApplyRulesOf(configSets_);
        for (const std::wstring& id : ids) {
            if (FindConfigSet(configSets_, id) < 0) {
                continue;
            }
            for (FileTab* tab : AllTabs()) {
                if (tab->ConfigSetId() == id) {
                    ApplyDisplayDefaults(*tab, tab->ExtraLineSpacingPx());
                }
            }
        }
    };
    callbacks.commit = [this](const std::vector<ConfigSet>& sets) { CommitConfigSets(sets); };
    HFONT uiFont = uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    ConfigBusy busy(*this, kConfigSets);
    ConfigSetsDialog dialog;
    dialog.Run(instance_, hwnd_, uiFont, filterInputFont_ ? filterInputFont_ : uiFont, &highlightHistory_,
               &favoritesHistory_, configSets_, ActiveConfigSetId(), std::move(callbacks));
}

void MainWindow::ShowOptionsDialog() {
    OptionsDialog::Callbacks callbacks;
    callbacks.applied = [this](const SettingsValues& before, const SettingsValues& after) {
        OnSettingsApplied(before, after);
    };
    HFONT uiFont = uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    ConfigBusy busy(*this, kConfigOptions);
    OptionsDialog dialog;
    dialog.Run(instance_, hwnd_, uiFont, CurrentSettingsValues(), std::move(callbacks));
}

// Nach OK/Apply im Konfigurationsdialog: CurrentSettings() ist schon neu.
void MainWindow::OnSettingsApplied(const SettingsValues& before, const SettingsValues& after) {
    for (const auto& [key, value] : after) {
        const auto it = before.find(key);
        if (it == before.end() || it->second != value) {
            AVTAIL_LOG_INF(L"Setting changed: " + key + L" = " + log::Quote(value));
        }
    }
    auto changed = [&](const wchar_t* key) {
        const auto a = before.find(key);
        const auto b = after.find(key);
        const std::wstring oldValue = a == before.end() ? std::wstring() : a->second;
        const std::wstring newValue = b == after.end() ? std::wstring() : b->second;
        return oldValue != newValue;
    };
    const AppSettings& settings = CurrentSettings();
    ApplyListCapacities();
    SetCrashDumpEnabled(settings.crashDump);
    if (changed(L"IndicatorRefreshMs")) {
        SetTimer(hwnd_, kIndicatorTimerId, static_cast<UINT>(settings.indicatorRefreshMs), nullptr);
    }
    if (changed(L"ConfigAutoReload")) {
        UpdateConfigWatcher();
    }
    ApplyTabPosition(static_cast<TabStrip::Position>(std::clamp(settings.tabPosition, 0, 3)));
    for (int view = 0; view < 2; ++view) {
        for (int i = 0; i < View(view).Count(); ++i) {
            UpdateTabLabel(view, i);
        }
    }
    // Wortgrenzen: die Highlighting-Regeln neu uebersetzen (Filter: ab dem
    // naechsten geoeffneten Tab).
    if (changed(L"WordSeparators") || changed(L"SeparatorWhitespace") || changed(L"SeparatorPunctuation") ||
        changed(L"SeparatorControl")) {
        const std::map<std::wstring, std::vector<HighlightRule>> sources = compiledSource_;
        for (const auto& [id, rules] : sources) {
            ApplyHighlightRules(id, rules);
        }
    }
    toolbar_.SetLayout(settings.toolbar);
    RefreshAppearance();
    ApplyLoggingChange(changed(L"Enabled") ? std::optional<bool>(ToAppSettings(after).loggingEnabled) : std::nullopt);
    // Level, Datei, Generationen und Groesse wirken sofort: das laufende Log
    // neu oeffnen (Overwrite und die Art des Fehlerhinweises gelten erst beim
    // naechsten Start).
    if (!changed(L"Enabled") && log::IsActive() &&
        (changed(L"Level") || changed(L"File") || changed(L"Generations") || changed(L"MaxSize"))) {
        AVTAIL_LOG_INF(L"Logging settings changed, the log is reopened with them");
        RestartLogging();
    }
}

// Startet das Diagnose-Logging nach den gespeicherten Einstellungen (ohne
// die Optionen der Kommandozeile) - auch als Neustart eines laufenden.
void MainWindow::RestartLogging() {
    const LoggingStart start = StartDiagnosticLogging(CommandLineOptions{});
    if (start.openFailure) {
        ShowLogOpenFailureDialog(*start.openFailure);
        return;
    }
    if (!start.logPath.empty()) {
        InstallCrashHandler(start.logPath);
        LogSettings(L"current", CurrentSettingsValues());
    }
}

// Farben/Darstellung neu - nach geaenderten Einstellungen und nach einem
// Wechsel des Hochkontrastmodus (WM_SETTINGCHANGE, WM_SYSCOLORCHANGE).
void MainWindow::RefreshAppearance() {
    toolbar_.Refresh();
    for (FileTab* tab : AllTabs()) {
        tab->RefreshSettings();
    }
    for (const std::unique_ptr<TabView>& view : views_) {
        view->Strip().Remeasure();
    }
    LayoutChildren();
    UpdateToolbar();
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

// [14] Logging\Enabled: aus wirkt sofort; ein nimmt das Logging auf
// Rueckfrage gleich auf, sonst ab dem naechsten Start.
void MainWindow::ApplyLoggingChange(std::optional<bool> enabled) {
    if (!enabled) {
        return;
    }
    if (!*enabled) {
        if (log::IsActive()) {
            AVTAIL_LOG_INF(L"Diagnostic logging switched off in the settings");
            log::Shutdown();
        }
        return;
    }
    if (log::IsActive()) {
        return;
    }
    HWND owner = GetLastActivePopup(hwnd_);
    const int choice = ShowChoiceDialog(owner ? owner : hwnd_, LoadStr(IDS_OPTDLG_TITLE), LoadStr(IDS_LOG_START_Q),
                                        LoadStr(IDS_LOG_START_CONTENT),
                                        {{IDYES, LoadStr(IDS_LOG_START_NOW)}, {IDNO, LoadStr(IDS_LOG_START_LATER)}},
                                        IDYES, IDNO);
    if (choice != IDYES) {
        return;
    }
    RestartLogging();
    AVTAIL_LOG_INF(L"Diagnostic logging switched on in the settings");
}

void MainWindow::ApplyListCapacities() {
    const AppSettings& settings = CurrentSettings();
    recentFiles_.SetCapacity(static_cast<std::size_t>(std::max(0, settings.recentFilesCount)));
    filterLibrary_.history.SetCapacity(FilterHistoryCapacity());
    favoritesHistory_.history.SetCapacity(FilterHistoryCapacity());
    highlightHistory_.history.SetCapacity(HighlightHistoryCapacity());
}

// [12] "Open Recent Files": zuletzt geoeffnete Datei zuerst, nur noch
// existierende Dateien, in einem Tab offene mit Haken, die ersten zehn mit
// 0..9 als Kuerzel, lange Pfade gekuerzt. Ohne anzuzeigende Eintraege wird
// der Menuepunkt selbst ausgegraut.
//
// Laeuft beim Aufklappen des File-Menues (nicht erst des Untermenues), weil
// nur dann noch entschieden werden kann, ob "Open Recent Files" ausgegraut
// sein muss.
void MainWindow::RebuildRecentFilesMenu(HMENU fileMenu) {
    // Frisch aus der Registry: eine parallel laufende AVTail-Instanz kann
    // die Liste inzwischen ergaenzt haben.
    recentFiles_.Assign(ActiveConfigStore().LoadRecentFiles());
    recentShown_.clear();
    for (const std::wstring& path : recentFiles_.Items()) {
        if (IsRecentFileAvailable(path)) {
            recentShown_.push_back(path);
        }
    }

    constexpr int kRecentMenuPosition = 1;  // siehe IDR_MAINMENU in AVTail.rc.
    const HMENU recentMenu = GetSubMenu(fileMenu, kRecentMenuPosition);
    while (GetMenuItemCount(recentMenu) > 0) {
        DeleteMenu(recentMenu, 0, MF_BYPOSITION);
    }
    for (std::size_t i = 0; i < recentShown_.size(); ++i) {
        // "&0  C:\...\app.log" - die Ziffer als Kuerzel (auch ueber den
        // Ziffernblock, da der dieselben Zeichen liefert); ab dem elften
        // Eintrag ohne Nummer, aber buendig eingerueckt.
        std::wstring text = i < kRecentNumberedEntries ? L"&" + std::to_wstring(i) + L"  " : L"     ";
        text += EscapeMenuText(AbbreviatePath(recentShown_[i], CurrentSettings().recentPathMaxChars));
        const UINT flags = MF_STRING | ((View(0).FindTab(recentShown_[i]) >= 0 || View(1).FindTab(recentShown_[i]) >= 0) ? MF_CHECKED : MF_UNCHECKED);
        AppendMenuW(recentMenu, flags, ID_FILE_RECENT_FIRST + i, text.c_str());
    }
    if (recentShown_.empty()) {
        // Ein Popup darf nicht leer sein - Platzhalter wie in AVTail.rc.
        AppendMenuW(recentMenu, MF_STRING | MF_GRAYED, ID_FILE_RECENT_NONE, LoadStr(IDS_RECENT_EMPTY).c_str());
    }
    EnableMenuItem(fileMenu, kRecentMenuPosition,
                   MF_BYPOSITION | (recentShown_.empty() ? MF_GRAYED : MF_ENABLED));
}

// [13] "Fast Open Menue": die aktiven Gruppen alphabetisch; ohne aktive
// Gruppe ist das Untermenue nicht eingehaengt. Frisch aus der Registry wie
// die Recent-Liste (eine andere Instanz kann die Gruppen geaendert haben).
void MainWindow::RebuildFastOpenMenu(HMENU fileMenu) {
    if (!fastOpenMenu_) {
        return;
    }
    fastOpenGroups_ = ActiveConfigStore().LoadFastOpenGroups();
    const std::vector<int> order = FastOpenSortedOrder(fastOpenGroups_, /*enabledOnly=*/true);
    while (GetMenuItemCount(fastOpenMenu_) > 0) {
        DeleteMenu(fastOpenMenu_, 0, MF_BYPOSITION);
    }
    fastOpenMenuIds_.clear();
    for (const int index : order) {
        if (fastOpenMenuIds_.size() > static_cast<std::size_t>(ID_FILE_FAST_OPEN_LAST - ID_FILE_FAST_OPEN_FIRST)) {
            break;
        }
        const FastOpenGroup& group = fastOpenGroups_[static_cast<std::size_t>(index)];
        AppendMenuW(fastOpenMenu_, MF_STRING, ID_FILE_FAST_OPEN_FIRST + fastOpenMenuIds_.size(),
                    EscapeMenuText(TrimFastOpenName(group.name)).c_str());
        fastOpenMenuIds_.push_back(group.id);
    }
    constexpr int kFastOpenMenuPosition = 2;  // hinter "Open Recent Files" (AVTail.rc).
    const bool wanted = !fastOpenMenuIds_.empty();
    if (wanted && !fastOpenMenuAttached_) {
        InsertMenuW(fileMenu, kFastOpenMenuPosition, MF_BYPOSITION | MF_POPUP,
                    reinterpret_cast<UINT_PTR>(fastOpenMenu_), LoadStr(IDS_MENU_FAST_OPEN).c_str());
        fastOpenMenuAttached_ = true;
    } else if (!wanted && fastOpenMenuAttached_) {
        RemoveMenu(fileMenu, kFastOpenMenuPosition, MF_BYPOSITION);  // zerstoert das Untermenue nicht.
        fastOpenMenuAttached_ = false;
    }
}

// Win32-Menues haben keine Tooltips ([13]): ein eigener Tracking-Tooltip
// rechts neben dem markierten Eintrag des Fast-Open-Untermenues bzw. neben
// Tools > Configuration from File... ([15] Phase 2: die aktive Datei).
void MainWindow::OnMenuSelect(HMENU menu, UINT item, UINT flags) {
    if ((flags & MF_POPUP) == 0 && flags != 0xFFFF && item == ID_TOOLS_CONFIG_FROM_FILE) {
        const ConfigStoreInfo info = ActiveConfigStore().Info();
        menuTipText_ = info.file ? FormatStr(IDS_CF_TIP_FILE, info.configPath) : LoadStr(IDS_CF_TIP_REGISTRY);
        if (info.file) {
            menuTipText_ += L"\r\n" + FormatStr(IDS_CF_STATE_FILE, info.statePath);
        }
        if (info.readOnly) {
            menuTipText_ += L"\r\n" + LoadStr(IDS_CF_READ_ONLY_NOTE);
        }
        const int count = GetMenuItemCount(menu);
        for (int position = 0; position < count; ++position) {
            if (GetMenuItemID(menu, position) == item) {
                ShowMenuTip(menu, static_cast<UINT>(position));
                return;
            }
        }
        HideMenuTip();
        return;
    }
    if (menu != fastOpenMenu_ || (flags & MF_POPUP) != 0 || flags == 0xFFFF || item < ID_FILE_FAST_OPEN_FIRST ||
        item > ID_FILE_FAST_OPEN_LAST) {
        HideMenuTip();
        return;
    }
    const std::size_t index = item - ID_FILE_FAST_OPEN_FIRST;
    const int group = index < fastOpenMenuIds_.size() ? FindFastOpenGroupById(fastOpenGroups_, fastOpenMenuIds_[index])
                                                      : -1;
    if (group < 0) {
        HideMenuTip();
        return;
    }
    const FastOpenGroup& entry = fastOpenGroups_[static_cast<std::size_t>(group)];
    menuTipText_ = TrimFastOpenName(entry.name);
    if (!entry.description.empty()) {
        menuTipText_ += L"\r\n" + entry.description;
    }
    ShowMenuTip(menu, static_cast<UINT>(index));
}

void MainWindow::ShowMenuTip(HMENU menu, UINT position) {
    RECT rect{};
    if (!GetMenuItemRect(nullptr, menu, position, &rect)) {
        HideMenuTip();
        return;
    }
    if (!menuTip_) {
        menuTip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                   0, 0, 0, 0, hwnd_, nullptr, instance_, nullptr);
        if (!menuTip_) {
            return;
        }
        TTTOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_TRACK | TTF_ABSOLUTE;
        info.hwnd = hwnd_;
        info.uId = 1;
        info.lpszText = const_cast<wchar_t*>(L"");
        SendMessageW(menuTip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        HDC dc = GetDC(hwnd_);
        SendMessageW(menuTip_, TTM_SETMAXTIPWIDTH, 0, MulDiv(480, GetDeviceCaps(dc, LOGPIXELSX), 96));
        ReleaseDC(hwnd_, dc);
    }
    TTTOOLINFOW info{};
    info.cbSize = sizeof(info);
    info.hwnd = hwnd_;
    info.uId = 1;
    info.lpszText = menuTipText_.data();
    SendMessageW(menuTip_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&info));
    SendMessageW(menuTip_, TTM_TRACKPOSITION, 0, MAKELPARAM(rect.right + 4, rect.top));
    SendMessageW(menuTip_, TTM_TRACKACTIVATE, TRUE, reinterpret_cast<LPARAM>(&info));
    // Ueber dem Menue (das selbst "topmost" ist).
    SetWindowPos(menuTip_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void MainWindow::HideMenuTip() {
    if (!menuTip_) {
        return;
    }
    TTTOOLINFOW info{};
    info.cbSize = sizeof(info);
    info.hwnd = hwnd_;
    info.uId = 1;
    SendMessageW(menuTip_, TTM_TRACKACTIVATE, FALSE, reinterpret_cast<LPARAM>(&info));
}

void MainWindow::LogFastOpenSkipped(const FastOpenGroup& group, const FastOpenResolution& resolution) {
    for (const FastOpenSkipped& skip : resolution.skipped) {
        std::wstring reason;
        if (skip.check.macro) {
            reason = L"macro error at position " + std::to_wstring(skip.check.macro->offset + 1);
        } else if (skip.check.syntax) {
            reason = L"syntax error at position " + std::to_wstring(skip.check.syntax->offset + 1);
        } else {
            reason = L"empty pattern";
        }
        const std::wstring what = skip.entry < 0 ? std::wstring(L"base folder invalid, group skipped")
                                                 : L"entry " + std::to_wstring(skip.entry + 1) +
                                                       (skip.field == FastOpenSkipped::Field::Folder ? L" (folder)"
                                                                                                     : L"") +
                                                       L" skipped";
        AVTAIL_LOG_WRN(L"Fast Open group \"" + TrimFastOpenName(group.name) + L"\": " + what + L" - " + reason);
    }
}

void MainWindow::WriteDiagnosticState() {
    // Unabhaengig vom Level ([08] "Zustand auf Anforderung").
    log::WriteAlways(__FUNCTION__, L"=== Diagnostic state requested by the user ===");
    RECT window{};
    GetWindowRect(hwnd_, &window);
    int dpi = 0;
    if (HDC dc = GetDC(hwnd_)) {
        dpi = GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(hwnd_, dc);
    }
    log::WriteAlways(__FUNCTION__, L"Main window " + std::to_wstring(window.right - window.left) + L"x" +
                                       std::to_wstring(window.bottom - window.top) + L" at " +
                                       std::to_wstring(window.left) + L"," + std::to_wstring(window.top) + L", DPI " +
                                       std::to_wstring(dpi) + L", tab position " +
                                       std::to_wstring(static_cast<int>(View(0).Strip().GetPosition())) +
                                       L", second view " + log::OnOff(secondVisible_) + L", focused view " +
                                       std::to_wstring(focused_ + 1));
    for (int view = 0; view < (secondVisible_ ? 2 : 1); ++view) {
        log::WriteAlways(__FUNCTION__, L"View " + std::to_wstring(view + 1) + L": " +
                                           std::to_wstring(View(view).Count()) + L" tab(s), active index " +
                                           std::to_wstring(View(view).ActiveIndex()));
        for (const std::unique_ptr<FileTab>& tab : View(view).Tabs()) {
            log::WriteAlways(__FUNCTION__, tab->DiagnosticState());
        }
    }
    for (const ConfigSet& set : configSets_) {
        log::WriteAlways(__FUNCTION__, L"Config set " + DescribeConfigSet(set));
    }
    log::WriteAlways(__FUNCTION__, L"Filter history " + std::to_wstring(filterLibrary_.history.Entries().size()) +
                                       L" entries, " + std::to_wstring(fastOpenGroups_.size()) +
                                       L" Fast Open group(s), start directory " + startDirectory_);
    const AppSettings& settings = CurrentSettings();
    log::WriteAlways(__FUNCTION__, std::wstring(L"Open settings: ask for duplicates ") +
                                       log::OnOff(settings.askForDuplicates) + L", confirm threshold " +
                                       std::to_wstring(settings.confirmThreshold));
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))) {
        log::WriteAlways(__FUNCTION__, L"Memory: working set " + log::Bytes(memory.WorkingSetSize) + L", peak " +
                                           log::Bytes(memory.PeakWorkingSetSize) + L", private " +
                                           log::Bytes(memory.PagefileUsage));
    }
    DWORD handles = 0;
    GetProcessHandleCount(GetCurrentProcess(), &handles);
    log::WriteAlways(__FUNCTION__, L"Handles " + std::to_wstring(handles) + L", GDI objects " +
                                       std::to_wstring(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS)) +
                                       L", USER objects " +
                                       std::to_wstring(GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS)));
    log::WriteAlways(__FUNCTION__, L"=== End of diagnostic state ===");
}

void MainWindow::LogFastOpenGroups(const wchar_t* what) const {
    AVTAIL_LOG_INF(std::to_wstring(fastOpenGroups_.size()) + L" Fast Open group(s) " + what);
    if (!log::IsEnabled(log::Level::Dbg)) {
        return;
    }
    for (const FastOpenGroup& group : fastOpenGroups_) {
        AVTAIL_LOG_DBG(L"Fast Open group " + log::Quote(group.name) + (group.enabled ? L"" : L" (disabled)") +
                       L", base folder " + log::Quote(group.baseFolder) + L", " +
                       std::to_wstring(group.entries.size()) + L" entr" + (group.entries.size() == 1 ? L"y" : L"ies"));
        for (std::size_t i = 0; i < group.entries.size(); ++i) {
            const FastOpenEntry& entry = group.entries[i];
            std::wstring text = L"  #" + std::to_wstring(i + 1) + L" ";
            if (entry.kind == FastOpenEntry::Kind::Regex) {
                text += L"regex " + log::Quote(entry.pattern) + L" in folder " + log::Quote(entry.folder) +
                        (entry.recursive ? L" with subfolders" : L"");
            } else {
                text += L"glob " + log::Quote(entry.pattern);
            }
            AVTAIL_LOG_DBG(text);
        }
    }
}

bool MainWindow::AppendFastOpenSpecs(const std::wstring& name, std::vector<OpenSpec>& specs) {
    const int index = FindFastOpenGroupByName(fastOpenGroups_, name);
    if (index < 0) {
        AVTAIL_LOG_WRN(L"Unknown Fast Open group, ignored: " + log::Quote(name));
        return false;
    }
    const FastOpenGroup& group = fastOpenGroups_[static_cast<std::size_t>(index)];
    if (!group.enabled) {
        AVTAIL_LOG_WRN(L"Fast Open group is disabled, ignored: " + log::Quote(name));
        return false;
    }
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    FastOpenResolution resolution = ResolveFastOpenGroup(group, startDirectory_, now);
    LogFastOpenSkipped(group, resolution);
    AVTAIL_LOG_INF(L"Fast Open group \"" + TrimFastOpenName(group.name) + L"\": " +
                   std::to_wstring(resolution.specs.size()) + L" request(s) after macro expansion");
    for (const OpenSpec& spec : resolution.specs) {
        AVTAIL_LOG_DBG(L"  " + DescribeOpenSpec(spec));
    }
    specs.insert(specs.end(), std::make_move_iterator(resolution.specs.begin()),
                 std::make_move_iterator(resolution.specs.end()));
    return !resolution.specs.empty();
}

void MainWindow::OpenFastOpenGroup(const std::wstring& id) {
    const int index = FindFastOpenGroupById(fastOpenGroups_, id);
    if (index < 0) {
        return;
    }
    std::vector<OpenSpec> specs;
    if (AppendFastOpenSpecs(fastOpenGroups_[static_cast<std::size_t>(index)].name, specs)) {
        OpenFiles(specs, DefaultFollowTail());
    }
}

void MainWindow::ShowFastOpenDialog() {
    ConfigBusy busy(*this, kConfigFastOpen);
    fastOpenGroups_ = ActiveConfigStore().LoadFastOpenGroups();
    FastOpenDialog::Callbacks callbacks;
    callbacks.commit = [this](const std::vector<FastOpenGroup>& groups) {
        fastOpenGroups_ = groups;
        ActiveConfigStore().SaveFastOpenGroups(fastOpenGroups_);
        LogFastOpenGroups(L"saved");
    };
    HFONT uiFont = uiFont_ ? uiFont_ : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    FastOpenDialog dialog;
    dialog.Run(instance_, hwnd_, uiFont, filterInputFont_ ? filterInputFont_ : uiFont, fastOpenGroups_,
               std::wstring(), startDirectory_, std::move(callbacks));
}

void MainWindow::AddToRecentFiles(const std::wstring& path) {
    recentFiles_.Assign(ActiveConfigStore().LoadRecentFiles());
    recentFiles_.Add(path);
    ActiveConfigStore().SaveRecentFiles(recentFiles_.Items());
}

void MainWindow::ShowOpenDialog() {
    const std::optional<OpenFileDialogResult> result = ShowOpenFileDialog(hwnd_, DefaultFollowTail());
    if (!result) {
        AVTAIL_LOG_DBG(L"Open dialog cancelled");
        return;
    }
    AVTAIL_LOG_INF(L"Open dialog: " + std::to_wstring(result->paths.size()) + L" file(s), follow tail " +
                   log::OnOff(result->followTail));
    // [13]: Wildcards wuerden auch hier expandiert (der Dialog selbst liefert
    // praktisch nie welche).
    std::vector<OpenSpec> specs;
    for (const std::wstring& path : result->paths) {
        specs.push_back(ClassifyArgument(path, /*noGlob=*/false, std::wstring()));
    }
    OpenFiles(specs, result->followTail);
}

void MainWindow::OnDropFiles(HDROP drop) {
    // Erst alle Pfade einsammeln und die Ablage freigeben - OpenFile() kann
    // eine Rueckfrage zeigen ("bereits geoeffnet").
    std::vector<std::wstring> paths;
    // [17] In die Ansicht, ueber der losgelassen wird.
    POINT point{};
    DragQueryPoint(drop, &point);
    const int view = ViewAt(point);
    const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    for (UINT i = 0; i < count; ++i) {
        const UINT length = DragQueryFileW(drop, i, nullptr, 0);
        std::wstring path(length, L'\0');
        if (length == 0 || DragQueryFileW(drop, i, path.data(), length + 1) != length) {
            continue;
        }
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            continue;  // Ordner - der Oeffnen-Dialog liesse sie auch nicht zu.
        }
        paths.push_back(std::move(path));
    }
    DragFinish(drop);
    AVTAIL_LOG_INF(L"Drag and drop: " + std::to_wstring(count) + L" item(s), " + std::to_wstring(paths.size()) +
                   L" file(s) (folders are skipped)");
    if (paths.empty()) {
        return;
    }
    // Der Explorer behaelt sonst den Vordergrund.
    SetForegroundWindow(hwnd_);
    std::vector<OpenSpec> specs;
    for (const std::wstring& path : paths) {
        specs.push_back(ClassifyArgument(path, /*noGlob=*/false, std::wstring()));
        specs.back().view = view + 1;
    }
    OpenFiles(specs, DefaultFollowTail());
}

void MainWindow::ActivateTab(int viewIndex, int index) {
    TabView& view = View(viewIndex);
    view.Activate(index);
    if (viewIndex != focused_) {
        return;
    }
    if (FileTab* tab = view.ActiveTab(); tab && GetForegroundWindow() == hwnd_) {
        tab->Focus();
    }
    SyncActiveConfigSet();
    UpdateWindowTitle();
    UpdateToolbar();
}

void MainWindow::CloseTab(int view, int index) {
    if (index < 0 || index >= View(view).Count()) {
        return;
    }
    CloseTabs(view, index, index + 1, -1);
}

void MainWindow::CloseTabs(int viewIndex, int first, int last, int keep, bool autoHide) {
    TabView& view = View(viewIndex);
    first = std::max(first, 0);
    last = std::min(last, view.Count());
    if (first >= last) {
        return;
    }
    // Rueckwaerts, damit die Indizes der noch zu schliessenden Tabs gueltig
    // bleiben. `next` verfolgt, wo der aktive Tab bzw. - wenn er selbst
    // geschlossen wird - sein rechter Nachbar landet ([12]: "Der Tab rechts
    // davon wird zum aktuellen Tab. Ist kein rechter Tab vorhanden, dann der
    // Tab links.").
    int next = view.ActiveIndex();
    for (int i = last - 1; i >= first; --i) {
        if (i == keep) {
            continue;
        }
        std::unique_ptr<FileTab> closed = view.RemoveTab(i);
        AVTAIL_LOG_INF(closed->LogTag() + L"Closed " + closed->Path());
        closed.reset();  // FileTab's destructor stops and destroys everything.
        if (i < next) {
            --next;
        }
    }
    RenumberViews();
    // Die Reiterzeile verschwindet ggf. ganz, oder alle Reiter passen wieder
    // hinein (dann keine Roll-Buttons mehr).
    LayoutChildren();
    if (view.Empty()) {
        view.Activate(-1);
        if (viewIndex == focused_) {
            UpdateWindowTitle();
            UpdateToolbar();
            if (GetForegroundWindow() == hwnd_) {
                FocusViewContent(viewIndex);
            }
        }
        // [17] Die leere Ansicht bleibt stehen - ausser mit der Option.
        if (autoHide) {
            MaybeAutoHideView(viewIndex);
        }
        return;
    }
    // Wurde der aktive Tab geschlossen, steht `next` jetzt auf seinem
    // rechten Nachbarn (bzw. hinter dem Ende, wenn es keinen gab).
    ActivateTab(viewIndex, std::min(next, view.Count() - 1));
}



// Mehrere Ansichten derselben Datei werden auf dem Reiter durchnummeriert
// ("MyFile.txt (1)", "MyFile.txt (2)"). Vergebene Nummern bleiben stabil;
// neue Ansichten bekommen die naechste freie Nummer hinter der hoechsten.
// Bleibt nur eine Ansicht uebrig, verliert sie ihre Nummer wieder.
void MainWindow::RenumberViews() {
    // [17] Je Ansicht: ein Tab derselben Datei in der anderen Ansicht braucht
    // keine Nummer. Vergebene Nummern bleiben stabil (auch ein umgehaengter
    // Tab behaelt seine, wenn sie in der Zielansicht frei ist); neue Tabs
    // bekommen die naechste freie Nummer hinter der hoechsten.
    for (int viewIndex = 0; viewIndex < 2; ++viewIndex) {
        const std::vector<std::unique_ptr<FileTab>>& tabs = View(viewIndex).Tabs();
        std::vector<bool> done(tabs.size(), false);
        for (std::size_t i = 0; i < tabs.size(); ++i) {
            if (done[i]) {
                continue;
            }
            std::vector<FileTab*> group;
            for (std::size_t j = i; j < tabs.size(); ++j) {
                if (!done[j] && SamePath(tabs[i]->Path(), tabs[j]->Path())) {
                    group.push_back(tabs[j].get());
                    done[j] = true;
                }
            }
            if (group.size() == 1) {
                group.front()->SetViewNumber(0);
                continue;
            }
            std::vector<int> used;
            std::vector<FileTab*> needsNumber;
            for (FileTab* tab : group) {
                const int number = tab->ViewNumber();
                if (number > 0 && std::find(used.begin(), used.end(), number) == used.end()) {
                    used.push_back(number);
                } else {
                    needsNumber.push_back(tab);
                }
            }
            int highest = used.empty() ? 0 : *std::max_element(used.begin(), used.end());
            for (FileTab* tab : needsNumber) {
                tab->SetViewNumber(++highest);
            }
        }
        for (int i = 0; i < View(viewIndex).Count(); ++i) {
            UpdateTabLabel(viewIndex, i);
        }
    }
}

void MainWindow::UpdateTabLabel(int view, int index) {
    const FileTab* tab = View(view).Tab(index);
    if (!tab) {
        return;
    }
    std::wstring label = AbbreviateFileName(FileNameOf(tab->Path()), CurrentSettings().tabNameMaxChars);
    if (tab->ViewNumber() > 0) {
        label += L" (" + std::to_wstring(tab->ViewNumber()) + L")";
    }
    View(view).Strip().SetItemText(index, label, TabTooltip(*tab));
}

std::wstring MainWindow::TabTooltip(const FileTab& tab) const {
    return tab.Path() + L"\n" + LoadStr(tab.IsFollowing() ? IDS_TAB_TIP_FOLLOWING : IDS_TAB_TIP_PAUSED);
}

// [12] "Inhalt der Titelzeile": "AVTail - <Dateiname> (<Groesse>)" fuer den
// aktiven Tab, sonst nur "AVTail".
void MainWindow::UpdateWindowTitle() {
    std::wstring title = LoadStr(IDS_APP_NAME);
    if (const FileTab* tab = ActiveTab()) {
        title += L" - " + FileNameOf(tab->Path()) + L" (" + FormatFileSize(tab->FileSize()) + L")";
    }
    SetWindowTextW(hwnd_, title.c_str());
}

void MainWindow::OnTabChanged(FileTab& tab) {
    // [14]: der Tooltip des Reiters nennt den Folge-Zustand.
    int view = 0;
    int index = 0;
    if (LocateTab(&tab, view, index)) {
        View(view).Strip().SetItemTooltip(index, TabTooltip(tab));
    }
    if (&tab == ActiveTab()) {
        UpdateWindowTitle();
        UpdateToolbar();
    }
}

// --- Symbolleiste ([12] GUI, Phase 4) ---------------------------------------

// Gibt der Symbolleiste den Stand des aktiven Tabs.
void MainWindow::UpdateToolbar() {
    if (!toolbar_.Handle()) {
        return;
    }
    MainToolbar::State state;
    if (FileTab* tab = ActiveTab()) {
        state.hasTab = true;
        state.following = tab->IsFollowing();
        state.filterVisible = tab->IsFilterViewVisible();
        state.wordWrap = tab->IsWordWrap();
        state.specialChars = tab->SpecialCharMode() != specialchars::Mode::Off;
        state.encoding = tab->CurrentEncodingChoice();
        state.effectiveEncoding = tab->EffectiveEncodingName();
        state.fontFace = tab->FontFace().empty() ? TextViewBase::DefaultFontFace() : tab->FontFace();
        state.fontSize = tab->FontPointSize();
        state.canFontBigger = state.fontSize < MainToolbar::kMaxFontSize;
        state.canFontSmaller = state.fontSize > MainToolbar::kMinFontSize;
        const int spacing = tab->ExtraLineSpacingPx();
        state.canSpacingBigger = spacing < tab->FontLineHeightPx();
        state.canSpacingSmaller = spacing > 0;
        state.pathText = tab->Path() + L" (" + FormatFileSize(tab->FileSize()) + L")";
    }
    // Satz-Auswahl (Phase 13): ohne Tab steht dort [default].
    state.configSetId = ActiveConfigSetId();
    for (int index : ConfigSetSelectionOrder(configSets_, state.configSetId)) {
        const ConfigSet& set = configSets_[static_cast<std::size_t>(index)];
        state.configSets.emplace_back(set.id, set.name);
    }
    toolbar_.Update(state);
}

// Schrift setzen und dabei den zusaetzlichen Zeilenabstand auf die neue
// Obergrenze klemmen ([12]: hoechstens eine Zeilenhoehe der gewaehlten
// Schrift und Groesse).
void MainWindow::ApplyFont(FileTab& tab, const std::wstring& face, int pointSize, int spacing) {
    pointSize = std::clamp(pointSize, MainToolbar::kMinFontSize, MainToolbar::kMaxFontSize);
    tab.SetFont(face, pointSize, std::max(0, spacing));
    const int maxSpacing = tab.FontLineHeightPx();
    if (tab.ExtraLineSpacingPx() > maxSpacing) {
        tab.SetFont(face, pointSize, maxSpacing);
    }
}

void MainWindow::FireDisplayCommand(MainToolbar::Event::Kind kind) {
    MainToolbar::Event event;
    event.kind = kind;
    OnToolbarEvent(event, /*fromToolbar=*/false);
}

namespace {

struct CodePageRequest {
    std::wstring text;
    EncodingChoice choice;
};

INT_PTR CALLBACK CodePageDialogProc(HWND dialog, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* request = reinterpret_cast<CodePageRequest*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG:
            SetHelpTopic(dialog, L"files.encoding");  // [23]
            SetWindowLongPtrW(dialog, DWLP_USER, lParam);
            request = reinterpret_cast<CodePageRequest*>(lParam);
            SetDlgItemTextW(dialog, IDC_CP_VALUE, request->text.c_str());
            SendDlgItemMessageW(dialog, IDC_CP_VALUE, EM_SETSEL, 0, -1);
            SetFocus(GetDlgItem(dialog, IDC_CP_VALUE));
            return FALSE;  // Fokus selbst gesetzt.
        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK) {
                wchar_t buffer[64]{};
                GetDlgItemTextW(dialog, IDC_CP_VALUE, buffer, ARRAYSIZE(buffer));
                const std::optional<EncodingChoice> choice = ParseEncodingChoice(buffer);
                if (!choice ||
                    (choice->kind == EncodingChoice::Kind::CodePage && !IsValidCodePage(choice->codePage))) {
                    MessageBoxW(dialog, FormatStr(IDS_CP_INVALID, buffer).c_str(), LoadStr(IDS_APP_NAME).c_str(),
                                MB_OK | MB_ICONWARNING);
                    SetFocus(GetDlgItem(dialog, IDC_CP_VALUE));
                    SendDlgItemMessageW(dialog, IDC_CP_VALUE, EM_SETSEL, 0, -1);
                    return TRUE;
                }
                request->choice = *choice;
                EndDialog(dialog, IDOK);
                return TRUE;
            }
            if (LOWORD(wParam) == IDCANCEL) {
                EndDialog(dialog, IDCANCEL);
                return TRUE;
            }
            break;
        default:
            break;
    }
    return FALSE;
}

}  // namespace

// View -> Encoding -> Code Page...: das Gegenstueck zur Eingabe einer
// Codepage-Nummer in der Kodierungsauswahl der Symbolleiste.
void MainWindow::ChooseCodePage(FileTab& tab) {
    CodePageRequest request;
    if (tab.CurrentEncodingChoice().kind == EncodingChoice::Kind::CodePage) {
        request.text = EncodingChoiceLabel(tab.CurrentEncodingChoice());
    }
    if (DialogBoxParamW(instance_, MAKEINTRESOURCEW(IDD_CODE_PAGE), hwnd_, &CodePageDialogProc,
                        reinterpret_cast<LPARAM>(&request)) != IDOK) {
        return;
    }
    AVTAIL_LOG_DBG(tab.LogTag() + L"Code page dialog: " + EncodingChoiceLabel(request.choice));
    MainToolbar::Event event;
    event.kind = MainToolbar::Event::Kind::Encoding;
    event.encoding = request.choice;
    OnToolbarEvent(event, /*fromToolbar=*/false);
}

// View -> Font -> Font...: Schriftart und -groesse ueber den Standarddialog
// (das Gegenstueck zur Schrift- und Groessenauswahl der Symbolleiste).
// Schnitt und Effekte des Dialogs werden nicht verwendet.
void MainWindow::ChooseTabFont(FileTab& tab) {
    LOGFONTW logFont{};
    const std::wstring face = tab.FontFace().empty() ? TextViewBase::DefaultFontFace() : tab.FontFace();
    wcsncpy_s(logFont.lfFaceName, face.c_str(), _TRUNCATE);
    HDC dc = GetDC(hwnd_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd_, dc);
    logFont.lfHeight = -MulDiv(tab.FontPointSize(), dpi, 72);
    logFont.lfWeight = FW_NORMAL;
    logFont.lfCharSet = DEFAULT_CHARSET;
    CHOOSEFONTW choose{};
    choose.lStructSize = sizeof(choose);
    choose.hwndOwner = hwnd_;
    choose.lpLogFont = &logFont;
    choose.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_NOVERTFONTS | CF_NOSCRIPTSEL | CF_LIMITSIZE;
    choose.nSizeMin = MainToolbar::kMinFontSize;
    choose.nSizeMax = MainToolbar::kMaxFontSize;
    if (!ChooseFontW(&choose)) {
        return;
    }
    const std::wstring chosen = logFont.lfFaceName;
    const int size = (choose.iPointSize + 5) / 10;
    AVTAIL_LOG_DBG(tab.LogTag() + L"Font chosen in the font dialog: " + log::Quote(chosen) + L", " +
                   std::to_wstring(size) + L" pt");
    // Die Standardschrift wird als "Standard" (leer) gemerkt.
    ApplyFont(tab, chosen == TextViewBase::DefaultFontFace() ? std::wstring() : chosen, size,
              tab.ExtraLineSpacingPx());
    UpdateToolbar();
}

void MainWindow::OnToolbarEvent(const MainToolbar::Event& event, bool fromToolbar) {
    using Kind = MainToolbar::Event::Kind;
    if (event.kind == Kind::Open) {
        ShowOpenDialog();
        return;
    }
    if (event.kind == Kind::EditConfigSets) {
        ShowConfigSetsDialog();
        return;
    }
    if (event.kind == Kind::Highlighting) {
        ShowHighlightDialog();
        return;
    }
    FileTab* tab = ActiveTab();
    if (!tab) {
        return;
    }
    const std::wstring face = tab->FontFace();
    const int size = tab->FontPointSize();
    const int spacing = tab->ExtraLineSpacingPx();
    // Nach Buttons/Checkbox geht der Tastaturfokus zurueck an die Ansicht;
    // nach Combobox-Eingaben nicht - die kommen auch beim Verlassen der
    // Combobox, und dann hat der Benutzer den Fokus schon woanders hin gesetzt.
    // Aus Menue oder Tastenkuerzel: der Fokus bleibt, wo er ist.
    bool refocus = fromToolbar;
    switch (event.kind) {
        case Kind::Close:
            CloseTab(focused_, FocusedView().ActiveIndex());
            return;
        case Kind::Follow:
            tab->SetFollowing(event.flag, L"toolbar");
            break;
        case Kind::Filter:
            tab->SetFilterViewVisible(event.flag);
            break;
        case Kind::WordWrap:
            tab->SetWordWrap(event.flag);
            break;
        case Kind::Highlighting:
        case Kind::EditConfigSets:
            break;  // oben behandelt.
        case Kind::ConfigSet:
            SetTabConfigSet(*tab, event.text);
            break;
        case Kind::Encoding:
            tab->SetEncodingChoice(event.encoding);
            refocus = false;
            break;
        case Kind::FontFace:
            // Die Standardschrift wird als "Standard" (leer) gemerkt.
            ApplyFont(*tab, event.text == TextViewBase::DefaultFontFace() ? std::wstring() : event.text, size,
                      spacing);
            refocus = false;
            break;
        case Kind::FontSize:
            ApplyFont(*tab, face, event.value, spacing);
            refocus = false;
            break;
        case Kind::FontBigger:
            ApplyFont(*tab, face, size + 1, spacing);
            break;
        case Kind::FontSmaller:
            ApplyFont(*tab, face, size - 1, spacing);
            break;
        case Kind::SpacingBigger:
            ApplyFont(*tab, face, size, std::min(spacing + 1, tab->FontLineHeightPx()));
            break;
        case Kind::SpacingSmaller:
            ApplyFont(*tab, face, size, spacing - 1);
            break;
        case Kind::Reset:
            // [12]: Kodierung, Schrift, Groesse und Zeilenabstand auf die
            // Standardvorgaben - die des Konfigurationssatzes (Phase 13).
            AVTAIL_LOG_DBG(tab->LogTag() + L"Display reset to the defaults of the config set");
            ApplyDisplayDefaults(*tab, CurrentSettings().lineSpacingPx);
            tab->ResetSpecialChars();  // [24] auch die Sonderzeichen.
            break;
        case Kind::SpecialChars:
            // [24] Umschalten zwischen "Abbreviations" und "Off".
            tab->SetSpecialCharMode(event.flag ? specialchars::Mode::Abbreviation : specialchars::Mode::Off);
            break;
        case Kind::Open:
            break;
    }
    UpdateToolbar();
    if (refocus) {
        tab->Focus();
    }
}

// --- [15] Export und Import der Konfiguration ---

namespace {

std::wstring Formatted(UINT id, int a, int b = 0, int c = 0, int d = 0) {
    wchar_t buffer[512]{};
    swprintf_s(buffer, LoadStr(id).c_str(), a, b, c, d);
    return buffer;
}

std::wstring StatsLine(UINT id, const exchange::ApplyStats& stats) {
    return Formatted(id, stats.added, stats.overwritten, stats.renamed, stats.skipped);
}

std::wstring StatsLog(const exchange::ApplyStats& stats) {
    return std::to_wstring(stats.added) + L" added, " + std::to_wstring(stats.overwritten) + L" overwritten, " +
           std::to_wstring(stats.renamed) + L" renamed, " + std::to_wstring(stats.skipped) + L" skipped, " +
           std::to_wstring(stats.newIds) + L" new id(s)";
}

}  // namespace

void MainWindow::ScheduleConfigImport(const std::wstring& path) {
    pendingImport_ = AbsolutePath(path, startDirectory_);
    PostMessageW(hwnd_, kImportConfigMessage, 0, 0);
}

void MainWindow::ExportConfiguration() {
    // Fast Open frisch (eine andere Instanz kann gespeichert haben).
    fastOpenGroups_ = ActiveConfigStore().LoadFastOpenGroups();
    const std::optional<ExchangeSelection> selection =
        ShowExportSelection(instance_, hwnd_, configSets_, fastOpenGroups_);
    if (!selection) {
        return;
    }
    const std::optional<std::wstring> path = ShowConfigSaveDialog(hwnd_, LoadStr(IDS_CX_DEFAULT_NAME));
    if (!path) {
        return;
    }
    const std::string text = BuildExportText(CurrentSettingsValues(), configSets_, fastOpenGroups_, *selection);
    std::wstring error;
    if (!WriteTextFileAtomic(*path, text, error)) {
        AVTAIL_LOG_ERR(L"Configuration export to " + log::Quote(*path) + L" failed: " + error);
        ShowChoiceDialog(hwnd_, LoadStr(IDS_CX_EXPORT_TITLE), FormatStr(IDS_CX_WRITE_FAILED, *path), error,
                         {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
        return;
    }
    std::wstring areas;
    if (selection->options) {
        areas += L"options";
    }
    if (selection->configSets) {
        areas += (areas.empty() ? L"" : L", ") + std::to_wstring(selection->setIds.size()) + L" config set(s)";
    }
    if (selection->fastOpen) {
        areas += (areas.empty() ? L"" : L", ") + std::to_wstring(selection->groupIds.size()) + L" Fast Open group(s)";
    }
    AVTAIL_LOG_INF(L"Configuration exported to " + log::Quote(*path) + L": " + areas + L", explanations " +
                   log::OnOff(selection->comments) + L", " + log::Bytes(text.size()));
    for (const ConfigSet& set : configSets_) {
        if (selection->configSets && selection->setIds.count(set.id) != 0) {
            AVTAIL_LOG_DBG(L"  exported set " + DescribeConfigSet(set));
        }
    }
    ShowToast(LoadStr(IDS_CX_EXPORTED), {*path});
}

namespace {

// Erste Bytes und Groesse einer bestehenden Datei - fuer die Pruefung des
// Encodings beim Anhaengen ([18]). nullopt: gibt es (noch) nicht.
struct ExistingFile {
    std::string firstBytes;
    std::uint64_t size = 0;
};
std::optional<ExistingFile> ReadExistingFile(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    ExistingFile existing;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size)) {
        existing.size = static_cast<std::uint64_t>(size.QuadPart);
    }
    char buffer[4] = {};
    DWORD read = 0;
    if (ReadFile(file, buffer, sizeof(buffer), &read, nullptr)) {
        existing.firstBytes.assign(buffer, read);
    }
    CloseHandle(file);
    return existing;
}

}  // namespace

void MainWindow::SaveFilterResults(FileTab& tab) {
    // Vorschlag: Name der Datei ohne Endung plus "_filter" - die Endung
    // folgt dem Dateityp.
    std::wstring baseName = tab.Path();
    std::wstring folder;
    const std::size_t slash = baseName.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        folder = baseName.substr(0, slash);
        baseName.erase(0, slash + 1);
    }
    const std::size_t dot = baseName.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) {
        baseName.erase(dot);
    }
    baseName += L"_filter";
    const std::optional<FilterExportChoice> choice = ShowFilterExportDialog(hwnd_, baseName, folder, filterExportMemory_);
    if (!choice) {
        return;
    }
    const std::vector<FileTab*> tabs = AllTabs();
    if (std::find(tabs.begin(), tabs.end(), &tab) == tabs.end() || !tab.HasFilterRun()) {
        return;  // waehrend des Dialogs geschlossen.
    }
    const std::wstring title = LoadStr(IDS_FX_DIALOG_TITLE);
    const FilterExportOptions& options = choice->options;
    if (options.append) {
        const std::optional<ExistingFile> existing = ReadExistingFile(choice->path);
        if (existing && !AppendEncodingMatches(DetectBom(existing->firstBytes), existing->size == 0, options.encoding)) {
            const int answer = ShowChoiceDialog(
                hwnd_, title, LoadStr(IDS_FX_ENCODING_MISMATCH),
                FormatStr(IDS_FX_ENCODING_DETAIL, ExportEncodingName(options.encoding)),
                {{IDOK, LoadStr(IDS_FX_APPEND_ANYWAY)}, {IDCANCEL, LoadStr(IDS_HL_CANCEL)}}, IDCANCEL, IDCANCEL, true);
            if (answer != IDOK) {
                return;
            }
        }
    }
    const wchar_t* formatName = options.format == FilterExportFormat::JsonLines ? L"JSON Lines"
                                : options.format == FilterExportFormat::Columns ? L"columns"
                                                                                 : L"text";
    FilterExportWriter writer;
    if (!writer.Open(choice->path, options, tab.ExportColumns())) {
        AVTAIL_LOG_ERR(tab.LogTag() + L"Saving filter results to " + log::Quote(choice->path) + L" failed: " +
                       writer.Error());
        ShowChoiceDialog(hwnd_, title, FormatStr(IDS_FX_WRITE_FAILED, choice->path), writer.Error(),
                         {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
        return;
    }
    const FilterExportSource source = tab.ExportSource();
    const LineFilterEngine& engine = tab.FilterEngine();
    FilterExportProgress progress;
    FilterExportOutcome outcome = FilterExportOutcome::Done;
    RunWithProgress(
        hwnd_, instance_, progress.cancel,
        [&]() { outcome = ExportFilterResults(engine, source, writer, progress); },
        [&]() {
            wchar_t text[256];
            swprintf_s(text, LoadStr(IDS_FX_PROGRESS).c_str(), std::to_wstring(progress.done.load()).c_str(),
                       std::to_wstring(progress.total.load()).c_str());
            return std::wstring(text);
        });
    if (!writer.Close() && outcome == FilterExportOutcome::Done) {
        outcome = FilterExportOutcome::WriteFailed;
    }
    const std::wstring summary = std::to_wstring(writer.HitCount()) + L" hits, " + formatName + L", " +
                                 (options.append && !writer.WasEmpty() ? L"appended" : L"new file") + L", file " +
                                 log::Bytes(writer.FileSize());
    wchar_t detail[512];
    swprintf_s(detail, LoadStr(IDS_FX_SAVED_DETAIL).c_str(), std::to_wstring(writer.HitCount()).c_str(),
               FormatFileSize(static_cast<std::int64_t>(writer.FileSize())).c_str());
    switch (outcome) {
        case FilterExportOutcome::Done:
            AVTAIL_LOG_INF(tab.LogTag() + L"Filter results saved to " + log::Quote(choice->path) + L": " + summary);
            ShowToast(LoadStr(IDS_FX_SAVED), {detail, choice->path});
            break;
        case FilterExportOutcome::Cancelled:
            AVTAIL_LOG_INF(tab.LogTag() + L"Saving filter results to " + log::Quote(choice->path) +
                           L" cancelled: " + summary);
            ShowToast(LoadStr(IDS_FX_CANCELLED), {LoadStr(IDS_FX_PARTIAL), detail, choice->path});
            break;
        case FilterExportOutcome::ListChanged:
            AVTAIL_LOG_WRN(tab.LogTag() + L"Saving filter results to " + log::Quote(choice->path) +
                           L" aborted, the result list was discarded: " + summary);
            ShowChoiceDialog(hwnd_, title, LoadStr(IDS_FX_LIST_CHANGED),
                             LoadStr(IDS_FX_PARTIAL) + L"\n" + detail + L"\n" + choice->path,
                             {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
            break;
        case FilterExportOutcome::WriteFailed:
            AVTAIL_LOG_ERR(tab.LogTag() + L"Saving filter results to " + log::Quote(choice->path) + L" failed: " +
                           writer.Error() + L" (" + summary + L")");
            ShowChoiceDialog(hwnd_, title, FormatStr(IDS_FX_WRITE_FAILED, choice->path), writer.Error(),
                             {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
            break;
    }
}

// --- [18] Phase 2: Spool ---

namespace {

std::wstring FullPathOf(const std::wstring& path) {
    wchar_t buffer[32768];
    const DWORD length = GetFullPathNameW(path.c_str(), static_cast<DWORD>(std::size(buffer)), buffer, nullptr);
    return length > 0 && length < std::size(buffer) ? std::wstring(buffer, length) : path;
}

bool SameFullPath(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(FullPathOf(a).c_str(), -1, FullPathOf(b).c_str(), -1, TRUE) == CSTR_EQUAL;
}

}  // namespace

std::wstring MainWindow::SpoolMenuText(const FileTab* tab) const {
    if (tab && tab->IsSpooling()) {
        std::wstring name = tab->Spool()->Path();
        const std::size_t slash = name.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            name.erase(0, slash + 1);
        }
        std::wstring escaped;  // "&" im Dateinamen ist kein Kuerzel.
        for (wchar_t c : name) {
            escaped += c == L'&' ? L"&&" : std::wstring(1, c);
        }
        return FormatStr(IDS_SP_MENU_STOP, escaped);
    }
    return LoadStr(IDS_SP_MENU_START);
}

void MainWindow::ToggleSpool(FileTab& tab) {
    if (tab.IsSpooling()) {
        tab.StopSpool(FilterSpoolStop::User);
        ShowToast(FormatStr(IDS_SP_STOPPED, LoadStr(IDS_SP_REASON_USER)), {});
        return;
    }
    if (tab.HasFilterRun()) {
        StartSpool(tab);
    }
}

void MainWindow::StartSpool(FileTab& tab) {
    std::wstring baseName = tab.Path();
    std::wstring folder;
    const std::size_t slash = baseName.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        folder = baseName.substr(0, slash);
        baseName.erase(0, slash + 1);
    }
    const std::size_t dot = baseName.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) {
        baseName.erase(dot);
    }
    baseName += L"_spool";
    const std::optional<FilterExportChoice> choice =
        ShowFilterExportDialog(hwnd_, baseName, folder, spoolMemory_, /*spool=*/true);
    if (!choice) {
        return;
    }
    const std::vector<FileTab*> tabs = AllTabs();
    if (std::find(tabs.begin(), tabs.end(), &tab) == tabs.end() || !tab.HasFilterRun()) {
        return;  // waehrend des Dialogs geschlossen.
    }
    const std::wstring title = LoadStr(IDS_SP_DIALOG_TITLE);
    auto refuse = [&](UINT message) {
        AVTAIL_LOG_WRN(tab.LogTag() + L"Spooling to " + log::Quote(choice->path) + L" refused: " + LoadStr(message));
        ShowChoiceDialog(hwnd_, title, FormatStr(IDS_SP_START_FAILED, choice->path), LoadStr(message),
                         {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
    };
    // Nicht in die eigene Datei und nicht zwei Spools in dieselbe ([18]).
    if (SameFullPath(choice->path, tab.Path())) {
        refuse(IDS_SP_OWN_FILE);
        return;
    }
    for (const FileTab* other : tabs) {
        if (other != &tab && other->IsSpooling() && SameFullPath(other->Spool()->Path(), choice->path)) {
            refuse(IDS_SP_IN_USE);
            return;
        }
    }
    const FilterExportOptions& options = choice->options;
    if (options.append) {
        const std::optional<ExistingFile> existing = ReadExistingFile(choice->path);
        if (existing && !AppendEncodingMatches(DetectBom(existing->firstBytes), existing->size == 0, options.encoding)) {
            const int answer = ShowChoiceDialog(
                hwnd_, title, LoadStr(IDS_FX_ENCODING_MISMATCH),
                FormatStr(IDS_FX_ENCODING_DETAIL, ExportEncodingName(options.encoding)),
                {{IDOK, LoadStr(IDS_FX_APPEND_ANYWAY)}, {IDCANCEL, LoadStr(IDS_HL_CANCEL)}}, IDCANCEL, IDCANCEL, true);
            if (answer != IDOK) {
                return;
            }
        }
    }
    FilterSpoolConfig config;
    config.path = choice->path;
    config.options = options;
    config.writeCurrentFirst = choice->writeCurrentFirst;
    const AppSettings& settings = CurrentSettings();
    config.limits.maxFileBytes = static_cast<std::uint64_t>(std::max(1, settings.spoolMaxFileMiB)) << 20;
    config.limits.maxDurationMs = static_cast<std::uint64_t>(std::max(0, settings.spoolMaxHours)) * 3600 * 1000;
    config.limits.minFreeBytes = static_cast<std::uint64_t>(std::max(0, settings.spoolMinFreeDiskMiB)) << 20;
    const std::shared_ptr<FilterSpool> spool = tab.StartSpool(std::move(config));
    const FilterSpoolStatus status = spool->Status();
    if (!status.running) {
        std::wstring detail = status.error;
        if (status.stop == FilterSpoolStop::LowDisk) {
            detail = FormatStr(IDS_SP_LOW_DISK_DETAIL,
                               FormatFileSize(static_cast<std::int64_t>(spool->Config().limits.minFreeBytes)));
        }
        AVTAIL_LOG_ERR(tab.LogTag() + L"Spooling to " + log::Quote(choice->path) + L" could not be started (" +
                       FilterSpoolStopKey(status.stop) + L"): " + status.error);
        ShowChoiceDialog(hwnd_, title, FormatStr(IDS_SP_START_FAILED, choice->path), detail,
                         {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
        return;
    }
    ShowToast(LoadStr(IDS_SP_STARTED), {choice->path});
}

void MainWindow::OnSpoolStopped(FileTab& tab, const FilterSpoolStatus& status) {
    (void)tab;
    std::wstring reason;
    switch (status.stop) {
        case FilterSpoolStop::MaxSize: reason = LoadStr(IDS_SP_REASON_MAX_SIZE); break;
        case FilterSpoolStop::MaxDuration: reason = LoadStr(IDS_SP_REASON_MAX_DURATION); break;
        case FilterSpoolStop::LowDisk: reason = LoadStr(IDS_SP_REASON_LOW_DISK); break;
        case FilterSpoolStop::WriteError: reason = LoadStr(IDS_SP_REASON_WRITE_ERROR); break;
        default: reason = LoadStr(IDS_SP_REASON_USER); break;
    }
    std::vector<std::wstring> lines;
    if (tab.Spool()) {
        lines.push_back(tab.Spool()->Path());
    }
    if (!status.error.empty()) {
        lines.push_back(status.error);
    }
    ShowToast(FormatStr(IDS_SP_STOPPED, reason), lines);
}

void MainWindow::ImportConfiguration(std::wstring path) {
    ConfigBusy busy(*this, kConfigAll);
    if (path.empty()) {
        const std::optional<std::wstring> chosen = ShowConfigOpenDialog(hwnd_, IDS_CX_IMPORT_TITLE);
        if (!chosen) {
            return;
        }
        path = *chosen;
    }
    const std::wstring title = LoadStr(IDS_CX_IMPORT_TITLE);
    exchange::ImportData data;
    std::wstring error;
    if (!LoadImportFile(path, data, error)) {
        ShowChoiceDialog(hwnd_, title, error, std::wstring(), {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
        return;
    }
    const std::optional<ExchangeSelection> selection = ShowImportSelection(instance_, hwnd_, path, data);
    if (!selection) {
        AVTAIL_LOG_INF(L"Configuration import cancelled");
        return;
    }
    using exchange::ImportMode;
    const bool replaceSets = selection->configSets && selection->setsMode == ImportMode::Replace;
    const bool replaceGroups = selection->fastOpen && selection->fastOpenMode == ImportMode::Replace;
    if (replaceSets || replaceGroups) {
        const UINT what = replaceSets && replaceGroups ? IDS_CX_SETS_AND_GROUPS_LOWER
                          : replaceSets               ? IDS_CX_SETS_LOWER
                                                      : IDS_CX_GROUPS_LOWER;
        if (!ConfirmWarning(hwnd_, title, LoadStr(IDS_CX_REPLACE_Q), FormatStr(IDS_CX_REPLACE_CONTENT, LoadStr(what)))) {
            AVTAIL_LOG_INF(L"Configuration import cancelled (replace not confirmed)");
            return;
        }
    }
    // Wie beim Dialog der Konfigurationssaetze: offene Dialoge auf denselben
    // Daten fragen nach ihren Aenderungen und schliessen sich.
    if (selection->configSets) {
        if (highlightDialog_.IsOpen() && !highlightDialog_.CloseForConfigSets()) {
            return;
        }
        if (favoritesDialog_.IsOpen() && !favoritesDialog_.CloseForConfigSets()) {
            return;
        }
    }

    // Namenskonflikte: einzeln oder "fuer alle weiteren" je Bereich.
    bool cancelled = false;
    std::optional<exchange::ConflictChoice> forAll[2];
    const exchange::ConflictResolver resolve = [&](exchange::Area area, const std::wstring& name) {
        const int slot = area == exchange::Area::ConfigSets ? 0 : 1;
        if (cancelled) {
            return exchange::ConflictChoice::Skip;
        }
        if (forAll[slot]) {
            return *forAll[slot];
        }
        constexpr int kOverwrite = 100;
        constexpr int kRename = 101;
        constexpr int kSkip = 102;
        constexpr int kCancel = 103;
        bool all = false;
        const int choice = ShowChoiceDialogWithCheck(
            hwnd_, title, FormatStr(slot == 0 ? IDS_CX_CONFLICT_SET : IDS_CX_CONFLICT_GROUP, name),
            LoadStr(IDS_CX_CONFLICT_CONTENT),
            {{kOverwrite, LoadStr(IDS_CX_OVERWRITE)},
             {kRename, LoadStr(IDS_CX_RENAME)},
             {kSkip, LoadStr(IDS_CX_SKIP)},
             {kCancel, LoadStr(IDS_CX_CANCEL)}},
            kRename, kCancel, LoadStr(IDS_CX_FOR_ALL), all, true);
        exchange::ConflictChoice result = exchange::ConflictChoice::Skip;
        if (choice == kCancel) {
            cancelled = true;
            return result;
        }
        result = choice == kOverwrite ? exchange::ConflictChoice::Overwrite
                 : choice == kRename  ? exchange::ConflictChoice::Rename
                                      : exchange::ConflictChoice::Skip;
        if (all) {
            forAll[slot] = result;
        }
        return result;
    };
    const exchange::RenameFunction rename = [](const std::wstring& name, int n) {
        if (n <= 1) {
            return FormatStr(IDS_CX_RENAME_1, name);
        }
        wchar_t buffer[1024]{};
        swprintf_s(buffer, LoadStr(IDS_CX_RENAME_N).c_str(), name.c_str(), n);
        return std::wstring(buffer);
    };

    // Erst alles auf Kopien - bei Abbruch bleibt der Stand unveraendert.
    SettingsValues values = CurrentSettingsValues();
    int changedOptions = 0;
    if (selection->options) {
        changedOptions = exchange::ApplyOptions(values, data.options);
    }
    std::vector<ConfigSet> sets = configSets_;
    exchange::ApplyStats setStats;
    if (selection->configSets) {
        std::vector<ConfigSet> chosen;
        for (const ConfigSet& set : data.configSets) {
            if (selection->setIds.count(set.id) != 0) {
                chosen.push_back(set);
            }
        }
        setStats = exchange::ApplyConfigSets(sets, std::move(chosen), selection->setsMode, resolve, rename,
                                             NewFilterGroupId);
    }
    std::vector<FastOpenGroup> groups = ActiveConfigStore().LoadFastOpenGroups();
    exchange::ApplyStats groupStats;
    if (selection->fastOpen && !cancelled) {
        std::vector<FastOpenGroup> chosen;
        for (const FastOpenGroup& group : data.fastOpen) {
            if (selection->groupIds.count(group.id) != 0) {
                chosen.push_back(group);
            }
        }
        groupStats = exchange::ApplyFastOpenGroups(groups, std::move(chosen), selection->fastOpenMode, resolve,
                                                   rename, NewFilterGroupId);
    }
    if (cancelled) {
        AVTAIL_LOG_INF(L"Configuration import cancelled at a name conflict - nothing changed");
        return;
    }

    // Uebernehmen.
    if (selection->options && changedOptions > 0) {
        const SettingsValues before = CurrentSettingsValues();
        const bool saved = ActiveConfigStore().SaveOptions(values);
        SetCurrentSettings(values);
        OnSettingsApplied(before, values);
        if (!saved) {
            ShowChoiceDialog(hwnd_, title, LoadStr(IDS_OPTDLG_SAVE_FAILED), std::wstring(),
                             {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
        }
    }
    if (selection->configSets) {
        CommitConfigSets(sets);
    }
    if (selection->fastOpen) {
        fastOpenGroups_ = std::move(groups);
        ActiveConfigStore().SaveFastOpenGroups(fastOpenGroups_);
        LogFastOpenGroups(L"imported");
    }

    // Zusammenfassung.
    std::vector<std::wstring> warnings = data.warnings;
    warnings.insert(warnings.end(), setStats.warnings.begin(), setStats.warnings.end());
    warnings.insert(warnings.end(), groupStats.warnings.begin(), groupStats.warnings.end());
    std::wstring content;
    std::wstring logLine = L"Configuration imported from " + log::Quote(path) + L":";
    if (selection->options) {
        content += Formatted(IDS_CX_SUMMARY_OPTIONS, changedOptions);
        logLine += L" options " + std::to_wstring(changedOptions) + L" changed;";
    }
    if (selection->configSets) {
        content += (content.empty() ? L"" : L"\n") +
                   (replaceSets ? Formatted(IDS_CX_SUMMARY_REPLACED_SETS, static_cast<int>(configSets_.size()))
                                : StatsLine(IDS_CX_SUMMARY_SETS, setStats));
        logLine += std::wstring(L" config sets (") + (replaceSets ? L"replace" : L"merge") + L") " +
                   StatsLog(setStats) + L";";
    }
    if (selection->fastOpen) {
        content += (content.empty() ? L"" : L"\n") +
                   (replaceGroups ? Formatted(IDS_CX_SUMMARY_REPLACED_GROUPS, static_cast<int>(fastOpenGroups_.size()))
                                  : StatsLine(IDS_CX_SUMMARY_GROUPS, groupStats));
        logLine += std::wstring(L" Fast Open groups (") + (replaceGroups ? L"replace" : L"merge") + L") " +
                   StatsLog(groupStats) + L";";
    }
    content += L"\n\n" + (warnings.empty() ? LoadStr(IDS_CX_SUMMARY_NO_WARNINGS)
                                           : Formatted(IDS_CX_SUMMARY_WARNINGS, static_cast<int>(warnings.size())));
    AVTAIL_LOG_INF(logLine + L" " + std::to_wstring(warnings.size()) + L" warning(s)");
    for (std::size_t i = data.warnings.size(); i < warnings.size(); ++i) {
        AVTAIL_LOG_WRN(L"Configuration import: " + warnings[i]);
    }
    constexpr std::size_t kShownWarnings = 30;
    std::wstring details;
    for (std::size_t i = 0; i < warnings.size() && i < kShownWarnings; ++i) {
        details += (details.empty() ? L"" : L"\n") + warnings[i];
    }
    if (warnings.size() > kShownWarnings) {
        details += L"\n" + Formatted(IDS_CX_MORE, static_cast<int>(warnings.size() - kShownWarnings));
    }
    ShowDetailsDialog(hwnd_, title, LoadStr(IDS_CX_DONE), content, details, !warnings.empty());
}

bool MainWindow::CloseConfigSetDialogs() {
    if (highlightDialog_.IsOpen() && !highlightDialog_.CloseForConfigSets()) {
        return false;
    }
    if (favoritesDialog_.IsOpen() && !favoritesDialog_.CloseForConfigSets()) {
        return false;
    }
    return true;
}

void MainWindow::ReloadConfiguration() {
    ConfigStore& store = ActiveConfigStore();
    SyncConfigGeneration();
    pendingConfigAreas_ = 0;
    pendingConfigNotice_ = false;
    ReloadConfigAreas(kConfigAll);
    UpdateConfigWatcher();
    filterLibrary_.history.SetCapacity(FilterHistoryCapacity());
    filterLibrary_.history.SetEntries(store.LoadFilterHistory());
    highlightHistory_.history.SetEntries(store.LoadHighlightHistory());
    recentFiles_.Assign(store.LoadRecentFiles());
    if (FileTab* tab = ActiveTab()) {
        tab->RefreshFilterList();
    }
}

void MainWindow::ReloadConfigAreas(unsigned areas) {
    ConfigStore& store = ActiveConfigStore();
    if (areas & kConfigOptions) {
        const SettingsValues before = CurrentSettingsValues();
        const SettingsValues values = store.LoadOptions();
        SetCurrentSettings(values);
        OnSettingsApplied(before, values);
    }
    if (areas & kConfigSets) {
        std::vector<ConfigSet> sets = store.LoadConfigSets();
        DeduplicateEntryIds(sets, NewFilterGroupId);
        const bool same = sets.size() == configSets_.size() &&
                          std::equal(sets.begin(), sets.end(), configSets_.begin(),
                                     [](const ConfigSet& a, const ConfigSet& b) {
                                         return a.id == b.id && a.SameContent(b);
                                     });
        if (!same) {
            CommitConfigSets(sets, /*save=*/false);
        }
    }
    if (areas & kConfigFastOpen) {
        fastOpenGroups_ = store.LoadFastOpenGroups();
        LogFastOpenGroups(L"loaded");
    }
}

// [15] Phase 3: Tools > Reload Configuration.
void MainWindow::ReloadConfigurationByHand() {
    if (!CloseConfigSetDialogs()) {
        return;
    }
    ConfigStore& store = ActiveConfigStore();
    const ConfigStoreInfo info = store.Info();
    const ExternalChange change = store.CheckExternalChange();
    if (info.file && !change.error.empty()) {
        // Die Datei ist gerade nicht lesbar - der bisherige Stand bleibt.
        shownConfigErrorGeneration_ = change.errorGeneration;
        AVTAIL_LOG_WRN(L"Reload Configuration: file not readable - previous state kept");
        ShowChoiceDialog(hwnd_, LoadStr(IDS_TOAST_CF_NOT_TAKEN), FormatStr(IDS_CX_READ_FAILED, info.configPath),
                         change.error + L"\n\n" + LoadStr(IDS_CF_PREVIOUS_KEPT), {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK,
                         IDOK, /*warning=*/true);
        return;
    }
    AVTAIL_LOG_INF(L"Reload Configuration from " + (info.file ? log::Quote(info.configPath) : std::wstring(L"the registry")));
    ReloadConfiguration();
    ShowToast(LoadStr(IDS_TOAST_CF_RELOADED), {info.file ? info.configPath : LoadStr(IDS_CF_TIP_REGISTRY)});
}

unsigned MainWindow::BlockedConfigAreas() const {
    unsigned areas = configBusy_;
    if (highlightDialog_.IsOpen() || favoritesDialog_.IsOpen()) {
        areas |= kConfigSets;
    }
    return areas;
}

void MainWindow::SyncConfigGeneration() {
    const ExternalChange change = ActiveConfigStore().CheckExternalChange();
    appliedConfigGeneration_ = change.generation;
    shownConfigErrorGeneration_ = change.errorGeneration;
}

void MainWindow::UpdateConfigWatcher() {
    const ConfigStoreInfo info = ActiveConfigStore().Info();
    if (!info.file || !CurrentSettings().configAutoReload || !hwnd_) {
        KillTimer(hwnd_, kConfigReloadTimerId);
        configReloadTimerArmed_ = false;
        configWatcher_.Stop();
        return;
    }
    const std::size_t slash = info.configPath.find_last_of(L"\\/");
    const std::wstring folder = slash == std::wstring::npos ? std::wstring(L".") : info.configPath.substr(0, slash);
    configWatcher_.Start(hwnd_, kConfigFolderChangedMessage, folder);
}

void MainWindow::CheckConfigReload() {
    ConfigStore& store = ActiveConfigStore();
    const ConfigStoreInfo info = store.Info();
    if (!info.file || !CurrentSettings().configAutoReload) {
        return;
    }
    const ExternalChange change = store.CheckExternalChange();
    if (change.errorGeneration != shownConfigErrorGeneration_) {
        shownConfigErrorGeneration_ = change.errorGeneration;
        if (!change.error.empty()) {
            ShowToast(LoadStr(IDS_TOAST_CF_NOT_TAKEN), {info.configPath, change.error, LoadStr(IDS_CF_PREVIOUS_KEPT)});
        }
    }
    if (change.generation != appliedConfigGeneration_) {
        appliedConfigGeneration_ = change.generation;
        pendingConfigAreas_ = kConfigAll;
        pendingConfigNotice_ = true;
        AVTAIL_LOG_INF(L"Configuration file changed elsewhere - taking it over");
    }
    ApplyPendingConfigReload();
}

void MainWindow::ApplyPendingConfigReload() {
    if (pendingConfigAreas_ == 0) {
        return;
    }
    const unsigned now = pendingConfigAreas_ & ~BlockedConfigAreas();
    if (now != 0) {
        pendingConfigAreas_ &= ~now;
        ReloadConfigAreas(now);
        AVTAIL_LOG_INF(L"Configuration taken over (areas " + std::to_wstring(now) + L")" +
                       (pendingConfigAreas_ ? L", deferred while a dialog is open: " + std::to_wstring(pendingConfigAreas_)
                                            : std::wstring()));
    }
    if (pendingConfigNotice_) {
        pendingConfigNotice_ = false;
        if (CurrentSettings().configReloadToast) {
            std::vector<std::wstring> lines = {ActiveConfigStore().Info().configPath, LoadStr(IDS_CF_UPDATED_ELSEWHERE)};
            if (pendingConfigAreas_ != 0) {
                lines.push_back(LoadStr(IDS_CF_UPDATE_DEFERRED));
            }
            ShowToast(LoadStr(IDS_TOAST_CF_UPDATED), lines);
        }
    }
}

void MainWindow::ConfigurationFromFile() {
    const ConfigStoreInfo info = ActiveConfigStore().Info();
    const std::wstring title = LoadStr(IDS_CF_DIALOG_TITLE);
    bool remember = false;
    const std::optional<std::wstring> chosen = ShowConfigFileDialog(
        hwnd_, info.file ? info.configPath : ExeFolderConfigPath(), IsImplicitConfigPath, remember);
    if (!chosen) {
        return;
    }
    const std::wstring path = AbsolutePath(*chosen, startDirectory_);
    if (info.file && CompareStringOrdinal(path.c_str(), -1, info.configPath.c_str(), -1, TRUE) == CSTR_EQUAL) {
        // Dieselbe Datei: nur ggf. merken.
        if (remember) {
            WriteConfigFilePointer(path);
            AVTAIL_LOG_INF(L"Configuration file remembered: " + log::Quote(path));
        }
        return;
    }
    if (!CloseConfigSetDialogs()) {
        return;
    }
    const DWORD attributes = GetFileAttributesW(path.c_str());
    const bool exists = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
    if (exists && OfferExport(hwnd_, ActiveConfigStore(), title, FormatStr(IDS_CF_SWITCH_TO_FILE, path),
                              LoadStr(IDS_CF_SWITCH_CONTENT), IDS_CF_CONTINUE) == ExportOffer::Cancelled) {
        AVTAIL_LOG_INF(L"Switch to configuration file " + log::Quote(path) + L" cancelled");
        return;
    }
    // Eine neue Datei entsteht aus dem aktuellen Stand - samt Verlaeufen
    // und Recent-Liste fuer die State-Datei.
    ConfigStore& previous = ActiveConfigStore();
    FileInitialContent initial{CurrentSettingsValues(), configSets_, previous.LoadFastOpenGroups()};
    const std::vector<std::wstring> recent = previous.LoadRecentFiles();
    const std::vector<FilterGroup> filterHistory = previous.LoadFilterHistory();
    const std::vector<FilterGroup> highlightHistory = previous.LoadHighlightHistory();
    const DialogSearchState dialogState = previous.LoadDialogSearchState();
    FileOpenResult result;
    std::unique_ptr<ConfigStore> store = OpenFileConfigStore(path, /*create=*/true, &initial, result);
    if (!store) {
        ShowChoiceDialog(hwnd_, title, LoadStr(IDS_CF_LOAD_FAILED), result.error + L"\n\n" + LoadStr(IDS_CF_KEPT),
                         {{IDOK, LoadStr(IDS_HL_OK)}}, IDOK, IDOK, true);
        return;
    }
    if (result.created) {
        store->SaveRecentFiles(recent);
        store->SaveFilterHistory(filterHistory);
        store->SaveHighlightHistory(highlightHistory);
        store->SaveDialogSearchState(dialogState);
    }
    SetActiveConfigStore(std::move(store), ConfigSource::Menu);
    if (remember) {
        WriteConfigFilePointer(path);
    }
    AVTAIL_LOG_INF(L"Configuration switched to file " + log::Quote(path) + (result.created ? L" (created)" : L"") +
                   (remember ? L", remembered" : L", this session only"));
    ReloadConfiguration();
    std::vector<std::wstring> lines = {path};
    if (result.created) {
        lines.push_back(LoadStr(IDS_CF_NEW_FROM_CURRENT));
    }
    if (result.readOnly) {
        lines.push_back(LoadStr(IDS_CF_READ_ONLY_NOTE));
    }
    if (result.warnings > 0) {
        lines.push_back(FormatStr(IDS_CF_WARNING_COUNT, std::to_wstring(result.warnings)));
    }
    ShowToast(LoadStr(IDS_TOAST_CF_SWITCHED), lines);
}

void MainWindow::ConfigurationFromRegistry() {
    const ConfigStoreInfo info = ActiveConfigStore().Info();
    if (!info.file) {
        return;  // schon auf der Registry.
    }
    std::wstring content = LoadStr(IDS_CF_SWITCH_CONTENT);
    if (IsImplicitConfigPath(info.configPath)) {
        content += L"\n\n" + FormatStr(IDS_CF_IMPLICIT_NOTE, info.configPath);
    }
    if (!CloseConfigSetDialogs()) {
        return;
    }
    if (OfferExport(hwnd_, ActiveConfigStore(), LoadStr(IDS_CF_DIALOG_TITLE), LoadStr(IDS_CF_SWITCH_TO_REGISTRY),
                    content, IDS_CF_CONTINUE) == ExportOffer::Cancelled) {
        AVTAIL_LOG_INF(L"Switch to the registry cancelled");
        return;
    }
    SetActiveConfigStore(CreateRegistryConfigStore(), ConfigSource::Registry);
    ClearConfigFilePointer();
    AVTAIL_LOG_INF(L"Configuration switched to the registry (pointer removed)");
    ReloadConfiguration();
    ShowToast(LoadStr(IDS_TOAST_CF_SWITCHED), {LoadStr(IDS_CF_REGISTRY)});
}

}  // namespace avtail
