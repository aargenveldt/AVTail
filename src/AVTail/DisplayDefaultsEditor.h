#pragma once

#include <windows.h>

#include <functional>
#include <optional>

#include "ColorChooser.h"
#include "ConfigSet.h"
#include "FontList.h"

namespace avtail {

// Seite "Display" des Dialogs der Konfigurationssaetze ([12] GUI (in
// Phasen).md, Phase 13; [A1]; docs/Decisions.md #42): die optionalen
// Standardeinstellungen der Anzeige. Je Einstellung eine Checkbox und das
// Steuerelement - Schrift, Groesse, Auszeichnung (sechs Checkboxen),
// Vorder- und Hintergrundfarbe (Farbauswahl mit "..." fuer den
// Farbauswahldialog) und Kodierung. Nicht aktiviert: ausgegraut mit dem
// Standardwert des Programms. Beim [default] Satz ist alles gesperrt; ein
// Hinweis erklaert, dass er immer die Standards des Programms verwendet.
class DisplayDefaultsEditor {
public:
    DisplayDefaultsEditor() = default;
    ~DisplayDefaultsEditor();

    DisplayDefaultsEditor(const DisplayDefaultsEditor&) = delete;
    DisplayDefaultsEditor& operator=(const DisplayDefaultsEditor&) = delete;

    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont);
    void SetChangedCallback(std::function<void()> callback) { changed_ = std::move(callback); }

    HWND Handle() const { return hwnd_; }
    SIZE MinSize();
    void SetBounds(int x, int y, int width, int height);

    void Load(const DisplayDefaults& display, bool isDefault);
    DisplayDefaults Get() const;

private:
    enum Row {
        kRowFont,
        kRowSize,
        kRowDecoration,
        kRowForeground,
        kRowBackground,
        kRowEncoding,
        // [24] Phase 2
        kRowControlChars,
        kRowReplacement,
        kRowFormatChars,
        kRowTabArrows,
        kRowLineEnds,  // [24] Phase 3
        kRowCount
    };

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateControls();
    int Arrange(int width, bool apply);
    void OnCommand(int id, int code);
    void UpdateStates();
    void NotifyChanged();

    void ShowFontFace(const std::optional<std::wstring>& face);
    void ShowSize(std::optional<int> size);
    void ShowDecoration(Decoration decoration);
    void ShowColor(bool foreground, std::optional<COLORREF> color);
    void ShowEncoding(const std::optional<EncodingChoice>& encoding);
    void CommitSize();
    void CommitEncoding();
    void ShowSpecialChars();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    std::function<void()> changed_;
    bool isDefault_ = false;
    bool updating_ = false;

    HWND note_ = nullptr;
    HWND checks_[kRowCount] = {};
    HWND fontCombo_ = nullptr;
    HWND sizeCombo_ = nullptr;
    HWND decorations_[6] = {};
    ColorChooser colors_[2];
    HWND encodingCombo_ = nullptr;
    HWND controlCharsCombo_ = nullptr;  // [24] Off / Replacement / Abbreviations
    HWND replacementEdit_ = nullptr;
    HWND formatCharsCombo_ = nullptr;  // Shown / Hidden
    HWND tabArrowsCombo_ = nullptr;
    HWND lineEndsCombo_ = nullptr;
    FontComboSupport fontList_;

    // Bearbeitungsstand ausserhalb der Steuerelemente.
    DisplayDefaults shown_;

    int textHeight_ = 16;
    int comboHeight_ = 22;
    int checkWidth_ = 100;
};

}  // namespace avtail
