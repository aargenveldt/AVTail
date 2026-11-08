#pragma once

#include <windows.h>

#include <map>
#include <string>

namespace avtail {

// Schriftliste einer Combobox ([12] GUI, Phase 4 Rueckfrage 5; Phase 10):
// zuoberst die Standardschrift der Textanzeige, dann Consolas (sofern nicht
// selbst Standard), eine Trennzeile, dann alle uebrigen installierten
// Schriften alphabetisch - jeder Eintrag in seiner eigenen Schrift.
// Gemeinsam fuer die Symbolleiste und den Highlighting-Dialog.
//
// Die Combobox braucht CBS_OWNERDRAWFIXED | CBS_HASSTRINGS; ihr
// Elternfenster reicht WM_MEASUREITEM/WM_DRAWITEM an Measure()/Draw() weiter.
class FontComboSupport {
public:
    FontComboSupport() = default;
    ~FontComboSupport();

    FontComboSupport(const FontComboSupport&) = delete;
    FontComboSupport& operator=(const FontComboSupport&) = delete;

    // `uiFont`: Grundlage der Vorschau-Schriften (gehoert dem Aufrufer).
    // `leadingEntry` (optional, z.B. "(Default)") steht vor allen Schriften,
    // in der UI-Schrift.
    void Fill(HWND combo, HFONT uiFont, const std::wstring& leadingEntry = {});
    // Index der Trennzeile (-1: keine).
    int SeparatorIndex() const { return separatorIndex_; }
    void Measure(MEASUREITEMSTRUCT& item, HWND combo) const;
    void Draw(const DRAWITEMSTRUCT& item);

private:
    HFONT PreviewFont(const std::wstring& face);

    HFONT uiFont_ = nullptr;
    int separatorIndex_ = -1;
    int leadingIndex_ = -1;
    std::map<std::wstring, HFONT> previewFonts_;
};

// Text eines Listeneintrags einer Combobox.
std::wstring ComboItemText(HWND combo, int index);

}  // namespace avtail
