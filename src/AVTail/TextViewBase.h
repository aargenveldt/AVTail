#pragma once

#include <windows.h>

#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "GutterSymbols.h"
#include "Highlighting.h"
#include "LineCaret.h"
#include "LineSelection.h"
#include "SpecialChars.h"
#include "TextDecoder.h"

namespace avtail {

// Gemeinsame Basis der beiden Textanzeige-Steuerelemente (docs/Decisions.md
// #21): TextViewControl (Hauptansicht, navigiert in Datei-Byte-Offsets ueber
// Follow-/Manual-Puffer - #13/#15) und die kuenftige FilterResultView
// (Trefferliste der Zeilen-Filterung, navigiert ueber die Position in der
// Trefferliste - #20). Beide zeigen dieselbe Art Inhalt (bereits dekodierte
// Zeilen mit Highlighting-Segmenten) auf dieselbe Weise an; sie
// unterscheiden sich nur darin, WOHER die Zeilen kommen und wie vertikal
// navigiert wird.
//
// Diese Klasse besitzt deshalb alles, was von der Datenquelle unabhaengig
// ist: Fensterklasse/WndProc, Standardschrift und Highlight-Font-Cache,
// Double-Buffer-Rendering inkl. DrawStyledLine() und variabler Zeilenhoehe
// (#18), horizontales Scrollen sowie die Eingabeverarbeitung (Tastatur,
// Mausrad, Rollbalken). Vertikale Navigation wird ueber virtuelle Methoden an
// die abgeleitete Klasse delegiert (Template-Method-Muster): Tasten/Mausrad/
// Rollbalken-Pfeile rufen ScrollVerticalTo() mit einem Index in
// ActiveLines(), Ctrl+Home/Ctrl+End/SB_TOP/SB_BOTTOM rufen JumpToStart()/
// JumpToEnd(), ein Ziehen des Rollbalken-Schiebers OnVerticalThumb() - was
// "Anfang", "Ende" und eine Schieberposition bedeuten, entscheidet allein
// die abgeleitete Klasse.
//
// Keine Kenntnis von FileViewManager/LineFilterEngine oder Kodierungen - wie
// schon bisher bei TextViewControl (#13 "bewusste Vereinfachung").
class TextViewBase {
public:
    // One line as the control knows it: already-decoded display text plus
    // the absolute file offset its content begins at. The offset is not
    // just metadata - it is the anchor that keeps the visible position
    // stable across buffer swaps (docs/Decisions.md #15): unlike a plain
    // array index, a file offset stays meaningful across a follow<->manual
    // mode switch or a window reload. For FilterResultView it plays the
    // same role (the result list is sorted by file offset - #20).
    struct DisplayLine {
        std::int64_t fileOffset = 0;
        std::wstring text;
        // [24] Phase 3: wie die Zeile in der Datei endete - der Marker
        // dahinter (ShowLineEnds) gehoert nicht zum Text.
        LineEnd lineEnd = LineEnd::None;

        // Text-Highlighting ([10] AVTail - Text Highlighting.md,
        // docs/Decisions.md #18/#22): die fertig aufgeloesten Format-Segmente
        // fuer `text`. Werden NICHT vom Aufrufer mitgeliefert, sondern erst
        // beim ersten Zeichnen/Vermessen dieser Zeile ueber den
        // SegmentProvider berechnet ([10]: "Das Text Highlighting erfolgt zum
        // Anzeigezeitpunkt") und hier zwischengespeichert - siehe
        // TextViewBase::SegmentsOf(). Nur ueber SegmentsOf() lesen.
        // Leer (der haeufige Fall - keine Regel trifft) heisst "ganz normal
        // im Standard-Stil zeichnen" - siehe PaintToBackBuffer()'s Fast-Path.
        // `mutable` aus demselben Grund wie cachedHeightPx unten.
        mutable std::vector<StyledSegment> segments;
        // Hintergrund der gewinnenden G-Regel (StyledLine::lineBackground) -
        // mit wholeLineToEdge_ auch hinter dem Zeilenende.
        // Zusammen mit `segments` berechnet; nur ueber LineBackgroundOf().
        mutable std::optional<COLORREF> lineBackground;
        mutable bool segmentsComputed = false;

        // Variable Zeilenhoehe ([10]: "Die Zeilenhoehe wird dabei vom
        // hoechsten vertikalen Platzbedarf bestimmt"): lazy berechnete,
        // gecachte Pixel-Hoehe dieser Zeile ueber alle ihre Laufweiten
        // hinweg, plus der y-Versatz der gemeinsamen Grundlinie ab
        // Zeilenanfang - siehe EnsureLineMetricsCached(). -1 = noch nicht
        // berechnet. `mutable`: die Berechnung passiert erst on-demand
        // (const-Zugriff ueber ActiveLines()), die Cache-Lebensdauer ist
        // aber an genau diese DisplayLine-Instanz gebunden - kein separates
        // Invalidieren noetig, sie verschwindet automatisch mit ihrer Zeile.
        mutable int cachedHeightPx = -1;
        mutable int cachedBaselineOffsetPx = 0;

        // Zeilenumbruch ([12] GUI, Phase 6; docs/Decisions.md #29): Index
        // des ersten Zeichens jeder Folge-Teilzeile (leer = eine Teilzeile),
        // lazy berechnet wie die Hoehe. Gueltig, solange wrapGeneration dem
        // TextViewBase::wrapGeneration_ entspricht - jede Aenderung von
        // Breite, Schrift oder Highlighting zaehlt jenes hoch, statt alle
        // Puffer zu durchlaufen.
        mutable std::vector<std::size_t> wrapBreaks;
        // [24] Phase 6: x (ab Anfang des Zeilentexts, ohne Einzug) des
        // ersten Zeichens jeder Folge-Teilzeile - fuer Tabstopps; gleich
        // lang wie wrapBreaks, zusammen mit ihnen berechnet.
        mutable std::vector<int> wrapOrigins;
        mutable int wrapGeneration = -1;

        // Markierbar ([12] GUI, Phase 7) - false nur fuer die Marker-Zeilen
        // der Trefferansicht (Luecke/fehlend).
        bool selectable = true;
    };

    // [10] AVTail - Text Highlighting.md, Abschnitt "Optionen fuer das
    // Highlighting": wie eine Zeile mit unterschiedlich hohen Laufweiten
    // (verschiedene Schriftgroessen/-arten durch Highlighting-Regeln)
    // vertikal ausgerichtet wird, sobald ihre Hoehe dadurch variiert - siehe
    // EnsureLineMetricsCached()/DrawStyledLine() in der .cpp fuer die beiden
    // grundverschiedenen Berechnungen. Anwendungsweite Einstellung (keine
    // Konfigurationsschicht/UI dafuer bisher, siehe docs/ToDo.md) -
    // `SharedBaseline` ist der in [10] spezifizierte Standard.
    enum class VerticalAlignment {
        // Alle Laufweiten teilen sich eine gemeinsame Grundlinie (maxAscent
        // separat von maxDescent maximiert) - siehe docs/Decisions.md #18.
        SharedBaseline,
        // Trivialer Ansatz (Auftraggeber-Entscheidung): kein
        // Grundlinien-Ausgleich. Die Zeilenhoehe ist schlicht das groesste
        // tmHeight aller in der Zeile benutzten Fonts; jeder Lauf wird
        // bezogen auf sein EIGENES tmHeight vertikal in dieser Box
        // zentriert. Bei stark unterschiedlichen Ascent-/Descent-
        // Verhaeltnissen zwischen den Fonts einer Zeile wirkt das optisch
        // unruhig (keine gemeinsame Grundlinie mehr) - das ist hier bewusst
        // in Kauf genommen, nicht ausgeglichen.
        Centered,
    };

    virtual ~TextViewBase();

    TextViewBase(const TextViewBase&) = delete;
    TextViewBase& operator=(const TextViewBase&) = delete;

    // Registers the window class once per process - safe to call more than
    // once (a static guard makes repeats a no-op). Also called by Create().
    // Both derived controls share this one class - StaticWndProc dispatches
    // to whichever object created the window.
    static void RegisterWindowClass(HINSTANCE instance);

    // Creates the child window. `id` is the child-window ID (HMENU slot) -
    // unused today (no WM_COMMAND notifications are sent yet), but a normal
    // Win32 child window needs one regardless.
    HWND Create(HWND parent, HINSTANCE instance, int id, int x, int y, int width, int height);

    HWND Handle() const { return hwnd_; }

    VerticalAlignment GetVerticalAlignment() const { return verticalAlignment_; }
    // Invalidiert den Hoehen-/Grundlinien-Cache aller aktuell geladenen
    // Zeilen (in ALLEN Puffern der abgeleiteten Klasse, siehe
    // ForEachLineBuffer()) und stoesst ueber OnLayoutChanged() ein
    // Neu-Klemmen/Neuzeichnen an. Kein Aufrufer heute (main.cpp setzt keinen
    // anderen Wert als den Default) - vorbereitet fuer die kuenftige
    // Konfigurationsschicht.
    void SetVerticalAlignment(VerticalAlignment mode);

    // Verzoegertes Highlighting (docs/Decisions.md #22): berechnet die
    // Format-Segmente einer Zeile aus ihrem Text - typischerweise
    // CompiledHighlightRules::ComputeStyledSegments(). Wird nur fuer
    // tatsaechlich gezeichnete/vermessene Zeilen aufgerufen (etwa eine
    // Bildschirmseite), jeweils hoechstens einmal pro Zeile, immer auf dem
    // UI-Thread dieses Controls. Ohne Provider: kein Highlighting. Ein
    // spaeterer Wechsel (z.B. neue Regeln) verwirft alle bereits berechneten
    // Segmente und Zeilenhoehen.
    // Liefert neben den Segmenten den Zeilenhintergrund einer G-Regel
    // (CompiledHighlightRules::ComputeStyledLine()).
    using SegmentProvider = std::function<StyledLine(const std::wstring& text)>;
    void SetSegmentProvider(SegmentProvider provider);

    // --- Schrift und Zeilenabstand ([12] GUI, Phase 4; docs/Decisions.md
    // #27) ---
    // Standardschrift: die erste installierte aus Cascadia Mono -> Consolas
    // -> Courier New (feste Kette aus der Spezifikation, Abschnitt 13). Leer,
    // wenn keine davon installiert ist (dann waehlt GDI eine Monospace-Ersatz-
    // schrift).
    static const std::wstring& DefaultFontFace();
    static constexpr int kDefaultFontPointSize = 10;

    // Setzt Schriftart (leer = DefaultFontFace()), Groesse in Punkt und
    // zusaetzlichen Zeilenabstand in Pixeln (unter jeder Zeile). Verwirft
    // alle davon abhaengigen Caches (Hervorhebungs-Schriften, Zeilenhoehen,
    // Breiten) und zeichnet neu; die oberste sichtbare Zeile bleibt.
    void SetFont(const std::wstring& face, int pointSize, int extraLineSpacingPx);
    const std::wstring& FontFace() const { return fontFace_; }
    int FontPointSize() const { return fontPointSize_; }
    int ExtraLineSpacingPx() const { return extraLineSpacingPx_; }
    // Zeilenhoehe der Schrift selbst (ohne zusaetzlichen Abstand) - die
    // Obergrenze fuer den zusaetzlichen Zeilenabstand ([12]).
    int FontLineHeightPx();

    // Grundfarben und Grundauszeichnung des Textes ([12] Phase 13: Standards
    // der Anzeige eines Konfigurationssatzes). Eine Regel des Highlighting
    // mit eigener Farbe bzw. Auszeichnung ueberschreibt sie.
    static constexpr COLORREF kDefaultTextColor = RGB(0, 0, 0);
    static constexpr COLORREF kDefaultBackgroundColor = RGB(255, 255, 255);
    void SetBaseStyle(COLORREF text, COLORREF background, Decoration decoration);

    // Zeilenumbruch am rechten Rand ([12] GUI, Phase 6; docs/Decisions.md
    // #29): Folgezeilen eingerueckt, kein waagerechter Rollbalken. Standard:
    // aus.
    void SetWordWrap(bool enabled);
    bool IsWordWrap() const { return wordWrap_; }
    // Einzug der Folgezeilen in Zeichen (Breite von "W"; [14], Standard 2).
    void SetWrapIndentChars(int chars);
    // Breite eines Tab-Zeichens in Leerzeichen der jeweiligen Schrift
    // (TabWidth, 0-24, Standard 4; 0 = Tabs unsichtbar). Feste Breite, keine
    // Tabstopps - der Zeilentext selbst behaelt das Tab-Zeichen.
    void SetTabWidthChars(int chars);
    // [24] Phase 6: Tabs bis zum naechsten Tabstopp (Raster TabWidth x
    // Leerzeichenbreite der Grundschrift, ab Anfang des Zeilentexts) statt
    // fester Breite.
    void SetTabStops(bool enabled);

    // [24] Anzeige von Steuerzeichen: wie Steuerzeichen und unsichtbare
    // Unicode-Zeichen gezeichnet werden, Tab-Pfeil und Zeilenende-Marker.
    // Der Zeilentext bleibt unveraendert - nur Messen und Zeichnen.
    struct SpecialCharSettings {
        specialchars::Mode mode = specialchars::Mode::Abbreviation;
        std::wstring replacement = specialchars::kDefaultReplacement;
        bool formatChars = true;  // ShowUnicodeFormatChars.
        bool tabArrows = false;   // ShowTabArrows.
        bool lineEnds = false;    // ShowLineEnds.
        int boxFontPercent = 75;  // ControlBoxFontPercent (50-100).
        std::optional<COLORREF> boxBackground;  // leer = Textfarbe des Laufs.
        std::optional<COLORREF> boxForeground;  // leer = Hintergrundfarbe des Laufs.
        COLORREF tabArrowColor = RGB(0xFF, 0x8C, 0x00);
        bool operator==(const SpecialCharSettings&) const = default;
    };
    void SetSpecialChars(const SpecialCharSettings& settings);
    const SpecialCharSettings& SpecialChars() const { return special_; }
    // Leiste am linken Rand ([14] Advanced: Colors & Markers) geaendert:
    // neu zeichnen, bei anderer Textposition auch neu umbrechen.
    void RefreshGutter();
    // Grundlage der Schrift fuer Nummern im Gutter ([20]): die UI-Schrift.
    void SetGutterUiFont(HFONT uiFont);
    // Highlighting einer ganzen Zeile (G-Regel): true = der Hintergrund
    // reicht bis zum rechten Rand - ohne Umbruch die Breite der laengsten
    // Zeile (maxLineWidthPx_), mit Umbruch die Breite der Ansicht; false =
    // er endet mit dem Text der Zeile (docs/Decisions.md #38; [14]).
    void SetWholeLineToEdge(bool enabled);

    // --- Markieren von Zeilen ([12] GUI, Phase 7; docs/Decisions.md #31) ---
    // Schluessel einer Zeile ist DisplayLine::fileOffset (siehe
    // LineSelection). Markiert wird per Maus (Klick, Shift-/Ctrl-Klick,
    // Ziehen mit automatischem Rollen) und Shift+Cursor/Seite.
    const LineSelection& Selection() const { return selection_; }
    bool HasSelection() const { return !selection_.Empty(); }
    void ClearSelection();
    // "Goto Line": nur die Zeile `key` bzw. den Bereich von `fromKey` bis
    // `toKey` (je inkl.) markieren - `keepOthers`: zur bisherigen Markierung
    // hinzu (Ctrl). Die aktuelle Zeile ist danach `toKey`.
    void SelectLineByKey(std::int64_t key, bool keepOthers);

    // [22] Fundstellen einer Suche in der markierten Trefferzeile `key`
    // hervorheben: `spans` liefert sie fuer den angezeigten Text (leer =
    // keine). Bleibt, bis eine andere Zeile markiert wird, der Edit-Modus
    // beginnt oder ClearFindMark() - gezeichnet nur, solange die Zeile
    // markiert ist.
    using FindMarkProvider = std::function<std::vector<MatchSpan>(const std::wstring&)>;
    void SetFindMark(std::int64_t key, FindMarkProvider spans);
    void ClearFindMark();
    void SelectSpanByKeys(std::int64_t fromKey, std::int64_t toKey, bool keepOthers);
    // [18] "Select All" im Edit-Modus: alle Zeichen der Zeile (wie Ctrl+A
    // dort). false ausserhalb des Edit-Modus - dann markiert der Aufrufer
    // die Zeilen (FileTab::SelectAll()).
    bool SelectAllEditText();

    // Nach jeder Aenderung der Markierung durch den Benutzer (nicht nach
    // ClearSelection()/Select...ByKey()).
    using SelectionChangedCallback = std::function<void()>;
    void SetSelectionChangedCallback(SelectionChangedCallback callback) {
        selectionChangedCallback_ = std::move(callback);
    }
    // Rechtsklick/Kontextmenue-Taste; `screen` in Bildschirmkoordinaten.
    using ContextMenuCallback = std::function<void(POINT screen)>;
    void SetContextMenuCallback(ContextMenuCallback callback) { contextMenuCallback_ = std::move(callback); }

    // Wartecursor ueber der Ansicht (lange "Goto Line"-Spruenge, Kopieren).
    void SetBusy(bool busy);

    // Halbtransparenter Anfasser unten mittig ([12] Phase 9, Variante "Kopf-
    // bereich eingeklappt ausgeblendet"): Ziehen nach oben bzw. Klicken klappt
    // die Filteransicht wieder aus. Der Callback bekommt die y-Position
    // (Client) beim Loslassen.
    using GripCallback = std::function<void(int releaseY)>;
    void SetGripCallback(GripCallback callback) { gripCallback_ = std::move(callback); }
    void SetGripVisible(bool visible);

    // --- Edit-Modus einer Zeile ([12] GUI, Phase 8; docs/Decisions.md #32) ---
    // Doppelklick (auch "langsam": zweiter Klick auf die bereits als einzige
    // markierte Zeile) oder F2; ESC, ein Klick auf eine andere Zeile oder
    // ExitEditMode() beenden ihn. Kein Aendern - ein Caret zum Navigieren
    // und Markieren von Zeichen innerhalb der einen Zeile.
    bool IsEditing() const { return editKey_.has_value(); }
    void ExitEditMode();
    // Schluessel (fileOffset) und angezeigter Text der Zeile im Edit-Modus,
    // die markierten Zeichenbereiche (sortiert, verschmolzen).
    std::optional<std::int64_t> EditLineKey() const { return editKey_; }
    std::optional<std::wstring> EditLineText() const;
    std::vector<CharSelection::Range> EditSelectionRanges() const { return charSelection_.Ranges(); }
    // Gibt es etwas zu kopieren - im Edit-Modus markierte Zeichen ([12]
    // Phase 8: ohne Markierung wird nichts kopiert), sonst markierte Zeilen.
    bool HasCopyableSelection() const { return IsEditing() ? !charSelection_.Empty() : HasSelection(); }
    // Trennzeichen fuer Ctrl+Cursor ([10], Suche nach ganzem Wort).
    void SetWordSeparatorTest(linecaret::SeparatorTest test) { wordSeparator_ = std::move(test); }

protected:
    TextViewBase();

    // [24] Text mit Sonderzeichen messen bzw. zeichnen (siehe die privaten
    // Helfer weiter unten); auch fuer die Spaltenzellen der Filteransicht.
    // `originX`: wo `text` innerhalb des Zeilentexts beginnt (Pixel) - fuer
    // die Tabstopps ([24] Phase 6).
    int PieceWidth(HDC dc, const wchar_t* text, std::size_t count, int originX = 0) const;
    void DrawPiece(HDC dc, int x, int y, UINT options, const RECT* rect, const wchar_t* text, std::size_t count,
                   bool selectionColors, int originX = 0) const;

    // Senkrechte Position: oberste sichtbare Zeile (Index in ActiveLines())
    // und deren oberste sichtbare Teilzeile. Ohne Umbruch ist `row` immer 0;
    // mit Umbruch wird teilzeilenweise gerollt (Rueckfrage 1 zu Phase 6) -
    // auch innerhalb einer Zeile, die hoeher als das Fenster ist.
    struct ScrollPos {
        int line = 0;
        int row = 0;
        auto operator<=>(const ScrollPos&) const = default;
    };

    // --- Von der abgeleiteten Klasse zu liefern ---

    // The buffer currently driving rendering/scrolling.
    virtual const std::vector<DisplayLine>& ActiveLines() const = 0;

    // Ordinary, incremental vertical scrolling: `target.line` is an index
    // into ActiveLines() (not yet clamped - may even lie outside it).
    // Responsible for clamping (ClampTopPos()), updating the position
    // (SetTopPos()), any mode/reload logic, the vertical scrollbar and the
    // repaint.
    virtual void ScrollVerticalTo(ScrollPos target) = 0;

    virtual void UpdateVerticalScrollBar() = 0;

    // Ctrl+Home / SB_TOP and Ctrl+End / SB_BOTTOM.
    virtual void JumpToStart() = 0;
    virtual void JumpToEnd() = 0;
    // Ausloeser des naechsten Wechsels von "Follow Tail" fuer das Log ([14]).
    virtual void NoteFollowCause(const wchar_t* /*cause*/) {}

    // SB_THUMBTRACK/SB_THUMBPOSITION: `trackPos` is a position in whatever
    // SCROLLINFO range UpdateVerticalScrollBar() last set up.
    virtual void OnVerticalThumb(int trackPos) = 0;

    // Ruft `visit` fuer JEDEN gehaltenen Zeilenpuffer auf, nicht nur fuer
    // ActiveLines() - damit die Basis ihre zeilenbezogenen Caches
    // (Segmente, Zeilenhoehen) ueberall verwerfen kann, siehe
    // SetVerticalAlignment()/SetSegmentProvider().
    virtual void ForEachLineBuffer(const std::function<void(std::vector<DisplayLine>&)>& visit) = 0;

    // After the client size or the row metrics changed: re-clamp/re-pin the
    // vertical position. Default: keep topLineIndex_ (re-clamped).
    virtual void OnLayoutChanged();

    // Markieren (Phase 7): der Moment, in dem der Benutzer zu markieren
    // beginnt (die Hauptansicht haelt dann das Folgen an - [12] Rueckfrage 4).
    virtual void OnSelectionStarted() {}

    // --- Erweiterungen fuer die Filteransicht ([16] Spalten) ---
    // Breite der linken Leiste (Standard: GutterWidthPx).
    virtual int GutterWidthPx() const;
    // Breite eines Bereichs VOR dem Text einer Zeile (Spalten der
    // Filteransicht), der waagerecht mit dem Text rollt; 0 = keiner. Mit
    // Umbruch beginnen auch die Folge-Teilzeilen rechts davon.
    virtual int LinePrefixPx(const DisplayLine& /*line*/) const { return 0; }
    // Zeichnet diesen Bereich fuer die erste Teilzeile einer Zeile ab `left`
    // (bereits um das waagerechte Rollen verschoben; links von TextLeftPx()
    // abgeschnitten). Der Hintergrund ist schon gefuellt; `textY` = y fuer
    // Text in der Grundschrift auf der Grundlinie der Zeile.
    virtual void PaintLinePrefix(HDC /*dc*/, const DisplayLine& /*line*/, int /*left*/, int /*y*/,
                                 int /*rowHeight*/, int /*textY*/, bool /*selected*/) const {}
    // Symbol am Zeilenanfang ([20]): nullopt = der Zeilenstartkreis.
    virtual std::optional<GutterSymbol> GutterSymbolOf(const DisplayLine& /*line*/) const { return std::nullopt; }
    // Vor der eigenen Behandlung jeder Nachricht (Tooltips): true = erledigt
    // mit `result`.
    virtual bool PreviewMessage(UINT /*msg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, LRESULT& /*result*/) {
        return false;
    }
    // Nach jeder Aenderung des waagerechten Rollens.
    virtual void OnHorizontalScrolled() {}
    // Prefix-Breiten haben sich geaendert: Umbruch, Breite, Rollbalken neu.
    // `relayout` = false: ohne OnLayoutChanged() (aus einem Ladevorgang heraus).
    void InvalidateLinePrefixes(bool relayout = true);
    int HorizontalScrollPx() const { return wordWrap_ ? 0 : horizontalScrollPx_; }
    HFONT TextFont() const { return font_; }
    COLORREF TextColor() const { return textColor_; }
    COLORREF BackgroundColor() const { return backgroundColor_; }
    // Farben markierter Zeilen (ohne Fokus heller).
    static COLORREF SelectedBackground(bool focused, COLORREF background);
    static COLORREF SelectedText(bool focused, COLORREF text);
    // F2 fuer die Zeile ab `lineStart`: false = sofort in den Edit-Modus.
    // true = die Ansicht holt die Zeile erst (Folgen anhalten, Sprung,
    // Nachladen) und beginnt den Edit-Modus danach selbst (EnterEditModeAt()).
    virtual bool DeferEditMode(std::int64_t /*lineStart*/) { return false; }
    // Edit-Modus fuer die Zeile ab `lineStart` in ActiveLines() (bzw. die
    // naechste waehlbare); false, wenn sie dort nicht geladen ist.
    bool EnterEditModeAt(std::int64_t lineStart);
    // Markierung/Edit-Modus geaendert: neu zeichnen, Callback melden.
    void NotifySelectionChanged();
    static bool IsSelectableLine(const DisplayLine& line) { return line.selectable; }

    // --- Hilfen fuer die abgeleitete Klasse ---

    // Creates font_ and its metrics on first use - must have run before any
    // DisplayLine can reach the rendering/measurement code (see
    // ResolveFont()).
    void EnsureFont();
    // Verwirft font_ und alles daraus Abgeleitete und zeichnet neu.
    void ResetFontCaches();

    // maxLineWidthPx_ over ActiveLines(), resp. the widest line in `lines`
    // (for an incremental update without rescanning everything).
    void RecomputeMaxLineWidth();
    int MeasureMaxTextWidth(const std::vector<DisplayLine>& lines) const;

    void UpdateHorizontalScrollBar();
    void ScrollHorizontalTo(int newLeftPx);
    int MaxHorizontalScroll() const;

    // Linker Rand des Textes: Leiste mit den Zeilenanfangs-Markierungen,
    // Trennlinie und Abstand ([12] GUI, Phase 6) - und die Breite, die
    // rechts davon fuer Text bleibt.
    int TextLeftPx() const;
    static constexpr int kGutterLinePx = 1;  // Trennlinie rechts der linken Leiste.
    int lastTextLeftPx_ = -1;
    // Index der Zeile unter y (Client-Koordinate) in ActiveLines(); unterhalb
    // der letzten Zeile die letzte, -1 ohne Zeilen.
    int LineIndexAtY(int y) const;
    // y-Position (oberste Teilzeile) der Zeile `index`, relativ zum Fenster.
    int LineTopY(int index) const;
    int ClientWidthPx() const { return clientWidthPx_; }
    int TextAreaWidthPx() const;

    // Lines that fit on screen starting at TopPos() (variable row heights,
    // wrapped lines; at least 1), resp. the highest position that still
    // fills the screen down to the last line of ActiveLines().
    int VisibleLineCount() const;
    ScrollPos MaxTopPos() const;

    ScrollPos TopPos() const { return {topLineIndex_, topRow_}; }
    void SetTopPos(ScrollPos pos) {
        topLineIndex_ = pos.line;
        topRow_ = pos.row;
    }
    // `pos` auf den gueltigen Bereich [0, MaxTopPos()] geklemmt, die
    // Teilzeile auf die Teilzeilen ihrer Zeile.
    ScrollPos ClampTopPos(ScrollPos pos) const;
    // `pos` um `deltaRows` Bildschirmzeilen verschoben (ohne Umbruch: Zeilen).
    // Zeilen ausserhalb von ActiveLines() zaehlen als eine Teilzeile; nicht
    // geklemmt.
    ScrollPos StepRows(ScrollPos pos, int deltaRows) const;
    // Bildschirmzeilen (Teilzeilen) ab TopPos(), die ganz sichtbar sind -
    // fuer Bild auf/ab.
    int VisibleRowCount() const;

    // "Goto Line" ([12] Phase 7): Position, bei der die Zeile `index` (bzw.
    // ihre erste Teilzeile) moeglichst senkrecht mittig steht; ob sie schon
    // ganz sichtbar ist; und beides zusammen - mittig nur, wenn sie nicht
    // ohnehin sichtbar ist ([12]: "Liegt das Ziel ausserhalb des aktuell
    // sichtbaren Bereichs").
    ScrollPos CenteredTopPos(int index) const;
    bool IsLineVisible(int index) const;
    void ShowIndexCentered(int index);

    // Mitfuehren der Hauptansicht mit der aktuellen Zeile der Trefferansicht
    // (docs/Decisions.md #35): Position, bei der die Zeile `index` mit ihrem
    // Anfang (erste Teilzeile) sichtbar ist und - soweit neben der ganzen
    // Zeile Platz bleibt - bis zu `contextLines` Zeilen darueber (0: die
    // Zeile steht oben); ob ihre erste Teilzeile ganz sichtbar ist; und
    // beides zusammen - verschoben wird nur, wenn ihr Anfang nicht ohnehin
    // sichtbar ist.
    ScrollPos ContextTopPos(int index, int contextLines) const;
    bool IsLineStartVisible(int index) const;
    void ShowIndexWithContext(int index, int contextLines);

    int ClientHeightPx() const { return clientHeightPx_; }

    // Locates, by binary search (every buffer is kept sorted ascending by
    // fileOffset - each is either a full re-decode or an append/prepend,
    // never reordered), the index of the line closest to `offset` without
    // overshooting past the end - the mechanism behind every "keep the same
    // file position visible across a buffer swap" moment.
    static int FindLineIndexForOffset(const std::vector<DisplayLine>& lines, std::int64_t offset);

    // The file offset of the line at `index`, clamped into `lines`' valid
    // range - 0 for an empty `lines` (std::clamp() itself requires lo <=
    // hi, so `index` cannot simply be clamped against [0, lines.size()-1]
    // when lines.size() is 0).
    static std::int64_t OffsetAtClampedIndex(const std::vector<DisplayLine>& lines, int index);

    HWND hwnd_ = nullptr;
    int topLineIndex_ = 0;       // index into ActiveLines().
    int topRow_ = 0;             // Teilzeile von topLineIndex_ (nur mit Umbruch > 0).
    int maxLineWidthPx_ = 0;     // measured over ActiveLines() only - see RecomputeMaxLineWidth().
    int horizontalScrollPx_ = 0;

private:
    HFONT gutterUiFont_ = nullptr;
    mutable GutterNumberFont gutterNumberFont_;
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void OnCreate();
    void OnDestroy();
    void OnSize(int width, int height);
    void OnPaint();
    void OnVScroll(WPARAM wParam);
    void OnHScroll(WPARAM wParam);
    void OnKeyDown(WPARAM key);
    void OnMouseWheel(short wheelDelta);

    // Text-Highlighting-Rendering (docs/Decisions.md #18): ein Segment-Stil
    // ist weiterhin optional-feldig (siehe StyledSegment) - erst hier, beim
    // tatsaechlichen Zeichnen, werden fehlende Felder gegen font_/
    // textColor_/backgroundColor_ aufgeloest. `FontKey` identifiziert eine
    // konkrete GDI-Schriftart (Familie + Punktgroesse + Dekoration);
    // ResolveFont() erzeugt sie lazy per CreateFontIndirectW() und haelt sie
    // im Cache fuer die Fensterlebensdauer (Freigabe in OnDestroy()) - die
    // Anzahl unterschiedlicher, tatsaechlich benutzter Stile ist durch die
    // Regelanzahl begrenzt, nie durch die Zeilenzahl.
    struct FontKey {
        std::wstring family;
        int pointSizeTenths = 0;  // Punktgroesse * 10, um float-Rundung als Map-Key zu vermeiden.
        Decoration decoration = Decoration::None;
        bool operator<(const FontKey& other) const;
    };
    // const, weil auch von der (const) Scroll-Arithmetik ueber
    // EnsureLineMetricsCached() erreicht - highlightFontCache_ ist deshalb
    // `mutable` (ein reiner Speicher-Cache, keine beobachtbare Zustands-
    // aenderung). EnsureFont() wird hier bewusst NICHT aufgerufen - font_ ist
    // zu diesem Zeitpunkt immer schon gueltig (siehe EnsureFont()).
    HFONT ResolveFont(const HighlightStyle& style) const;

    // Die (ggf. erst jetzt per segmentProvider_ berechneten) Segmente einer
    // Zeile - siehe DisplayLine::segments.
    const std::vector<StyledSegment>& SegmentsOf(const DisplayLine& line) const;
    // Der Hintergrund, mit dem die Flaeche hinter dem Text einer Zeile bis
    // zum rechten Rand gefuellt wird - nur mit
    // wholeLineToEdge_ und einer treffenden G-Regel mit
    // Hintergrund, sonst leer.
    std::optional<COLORREF> LineFillOf(const DisplayLine& line) const;
    // Zeichnet Teilzeile `row` von `line` (ohne Umbruch: die ganze Zeile).
    void DrawRow(HDC dc, int y, const DisplayLine& line, int row, int width, bool selected);
    // Zeichen [start, end) einer Zeile mit den Format-Segmenten `segments`
    // (SegmentsOf(), ggf. mit SelectionMatchSegments() ueberlagert) ab x.
    int DrawStyledRow(HDC dc, int y, const DisplayLine& line, const std::vector<StyledSegment>& segments, int originX,
                       std::size_t start, std::size_t end, int x, int width);
    // [22] Hervorhebung des im Edit-Modus markierten Texts an anderen
    // Stellen: der markierte Text (genau ein Bereich, nicht nur Leerraum),
    // sonst leer - zu Beginn jedes Zeichnens neu bestimmt.
    std::wstring SelectionMatchText() const;
    // Die Segmente der Zeile, an den Fundstellen von selectionMatch_ mit
    // dem Hintergrund aus den Einstellungen; false = keine Fundstelle.
    bool SelectionMatchSegments(const DisplayLine& line, std::vector<StyledSegment>& out) const;

    // Umbruch (siehe DisplayLine::wrapBreaks): Anzahl Teilzeilen einer Zeile
    // (ohne Umbruch 1) und deren Gesamthoehe. MeasureCharWidths() misst
    // jedes Zeichen in der Schrift seines Format-Segments.
    void EnsureWrapCached(const DisplayLine& line, HDC dc) const;
    std::vector<int> MeasureCharWidths(const DisplayLine& line, HDC dc) const;

    // [24] Text mit Sonderzeichen (Tab, Steuerzeichen, unsichtbare
    // Unicode-Zeichen) in der gerade gewaehlten Schrift messen bzw. zeichnen
    // - ohne Sonderzeichen genau ein GetTextExtentPoint32W()/ExtTextOutW().
    // `selectionColors`: die Farben im DC sind Markierungs- bzw.
    // Fundstellen-Farben - Kaestchen und Tab-Pfeil folgen ihnen dann statt
    // eigener Farben.
    // forceBox: immer als Kuerzel-Kaestchen (Zeilenende-Marker, auch im
    // Modus "Replacement").
    // atX: Position im Zeilentext (Tabstopps).
    int SpecialWidth(HDC dc, const specialchars::Hit& hit, bool forceBox = false, int atX = 0) const;
    // [24] Phase 6: Tabstopp-Raster in Pixeln (gecacht) und Anfang einer
    // Teilzeile im Zeilentext.
    int TabStopPx() const;
    int RowOrigin(const DisplayLine& line, int row) const;
    void DrawSpecial(HDC dc, int x, int y, int width, const specialchars::Hit& hit, const RECT* clip,
                     bool selectionColors, bool forceBox = false) const;
    // [24] Phase 3: Zeilenende-Marker in der Grundschrift (font_ muss
    // gewaehlt sein); 0 ohne Marker.
    int LineEndWidth(HDC dc, const DisplayLine& line) const;
    void DrawLineEnd(HDC dc, int x, int y, const DisplayLine& line, const RECT& clip, bool selectionColors) const;
    // Kaestchen-Schrift zu `runFont` (ControlBoxFontPercent), gecacht.
    HFONT BoxFont(HFONT runFont) const;
    void ClearBoxFonts();
    specialchars::Options SpecialOptions() const { return {special_.mode, special_.formatChars}; }
    int RowCount(const DisplayLine& line, HDC dc = nullptr) const;
    int LineTotalHeightPx(const DisplayLine& line, HDC dc = nullptr) const;

    // Variable Zeilenhoehe (docs/Decisions.md #18, Nachtrag "variable
    // Zeilenhoehe"): fuellt DisplayLine::cachedHeightPx/
    // cachedBaselineOffsetPx einmalig. Fast-Path fuer unstilisierte Zeilen
    // (SegmentsOf(line).empty()): Hoehe ist trivial lineHeightPx_/fontAscentPx_,
    // keine GDI-Messung noetig. Sonst: ueber alle in der Zeile tatsaechlich
    // benutzten Fonts (ResolveFont()) TEXTMETRICW einholen und Ascent/
    // Descent GETRENNT maximieren (nicht nur tmHeight insgesamt - sonst
    // verschiebt sich die gemeinsame Grundlinie falsch). `dc` optional
    // (nullptr = eigenes GetDC(hwnd_)/ReleaseDC()) - Aufrufer mit bereits
    // vorhandenem DC (Rendering) vermeiden so ein zusaetzliches GetDC-Paar
    // pro Zeile.
    void EnsureLineMetricsCached(const DisplayLine& line, HDC dc = nullptr) const;
    int LineHeightPx(const DisplayLine& line, HDC dc = nullptr) const;
    int LineBaselineOffsetPx(const DisplayLine& line, HDC dc = nullptr) const;

    // Vorwaerts-/Rueckwaerts-Zeilenzaehlung ueber variable Hoehen - die
    // Grundlage von VisibleLineCount()/MaxTopIndex(). Beide zaehlen
    // mindestens eine Zeile, auch wenn schon die erste allein budgetPx
    // sprengt.
    int CountLinesForward(ScrollPos start, int budgetPx) const;
    // `lastIndex`: die Zeile, die unten abschliessen soll (-1: die letzte).
    ScrollPos FindTopPosForBottom(int budgetPx, int lastIndex = -1) const;
    // max(1, clientHeightPx_/lineHeightPx_) - nur Fallback fuer
    // ActiveLines().empty() (z.B. direkt nach Create()), wo es nichts zu
    // durchlaufen gibt.
    int FlatLineCountEstimate() const;

    // --- Markieren (Phase 7) ---
    // Index der Zeile unter y (Client-Koordinate) in ActiveLines(); unterhalb
    // der letzten Zeile die letzte, -1 ohne Zeilen.
    // [fileOffset, fileOffset der Folgezeile) - siehe LineSelection.
    LineSelection::Range LineRangeAt(int index) const;
    // Naechste markierbare Zeile ab `index` in Richtung `step` (+1/-1), -1
    // wenn keine.
    int SelectableIndexFrom(int index, int step) const;
    void OnMouseDown(int x, int y, WPARAM keys, bool rightButton);
    void OnMouseMove(int x, int y);
    void OnMouseUp();
    void OnDoubleClick(int x, int y, WPARAM keys);
    // [19] Doppel-/Dreifachklick im Edit-Modus: das Wort an der Klickstelle
    // markieren (`whitespaceOnly`: nur Whitespace trennt).
    void SelectEditWord(int index, int x, int y, bool whitespaceOnly, bool additional);
    bool IsTripleClick(int x, int y) const;
    void EndDrag();
    void OnDragTimer();
    void ExtendSelectionToIndex(int index, bool keepOthers);
    // Shift+Cursor/Seite: die aktuelle Zeile um `delta` Zeilen bewegen.
    void ExtendSelectionBy(int delta, bool keepOthers);
    // Cursor/Seite ohne Shift/Ctrl (docs/Decisions.md #35): die aktuelle
    // Zeile um `delta` Zeilen bewegen und nur sie markieren. Ohne aktuelle
    // Zeile beginnt sie bei der obersten sichtbaren.
    void MoveCurrentLineBy(int delta);
    void EnsureLineVisible(int index);

    // --- Edit-Modus (Phase 8) ---
    void EnterEditMode(int index, std::size_t caret);
    // Index der Edit-Zeile in ActiveLines(), -1 wenn nicht geladen.
    int EditLineIndex() const;
    // x-Position jeder Caret-Position 0..text.size() ab Zeilenanfang (ohne
    // Einzug), in den Schriften der Laeufe gemessen - fuer die Edit-Zeile
    // zwischengespeichert.
    const std::vector<int>& EditCharX(const DisplayLine& line) const;
    std::vector<std::size_t> EditBreaks(const DisplayLine& line) const;
    // x einer Caret-Position relativ zum Anfang ihrer dargestellten Zeile
    // (inkl. Einzug), und umgekehrt die naechste Position zu einem x.
    // Bei Umbruch ist die Position hinter dem letzten Zeichen einer
    // dargestellten Zeile dieselbe wie der Anfang der naechsten - `atRowEnd`
    // (editCaretAtRowEnd_) sagt, an welchem der beiden Enden das Caret steht.
    std::size_t EditCaretRow(const DisplayLine& line, std::size_t pos, bool atRowEnd) const;
    int EditRowX(const DisplayLine& line, std::size_t pos, bool atRowEnd) const;
    std::size_t EditPosNearX(const DisplayLine& line, std::size_t row, int rowX, bool* atRowEnd = nullptr) const;
    // Caret-Position unter einem Client-Punkt (auf die Edit-Zeile geklemmt).
    std::size_t EditPosAt(int index, int x, int y, bool* atRowEnd = nullptr) const;
    bool OnEditKey(WPARAM key, bool shift, bool ctrl);
    void MoveEditCaret(std::size_t pos, bool extend, bool keepDesiredX, bool atRowEnd = false);
    void EnsureCaretVisible();
    void UpdateCaret();
    void PaintEditOverlay(HDC dc, int lineY, const DisplayLine& line, int width, int height);

    void ResizeBackBuffer(int width, int height);
    void ReleaseBackBuffer();
    void PaintToBackBuffer(HDC dc, int width, int height);
    void PaintGutter(HDC dc, int height, const std::vector<std::pair<int, const DisplayLine*>>& markers) const;

    HFONT font_ = nullptr;
    std::wstring fontFace_;  // leer = DefaultFontFace().
    COLORREF textColor_ = kDefaultTextColor;
    COLORREF backgroundColor_ = kDefaultBackgroundColor;
    Decoration baseDecoration_ = Decoration::None;
    // Doppelt durchgestrichen/gesperrt gibt es nur im formatierten Pfad.
    bool baseNeedsStyledPath_ = false;
    int fontPointSize_ = kDefaultFontPointSize;
    int extraLineSpacingPx_ = 0;
    int fontLineHeightPx_ = 0;  // ohne extraLineSpacingPx_.
    int lineHeightPx_ = 0;      // inkl. extraLineSpacingPx_.
    int charWidthPx_ = 0;
    // font_'s ascent (TEXTMETRICW::tmAscent) - the reference baseline offset
    // within a row that every highlighted run aligns to ("gemeinsame
    // Grundlinie" per [10]), see DrawStyledLine().
    int fontAscentPx_ = 0;
    // Einzug der Folgezeilen beim Umbruch: wrapIndentChars_ x die Breite von
    // "W" in font_ ([12] GUI, Phase 6; [14] konfigurierbar).
    int wrapIndentPx_ = 0;
    int wrapIndentChars_ = 2;
    // Siehe SetTabWidthChars().
    int tabWidthChars_ = 4;
    bool tabStops_ = true;         // [24] Phase 6
    mutable int tabStopPx_ = -1;  // -1 = neu messen
    bool wholeLineToEdge_ = true;

    bool wordWrap_ = false;
    // Siehe DisplayLine::wrapGeneration.
    int wrapGeneration_ = 0;

    LineSelection selection_;
    SelectionChangedCallback selectionChangedCallback_;
    ContextMenuCallback contextMenuCallback_;
    bool dragging_ = false;
    int dragY_ = 0;           // letzte Mausposition beim Ziehen (Client-y).
    bool busy_ = false;
    GripCallback gripCallback_;
    bool gripVisible_ = false;
    bool gripDragging_ = false;
    RECT GripRect() const;
    void PaintGrip(HDC dc) const;
    // Zeitpunkt (GetTickCount64) der letzten ESC-Taste, 0 nach jeder anderen
    // Taste - fuer "2x ESC verwirft die Markierung".
    ULONGLONG lastEscapeMs_ = 0;

    // Edit-Modus (Phase 8).
    std::optional<std::int64_t> editKey_;
    CharSelection charSelection_;
    std::wstring selectionMatch_;  // siehe SelectionMatchText().
    std::optional<std::int64_t> findMarkKey_;  // siehe SetFindMark().
    FindMarkProvider findMarkSpans_;
    int editDesiredX_ = -1;      // fuer Cursor hoch/runter; -1 = aus dem Caret.
    bool editCaretAtRowEnd_ = false;  // siehe EditCaretRow().
    bool editDragging_ = false;
    int dragX_ = 0;
    int caretHeight_ = 0;        // 0 = kein Caret erzeugt.
    linecaret::SeparatorTest wordSeparator_;
    mutable std::vector<int> editCharX_;
    mutable std::int64_t editCharXKey_ = -1;
    mutable std::size_t editCharXSize_ = 0;
    mutable int editCharXGeneration_ = -1;
    // "Langsamer Doppelklick" (zweiter Klick auf die als einzige markierte
    // Zeile nach Ablauf der Doppelklickzeit, ohne Ziehen).
    ULONGLONG lastClickMs_ = 0;
    std::int64_t lastClickKey_ = -1;
    bool slowEditPending_ = false;
    int clickX_ = 0;
    int clickY_ = 0;
    // [19] Dreifachklick: Zeitpunkt/Stelle des letzten Doppelklicks, der im
    // Edit-Modus ein Wort markiert hat (0 = keiner).
    ULONGLONG wordClickMs_ = 0;
    int wordClickX_ = 0;
    int wordClickY_ = 0;

    VerticalAlignment verticalAlignment_ = VerticalAlignment::SharedBaseline;
    SegmentProvider segmentProvider_;

    mutable std::map<FontKey, HFONT> highlightFontCache_;
    // [24] Schriften der Kuerzel-Kaestchen je Laufschrift.
    mutable std::map<HFONT, HFONT> boxFontCache_;
    SpecialCharSettings special_;

    int clientWidthPx_ = 0;
    int clientHeightPx_ = 0;

    // Double-buffer to avoid flicker: WM_ERASEBKGND is suppressed, and
    // WM_PAINT repaints every pixel of this buffer from scratch before
    // blitting it in one BitBlt(). Recreated whenever the client area size
    // changes. (Unrelated to the manual-window "double buffering" of
    // TextViewControl - docs/Decisions.md #15 - that one is about not
    // disrupting the visible scroll position while a background disk read
    // is in flight.)
    HDC backBufferDc_ = nullptr;
    HBITMAP backBufferBitmap_ = nullptr;
    HBITMAP backBufferOldBitmap_ = nullptr;
    int backBufferWidthPx_ = 0;
    int backBufferHeightPx_ = 0;
};

}  // namespace avtail
