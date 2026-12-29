#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <initializer_list>
#include <map>
#include <utility>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ActivityMeter.h"
#include "AppSettings.h"
#include "FileTab.h"
#include "FilterDropDown.h"
#include "FilterInputModel.h"
#include "FilterLibrary.h"
#include "SearchInput.h"

namespace avtail {

// Kopf- und Eingabebereich der Filteransicht ([12] GUI (in Phasen).md,
// Phase 9; docs/Decisions.md #33). Ein eigenes Fenster zwischen Trenner und
// Trefferansicht mit zwei Zeilen:
// - Kopfzeile: Statussymbol und Aktivitaetsanzeige (gezeichnet, 30 % groesser
//   als im Reiter), Start/Neu starten, Pause/Fortsetzen, Stopp, Clear,
//   "Filter Tail", "Follow", nach einem Trenner "Word Wrap" (Umbruch der
//   Trefferansicht), das Statuslabel (fuellt den Rest; Tooltip, Kontextmenue
//   "Copy") und rechts der Button zum Ein-/Ausklappen.
// - Eingabezeile: Favorites..., Add, die Eingabezeile (fuellt den Rest) mit
//   Stift und Listen-Button, rechts davon Regex|Textsearch, Ignore Case,
//   Whole word, Invert match (Rueckfrage zur Anordnung: Optionen rechts).
// Eingeklappt ist nur die Kopfzeile sichtbar.
//
// Das Panel kennt keine Engine: es meldet Bedienungen als Command, und
// FileTab gibt ihm per Update() den Zustand zurueck.
class FilterPanel {
public:
    enum class Command {
        Start,
        PauseResume,
        Stop,
        Clear,
        TailToggled,
        FollowChanged,   // "Follow Filter Tail" umgeschaltet.
        Collapse,
        Favorites,
        AddFavorite,
        EditGroup,
        DropDown,
        InputChanged,    // Text oder Option geaendert.
        WordWrapToggled, // Umbruch der Trefferansicht umgeschaltet.
        SpoolClicked,    // [18] Klick auf die Spool-Anzeige (quittiert "gestoppt").
    };
    using CommandCallback = std::function<void(Command command)>;

    enum class Run { Ready, Running, Paused };

    struct HeaderState {
        TabIndicators::Filter symbol = TabIndicators::Filter::None;
        bool symbolPaused = false;  // Symbol grau (Rueckfrage 6).
        int litBars = ActivityMeter::kIdle;
        Run run = Run::Ready;
        bool resumeEnabled = true;     // "Fortsetzen" erlaubt (Konfiguration unveraendert).
        bool highlightRestart = false; // alternative Konfigurationsoption.
        bool stopEnabled = false;
        std::wstring status;
        bool statusError = false;      // rote Fehleranzeige.
        bool expanded = false;
        bool addEnabled = false;
        bool wordWrap = false;         // Umbruch der Trefferansicht.
        // [18] Spool-Anzeige rechts in der Kopfzeile - leer: kein Spool.
        std::wstring spoolText;
        std::wstring spoolTip;
        bool spoolStopped = false;  // von selbst gestoppt, noch nicht quittiert.
    };

    // "Follow Filter Tail" (Button mit drei Zustaenden): Auto = Symbol mit
    // "A" (Standard), Always = gedrueckt, Never = Symbol mit Querstrich.
    enum class Follow { Auto, Always, Never };

    // Optionen der Eingabe - auch fuer die Hotkeys Alt+R/T/C/W/I.
    enum class Option { Regex, Text, IgnoreCase, WholeWord, Invert };

    // Beschriftung der Buttons: Symbol, Text oder beides - eine
    // Konfigurationsoption ([12]), in der Kopfzeile je Button.
    enum class Labels { Icon, Text, Both };

    FilterPanel() = default;
    ~FilterPanel();

    FilterPanel(const FilterPanel&) = delete;
    FilterPanel& operator=(const FilterPanel&) = delete;

    // `uiFont`: Schrift der Bedienelemente, `inputFont`: der Eingabezeile
    // (Monospace); beide gehoeren dem Aufrufer.
    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont);
    void SetCommandCallback(CommandCallback callback) { callback_ = std::move(callback); }

    HWND Handle() const { return hwnd_; }
    HWND InputHandle() const;
    int HeaderHeight() const { return headerHeight_; }
    int FullHeight() const { return headerHeight_ + inputHeight_; }
    // Positioniert das Panel; `withInput`: Eingabezeile sichtbar (ausgeklappt).
    void SetBounds(int x, int y, int width, bool withInput);

    void Update(const HeaderState& state);

    // Text und Optionen der Eingabe.
    FilterEntry Entry() const;
    void SetEntry(const FilterEntry& entry);
    bool IsTailChecked() const;
    void SetTailChecked(bool checked);
    void ToggleOption(Option option);
    Follow FollowMode() const;
    // Naechster Zustand wie per Klick (Hotkey Shift+F7): Automatik ->
    // immer -> nie -> Automatik.
    void CycleFollow();
    void FocusInput();
    // Die Eingabezeile blinkt 3x auf (Add mit fehlerhaftem Ausdruck).
    void FlashInput();

    // --- Eingabeverhalten (Schritt 4) ---
    // Programmweite Filterdaten fuer Liste und Autovervollstaendigung.
    void SetLibrary(FilterLibrary* library);
    // Die Liste ein-/ausklappen (Listen-Button, Alt+Cursor runter).
    void ToggleList();
    void RefreshList();
    // Die aktuelle Eingabe als Gruppe: die aus der Liste gewaehlte (auch mit
    // mehreren Eintraegen), sonst ein Eintrag aus Text und Optionen.
    FilterGroup CurrentGroup() const;
    // [17] Zeigt `group` als Ausgangsstand der Eingabe (Duplikat eines Tabs).
    void LoadGroup(const FilterGroup& group);
    // [20] Ergebnis des Gruppendialogs: wie aus der Liste gewaehlt.
    void ChooseGroup(const FilterGroup& group, bool favorite);
    // Nach einem Filterstart beginnt eine neue Editiersitzung.
    void OnRunStarted();
    // [14] Geaenderte Einstellungen (Beschriftung der Buttons).
    void RefreshSettings();

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateImages();
    HIMAGELIST BuildImageList() const;
    HWND CreateToolbar(const std::vector<TBBUTTON>& buttons);
    void CreateButtonBars();
    void Layout();
    void Paint(HDC dc);
    void OnCommand(int id);
    void Fire(Command command);
    void SyncTailButtons();  // Symbole/gedrueckt nach tailChecked_/follow_.
    std::wstring TooltipFor(int command) const;
    void SetButton(HWND toolbar, int command, int image, UINT textId);
    // Feste Breite fuer einen Button, der Symbol/Text wechselt: die groesste
    // der angegebenen Fassungen (Symbol, Text-ID); danach die erste.
    void FixButtonWidth(HWND toolbar, int command, std::initializer_list<std::pair<int, UINT>> looks);

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT inputFont_ = nullptr;
    HIMAGELIST images_ = nullptr;
    int iconSize_ = 16;

    Labels LabelOf(int command) const;  // Kopfzeile: Beschriftung eines Buttons.
    int HeaderRowHeight() const;        // Hoehe der Kopfzeile nach ihren Buttonleisten.

    AppSettings::FilterHeaderLabels headerLabels_;  // Kopfzeile, je Button ([14]).
    Labels inputLabels_ = Labels::Icon;  // Eingabezeile ([14]).
    // Kopfzeile.
    HWND headerBar_ = nullptr;    // Start, Pause, Stopp, Clear.
    std::map<int, int> fixedWidths_;  // Command -> feste Breite (FixButtonWidth()).
    HWND tailBar_ = nullptr;      // Filter Tail, Follow Filter Tail.
    bool tailChecked_ = false;    // [12] Rueckfrage 1: Standard kein Tail.
    Follow follow_ = Follow::Auto;
    HWND collapseBar_ = nullptr;  // Ein-/Ausklappen.
    HWND wrapBar_ = nullptr;      // Trenner, Word Wrap.
    // Eingabezeile.
    HWND favoritesBar_ = nullptr; // Favorites..., Add.
    std::unique_ptr<SearchInput> input_;  // Eingabezeile mit Stift, Liste und Optionen.
    HWND tooltip_ = nullptr;      // Statussymbol, Aktivitaet, Statuslabel.

    int headerHeight_ = 0;
    int inputHeight_ = 0;
    int width_ = 0;
    bool withInput_ = false;
    int boundsX_ = 0;
    int boundsY_ = 0;
    bool layoutDone_ = false;
    RECT indicatorFrame_{};  // gerundeter Rahmen um Symbol und Aktivitaetsanzeige.
    RECT symbolRect_{};
    RECT meterRect_{};
    RECT statusRect_{};
    RECT spoolRect_{};  // [18] Spool-Anzeige; leer ohne Spool.

    HeaderState state_;
    bool initialized_ = false;
    bool updating_ = false;
    std::vector<std::wstring> texts_;  // muessen fuer die Toolbar-Controls bestehen bleiben.
    CommandCallback callback_;

};

}  // namespace avtail
