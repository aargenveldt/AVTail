#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ColorChooser.h"
#include "FilterLibrary.h"
#include "FontList.h"
#include "HighlightRuleList.h"
#include "HighlightRuleListView.h"
#include "ReferenceEditing.h"
#include "resource.h"
#include "SearchInput.h"

namespace avtail {

// Control zur Definition der Highlighting-Regeln ([12] GUI (in Phasen).md,
// Phase 10 "Aufbau des Controls zur Definition der Highlighting Regeln";
// docs/Decisions.md #34) - eigenstaendig, damit es spaeter auch der
// Bearbeitungsdialog der Konfigurationssaetze nutzen kann. Von oben nach
// unten:
// - die Liste der Regeln (waechst mit dem Control),
// - die Buttonleiste Add, Apply, Delete, Clear, Move up, Move down (gleich
//   breit, mittig; die Luecken wachsen von 8 Pixeln bis auf eine halbe
//   Buttonbreite) - sie bestimmt die Mindestbreite,
// - der Bearbeitungsbereich: Vorder-/Hintergrundfarbe (Combobox + Button
//   fuer den Farbauswahldialog; Beschriftung ueber bzw. bei Platz links der
//   Combobox), die Eingabe des Suchtexts/-ausdrucks (SearchInput mit Verlauf,
//   ohne Favoriten; Optionen darueber bzw. bei Platz rechts daneben) und die
//   Darstellungsoptionen (match only|whole line, Always, Bold, Italic,
//   Schrift, Groesse, Schriftoptionen) im Fliesslayout.
//
// Arbeitet auf einer HighlightRuleList; jede Aenderung der Liste meldet es
// ueber den Callback (Live-Vorschau des Dialogs).
class HighlightRulesEditor {
public:
    using ChangedCallback = std::function<void()>;

    HighlightRulesEditor() = default;
    ~HighlightRulesEditor();

    HighlightRulesEditor(const HighlightRulesEditor&) = delete;
    HighlightRulesEditor& operator=(const HighlightRulesEditor&) = delete;

    // `uiFont`/`inputFont` gehoeren dem Aufrufer; `history`: Verlauf der
    // Suchtexte/-ausdruecke (Favoriten bleiben leer).
    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont, FilterLibrary* history);
    void SetChangedCallback(ChangedCallback callback) { onChanged_ = std::move(callback); }

    HWND Handle() const { return hwnd_; }
    // Mindestgroesse: Breite aus der Buttonleiste, Hoehe aus dem Bedarf bei
    // Mindestbreite und zehn Standard-Eintraegen der Liste.
    SIZE MinSize();
    void SetBounds(int x, int y, int width, int height);

    // Neuer Ausgangsstand (Dialog geoeffnet).
    void SetRules(std::vector<HighlightRuleEntry> entries);
    const HighlightRuleList& List() const { return list_; }
    // Die Liste wurde uebernommen (Apply des Dialogs): neuer Ausgangsstand
    // fuer die Zaehlung der Aenderungen.
    void MarkApplied() { list_.Rebase(); }

    // Bearbeitungsstand, der noch nicht per Apply/Add in der Liste steht:
    // bei einem aktuellen Eintrag eine abweichende Regel, sonst ein
    // eingegebener Suchtext.
    bool HasUnappliedEdits() const;
    // Apply (mit aktuellem Eintrag) bzw. Add; false bei ungueltigem Ausdruck.
    bool ApplyOrAdd();

    // Hotkeys des Bearbeitungsbereichs (Alt+R/T/C/W/I fuer die Optionen der
    // Eingabe, Alt+M/H/Y fuer match only/whole line/Always). true, wenn
    // verarbeitet.
    bool HandleKey(const MSG& msg);
    void FocusInput() { input_->Focus(); }

    // [12] Phase 14: Referenzen auf Regeln anderer Saetze (Spalte "Ref",
    // Klappfeld, Rueckfragen, "Add References...") - ohne Kontext gesperrt.
    void SetReferenceContext(ReferenceContext context);
    // Alle Saetze des Kontexts, der eigene mit der Liste des Editors, die
    // Kopien der Referenzen frisch.
    std::vector<ConfigSet> Workspace() const { return references_.Workspace(list_); }

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateControls();
    HIMAGELIST BuildImages(COLORREF glyph) const;
    HWND CreateToolbar(const std::vector<TBBUTTON>& buttons);
    // Ordnet alles fuer `width` x `height` an (apply = false: nur rechnen)
    // und liefert die Hoehe ohne die Liste.
    int Arrange(int width, int height, bool apply);
    void OnCommand(int id, int code, HWND control);
    void UpdateButtons();
    void UpdateScopeStates();
    void UpdateFontControls();
    void RefreshList();
    void NotifyChanged();

    void LoadEntry(const HighlightRuleEntry& entry);
    HighlightRuleEntry BuildEntry() const;
    bool Validate();
    void UseInHistory(const HighlightRuleEntry& entry);

    void Add();
    void Apply();
    void Delete();
    void Clear();
    void AddReferences();
    void ShowReferencePopup(int row, const RECT& cell);
    void UpdateReferenceMark();
    void ShowFontOptions();
    void SetScope(RuleScope scope);
    // Symbol und Text des Umschalt-Buttons (ohne UpdateScopeStates()).
    void ShowScope(RuleScope scope);
    std::wstring SizeText() const;
    void ToggleAlways();

    void SelectFontFace(const std::optional<std::wstring>& face);
    void SelectFontSize(const std::optional<FontSizeSpec>& size);

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT inputFont_ = nullptr;
    FilterLibrary* history_ = nullptr;
    ChangedCallback onChanged_;
    HighlightRuleList list_;

    // Add, Update, Delete, Clear, Move up, Move down, Add References.
    static constexpr int kButtonCount = 7;
    HighlightRuleListView listView_;
    HWND buttons_[kButtonCount] = {};
    ReferenceEditing<HighlightRuleEntry, HighlightRuleList> references_{IDS_HL_TITLE};
    HWND fgLabel_ = nullptr;
    ColorChooser fgColor_;
    HWND bgLabel_ = nullptr;
    ColorChooser bgColor_;
    std::unique_ptr<SearchInput> input_;
    HWND scopeBar_ = nullptr;      // match only/whole line (ein Button), Always.
    RuleScope scope_ = RuleScope::WholeLine;
    int scopeButtonWidth_ = 0;
    HWND boldCheck_ = nullptr;
    HWND italicCheck_ = nullptr;
    HWND fontLabel_ = nullptr;
    HWND fontCheck_ = nullptr;
    HWND fontCombo_ = nullptr;
    HWND sizeLabel_ = nullptr;
    HWND sizeCheck_ = nullptr;
    HWND sizeCombo_ = nullptr;
    HWND fontOptions_ = nullptr;
    FontComboSupport fontList_;
    HIMAGELIST images_ = nullptr;
    HIMAGELIST disabledImages_ = nullptr;
    std::vector<std::wstring> texts_;  // muessen fuer die Toolbar-Controls bestehen bleiben.
    HWND tip_ = nullptr;               // Schriftoptionen.
    std::wstring tipText_;
    HICON scopeIcons_[2] = {};         // match only, whole line.

    int iconSize_ = 16;
    int buttonWidth_ = 80;
    int buttonHeight_ = 24;
    int comboHeight_ = 22;
    int colorComboWidth_ = 140;
    int width_ = 0;
    int height_ = 0;

    // Bearbeitungsstand ausserhalb der Steuerelemente.
    Decoration extraDecoration_ = Decoration::None;  // unterstrichen, durchgestrichen, ... (Schriftoptionen).
    bool alwaysKept_ = false;  // "Always" bei whole line abgehakt, bei match only wieder an.
    bool updating_ = false;
};

}  // namespace avtail
