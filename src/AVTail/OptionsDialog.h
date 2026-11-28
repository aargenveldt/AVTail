#pragma once

#include <windows.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "SettingsCatalog.h"

namespace avtail {

class ColorChooser;
class FontComboSupport;
class ToolbarLayoutEditor;

// Konfigurationsdialog Tools > Options ([14]; docs/Decisions.md #45) -
// modal, eigene Nachrichtenschleife:
//
// - links die Gruppen ("General" oben und vorgewaehlt; waehrend einer Suche
//   mit der Trefferzahl in Klammern), darunter Reset All und Undo All;
// - rechts oben der Suchfilter (Eingabe mit (x), Modus: irgendein Wort /
//   alle Woerter / exakte Phrase; Anzeige: nur Treffer / andere ausgegraut -
//   Modus und Anzeige merkt sich der Dialog), darunter die Optionen der
//   Gruppe in einem senkrecht scrollenden Bereich und Reset/Undo der Seite;
// - je Option eine Zeile: Titel, Control, Grenzen, Info, Reset; ein
//   ungueltiger Wert zeigt seinen Fehler rot unter dem Control. Der Tooltip
//   von Titel und Control ist der Hilfetext, Info zeigt ihn in einem
//   eigenen, nicht modalen Fenster;
// - unten OK, Apply, Cancel (Cancel mit offenen Aenderungen fragt nach).
//
// Eine Option kann auf mehreren Seiten stehen - es gibt nur einen Wert; die
// Seite wird beim Anzeigen aus ihm aufgebaut.
class OptionsDialog {
public:
    struct Callbacks {
        // Nach OK/Apply: gespeichert und als CurrentSettings() gesetzt.
        std::function<void(const SettingsValues& before, const SettingsValues& after)> applied;
    };

    OptionsDialog();
    ~OptionsDialog();

    OptionsDialog(const OptionsDialog&) = delete;
    OptionsDialog& operator=(const OptionsDialog&) = delete;

    void Run(HINSTANCE instance, HWND owner, HFONT uiFont, const SettingsValues& values, Callbacks callbacks);

private:
    struct Row;

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK StaticPanelProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK StaticInfoProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT PanelProc(UINT msg, WPARAM wParam, LPARAM lParam);

    bool Create();
    bool PreTranslateMessage(MSG& msg);
    void Layout();
    SIZE MinClientSize() const;
    int TextWidth(const std::wstring& text, HFONT font = nullptr) const;

    // --- Gruppen und Suche ---
    void UpdateFilter();
    void UpdateGroupList();
    bool Matches(const OptionDef& option) const;
    bool FilterActive() const { return !terms_.empty(); }
    void ShowGroup(int group);
    int WarningHeight(int width) const;
    void DrawWarning(const DRAWITEMSTRUCT& item) const;

    // --- Zeilen der Seite ---
    void BuildRows();
    void DestroyRows();
    void CreateRowControls(Row& row, int index);
    void LayoutRows();
    void ScrollTo(int position);
    void EnsureVisible(HWND control);
    Row* RowOfControl(HWND control);
    Row* RowOfId(int id);
    void ShowValue(Row& row);
    std::wstring ReadControl(const Row& row) const;
    void OnRowEdited(Row& row);
    void UpdateRowError(Row& row);
    void OnPanelCommand(int id, int code, HWND control);
    void Step(Row& row, int delta);
    void BrowseLogFile(Row& row);

    // --- Werte ---
    // Vergleichbarer Wert (gueltig: vereinheitlicht).
    std::wstring Canonical(const OptionDef& option, const std::wstring& value) const;
    const std::wstring& ValueOf(const OptionDef& option) const;
    bool DiffersFromDefault(const OptionDef& option) const;
    bool DiffersFromApplied(const OptionDef& option) const;
    void UpdateStates();
    void ResetPage(bool toDefaults);
    void ResetAll(bool toDefaults);
    void SetValue(const OptionDef& option, const std::wstring& value);
    void RefreshRows();
    // Ungueltige Werte: zeigt den ersten und liefert false.
    bool CheckValid();
    bool Apply();
    void TryClose();

    // --- Info-Fenster ---
    void ShowInfo(const OptionDef& option);

    HINSTANCE instance_ = nullptr;
    HWND owner_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT titleFont_ = nullptr;
    Callbacks callbacks_;
    bool running_ = false;
    bool updating_ = false;

    HWND groupsLabel_ = nullptr;
    HWND groups_ = nullptr;
    HWND resetAll_ = nullptr;
    HWND undoAll_ = nullptr;
    HWND search_ = nullptr;
    HWND clear_ = nullptr;
    HWND mode_ = nullptr;
    HWND display_ = nullptr;
    HWND title_ = nullptr;
    HWND warning_ = nullptr;  // Warnhinweis der Advanced-Seiten.
    HICON warningIcon_ = nullptr;
    HWND panel_ = nullptr;
    HWND empty_ = nullptr;  // "Keine Treffer" im Bereich.
    HWND resetPage_ = nullptr;
    HWND undoPage_ = nullptr;
    HWND ok_ = nullptr;
    HWND apply_ = nullptr;
    HWND cancel_ = nullptr;
    HWND tip_ = nullptr;
    HWND info_ = nullptr;
    HWND infoText_ = nullptr;
    HWND lastFocus_ = nullptr;

    SettingsValues values_;   // Stand im Dialog (auch ungueltige Eingaben).
    SettingsValues applied_;  // Stand beim Oeffnen bzw. nach Apply.
    std::vector<std::wstring> terms_;
    SettingsSearchMode searchMode_ = SettingsSearchMode::AnyWord;
    bool hideNonMatches_ = true;
    std::map<std::wstring, std::wstring> haystacks_;  // Suchtext je Option.

    int group_ = 0;
    std::vector<std::unique_ptr<Row>> rows_;
    int scroll_ = 0;
    int contentHeight_ = 0;
    int titleColumn_ = 0;

    int textHeight_ = 16;
    int buttonWidth_ = 80;
    int buttonHeight_ = 24;
    int rowHeight_ = 26;
};

}  // namespace avtail
