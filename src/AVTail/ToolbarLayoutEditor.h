#pragma once

#include <windows.h>

#include <functional>
#include <string>

#include "SettingsModel.h"

namespace avtail {

// Editor der Symbolleiste im Konfigurationsdialog ([14] "Konfiguration der
// Toolbar"): links der Pool der verfuegbaren Eintraege (der Trenner immer,
// beliebig oft), rechts die Eintraege der Leiste in ihrer Reihenfolge -
// Trenner als durchgezogene Linie, Buttons mit einem eigenen Schalter rechts
// fuer die Anzeigeart (Symbol, Text, beides; Klick oder Leertaste schaltet
// weiter). Add/Remove (auch Doppelklick), Move Up/Down; darunter die Breite
// des Pfadfelds (Restbreite oder feste Breite in px).
//
// Ein eigenes Kind-Fenster (WS_EX_CONTROLPARENT).
class ToolbarLayoutEditor {
public:
    ToolbarLayoutEditor() = default;
    ~ToolbarLayoutEditor();

    ToolbarLayoutEditor(const ToolbarLayoutEditor&) = delete;
    ToolbarLayoutEditor& operator=(const ToolbarLayoutEditor&) = delete;

    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont, int id);
    HWND Handle() const { return hwnd_; }
    // Erstes Control in Tab-Reihenfolge.
    HWND FirstControl() const { return pool_; }
    void SetChangedCallback(std::function<void()> callback) { changed_ = std::move(callback); }

    // Ohne Meldung an den Callback.
    void SetLayout(const ToolbarLayout& layout);
    const ToolbarLayout& Layout() const { return layout_; }

    int PreferredHeight() const;
    void Enable(bool enable);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ListProc(HWND list, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                     DWORD_PTR data);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void LayoutControls();
    void FillLists(int selectLayout, int selectPool);
    void UpdateStates();
    void UpdatePathControls();
    void Changed();

    void Add();
    void Remove();
    void Move(int delta);
    void ToggleLabel(int index);
    void CommitPathWidth();

    // Rechteck des Anzeigeart-Schalters in einer Zeile der Leistenliste.
    RECT LabelButtonRect(const RECT& item) const;
    void DrawLayoutItem(const DRAWITEMSTRUCT& item) const;
    std::wstring ItemName(ToolbarItem item) const;
    std::wstring LabelText(ButtonLabel label) const;

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    HWND poolLabel_ = nullptr;
    HWND pool_ = nullptr;
    HWND add_ = nullptr;
    HWND remove_ = nullptr;
    HWND listLabel_ = nullptr;
    HWND list_ = nullptr;
    HWND up_ = nullptr;
    HWND down_ = nullptr;
    HWND pathSpring_ = nullptr;
    HWND pathFixed_ = nullptr;
    HWND pathWidth_ = nullptr;
    HWND pathUnit_ = nullptr;
    HWND tip_ = nullptr;

    ToolbarLayout layout_;
    std::vector<ToolbarItem> poolItems_;  // Index 0 = Trenner.
    std::function<void()> changed_;
    bool updating_ = false;
    bool enabled_ = true;
    int textHeight_ = 16;
    int itemHeight_ = 20;
    int labelButtonWidth_ = 80;
};

}  // namespace avtail
