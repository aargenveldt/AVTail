#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>

#include "ActivityMeter.h"
#include "ConfigSet.h"
#include "EncodingChoice.h"
#include "FileViewManager.h"
#include "FilterExport.h"
#include "FilterGroupDialog.h"
#include "FilterInputModel.h"
#include "FilterResultView.h"
#include "FilterSpool.h"
#include "FindText.h"
#include "FollowBanner.h"
#include "GotoLineDialog.h"
#include "Highlighting.h"
#include "LineFilterEngine.h"
#include "TextViewControl.h"

namespace avtail {

class FilterColumnHeader;
class FilterViewSource;
class FindActivity;
class FilterPanel;
struct FilterLibrary;

// Anzeigename eines Filter-Teilzustands (Diagnose-Ausgaben, Titelzeile).
const wchar_t* FilterPhaseName(FilterPhaseState state);

// Was der Tab-Reiter rechts neben dem Namen zeigt ([12] "Anzeige in Tabs").
struct TabIndicators {
    // Symbol fuer eine laufende Filteroperation.
    enum class Filter {
        None,
        Tail,                  // nur T laeuft: Dreieck nach unten.
        CurrentFileWithTail,   // CF laeuft, T ebenfalls: Dreieck mit Querstrich, gruen.
        CurrentFileOnly,       // CF laeuft, T nicht: Dreieck mit Querstrich, magenta.
    };
    Filter filter = Filter::None;
    // ActivityMeter::LitBars(): ActivityMeter::kIdle (grau) oder 0..5.
    int litBars = -1;
    // Der Tab folgt nicht ([14]: Pause-Markierung im Reiter, abschaltbar).
    bool paused = false;
    // [18] Ein Spool laeuft (roter Punkt am Reiter).
    bool spool = false;

    bool operator==(const TabIndicators& other) const {
        return filter == other.filter && litBars == other.litBars && paused == other.paused && spool == other.spool;
    }
    bool operator!=(const TabIndicators& other) const { return !(*this == other); }
};

// Alles, was zur Anzeige EINER Datei gehoert ([12] GUI (in Phasen).md,
// Phase 1 "Anzeige in Tabs"; docs/Decisions.md #24): FileViewManager,
// Zeilen-Filterung (LineFilterEngine + eigener Filtersatz), Hauptansicht,
// Trefferansicht und der verschiebbare Trenner zwischen beiden.
//
// Bis Phase 1 lag all das als globale Variablen in main.cpp (genau eine
// Datei pro Prozess). Ein FileTab besitzt dafuer ein eigenes Container-
// Fenster (Kind des Hauptfensters), das
// - die beiden Ansichten als Kinder traegt und den Trenner zeichnet/zieht
//   (der Trenner ist ein Streifen Container-Hintergrund, siehe #23), und
// - Ziel der Nachrichten ist, die FileViewManager und LineFilterEngine von
//   ihren Hintergrund-Threads posten. Dadurch braucht es keine Tab-IDs oder
//   Nachschlagetabellen: jede Nachricht landet automatisch beim richtigen
//   Tab, und beim Schliessen werden nur die Nachrichten DIESES Fensters
//   abgeraeumt (siehe Close()).
//
// Alle Tabs laufen permanent weiter - auch unsichtbare halten Follow-Puffer
// und Filterergebnisse aktuell ([12]). Sichtbarkeit ist reine Sache des
// Container-Fensters (Show()).
//
// Alle Methoden nur auf dem UI-Thread aufrufen.
class FileTab {
public:
    // Wird nach jeder fuer das Hauptfenster relevanten Aenderung aufgerufen
    // (Dateigroesse, Filterstatus) - synchron auf dem UI-Thread, aus der
    // WndProc des Containers heraus.
    using ChangeCallback = std::function<void(FileTab& tab)>;

    // `followTail`: [12] "Open..." - true startet wie bisher am Dateiende im
    // Folge-Modus, false zeigt nach dem ersten Laden den Dateianfang (siehe
    // TextViewControl::ShowFileStart()).
    FileTab(std::wstring path, bool followTail, std::shared_ptr<CompiledHighlightRules> highlightRules);
    ~FileTab();

    // Neuer Regelsatz fuer beide Ansichten (Highlighting-Dialog, Phase 10) -
    // sie zeichnen sofort damit neu.
    void SetHighlightRules(std::shared_ptr<CompiledHighlightRules> rules);

    FileTab(const FileTab&) = delete;
    FileTab& operator=(const FileTab&) = delete;

    // Erzeugt Container und Ansichten (unsichtbar) und startet die
    // Dateiueberwachung. false, wenn die Datei nicht geoeffnet werden
    // konnte - der Tab ist dann bereits wieder vollstaendig abgebaut und
    // nur noch zu zerstoeren.
    bool Open(HWND parent, HINSTANCE instance);

    // Vor Open(): Schriften des Kopf-/Eingabebereichs der Filteransicht und
    // die programmweiten Filterdaten (Verlauf, Favoriten - [12] Phase 9).
    // Gehoeren dem Aufrufer und muessen den Tab ueberleben.
    void SetFilterResources(HFONT uiFont, HFONT inputFont, FilterLibrary* library) {
        uiFont_ = uiFont;
        inputFont_ = inputFont;
        library_ = library;
    }

    // Stoppt alle Hintergrund-Threads und zerstoert die Fenster. Idempotent;
    // der Destruktor ruft es ebenfalls auf.
    void Close();

    void SetChangeCallback(ChangeCallback callback) { changeCallback_ = std::move(callback); }

    HWND Handle() const { return container_; }
    void SetBounds(const RECT& bounds);
    void Show(bool visible);
    void Focus();

    const std::wstring& Path() const { return path_; }
    // "[tab 3] " - Praefix fuer Logmeldungen zu diesem Tab.
    const std::wstring& LogTag() const { return logTag_; }
    // Zustand fuer "Write Diagnostic State to Log" (eine Zeile, englisch).
    std::wstring DiagnosticState() const;
    // Der Konfigurationssatz des Tabs ([12] Phase 13) - Highlighting-Regeln,
    // Favoriten (Strg+D) und Standards der Anzeige.
    const std::wstring& ConfigSetId() const { return configSetId_; }
    void SetConfigSetId(const std::wstring& id) { configSetId_ = id; }  // Logmeldung: MainWindow.
    std::int64_t FileSize() const { return fileSize_; }

    // Nummer dieser Ansicht, wenn dieselbe Datei in mehreren Tabs offen ist
    // ([12]-Rueckfrage: "MyFile.txt (1)", "MyFile.txt (2)"); 0 = einzige
    // Ansicht, keine Nummer. Vergeben vom MainWindow.
    int ViewNumber() const { return viewNumber_; }
    void SetViewNumber(int number) { viewNumber_ = number; }

    // --- Einstellungen der Anzeige, je Tab ([12] GUI, Phase 4) ---
    // Wirken auf Haupt- und Trefferansicht. Ein neuer Tab startet mit den
    // Standardwerten (Rueckfrage 2 zu Phase 4).
    // Grundfarben und -auszeichnung beider Ansichten (Phase 13).
    void SetBaseStyle(COLORREF text, COLORREF background, Decoration decoration);
    void SetFont(const std::wstring& face, int pointSize, int extraLineSpacingPx);
    const std::wstring& FontFace() const;  // leer = Standardschrift.
    int FontPointSize() const;
    int ExtraLineSpacingPx() const;
    int FontLineHeightPx() const;

    // Kodierung: "Auto" erkennt neu, alles andere legt fest. Asynchron (siehe
    // FileViewManager::SetEncodingOverride()) - die Datei wird danach als
    // frisches Loaded neu geliefert; eine manuell angesteuerte Position
    // bleibt dabei erhalten, die Trefferansicht wird neu dekodiert.
    void SetEncodingChoice(const EncodingChoice& choice);
    const EncodingChoice& CurrentEncodingChoice() const { return encodingChoice_; }
    // Die tatsaechlich verwendete Kodierung, z.B. fuer "Auto (UTF-8)".
    std::wstring EffectiveEncodingName() const;

    // Folge-Modus (Symbolleiste "Follow Tail"); Aenderungen - auch durch
    // Scrollen - melden sich ueber den ChangeCallback.
    bool IsFollowing() const;
    // `cause`: Ausloeser fuer das Log ([14]: Symbolleiste, Ctrl+T, Menue ...).
    void SetFollowing(bool follow, const wchar_t* cause);
    // Einstellungen geaendert ([14]): Hinweisleiste, Farben.
    void RefreshSettings();
    // [14] Anzeige-Optionen beider Ansichten (Einzug, Zeilenhintergrund,
    // vertikale Ausrichtung).
    void ApplyViewSettings();

    // Filteransicht aus-/einklappen ([12] Phase 9: Symbolleiste "Filter", F4,
    // Button im Kopfbereich). Eingeklappt bleibt der Kopfbereich unten sichtbar
    // (bzw. nur ein Anfasser - Konfigurationsoption). Ausklappen macht die
    // Eingabezeile zum aktiven Steuerelement; ein Filterstart klappt aus.
    bool IsFilterViewVisible() const { return filterViewVisible_; }
    void SetFilterViewVisible(bool visible);
    // F6: Fokus zwischen Haupt- und Trefferansicht wechseln (#36).
    void SwitchViewFocus();

    // --- Markieren und Kopieren ([12] GUI, Phase 7; docs/Decisions.md #31) ---
    enum class View { Main, Filter };
    // Die Ansicht, auf die sich Copy und Goto Line beziehen: die mit dem
    // Fokus, sonst die, in der zuletzt markiert wurde ([12]: "in der als
    // letztes eine Markierung stattgefunden hat"), anfangs die Hauptansicht.
    View TargetView() const;
    // Etwas zu kopieren: markierte Zeilen bzw. im Edit-Modus markierte
    // Zeichen (Phase 8).
    bool HasSelection(View view) const;
    HWND ViewHandle(View view) const;
    // Kopiert die markierten Zeilen der Ansicht in die Zwischenablage, als
    // reinen Text und mit `withHighlighting` zusaetzlich als HTML. `owner`
    // fuer Rueckfragen und Meldungen.
    // `textOnly`: aus der Trefferansicht nur den Zeilentext, ohne Spalten
    // ([16] "Nur Fundtext kopieren").
    void CopySelection(View view, bool withHighlighting, HWND owner, bool textOnly = false);
    // [18] "Select All" (Ctrl+A): alle Zeilen der Hauptansicht bzw. alle
    // Treffer der Ergebnisliste - der Stand jetzt, spaeter eintreffende
    // bleiben unmarkiert. Im Edit-Modus alle Zeichen der Zeile.
    void SelectAll(View view);

    // --- [18] Textexport der Filteransicht ---
    // Es gibt einen Filterlauf (auch einen beendeten) - "Save Filter
    // Results..." ist dann verfuegbar.
    bool HasFilterRun() const { return runExists_; }
    const LineFilterEngine& FilterEngine() const { return *lineFilter_; }
    // Was der Export zum Lesen braucht (Kopien, fuer den Export-Thread) und
    // die Spaltenkoepfe des Laufs.
    FilterExportSource ExportSource() const;
    FilterExportColumns ExportColumns() const;
    // --- [18] Phase 2: Spool ---
    // Startet einen Spool in `config.path` (ein vorheriger, gestoppter wird
    // verworfen); Quelle, Ausdruecke, Gruppenregeln und Spaltentitel ergaenzt
    // der Tab. Rueckgabe: der Spool - Status() sagt, ob er laeuft bzw. warum
    // nicht (dann behaelt der Tab ihn nicht).
    std::shared_ptr<FilterSpool> StartSpool(FilterSpoolConfig config);
    void StopSpool(FilterSpoolStop reason);
    bool IsSpooling() const;
    // Laufender bzw. von selbst gestoppter, noch nicht quittierter Spool.
    const FilterSpool* Spool() const { return spool_.get(); }
    // Kopfanzeige "gestoppt: Grund" quittieren.
    void AcknowledgeSpool();
    // Ein Spool hat von selbst gestoppt (Groesse, Dauer, Platz, Fehler) - auf
    // dem UI-Thread, fuer den Hinweis.
    using SpoolStoppedCallback = std::function<void(FileTab& tab, const FilterSpoolStatus& status)>;
    void SetSpoolStoppedCallback(SpoolStoppedCallback callback) { spoolStoppedCallback_ = std::move(callback); }
    // Hinweis (Toast) des Hauptfensters - [20] Abbrueche einer Scoped group.
    using ToastCallback = std::function<void(const std::wstring& title, const std::vector<std::wstring>& lines)>;
    void SetToastCallback(ToastCallback callback) { toastCallback_ = std::move(callback); }

    // Die Trefferansicht zeigt Spalten (fuer "Copy Text Only" im Kontextmenue).
    bool FilterViewHasColumns() const { return filterView_ && filterView_->HasVisibleColumns(); }
    // Zelle der Trefferansicht unter dem Bildschirmpunkt `screen` (fuer
    // "Copy Cell" im Kontextmenue).
    std::optional<FilterResultView::CellHit> FilterCellAt(POINT screen) const {
        if (!filterView_ || !filterView_->Handle()) {
            return std::nullopt;
        }
        ScreenToClient(filterView_->Handle(), &screen);
        return filterView_->CellAt(screen);
    }

    // "Goto Line" ([12] Phase 7) in der Ansicht `view`, relativ zu ihrer
    // aktuellen Zeile (der zuletzt bewegten markierten, sonst der letzten).
    // In der Hauptansicht zaehlt ein Hintergrund-Thread die Zeilen in der
    // Datei; bis er fertig ist, bleibt die Anzeige unveraendert
    // (Wartecursor, CancelGoto() bricht ab - [12] Rueckfrage 6).
    void GotoLine(View view, const GotoLineRequest& request);
    bool IsGotoRunning() const { return gotoThread_.joinable(); }
    void CancelGoto();

    // --- [22] Find Text (docs/Decisions.md #52) ---
    // Die Ansicht hat eine aktuelle Zeile (die zuletzt bewegte markierte) -
    // nur dann bietet der Dialog die Suche ab der aktuellen Zeile an.
    bool HasCurrentLine(View view) const;
    // Neue Suche (Dialog): verwirft den Treffer-Cache der Ansicht und sucht
    // im eigenen Thread; waehrenddessen die Aktivitaetsanzeige. Ein Treffer
    // wird die aktuelle Zeile; sonst ein Hinweis (Toast).
    void StartFind(View view, const FilterEntry& entry, FindOrigin origin);
    // F3 / Shift+F3: weitersuchen ab der aktuellen Zeile (ohne: ab dem Anfang
    // bzw. Ende) - aus dem Cache, wenn der Treffer dort sicher bekannt ist.
    // false, wenn in der Ansicht noch nicht gesucht wurde (dann der Dialog).
    bool FindAgain(View view, FindDirection direction);
    bool IsFindRunning() const { return findThread_.joinable(); }
    // ESC bzw. "Cancel" der Aktivitaetsanzeige: bricht ab und verwirft den
    // Cache ([22]).
    void CancelFind();
    // Vorbelegung des Dialogs: der zuletzt gesuchte Ausdruck der Ansicht
    // (leer = noch keiner) und der zuletzt gewaehlte Ausgangspunkt.
    std::optional<FilterEntry> LastFindEntry(View view) const;
    FindOrigin LastFindOrigin(View view) const;

    // Rechtsklick/Kontextmenue-Taste in einer der Ansichten.
    using ViewContextMenuCallback = std::function<void(FileTab& tab, View view, POINT screen)>;
    void SetViewContextMenuCallback(ViewContextMenuCallback callback) {
        viewContextMenuCallback_ = std::move(callback);
    }
    // Favorites... bzw. Strg+Umschalt+D der Filteransicht: der Dialog gehoert
    // dem Hauptfenster ([12] Phase 11).
    void SetFavoritesDialogCallback(std::function<void()> callback) { favoritesDialogCallback_ = std::move(callback); }
    // Strg+D bzw. Add hat einen Favoriten gespeichert (fuer einen offenen
    // Favoriten-Dialog).
    void SetFavoriteAddedCallback(std::function<void(const FilterGroup& group)> callback) {
        favoriteAddedCallback_ = std::move(callback);
    }
    // [20] Der Gruppendialog hat einen Favoriten des Satzes geaendert.
    void SetFavoriteUpdatedCallback(std::function<void()> callback) { favoriteUpdatedCallback_ = std::move(callback); }
    // Die Favoriten der FilterLibrary haben sich geaendert (Favoriten-Dialog):
    // die Ausklappliste neu fuellen.
    void RefreshFilterList();

    // Zeilenumbruch ([12] GUI, Phase 6), fuer Haupt- und Trefferansicht
    // getrennt (Rueckfrage 3). Ein neuer Tab startet ohne Umbruch.
    // [16] "Nur Fundtext" (Ctrl+L): wirksam bei Fokus in der Trefferansicht
    // bzw. im Kopf-/Eingabebereich.
    bool FilterAreaHasFocus() const;
    void ToggleFilterTextOnly();
    bool IsFilterTextOnly() const;
    bool IsWordWrap() const;
    void SetWordWrap(bool enabled);
    bool IsFilterViewWordWrap() const;
    void SetFilterViewWordWrap(bool enabled);

    // [24] Anzeige von Steuerzeichen, fuer Haupt- und Trefferansicht
    // gemeinsam. Wirksam ist je Wert: die Wahl im View-Menue fuer diesen Tab,
    // sonst der Wert des Konfigurationssatzes, sonst der Programmstandard.
    struct SpecialCharChoice {
        std::optional<specialchars::Mode> mode;
        std::optional<std::wstring> replacement;
        std::optional<bool> formatChars;
        std::optional<bool> tabArrows;
        std::optional<bool> lineEnds;
        bool operator==(const SpecialCharChoice&) const = default;
    };
    // Werte des Konfigurationssatzes (MainWindow::ApplyDisplayDefaults()).
    void SetSpecialCharDefaults(const SpecialCharChoice& fromSet);
    specialchars::Mode SpecialCharMode() const;
    bool ShowsUnicodeFormatChars() const;
    bool ShowsTabArrows() const;
    bool ShowsLineEnds() const;
    void SetSpecialCharMode(specialchars::Mode mode);
    void SetShowUnicodeFormatChars(bool show);
    void SetShowTabArrows(bool show);
    void SetShowLineEnds(bool show);
    // Die Wahl dieses Tabs verwerfen (View-Menue "Reset to Configuration",
    // "Reset Display").
    void ResetSpecialChars();
    bool HasSpecialCharOverride() const { return !(specialTab_ == SpecialCharChoice{}); }

    // Aktueller Stand der Reiter-Anzeigen; `nowMs` aus GetTickCount64().
    TabIndicators Indicators(std::int64_t nowMs);
    FilterStatus CurrentFilterStatus() const;

    // --- [17] Duplizieren in die andere Ansicht ---
    // Oberste sichtbare Position der Hauptansicht, wenn sie nicht folgt.
    std::optional<std::int64_t> ScrollPosition() const;
    // Vor Open(): nach dem ersten Laden an diese Position (statt ans Ende
    // bzw. an den Anfang).
    void SetStartPosition(std::int64_t offset) { startOffset_ = offset; }
    // Die Filtereingabe (Suchtext bzw. Filtergruppe mit ihren Optionen,
    // Haken "Tail") - ohne Lauf.
    FilterGroup FilterInput() const { return CurrentInputGroup(); }
    bool FilterTailChecked() const;
    // Belegt die Filtereingabe vor; eine Filterung wird nicht gestartet.
    void PresetFilterInput(const FilterGroup& group, bool tail);
    // [17] Duplikat: Filteransicht aus-/eingeklappt und Lage des Trenners
    // (Anteil der Hauptansicht, negativ = noch nicht bestimmt).
    double FilterSplitRatio() const { return splitterRatio_; }
    void PresetFilterLayout(bool visible, double ratio);

    // Hotkeys der Filteransicht ([12] Phase 9, Rueckfrage 3; docs/
    // Decisions.md #36; [22] Umbelegung): F8 (optional auch F4) ein-/
    // ausklappen, Shift+F8 (Eingabezeile), F6 (Ansicht wechseln), F9
    // (Ctrl/Shift), Ctrl+Shift+F9 (Clear), F7, Ctrl+D, Ctrl+Shift+D, Ctrl+E und
    // Alt+R/T/C/W/I (auch waehrend der Eingabe). `msg`: WM_KEYDOWN/WM_SYSKEYDOWN aus der
    // Nachrichtenschleife. true, wenn die Taste verarbeitet wurde.
    bool HandleFilterHotkey(const MSG& msg);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void LayoutChildren();
    void LayoutViews();
    void ShowFilterView();
    bool IsOverSplitter(int y) const;

    // Kopf-/Eingabebereich der Filteransicht (Phase 9).
    void OnPanelCommand(int command);
    // `forcedMode`: sonst nach "Filter Tail" CF bzw. CF+T.
    void StartFilter(std::optional<FilterMode> forcedMode = std::nullopt);
    void PauseResumeFilter();
    void StopFilter();
    void ToggleTail();
    // Status fuer Anzeige und Steuerung: ein per Haken abgewaehltes Tail ist
    // in der Engine nur pausiert (die Luecke wird beim Wiederanwaehlen
    // markiert), gilt hier aber als aus.
    FilterStatus EffectiveFilterStatus() const;
    // Folge-Verhalten der Trefferansicht aus "Follow Filter Tail" und ob
    // gerade Tail gefiltert wird (ohne Tail: nie folgen).
    void ApplyFollowPolicy(bool tailActive);
    void AddCurrentToFavorites();
    // [20] Ctrl+E bzw. Stift: Bearbeitungsdialog fuer Filtergruppen.
    void EditGroup();
    void OnGroupEdited(const FilterGroupDialog::Result& result);
    void UpdateFilterHeader();
    FilterGroup CurrentInputGroup() const;
    // Fehler im regulaeren Ausdruck der Eingabe (leer = keiner bzw. Text).
    std::optional<std::wstring> ValidateInput(const FilterEntry& entry) const;
    // [20] CheckFilterProgram() fuer die ganze Gruppe, als Text fuers Statuslabel.
    std::optional<std::wstring> ValidateGroup(const FilterGroup& group) const;

    void OnLineChange(std::unique_ptr<LineChangeEvent> event);
    void OnFilterChange();
    std::vector<TextViewControl::DisplayLine> DecodeDisplayLines(const std::vector<TextLine>& lines) const;
    // Die noch nicht abgeschlossene letzte Zeile eines Ereignisses, dekodiert
    // ([03]/[04]: live anzeigen, waehrend sie geschrieben wird).
    std::optional<TextViewControl::DisplayLine> DecodePendingLine(const LineChangeEvent& event) const;
    void CheckManualWindowCompletion();
    void ReportFollowLineLengthStatusIfChanged(const LineChangeEvent& event);
    void DiscardPendingMessages();
    void NotifyChanged();
    // Hinweisleiste "Follow Tail paused" ([14]) zeigen/verbergen, neue Daten.
    void UpdateBanner();

    // Text der markierten Zeilen in Dateireihenfolge - leer (nullopt), wenn
    // der Benutzer eine Rueckfrage zur Groesse verneint hat.
    std::optional<std::vector<std::wstring>> CollectSelectedLines(View view, HWND owner,
                                                                  std::vector<FilterResultEntry>* entries = nullptr);
    // Edit-Modus (Phase 8): der Text der Edit-Zeile (aus der Datei, ohne das
    // "..." der Anzeige) und daraus die markierten Bereiche - jeder ein
    // Eintrag, mit dem Zeilenanfang im Ganzen fuer das Highlighting.
    std::vector<std::wstring> CollectEditSelection(View view, std::wstring& lineText);
    TextViewBase& ViewOf(View view) const;
    void GotoLineInFilterView(const GotoLineRequest& request);
    // Die aktuelle Zeile der Trefferansicht in der Hauptansicht markieren und
    // anzeigen (docs/Decisions.md #35).
    void SyncMainViewToFilterLine();
    void OnGotoDone(bool ok);
    void StopGotoThread();

    // [22] Find Text.
    struct FindState {
        std::optional<FilterEntry> entry;  // der zuletzt gesuchte Ausdruck.
        FindOrigin origin = FindOrigin::ForwardFromCurrent;
        FindHitCache cache;
        std::set<std::int64_t> found;  // verschiedene Treffer seit der letzten neuen Suche.
    };
    FindState& FindStateOf(View view) { return findStates_[view == View::Main ? 0 : 1]; }
    const FindState& FindStateOf(View view) const { return findStates_[view == View::Main ? 0 : 1]; }
    std::optional<std::int64_t> CurrentLineOffset(View view) const;
    // Zeilennummer der Zeile bei `offset`, soweit bekannt (Cache, Treffer
    // der Filteransicht); 0 = unbekannt.
    std::uint64_t KnownLineNumber(View view, std::int64_t offset) const;
    void RunFind(View view, FindDirection direction, std::optional<std::int64_t> from);
    void OnFindDone();
    void StopFindThread();
    void ShowFindHit(View view, const FindHit& hit);
    // Fundstellen der Suche in der Trefferzeile hervorheben bzw. die
    // Hervorhebung entfernen (bei der Filteransicht auch in der
    // mitgefuehrten Hauptansicht).
    void MarkFindHit(View view, std::int64_t fileOffset);
    void ClearFindMark(View view);
    void ReportFindMiss(View view, FindDirection direction, bool failed);
    // Datei neu bzw. anders dekodiert, Ergebnisliste neu: laufende Suche
    // abbrechen, Cache verwerfen.
    void InvalidateFind(View view);
    std::wstring FindActivityText() const;
    RECT ViewRectInContainer(View view) const;
    void RepositionFindActivity();

    std::wstring path_;
    // Kennung in Logmeldungen ("[tab 3] "), laufend je Programmlauf.
    unsigned logId_ = 0;
    std::wstring logTag_;
    std::wstring configSetId_ = kDefaultConfigSetId;
    // [24] Siehe SetSpecialCharDefaults().
    SpecialCharChoice specialSet_;
    SpecialCharChoice specialTab_;
    TextViewBase::SpecialCharSettings EffectiveSpecialChars() const;
    void ApplySpecialChars();
    bool followTail_ = true;
    std::unique_ptr<FollowBanner> banner_;
    bool bannerShown_ = false;
    bool updatingBanner_ = false;       // UpdateBanner() laeuft (Schutz vor Wiedereintritt).
    bool bannerUpdatePending_ = false;  // waehrenddessen erneut angefordert.
    std::int64_t pausedAtSize_ = 0;  // Dateigroesse beim Ende des Folgens.
    bool firstLoadSeen_ = false;
    std::optional<std::int64_t> startOffset_;  // [17] SetStartPosition().
    int viewNumber_ = 0;
    std::shared_ptr<CompiledHighlightRules> highlightRules_;
    void ConnectHighlightRules();
    ChangeCallback changeCallback_;
    ViewContextMenuCallback viewContextMenuCallback_;
    std::function<void()> favoritesDialogCallback_;
    std::function<void(const FilterGroup& group)> favoriteAddedCallback_;
    std::function<void()> favoriteUpdatedCallback_;
    View selectionView_ = View::Main;  // siehe TargetView().

    // [18] Spool: Nachricht vom Spool-Thread (hoechstens eine unterwegs).
    void OnSpoolChange();
    std::shared_ptr<FilterSpool> spool_;
    bool spoolStopReported_ = false;
    std::atomic<bool> spoolMessagePosted_{false};
    SpoolStoppedCallback spoolStoppedCallback_;
    ToastCallback toastCallback_;

    // Laufender "Goto Line" der Hauptansicht (siehe GotoLine()).
    std::thread gotoThread_;
    std::atomic<bool> gotoCancel_{false};
    std::atomic<std::int64_t> gotoResult_{0};
    GotoLineRequest gotoRequest_;
    std::int64_t gotoFrom_ = 0;

    // [22] Laufende Suche (hoechstens eine je Tab).
    FindState findStates_[2];
    std::thread findThread_;
    FindProgress findProgress_;
    FindResult findResult_;  // vom Such-Thread geschrieben, nach dem Join gelesen.
    View findView_ = View::Main;
    FindDirection findDirection_ = FindDirection::Forward;
    std::optional<std::int64_t> findFrom_;
    std::unique_ptr<FindActivity> findActivity_;

    HWND container_ = nullptr;
    std::unique_ptr<TextViewControl> textView_;
    std::unique_ptr<FilterResultView> filterView_;
    std::unique_ptr<FilterColumnHeader> filterHeader_;
    std::optional<FilterResultView::ColumnOptions> columnDefaultsApplied_;
    std::unique_ptr<FileViewManager> fileViewManager_;
    std::unique_ptr<LineFilterEngine> lineFilter_;
    std::unique_ptr<FilterViewSource> filterSource_;

    std::int64_t fileSize_ = 0;
    ActivityMeter activity_;

    EncodingChoice encodingChoice_;
    // Nach SetEncodingChoice() bis zum folgenden Loaded: dann Trefferansicht
    // neu dekodieren und ggf. die manuelle Position wiederherstellen.
    bool encodingChangePending_ = false;
    std::optional<std::int64_t> positionToRestore_;
    bool relockFollowingAfterReload_ = false;

    // Trefferansicht unterhalb der Hauptansicht (docs/Decisions.md #23),
    // bis zum ersten Filterstart ausgeblendet.
    bool filterViewVisible_ = false;  // ausgeklappt.

    // Kopf-/Eingabebereich der Filteransicht (Phase 9).
    std::unique_ptr<FilterPanel> panel_;
    HFONT uiFont_ = nullptr;
    HFONT inputFont_ = nullptr;
    FilterLibrary* library_ = nullptr;
    FilterGroup runGroup_;           // womit der aktuelle Lauf gestartet wurde.
    bool runExists_ = false;
    // [18]: Ausdruecke und Spaltenregeln des aktuellen Laufs (fuer den Export).
    std::vector<FilterExpression> runExpressions_;
    GroupShape runShape_;  // [20] Rollen der Elemente des Laufs (Gutter).
    FilterGroupScope runGroupScope_ = FilterGroupScope::AllExpressions;
    std::size_t runMaxGroupColumns_ = kDefaultMaxFilterGroupColumns;
    bool runTimeTenths_ = false;
    bool stoppedByUser_ = false;
    bool runPaused_ = false;  // Pause per Button/Ctrl+F9 (nicht per Haken).
    bool rolledOver_ = false;        // Rotation/Loeschen seit dem Start.
    std::optional<std::wstring> expressionError_;  // Fehleranzeige im Statuslabel.
    ActivityMeter filterActivity_;   // Durchsatz der Treffer (eigene Grenzwerte).
    std::uint64_t lastHitTotal_ = 0;
    int splitterY_ = 0;  // Hoehe der Hauptansicht in Pixeln.
    bool splitterDragging_ = false;
    // Relative Trennerposition: Anteil der Hauptansicht an der fuer beide
    // Ansichten verfuegbaren Hoehe (ohne Trenner und Kopf-/Eingabebereich).
    // Bei Groessenaenderung des Fensters wird splitterY_ daraus neu berechnet,
    // damit die Aufteilung erhalten bleibt. Negativ = noch nicht bestimmt.
    double splitterRatio_ = -1.0;
    bool splitterRatioDirty_ = false;  // splitterY_ vom Benutzer gesetzt.
    int splitterLayoutHeight_ = 0;     // Client-Hoehe beim letzten Layout.

    // See CheckManualWindowCompletion() (docs/Decisions.md #15).
    std::optional<std::pair<std::int64_t, std::size_t>> pendingManualWindowRequest_;

    // Engine-Events werden gebuendelt: hoechstens EINE Filter-Nachricht ist
    // unterwegs; ein Listen-Neubeginn (listReset) dazwischen wird gesammelt.
    // Beide werden vom Worker-Thread der Engine geschrieben.
    std::atomic<bool> filterMessagePosted_{false};
    std::atomic<bool> filterListResetPending_{false};
    // [20] seit dem letzten OnFilterChange() zwangsweise geschlossene Gruppen.
    std::atomic<std::size_t> scopedAbortsPending_{0};

    // docs/Decisions.md #17 - nur zur Aenderungserkennung, siehe
    // ReportFollowLineLengthStatusIfChanged().
    bool lastReportedFollowLineLengthCapped_ = false;
    std::int64_t lastReportedMaxObservedLineBytes_ = 0;
};

}  // namespace avtail
