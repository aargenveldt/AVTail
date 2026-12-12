#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "HelpDocument.h"

namespace avtail {

// Setzt den IRichEditOleCallback fuer ein RichEdit der Hilfe (Anzeige und
// Druck): ohne ihn verwirft RichEdit die Bilder des RTF.
void SetHelpOleCallback(HWND richEdit);

// Anzeige eines oder mehrerer Hilfethemen ([23] "Darstellung: RichEdit und
// Markdown"): ein schreibgeschuetztes RichEdit (Msftedit.dll, verzoegert und
// nur aus System32 geladen) mit dem RTF aus help::RenderRtf(). Laesst sich
// Msftedit.dll nicht laden, ein mehrzeiliges EDIT mit dem Klartext.
//
// Links und Blockanfaenge kommen als private Marken im Text an; nach dem
// Laden merkt sich die Ansicht ihre Positionen und entfernt sie. So sind
// Links anklickbar (EN_LINK) und eine Markierung laesst sich auf die
// Markdown-Bloecke abbilden ("Copy as Markdown").
class HelpTextView {
public:
    HelpTextView() = default;
    ~HelpTextView();
    HelpTextView(const HelpTextView&) = delete;
    HelpTextView& operator=(const HelpTextView&) = delete;

    bool Create(HWND parent, HINSTANCE instance, int id);
    HWND Handle() const { return hwnd_; }
    bool IsRich() const { return rich_; }

    // Zeigt die Themen (Reihenfolge wie angegeben). `childLinks`: unter
    // einem einzelnen Thema die Liste seiner Unterthemen.
    void Show(const help::Document& doc, const std::vector<int>& topics, bool childLinks);
    const std::vector<int>& Topics() const { return topics_; }

    // Fundstellen hervorheben (leer = keine) und die erste ansteuern.
    // Liefert die Anzahl.
    int Highlight(const FilterEntry& query, const WordBoundaryConfig& boundaries);
    bool NextMatch(bool forward);
    int MatchCount() const { return static_cast<int>(matches_.size()); }

    // Zoom in Prozent (EM_SETZOOM); 0 = aktueller Wert abfragen.
    void SetZoom(int percent);
    int Zoom() const;

    bool HasSelection() const;
    void Copy();
    void SelectAll();
    // Die Markdown-Bloecke der Markierung (ohne Markierung: alle).
    std::vector<help::BlockRef> SelectedBlocks() const;
    // Die Markierung als RTF (fuer "Drucken: Markierung").
    std::string SelectionRtf() const;

    // Rueckrufe des Besitzers.
    std::function<void(const std::wstring& target)> onLink;
    // Tastendruck (WM_KEYDOWN/WM_SYSKEYDOWN): true = verarbeitet.
    std::function<bool(UINT message, WPARAM key)> onKey;
    std::function<void(POINT screen)> onContextMenu;

    // Ausgabe-Optionen fuer RTF (Schrift, Breite, Bilder) fuer `dpi`.
    static help::RtfOptions RtfOptionsFor(HINSTANCE instance, int dpi, int widthTwips, bool markers);
    // Laedt Msftedit.dll (einmal); false = nicht verfuegbar.
    static bool LoadRichEdit();

    // WM_NOTIFY des Elternfensters: EN_LINK. true = verarbeitet.
    bool HandleNotify(const NMHDR* header);

private:
    static LRESULT CALLBACK SubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                         DWORD_PTR data);
    std::wstring FullText() const;
    int Dpi() const;

    struct LinkRange {
        long start;
        long end;
        std::wstring target;
    };

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    bool rich_ = false;
    const help::Document* doc_ = nullptr;
    std::vector<int> topics_;
    std::vector<LinkRange> links_;
    std::vector<std::pair<long, help::BlockRef>> blocks_;
    std::vector<help::TextRange> matches_;
    int currentMatch_ = -1;
    int zoom_ = 100;
};

}  // namespace avtail
