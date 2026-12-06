#pragma once

#include <windows.h>

#include <commctrl.h>
#include <shellapi.h>

#include <array>
#include <cstdint>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ConfigFileWatcher.h"
#include "ConfigSet.h"
#include "FileTab.h"
#include "FilterExportDialog.h"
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
#include "TabView.h"
#include "Toast.h"

namespace avtail {

// Das Hauptfenster ([12] GUI (in Phasen).md, Phase 1; docs/Decisions.md
// #24): Titelzeile, Hauptmenue, Symbolleiste (Phase 4), Tab-Leiste und je
// geoeffneter Datei ein FileTab.
//
// Die Tab-Leiste ist seit Phase 5 eine eigene Reiterleiste (TabStrip, #28) -
// oben, unten, links oder rechts. Die Inhalte der Tabs (FileTab-Container,
// Kinder des Hauptfensters) liegen auf der restlichen Flaeche, nur der aktive
// ist sichtbar.
//
// [17] (docs/Decisions.md #48): Tab-Leiste und Tabs bilden eine Ansicht
// (TabView). Es gibt eine oder - nebeneinander, mit Trenner - zwei; genau
// eine ist fokussiert und Ziel von Symbolleiste, Menue und Tastenkuerzeln.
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
    // [17] `view`: 0 = die fokussierte Ansicht, 1/2 = erste/zweite (die
    // zweite wird bei Bedarf eingeblendet); Duplikate zaehlen nur dort.
    bool OpenFile(const std::wstring& path, bool followTail, bool askIfOpen = true, int view = 0);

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
    void CreateViews();
    void LayoutChildren();
    void SetTabPosition(TabStrip::Position position);

    // --- [17] Ansichten -------------------------------------------------
    // Index (0/1) einer Ansicht; nach dem Ausblenden der ersten ist die
    // verbleibende wieder Index 0.
    int ViewIndex(const TabView& view) const;
    TabView& View(int index) const { return *views_[static_cast<std::size_t>(index)]; }
    TabView& FocusedView() const { return View(focused_); }
    // Alle Tabs beider Ansichten.
    std::vector<FileTab*> AllTabs() const;
    // Ansicht und Index eines Tabs (false: unbekannt, z.B. geschlossen).
    bool LocateTab(const FileTab* tab, int& view, int& index) const;
    // Ansicht, zu der das Fenster gehoert (-1: keine).
    int ViewOwning(HWND window) const;
    // Ansicht unter einem Punkt (Client-Koordinaten des Hauptfensters).
    int ViewAt(POINT client) const;
    // Zielansicht 0/1/2 (0 = fokussiert) -> Index; blendet ggf. ein.
    int ResolveTargetView(int view);
    void SetFocusedView(int index, bool moveKeyboardFocus);
    // Tastaturfokus in die Ansicht: aktiver Tab, sonst Platzhalter.
    void FocusViewContent(int index);
    void UpdateViewDecorations();
    void ShowSecondView();
    // Nur eine leere Ansicht; false = nicht ausgeblendet.
    bool HideView(int index);
    // Leere Ansicht automatisch ausblenden (Konfigurationsoption).
    void MaybeAutoHideView(int index);
    void CloseAllAndHideView(int index);
    void MoveAllAndHideView(int index);
    // Verschiebt den Tab in die andere Ansicht (`slot` -1: ans Ende).
    void MoveTabToView(int from, int index, int to, int slot, bool autoHide = true);
    // Neuer, eigenstaendiger Tab derselben Datei in der Ansicht `to`.
    void DuplicateTabToView(int from, int index, int to, int slot);
    // Drag & Drop eines Reiters aus der Ansicht `from` ausserhalb ihrer Leiste.
    bool OnTabDragOutside(int from, int index, POINT screen, bool copy, bool drop);
    void ClearDropMarks();
    // Kontextmenue der freien Leistenflaeche und der leeren Ansicht.
    void ShowViewAreaMenu(int view, POINT screen);
    void ExecuteViewCommand(int id, int view);
    void PaintViewFrames(HDC dc);
    bool IsOverViewSplitter(POINT client) const;
    // Erzeugt, oeffnet und aktiviert einen Tab in der Ansicht `view`.
    FileTab* CreateTab(const std::wstring& path, bool followTail, int view, int slot, const wchar_t* note);

    void OnCommand(int id);
    void ExecuteCloseCommand(int view, int id, int index);
    // `screen`: Klickposition in Bildschirmkoordinaten.
    void ShowTabContextMenu(int view, int index, POINT screen);
    // [12] GUI, Phase 7: Kontextmenue der Haupt-/Trefferansicht und die
    // Befehle des Edit-Menues fuer eine Ansicht.
    void ShowViewContextMenu(FileTab& tab, FileTab::View view, POINT screen);
    void ExecuteEditCommand(int id, FileTab& tab, FileTab::View view);
    // [22] Suchdialog fuer die Ansicht `view` des Tabs; `origin` ueberschreibt
    // den zuletzt gewaehlten Ausgangspunkt (F3/Shift+F3 ohne vorherige Suche).
    void ShowFindDialog(FileTab& tab, FileTab::View view, std::optional<FindOrigin> origin = std::nullopt);
    void OnInitMenuPopup(HMENU menu);
    // [23] Help -> Cheat Sheets aus den Hilfeinhalten fuellen.
    void UpdateCheatSheetMenu(HMENU menu);
    void ShowOpenDialog();
    // Aus dem Explorer auf das Hauptfenster gezogene Dateien (WM_DROPFILES):
    // jede wie aus dem Oeffnen-Dialog oeffnen; Ordner werden uebergangen
    // (docs/Decisions.md #39).
    void OnDropFiles(HDROP drop);
    void RebuildRecentFilesMenu(HMENU fileMenu);
    void AddToRecentFiles(const std::wstring& path);

    void ActivateTab(int view, int index);
    void CloseTab(int view, int index);
    // Schliesst alle Tabs in [first, last) ausser `keep` (-1 = keinen
    // ausnehmen); der aktive Tab wird danach wie bei CloseTab() bestimmt.
    // `autoHide`: eine leer gewordene Ansicht ggf. ausblenden.
    void CloseTabs(int view, int first, int last, int keep, bool autoHide = true);
    void RenumberViews();
    void UpdateTabLabel(int view, int index);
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
    // [22] Der zuletzt gesuchte Ausdruck (Vorbelegung, wenn die Ansicht noch
    // keinen eigenen hat).
    std::optional<FilterEntry> lastFindEntry_;
    // [18] Speichern-Dialog des Textexports: letzte Wahl dieser Sitzung.
    FilterExportMemory filterExportMemory_;
    // [18] Phase 2: Dialog "Start Spooling..." - eigene Wahl, Append als Vorgabe.
    FilterExportMemory spoolMemory_ = [] {
        FilterExportMemory memory;
        memory.append = true;
        return memory;
    }();
    MainToolbar toolbar_;
    Toast toast_;

    // [17] Die Ansichten: [0] immer da, [1] nur bei secondVisible_ sichtbar.
    std::array<std::unique_ptr<TabView>, 2> views_;
    bool secondVisible_ = false;
    int focused_ = 0;
    // Trenner zwischen den Ansichten: Anteil der ersten an der Breite (ohne
    // Trenner), Flaechen der Ansichten (mit Rahmen) und des Trenners.
    double viewSplitRatio_ = 0.5;
    bool viewSplitDragging_ = false;
    std::array<RECT, 2> viewRects_{};
    RECT viewSplitter_{};
    int viewSplitArea_ = 0;  // Breite ohne Trenner beim letzten Layout.
    int viewSplitLeft_ = 0;  // linke Kante der Flaeche beider Ansichten.
    // Luecke zwischen den Haelften der gemeinsamen senkrechten Reiterleiste
    // (Reiter links/rechts) - dort steht ein sichtbarer Trenner.
    RECT sharedStripGap_{};
    // Ansicht, auf die ein gezogener Reiter gerade fallen wuerde (-1 = keine):
    // ihr Rahmen wird hervorgehoben.
    int dropTargetView_ = -1;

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
    // [18] "Save Filter Results...": Dialog, Export im Hintergrund, Ergebnis.
    void SaveFilterResults(FileTab& tab);
    // [18] Phase 2: Ctrl+Shift+S - Spool starten bzw. beenden.
    void ToggleSpool(FileTab& tab);
    void StartSpool(FileTab& tab);
    void OnSpoolStopped(FileTab& tab, const FilterSpoolStatus& status);
    // Menuetext "Start Spooling..." bzw. "Stop Spooling (name)".
    std::wstring SpoolMenuText(const FileTab* tab) const;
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
