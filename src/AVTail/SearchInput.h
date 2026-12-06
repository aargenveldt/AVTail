#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "FilterDropDown.h"
#include "FilterInputModel.h"
#include "FilterLibrary.h"

namespace avtail {

// Eingabezeile fuer einen Suchtext/-ausdruck samt Optionen ([12] GUI (in
// Phasen).md, Phase 9 "Eingabebereich"; docs/Decisions.md #33/#34) - aus der
// Filteransicht herausgeloest, damit der Highlighting-Dialog (Phase 10)
// dieselbe Eingabe nutzt: Eingabezeile (Monospace) mit gelbem Stern fuer
// einen gewaehlten Favoriten, optional Stift (Gruppe bearbeiten), Button fuer
// die Ausklappliste (Favoriten und Verlauf), Regex|Textsearch, Ignore Case,
// Whole word, Invert match - mit Autovervollstaendigung, Listenfilter,
// Rueckgaengig, 3x ESC und Kontextmenue ([12] "Eingabeverhalten").
//
// Ein eigenes Kindfenster (WS_EX_CONTROLPARENT: Tab erreicht die Teile).
// Die Optionen stehen rechts neben der Eingabezeile oder - bei wenig
// Platz - rechtsbuendig darueber (SetBounds()).
class SearchInput {
public:
    enum class Event {
        Changed,    // Text oder Option geaendert.
        Submit,     // ENTER (ohne offene Liste).
        EditGroup,  // Stift.
    };
    using EventCallback = std::function<void(Event event)>;

    // Optionen - auch fuer die Hotkeys Alt+R/T/C/W/I.
    enum class Option { Regex, Text, IgnoreCase, WholeWord, Invert };

    struct Config {
        bool groupEditButton = false;  // Stift "Gruppe bearbeiten".
        UINT inputTipId = 0;           // Tooltip der Eingabezeile.
        UINT listTipId = 0;            // Tooltip des Listen-Buttons.
        // Beschriftung der Eingabezeile (mit Mnemonic) - nur bei den
        // Optionen darueber, links in deren Zeile ([12] Phase 11).
        UINT labelId = 0;
    };

    SearchInput() = default;
    ~SearchInput();

    SearchInput(const SearchInput&) = delete;
    SearchInput& operator=(const SearchInput&) = delete;

    // `uiFont`: Schrift der Buttons, `inputFont`: der Eingabezeile
    // (Monospace); beide gehoeren dem Aufrufer.
    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont, const Config& config);
    void SetEventCallback(EventCallback callback) { callback_ = std::move(callback); }

    HWND Handle() const { return hwnd_; }
    HWND EditHandle() const { return edit_; }
    int IconSize() const { return iconSize_; }

    // Hoehe einer Zeile (Eingabezeile bzw. Optionen).
    int RowHeight() const { return rowHeight_; }
    // Breite von Regex|Textsearch samt Abstand und den uebrigen Optionen.
    int OptionsWidth() const;
    // Breite von Stift und Listen-Button.
    int InputButtonsWidth() const;
    // Hoehe bei den Optionen neben bzw. ueber der Eingabezeile.
    int Height(bool optionsAbove) const { return optionsAbove ? 2 * rowHeight_ : rowHeight_; }
    // Positioniert das Fenster (Koordinaten im Elternfenster).
    void SetBounds(int x, int y, int width, bool optionsAbove);

    FilterEntry Entry() const;
    void SetEntry(const FilterEntry& entry);
    void ToggleOption(Option option);
    void Focus();
    // Die Eingabezeile blinkt 3x auf (fehlerhafter Ausdruck).
    void Flash();

    // Programmweite Daten fuer Liste und Autovervollstaendigung.
    void SetLibrary(FilterLibrary* library) { library_ = library; }
    void ToggleList();
    void RefreshList();
    void CloseList();
    // Die aktuelle Eingabe als Gruppe: die aus der Liste gewaehlte (auch mit
    // mehreren Eintraegen), sonst ein Eintrag aus Text und Optionen.
    FilterGroup CurrentGroup() const;
    // Zeigt `group` als Ausgangsstand (ohne Rueckgaengig-Schritt): eine
    // Gruppe mit mehreren Eintraegen grau und "Nur lesen" wie nach der Wahl
    // aus der Liste, sonst ihr Eintrag editierbar. Neue Editiersitzung.
    void LoadGroup(const FilterGroup& group);
    // [20] Wie die Wahl von `group` aus der Liste (mit Rueckgaengig-Schritt):
    // eine Gruppe mit mehreren Eintraegen mit ihrem Namen, "Nur lesen".
    void ChooseGroup(const FilterGroup& group, bool favorite) { SelectGroup(group, favorite); }
    // [20] Nachtrag: die Gruppe, deren Symbol links in der Eingabezeile steht
    // (gewaehlte Gruppe bzw. Treffer der Vervollstaendigung), sonst nullptr.
    const FilterGroup* MarkedGroup() const;
    // Zeigt die Eingabe gerade eine Gruppe mit mehreren Eintraegen ("Nur
    // lesen")?
    bool ShowsMultiGroup() const { return selectedGroup_ && selectedGroup_->IsMulti(); }
    // Beginn einer neuen Editiersitzung (z.B. nach einem Filterstart).
    void BeginSession();
    // [12] Phase 14: der bearbeitete Eintrag ist eine Referenz (1) bzw. wird
    // referenziert (2) - pastellfarbener Hintergrund und das Symbol der
    // Spalte "Ref" links (statt des Sterns); 0 = weder noch.
    void SetReferenceMark(int kind);
    // [20] "Invert match" gesperrt (Trigger, Terminator einer Scoped group):
    // abgehakt und grau; Entry() liefert invert = false.
    void SetInvertLocked(bool locked);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                             DWORD_PTR refData);

    void CreateImages();
    HIMAGELIST BuildImageList(COLORREF glyphColor) const;
    HWND CreateToolbar(const std::vector<TBBUTTON>& buttons);
    HWND OptionBar(int command) const;
    void Layout();
    void OnCommand(int id, int code);
    void Fire(Event event);
    std::wstring TooltipFor(int command) const;
    void UpdateOptionStates();

    EditState CaptureState() const;
    void RestoreState(const EditState& state);
    void SelectGroup(const FilterGroup& group, bool favorite);
    void LeaveReadOnly();
    void OnEditChanged();
    void OnOptionsChanged();
    void AutoComplete();
    void ShowEditContextMenu(POINT screen);
    void UpdateStar();
    void EnableOptions(bool enabled);
    bool OnEditKeyDown(WPARAM key);
    void OnEscape();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT inputFont_ = nullptr;
    Config config_;
    HIMAGELIST images_ = nullptr;
    // Ausgegraute Fassung: die gezeichneten Glyphen sind fast schwarz, die
    // automatische Graudarstellung der Toolbar laesst sie unveraendert.
    HIMAGELIST disabledImages_ = nullptr;
    int iconSize_ = 16;
    int rowHeight_ = 0;
    int width_ = 0;
    bool optionsAbove_ = false;

    HWND label_ = nullptr;         // Config::labelId.
    HWND edit_ = nullptr;
    HWND star_ = nullptr;          // gelber Stern im Rand der Eingabezeile (Kind des Edit-Controls).
    HICON starIcon_ = nullptr;
    HICON referenceIcons_[2] = {};  // Referenz, referenziert (Phase 14).
    // [20] Nachtrag: Symbol der Gruppe (mehrere Ausdruecke bzw. Scoped group)
    // links in der Eingabezeile, solange die Eingabe fuer eine Gruppe steht.
    HWND groupMark_ = nullptr;
    HICON groupIcons_[2] = {};  // Liste, Scoped group.
    int referenceMark_ = 0;
    HWND inputButtons_ = nullptr;  // (Stift,) Liste.
    HWND modeBar_ = nullptr;       // Regex|Textsearch.
    HWND optionsBar_ = nullptr;    // Ignore Case, Whole word, Invert.
    HWND tooltip_ = nullptr;       // Eingabezeile.
    std::vector<std::wstring> texts_;  // muessen fuer die Toolbar-Controls bestehen bleiben.

    bool updating_ = false;       // SetEntry() setzt Steuerelemente - keine Events.
    bool wholeWordKept_ = false;  // "Whole word" bei Regex abgehakt, bei Textsuche wieder an.
    bool invertLocked_ = false;   // [20] SetInvertLocked().
    int flashCount_ = 0;
    EventCallback callback_;

    FilterLibrary* library_ = nullptr;
    std::unique_ptr<FilterDropDown> dropDown_;
    std::optional<FilterGroup> selectedGroup_;  // aus der Liste gewaehlt.
    bool selectedFavorite_ = false;             // gelber Stern.
    std::optional<Completion> completion_;      // angezeigte Autovervollstaendigung.
    EditUndoStack undo_;
    EditState currentState_;
    bool lastChangeWasTyping_ = false;
    bool typingKey_ = false;      // WM_CHAR eines druckbaren Zeichens laeuft.
    bool listFiltering_ = false;  // Liste mit leerer Eingabe geoeffnet: Eingaben filtern sie.
    bool listFilterSuspended_ = false;  // per ESC aufgehoben, bis zur naechsten Eingabe.
    int escCount_ = 0;
    ULONGLONG firstEscMs_ = 0;
    ULONGLONG lastDoubleClickMs_ = 0;
    POINT lastDoubleClick_{};
};

}  // namespace avtail
