#pragma once

#include <windows.h>

#include <commctrl.h>

#include <functional>
#include <optional>
#include <string>

namespace avtail {

// Farbauswahl der Bearbeitungsdialoge ([12] Phase 10 und 13;
// docs/Decisions.md #34, #42) - ein Control aus einer Klappliste mit
// Farbkaestchen und Namen ("Default" (optional), "Custom", die benannten
// Farben) und einem Farbkreis-Button fuer den Farbauswahldialog. Die
// Klappliste zeigt im Tooltip die aktuelle Farbe, der Button "Choose a
// color...". Mit dem Farbauswahldialog gewaehlt wird die Farbe zu "Custom".
//
// Ein eigenes Kind-Fenster (WS_EX_CONTROLPARENT); Beschriftung und Mnemonic
// liefert der Aufrufer davor (ein Mnemonic fuehrt in die Klappliste).
class ColorChooser {
public:
    struct Options {
        bool withDefault = false;  // Eintrag "Default" = keine Farbe.
        // Farbe von "Default" und von "Custom" ohne eigene Farbe.
        COLORREF standard = RGB(0, 0, 0);
        // Tooltip der Klappliste, "%ls" = aktuelle Farbe.
        UINT tipId = 0;
    };

    ColorChooser() = default;
    ~ColorChooser();

    ColorChooser(const ColorChooser&) = delete;
    ColorChooser& operator=(const ColorChooser&) = delete;

    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont, const Options& options);
    // Nach einer Auswahl in der Liste oder im Farbauswahldialog.
    void SetChangedCallback(std::function<void()> callback) { changed_ = std::move(callback); }

    HWND Handle() const { return hwnd_; }
    HWND Combo() const { return combo_; }
    int ComboHeight() const { return comboHeight_; }
    SIZE PickSize() const;
    // Breite der Klappliste; das Control ist so breit wie Liste + Button und
    // so hoch wie das hoehere der beiden.
    void SetBounds(int x, int y, int comboWidth);
    int Width(int comboWidth) const;
    int Height() const;
    void Enable(bool enable);

    // Ohne "Default": nullopt zeigt die Standardfarbe.
    void Set(const std::optional<COLORREF>& color);
    // nullopt nur bei "Default".
    std::optional<COLORREF> Get() const;
    // Die eigene Farbe hinter "Custom" (Highlighting-Regeln merken sie sich).
    std::optional<COLORREF> Custom() const { return custom_; }
    void SetCustom(const std::optional<COLORREF>& custom);

    void Focus() { SetFocus(combo_); }

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    int CustomIndex() const { return options_.withDefault ? 1 : 0; }
    int NamedIndex() const { return CustomIndex() + 1; }
    COLORREF ColorOfItem(int index) const;
    void DrawItem(const DRAWITEMSTRUCT& item);
    std::wstring TipText() const;
    void Pick();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND combo_ = nullptr;
    HWND pick_ = nullptr;
    HWND tip_ = nullptr;
    HFONT uiFont_ = nullptr;
    HIMAGELIST images_ = nullptr;
    HIMAGELIST disabledImages_ = nullptr;
    Options options_;
    std::optional<COLORREF> custom_;
    std::function<void()> changed_;
    std::wstring tipText_;
    int comboHeight_ = 22;
    int gap_ = 2;
};

}  // namespace avtail
