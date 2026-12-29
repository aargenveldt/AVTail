#pragma once

#include <windows.h>

#include <optional>
#include <string>

#include "ActivityMeter.h"
#include "EncodingChoice.h"
#include "Matcher.h"
#include "SettingsModel.h"

namespace avtail {

// Die Einstellungen des Konfigurationsdialogs in typisierter Form ([14];
// docs/Decisions.md #45) - so liest sie die Anwendung. Erzeugt aus den
// Textwerten des Katalogs (SettingsCatalog.h); die Standardwerte hier sind
// die des Katalogs.
//
// CurrentSettings() gilt programmweit und wird nur auf dem UI-Thread
// gelesen und (beim OK/Apply des Dialogs) ersetzt.
struct AppSettings {
    // General.
    int tabPosition = 0;  // TabStrip::Position: Top, Bottom, Left, Right.
    int tabNameMaxChars = 30;
    bool middleClickClosesTab = true;
    // [17] Zweite Ansicht: leere Ansicht automatisch ausblenden, Farbe des
    // Rahmens der fokussierten Ansicht.
    bool autoHideEmptyView = false;
    COLORREF focusFrameColor = RGB(0x00, 0x78, 0xD7);
    int recentFilesCount = 15;
    int recentPathMaxChars = 50;
    bool dialogsOptimizedSize = false;
    // [15] Phase 3: Aenderungen anderer Instanzen an der Konfigurationsdatei
    // automatisch uebernehmen; Hinweis als Toast (sonst nur im Log).
    bool configAutoReload = true;
    bool configReloadToast = true;
    // [23] Hilfe und Cheat-Sheets: Schriftgroesse (Zoom in %), Cheat-Sheets
    // immer im Vordergrund, ESC schliesst die Fenster.
    int helpZoomPercent = 100;
    bool cheatSheetsOnTop = false;
    bool helpEscCloses = true;

    // Opening Files.
    bool followTailOnOpen = true;
    bool askForDuplicates = false;
    unsigned confirmThreshold = 50;

    // Display (Programmstandard; ein Konfigurationssatz kann ihn ersetzen).
    std::wstring fontFace;  // leer = automatisch (TextViewBase::DefaultFontFace()).
    int fontPointSize = 10;
    int lineSpacingPx = 0;
    std::optional<COLORREF> textColor;        // leer = COLOR_WINDOWTEXT.
    std::optional<COLORREF> backgroundColor;  // leer = COLOR_WINDOW.
    bool wordWrap = false;
    bool filterWordWrap = false;
    int wrapIndentChars = 2;
    int tabWidthChars = 4;  // Tab-Zeichen = so viele Leerzeichen (0-24).
    bool tabStops = true;   // [24] Phase 6: TabMode "TabStops" (sonst "FixedWidth").
    // [24] Anzeige von Steuerzeichen (Programmstandard; ein
    // Konfigurationssatz und das View-Menue je Tab koennen abweichen).
    int controlCharMode = 2;  // 0 Off, 1 Replacement, 2 Abbreviation.
    std::wstring controlCharReplacement = L"\u00BF";
    bool showUnicodeFormatChars = true;
    bool showTabArrows = false;
    bool showLineEnds = false;
    bool wholeLineToEdge = true;
    bool verticalCentered = false;

    // Follow Tail.
    COLORREF followColor = RGB(0x4C, 0xAF, 0x50);
    COLORREF pausedColor = RGB(0xFF, 0xC1, 0x07);
    bool pausedBanner = true;
    bool pausedTabMarker = true;
    int followFilterTail = 0;  // FilterPanel::Follow: Auto, Always, Never.

    // Toolbar.
    ToolbarLayout toolbar = DefaultToolbarLayout();
    // Kopfzeile der Filteransicht, je Button.
    struct FilterHeaderLabels {
        ButtonLabel start = ButtonLabel::IconAndText;
        ButtonLabel pause = ButtonLabel::IconAndText;
        ButtonLabel stop = ButtonLabel::IconAndText;
        ButtonLabel clear = ButtonLabel::IconAndText;
        ButtonLabel tail = ButtonLabel::IconAndText;
        ButtonLabel follow = ButtonLabel::IconAndText;
        ButtonLabel wordWrap = ButtonLabel::Icon;

        bool operator==(const FilterHeaderLabels&) const = default;
    };
    FilterHeaderLabels filterHeaderLabels;
    ButtonLabel filterInputLabels = ButtonLabel::Icon;

    // Filter.
    int filterHistorySize = 50;
    int filterSyncContextLines = 3;
    // [22] Filteransicht ein-/ausklappen zusaetzlich zu F8 auch mit F4.
    bool filterViewKeyF4 = false;
    bool collapsedKeepsHeader = true;
    bool pausedChangeHighlightsRestart = false;
    int filterMaxResultsMiB = 8;
    // [16] Spalten der Filteransicht (Startwerte je Tab; Spaltenkopf-Menue
    // und Ctrl+L aendern sie nur fuer den Tab).
    bool filterColumnLine = true;
    bool filterColumnTime = true;
    bool filterColumnGroups = true;
    bool filterTextOnly = false;
    bool filterCopyLineTextOnly = false;
    bool filterLineCountPass = true;
    int filterGroupScope = 0;  // FilterGroupScope: AllExpressions, MainExpression.
    int filterMaxGroupColumns = 6;
    int filterTimeFormat = 0;       // 0 = Datum und Uhrzeit, 1 = nur Uhrzeit.
    int filterTimeStepMs = 1000;    // 1000 oder 100.
    int filterColumnWidthMode = 1;  // 0 = minimal, 1 = optimal, 2 = Startwert in Pixel.
    int filterColumnWidthPx = 80;
    // [18] Sicherungen des Spools.
    int spoolMaxFileMiB = 100;
    int spoolMaxHours = 24;           // 0 = ohne Grenze.
    int spoolMinFreeDiskMiB = 10240;  // 0 = keine Pruefung.
    // [20] Scoped group: Vorgaben der Failsafes, Toast bei einem Abbruch.
    int scopedMaxLines = 1000;
    int scopedMaxOpenGroups = 20;
    bool scopedAbortToast = true;

    // Highlighting & Search.
    int highlightHistorySize = 50;
    // [22] Treffer-Cache der Suche je Ansicht und Datei (0 = aus).
    int findCacheSize = 100;
    // [22] Hintergrund der Stellen, die dem im Edit-Modus markierten Text
    // gleichen (helles Gruengelb).
    COLORREF selectionMatchBackground = RGB(0xE2, 0xF5, 0xA3);
    // [22] Hintergrund der Fundstellen in der Trefferzeile einer Suche
    // (helles Orange).
    COLORREF findMatchBackground = RGB(0xFF, 0xC8, 0x7A);
    WordBoundaryConfig wordBoundaries;

    // Encoding & Line Endings.
    EncodingChoice defaultEncoding;
    bool fallbackUtf8 = false;  // sonst ANSI.
    unsigned ansiCodePage = 0;
    int lineEnding = 0;  // CrLf, Lf, Cr.

    // Copy.
    std::int64_t copyConfirmBytes = std::int64_t{100} << 20;
    std::size_t copyHtmlMaxChars = std::size_t{10} << 20;

    // Diagnostic Logging: die Registry-Werte unter ...\Logging liest der
    // Programmstart selbst (Startup.cpp); hier nur, was zur Laufzeit gilt.
    bool crashDump = true;
    bool loggingEnabled = false;  // nur fuer den Wechsel zur Laufzeit ([14]).

    // Advanced: Buffers ([14] Stufe C). Die Grenzen untereinander (Abstand
    // hoechstens ein Viertel des Fensters) setzt ToAppSettings() durch.
    std::size_t followWindowBytes = std::size_t{1} << 20;
    std::int64_t followLinesBudgetBytes = std::int64_t{4} << 20;
    std::size_t manualWindowBytes = std::size_t{1} << 20;
    std::int64_t manualReloadMarginBytes = 100 * 1024;
    int manualMaxEmptyReloads = 5;
    std::size_t maxLineBytes = std::size_t{8} << 20;
    std::size_t filterViewWindowHits = 600;
    std::size_t filterViewTextBudgetBytes = std::size_t{2} << 20;
    std::size_t filterViewReloadMarginRows = 100;

    // Advanced: Timing & Activity. Die Stufen sind aufsteigend sortiert.
    int pollIntervalMs = 100;
    int deletedDebounceCycles = 3;
    int indicatorRefreshMs = 500;
    int toastVisibleMs = 6000;
    int selectionDragScrollMs = 60;
    int tabDragScrollMs = 150;
    int doubleEscapeMs = 1000;
    int tripleEscapeMs = 1500;
    int configReloadDelayMs = 300;  // [15] Phase 3: Entprellen.
    ActivityMeter::Config tabActivity;
    ActivityMeter::Config filterActivity;

    // Advanced: Colors & Markers ([20]: konstante Breite; markerDiameterPx
    // ist die Hoehe aller Symbole im Gutter).
    COLORREF gutterColor = RGB(96, 96, 96);
    // [24] Kuerzel-Kaestchen und Tab-Pfeil.
    int controlBoxFontPercent = 75;
    std::optional<COLORREF> controlBoxBackground;  // leer = Textfarbe des Laufs.
    std::optional<COLORREF> controlBoxForeground;  // leer = Hintergrundfarbe des Laufs.
    COLORREF tabArrowColor = RGB(0xFF, 0x8C, 0x00);
    COLORREF gutterLineColor = RGB(0, 0, 0);
    COLORREF markerBorderColor = RGB(0, 0, 0);
    COLORREF markerFillColor = RGB(211, 211, 211);
    int gutterWidthPx = 17;
    int markerDiameterPx = 11;
    // [20] Nachtrag: der reine Zeilenanfangskreis (Hauptansicht, Zeilen
    // ohne Treffer) - unauffaelliger als die Treffersymbole.
    int lineMarkerDiameterPx = 6;
    int textPaddingPx = 3;
    COLORREF hitMarkerColor = RGB(128, 128, 128);
    // [20] Symbole im Gutter: Treffer bzw. allgemeines Element, Trigger,
    // Terminator.
    COLORREF hitSymbolColor = RGB(64, 128, 224);
    COLORREF triggerSymbolColor = RGB(40, 170, 70);
    COLORREF terminatorSymbolColor = RGB(220, 50, 50);
    COLORREF referenceSymbolColor = RGB(25, 90, 190);
    COLORREF referencedSymbolColor = RGB(165, 30, 140);
    COLORREF referenceTint = RGB(221, 236, 255);
    COLORREF referencedTint = RGB(250, 226, 246);
};

AppSettings ToAppSettings(const SettingsValues& values);

const AppSettings& CurrentSettings();
const SettingsValues& CurrentSettingsValues();
void SetCurrentSettings(const SettingsValues& values);

}  // namespace avtail
