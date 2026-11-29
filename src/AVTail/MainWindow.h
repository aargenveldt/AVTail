#pragma once

#include <windows.h>

#include <commctrl.h>
#include <shellapi.h>

#include <cstdint>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ConfigFileWatcher.h"
#include "ConfigSet.h"
#include "FileTab.h"
#include "FilterLibrary.h"
#include "FastOpen.h"
#include "FavoritesDialog.h"
#include "FileCollector.h"
#include "HighlightRuleList.h"
#include "HighlightRulesDialog.h"
#include "Highlighting.h"
#include "MainToolbar.h"
#include "RecentFileList.h"
#include "TabStrip.h"
#include "Toast.h"

namespace avtail {

// Das Hauptfenster ([12] GUI (in Phasen).md, Phase 1; docs/Decisions.md
// #24): Titelzeile, Hauptmenue, Symbolleiste (Phase 4), Tab-Leiste und je
// geoeffneter Datei ein FileTab.
//
// Die Tab-Leiste ist seit Phase 5 eine eigene Reiterleiste (TabStrip, #28) -
// oben, unten, links oder rechts. Die Inhalte der Tabs (FileTab-Container,
// Kinder des Hauptfensters) liegen auf der restlichen Flaeche, nur der aktive
// ist sichtbar. tabs_ und die Reiter der Leiste haben dieselbe Reihenfolge.
//
// Alle Methoden nur auf dem UI-Thread aufrufen.
class MainWindow {
public:
    MainWindow();
    ~MainWindow();

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool Create(HINSTANCE instance, int showCommand);
    // [15] --import-config: oeffnet den Import-Dialog, sobald die
    // Nachrichtenschleife laeuft (relativ zum Startverzeichnis).
    void ScheduleConfigImport(const std::wstring& path);
    HWND Handle() const { return hwnd_; }

    // Oeffnet `path` in einem neuen Tab am Ende und aktiviert ihn. Ist die
    // Datei schon in einem Tab offen, wird zuerst gefragt, ob eine weitere
    // Ansicht geoeffnet werden soll - "Nein" aktiviert den vorhandenen Tab.
    // Meldet einen Fehler selbst (MessageBox) und liefert dann false.
    // `askIfOpen` = false: ohne Rueckfrage eine weitere Ansicht.
    bool OpenFile(const std::wstring& path, bool followTail, bool askIfOpen = true);

    // [13]: oeffnet Pfade, Muster (Wildcards) und Fast-Open-Eintraege in
    // der gegebenen Reihenfolge - jede Datei hoechstens einmal. Muster ohne
    // Treffer meldet ein Toast, mehr als "ConfirmThreshold" Dateien eine
    // Rueckfrage; bereits geoeffnete Treffer siehe LoadOpenSettings().
    void OpenFiles(const std::vector<OpenSpec>& specs, bool followTail);

    // Kurzer Hinweis unten rechts ([13], Toast.h).
    void ShowToast(const std::wstring& title, const std::vector<std::wstring>& lines);

    // Bezug relativer Angaben (Startverzeichnis des Programms; [13]).
    void SetStartDirectory(const std::wstring& directory) { startDirectory_ = directory; }
    // [13] "--fast-open": haengt die OpenSpecs der Gruppe `name` an (ohne
    // Gross-/Kleinschreibung). Unbekannte und deaktivierte Gruppen sowie
    // fehlerhafte Eintraege nur als Warnung ins Log; false = nichts angehaengt.
    bool AppendFastOpenSpecs(const std::wstring& name, std::vector<OpenSpec>& specs);

    // Der Tab, auf den sich Tastatur-/Menuebefehle beziehen - nullptr, wenn
    // keine Datei geoeffnet ist.
    FileTab* ActiveTab() const;

    // Fuer den Nachrichtenloop: Tastenkuerzel (Accelerator-Tabelle) und
    // Tasten, die unabhaengig vom fokussierten Kind-Fenster gelten (F5..F9).
    // true = verbraucht.
    bool PreTranslateMessage(MSG& msg);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateUiFonts();
    void CreateTabStrip();
    void LayoutChildren();
    RECT TabContentRect() const;
    void SetTabPosition(TabStrip::Position position);
    // Drag & Drop (Phase 5): die Leiste hat Reiter `from` nach `to` gezogen.
    void MoveTab(int from, int to);

    void OnCommand(int id);
    void ExecuteCloseCommand(int id, int index);
    // `screen`: Klickposition in Bildschirmkoordinaten.
    void ShowTabContextMenu(int index, POINT screen);
    // [12] GUI, Phase 7: Kontextmenue der Haupt-/Trefferansicht und die
    // Befehle des Edit-Menues fuer eine Ansicht.
    void ShowViewContextMenu(FileTab& tab, FileTab::View view, POINT screen);
    void ExecuteEditCommand(int id, FileTab& tab, FileTab::View view);
    void OnInitMenuPopup(HMENU menu);
    void ShowOpenDialog();
    // Aus dem Explorer auf das Hauptfenster gezogene Dateien (WM_DROPFILES):
    // jede wie aus dem Oeffnen-Dialog oeffnen; Ordner werden uebergangen
    // (docs/Decisions.md #39).
    void OnDropFiles(HDROP drop);
    void RebuildRecentFilesMenu(HMENU fileMenu);
    void AddToRecentFiles(const std::wstring& path);

    void ActivateTab(int index);
    void CloseTab(int index);
    // Schliesst alle Tabs in [first, last) ausser `keep` (-1 = keinen
    // ausnehmen); der aktive Tab wird danach wie bei CloseTab() bestimmt.
    void CloseTabs(int first, int last, int keep);
    int FindTab(const std::wstring& path) const;
    void RenumberViews();
    void UpdateTabLabel(int index);
    std::wstring TabTooltip(const FileTab& tab) const;
    void UpdateWindowTitle();
    void UpdateToolbar();
    // `fromToolbar`: danach geht der Fokus an die Ansicht zurueck (bei
    // Menue und Tastenkuerzel bleibt er, wo er ist).
    void OnToolbarEvent(const MainToolbar::Event& event, bool fromToolbar = true);
    // Gegenstuecke der Symbolleiste im Hauptmenue.
    void FireDisplayCommand(MainToolbar::Event::Kind kind);
    void ChooseTabFont(FileTab& tab);
    void ChooseCodePage(FileTab& tab);
    void UpdateEncodingMenu(HMENU menu);
    void UpdateFontMenu(HMENU menu);
    void UpdateFontSizeMenu(HMENU menu);
    void ApplyFont(FileTab& tab, const std::wstring& face, int pointSize, int spacing);
    void OnTabChanged(FileTab& tab);

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    bool commandFromAccelerator_ = false;  // waehrend OnCommand().
    HFONT uiFont_ = nullptr;
    // Eingabezeile der Filteransicht: Monospace wie die Textansichten, in der
    // Groesse der Bedienelemente ([12] Phase 9).
    HFONT filterInputFont_ = nullptr;
    // Verlauf und Favoriten der Filter-Eingabe, fuer alle Tabs (Phase 9).
    FilterLibrary filterLibrary_;
    HFONT uiBoldFont_ = nullptr;  // aktiver Reiter.
    HACCEL accelerators_ = nullptr;
    // Letzte Eingabe im "Goto Line"-Dialog ([12] Phase 7).
    GotoLineMemory gotoMemory_;
    MainToolbar toolbar_;
    TabStrip tabStrip_;
    Toast toast_;

    std::vector<std::unique_ptr<FileTab>> tabs_;
    int activeIndex_ = -1;

    // "Open Recent Files": die gespeicherte Liste und - beim letzten
    // Aufklappen des File-Menues ermittelt - die davon angezeigten (noch
    // existierenden) Eintraege; ID_FILE_RECENT_FIRST + i waehlt
    // recentShown_[i].
    RecentFileList recentFiles_;
    std::vector<std::wstring> recentShown_;

    // Fast Open ([13]): die Gruppen (beim Start und bei jedem Aufklappen des
    // File-Menues frisch aus der Registry), das Untermenue "Fast Open" (nur
    // eingehaengt, solange eine Gruppe aktiv ist) mit den Ids in
    // Menuereihenfolge (ID_FILE_FAST_OPEN_FIRST + i) und sein Tooltip.
    std::vector<FastOpenGroup> fastOpenGroups_;
    HMENU fastOpenMenu_ = nullptr;
    bool fastOpenMenuAttached_ = false;
    std::vector<std::wstring> fastOpenMenuIds_;
    HWND menuTip_ = nullptr;
    std::wstring menuTipText_;
    std::wstring startDirectory_;
    void RebuildFastOpenMenu(HMENU fileMenu);
    void OnMenuSelect(HMENU menu, UINT item, UINT flags);
    // menuTipText_ neben dem Eintrag an `position` von `menu`.
    void ShowMenuTip(HMENU menu, UINT position);
    void HideMenuTip();
    // Aus dem Menue: die Gruppe mit der Id `id` oeffnen.
    void OpenFastOpenGroup(const std::wstring& id);
    // Loggt die uebergangenen Eintraege einer Gruppe.
    void LogFastOpenSkipped(const FastOpenGroup& group, const FastOpenResolution& resolution);
    // INF: Zahl der Gruppen; DBG: jede Gruppe mit ihren Eintraegen.
    void LogFastOpenGroups(const wchar_t* what) const;
    // Help -> Write Diagnostic State to Log ([08]).
    void WriteDiagnosticState();
    // File -> Fast Open Groups...
    void ShowFastOpenDialog();

    // Konfigurationssaetze ([12] Phase 13; docs/Decisions.md #42): in
    // Listenreihenfolge, [default] zuerst. Jeder Tab hat seinen Satz
    // (FileTab::ConfigSetId()); ohne Tab gilt [default].
    std::vector<ConfigSet> configSets_;
    // Der Satz zu `id` - [default], wenn es ihn nicht (mehr) gibt.
    ConfigSet& ConfigSetById(const std::wstring& id);
    // Satz des aktiven Tabs, ohne Tab [default].
    std::wstring ActiveConfigSetId() const;
    // Weist `tab` den Satz `id` zu (Regeln; ist er aktiv, folgen Dialoge und
    // Favoriten).
    void SetTabConfigSet(FileTab& tab, const std::wstring& id);
    // Nach einem Wechsel des aktiven Tabs bzw. seines Satzes: offene
    // Highlighting-/Favoriten-Dialoge fragen nach ihren Aenderungen am
    // bisherigen Satz und zeigen dann den neuen ([12] Phase 10A/11), die
    // Favoriten der Filteransicht wechseln.
    void SyncActiveConfigSet();
    // Standards der Anzeige des Satzes von `tab` (bzw. des Programms):
    // Schrift, Groesse, Auszeichnung, Farben und Kodierung - beim Oeffnen,
    // beim Wechsel des Satzes (Zeilenabstand bleibt) und beim Reset
    // (Zeilenabstand 0; Rueckfrage zu Phase 13).
    void ApplyDisplayDefaults(FileTab& tab, int spacing);
    void ApplyDisplayDefaults(FileTab& tab, int spacing, const DisplayDefaults& display);
    std::wstring activeConfigSet_ = kDefaultConfigSetId;
    // View -> Configuration Set: die Ids in Menuereihenfolge
    // (ID_VIEW_CONFIG_SET_FIRST + i).
    std::vector<std::wstring> configSetMenuIds_;
    void RebuildConfigSetMenu(HMENU menu);
    // View -> Configuration Sets..., Strg+Umschalt+K, letzter Eintrag der
    // Satz-Auswahl in der Symbolleiste.
    void ShowConfigSetsDialog();
    // `save` false: nur anzeigen (der Stand kommt schon aus dem Speicher).
    void CommitConfigSets(const std::vector<ConfigSet>& sets, bool save = true);
    // [15] Tools > Export/Import Configuration. `path` leer: Datei-Dialog.
    void ExportConfiguration();
    void ImportConfiguration(std::wstring path);
    // [15] Phase 2: Tools > Configuration from File... / from Registry.
    void ConfigurationFromFile();
    void ConfigurationFromRegistry();
    // Offene Dialoge auf den Konfigurationssaetzen schliessen (fragen nach
    // ihren Aenderungen); false = der Benutzer hat abgebrochen.
    bool CloseConfigSetDialogs();
    // Laedt alles aus dem aktiven Speicher und wendet es an wie "Apply" im
    // Konfigurationsdialog - ohne zurueckzuschreiben.
    void ReloadConfiguration();

    // [15] Phase 3: Neuladen von Hand und automatisch (Datei-Modus).
    // Bereiche der Konfiguration, die ein offener Dialog bearbeitet.
    enum ConfigArea : unsigned {
        kConfigOptions = 1,
        kConfigSets = 2,
        kConfigFastOpen = 4,
        kConfigAll = 7,
    };
    // Waehrend ein modaler Dialog bzw. Ablauf Bereiche bearbeitet, werden sie
    // nicht von aussen neu geladen; beim Ende folgen die aufgeschobenen.
    class ConfigBusy {
    public:
        ConfigBusy(MainWindow& window, unsigned areas) : window_(window), previous_(window.configBusy_) {
            window_.configBusy_ |= areas;
        }
        ~ConfigBusy() {
            window_.configBusy_ = previous_;
            window_.ApplyPendingConfigReload();
        }
        ConfigBusy(const ConfigBusy&) = delete;
        ConfigBusy& operator=(const ConfigBusy&) = delete;

    private:
        MainWindow& window_;
        unsigned previous_;
    };
    void ReloadConfigurationByHand();
    void ReloadConfigAreas(unsigned areas);
    unsigned BlockedConfigAreas() const;
    // Prueft die Datei (nach dem Entprellen, beim Aktivieren) und laedt neu.
    void CheckConfigReload();
    void ApplyPendingConfigReload();
    // Ueberwachung des Verzeichnisses: an im Datei-Modus mit AutoReload.
    void UpdateConfigWatcher();
    // Der aktuelle Stand des Speichers gilt als angewendet.
    void SyncConfigGeneration();
    ConfigFileWatcher configWatcher_;
    unsigned configBusy_ = 0;
    unsigned pendingConfigAreas_ = 0;
    bool pendingConfigNotice_ = false;
    bool configReloadTimerArmed_ = false;
    std::uint64_t appliedConfigGeneration_ = 0;
    std::uint64_t shownConfigErrorGeneration_ = 0;
    std::wstring pendingImport_;  // --import-config, nach dem Start.
    // [14] Tools > Options und das Uebernehmen geaenderter Einstellungen.
    void ShowOptionsDialog();
    void OnSettingsApplied(const SettingsValues& before, const SettingsValues& after);
    void RefreshAppearance();
    void ApplyLoggingChange(std::optional<bool> enabled);
    void RestartLogging();
    void ApplyListCapacities();
    void ApplyTabPosition(TabStrip::Position position);

    // Text-Highlighting ([10]): die uebersetzten Regeln je Satz, von allen
    // Tabs des Satzes gemeinsam genutzt (nur auf dem UI-Thread, siehe
    // FileTab::Open()).
    std::map<std::wstring, std::shared_ptr<CompiledHighlightRules>> compiledRules_;
    std::shared_ptr<CompiledHighlightRules> CompiledRulesFor(const std::wstring& setId);
    // Uebersetzt `rules` fuer den Satz `setId` und gibt sie an dessen Tabs
    // (auch die Live-Vorschau der Dialoge).
    void ApplyHighlightRules(const std::wstring& setId, const std::vector<HighlightRule>& rules);
    // Die Regeln, aus denen compiledRules_ uebersetzt ist.
    std::map<std::wstring, std::vector<HighlightRule>> compiledSource_;
    // Regeln aller vorhandenen Saetze nach dem Stand in `sets` (mit
    // aufgeloesten Referenzen) - nur, wo sie sich geaendert haben. Vorschau
    // der Dialoge und Rueckkehr zum gespeicherten Stand (Phase 14: eine
    // Aenderung wirkt auch in den Saetzen, die den Eintrag referenzieren).
    void ApplyRulesOf(const std::vector<ConfigSet>& sets);
    // View -> Highlighting Rules..., Strg+H, Symbolleiste (Phase 10) - fuer
    // den Satz des aktiven Tabs.
    void ShowHighlightDialog();
    HighlightRulesDialog highlightDialog_;
    std::wstring highlightDialogSet_;  // Satz, den der Dialog bearbeitet.
    // Verlauf der Suchtexte/-ausdruecke des Dialogs (ohne Favoriten).
    FilterLibrary highlightHistory_;

    // Favoriten-Dialog ([12] Phase 11): View -> Filter Favorites...,
    // Strg+Umschalt+D, Favorites... der Filteransicht - auch ohne offene
    // Datei; fuer den Satz des aktiven Tabs. OK/Apply schreiben dessen
    // Favoriten und die Registry. filterLibrary_.favorites sind immer die
    // des aktiven Satzes (nur der aktive Tab zeigt seine Filteransicht).
    void ShowFavoritesDialog();
    FavoritesDialog favoritesDialog_;
    std::wstring favoritesDialogSet_;  // Satz, den der Dialog bearbeitet.
    // Fuer die Eingabe des Dialogs: der Verlauf der Filter-Eingabe, ohne
    // Favoriten (Rueckfrage zu Phase 11).
    FilterLibrary favoritesHistory_;
};

}  // namespace avtail
