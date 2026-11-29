#pragma once

#include <windows.h>

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace avtail {

// Schriftliste einer Combobox ([12] GUI, Phase 4 Rueckfrage 5; Phase 10;
// [14] Gruppen): zuoberst die Standardschrift der Textanzeige und Consolas
// (sofern nicht selbst Standard), darunter zwei einklappbare Gruppen mit
// Zwischenueberschrift und Anzahl - "Monospaced" (auch mit den obersten
// Schriften, standardmaessig ausgeklappt) und "Proportional"
// (standardmaessig eingeklappt), je alphabetisch. Jeder Eintrag erscheint in
// seiner eigenen Schrift. Ein Klick auf eine Ueberschrift klappt die Gruppe
// um, die Liste bleibt dabei offen. Die gewaehlte Schrift bleibt auch in
// einer eingeklappten Gruppe sichtbar.
// Gemeinsam fuer die Symbolleiste und die Dialoge.
//
// Die Combobox braucht CBS_OWNERDRAWFIXED | CBS_HASSTRINGS; ihr
// Elternfenster reicht WM_MEASUREITEM/WM_DRAWITEM an Measure()/Draw() weiter.
// Ueberschriften stehen als leere Strings in der Liste (keine Treffer fuer
// die Tastatursuche der Combobox); Schriften sucht FindFace().
class FontComboSupport {
public:
    FontComboSupport() = default;
    ~FontComboSupport();

    FontComboSupport(const FontComboSupport&) = delete;
    FontComboSupport& operator=(const FontComboSupport&) = delete;

    // `uiFont`: Grundlage der Vorschau-Schriften (gehoert dem Aufrufer).
    // `leadingEntry` (optional, z.B. "(Default)") steht vor allen Schriften,
    // in der UI-Schrift.
    // `lazy`: zunaechst nur der Kopf der Liste (Eintrag davor, Standardschrift,
    // Consolas); die Gruppen fuegt EnsureFilled() an - der Aufrufer ruft es
    // bei CBN_SETFOCUS und CBN_DROPDOWN. Spart beim Aufbau eines Dialogs die
    // meiste Zeit (docs/Decisions.md #42).
    void Fill(HWND combo, HFONT uiFont, const std::wstring& leadingEntry = {}, bool lazy = false);
    // Fuellt eine per `lazy` angelegte Liste auf; die Auswahl bleibt.
    void EnsureFilled();

    // Gruppenueberschrift (nicht waehlbar)?
    bool IsHeader(int index) const;
    // Installierte Schrift zu `text` (Gross-/Kleinschreibung egal; `prefix`:
    // erste Schrift, die so beginnt) in der Schreibweise der Liste - auch aus
    // einer eingeklappten Gruppe.
    std::optional<std::wstring> FindFace(const std::wstring& text, bool prefix = false) const;
    // Waehlt die Schrift aus (leer: den Eintrag davor) und gibt ihren Index
    // zurueck. Eine nicht installierte Schrift wird bei `addIfMissing`
    // angefuegt, sonst -1 (keine Auswahl).
    int SelectFace(const std::wstring& face, bool addIfMissing = true);
    // Bei CBN_SELCHANGE aufrufen: steht die Auswahl (Pfeiltasten) auf einer
    // Ueberschrift, rueckt sie in Bewegungsrichtung auf die naechste Schrift.
    // Gibt den gewaehlten Index zurueck (-1: keiner).
    int SettleSelection();

    void Measure(MEASUREITEMSTRUCT& item, HWND combo) const;
    void Draw(const DRAWITEMSTRUCT& item);

private:
    enum class RowKind : LPARAM { Face = 0, Leading = 1, MonoHeader = 2, PropHeader = 3 };
    struct Row {
        std::wstring text;
        RowKind kind = RowKind::Face;
        bool operator==(const Row& other) const { return kind == other.kind && text == other.text; }
    };

    static LRESULT CALLBACK ListProc(HWND list, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                     DWORD_PTR data);

    HFONT PreviewFont(const std::wstring& face);
    HFONT CreatePreviewFont(const std::wstring& face) const;
    HFONT HeaderFont();
    std::vector<Row> BuildRows() const;
    // Bringt die Liste auf BuildRows() (nur der geaenderte Teil) und waehlt
    // wieder `pinned_`.
    void Apply();
    void Toggle(int index);
    // [19] Breite der aufgeklappten Liste: neu hinzugekommene Namen messen
    // bzw. die Liste (nur breiter, hoechstens halbe Monitorbreite) setzen.
    void MeasureNewRows();
    void WidenDropDown(int width);
    int IndexOf(const Row& row) const;

    HWND combo_ = nullptr;
    HWND list_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT headerFont_ = nullptr;
    bool filled_ = true;
    bool monoExpanded_ = true;
    bool propExpanded_ = false;
    bool swallowButtonUp_ = false;
    std::wstring leading_;
    std::vector<std::wstring> top_;
    std::vector<std::wstring> mono_;
    std::vector<std::wstring> prop_;
    std::vector<std::wstring> extras_;  // nicht installiert, aber gewaehlt.
    std::vector<Row> rows_;             // so steht die Liste in der Combobox.
    std::optional<Row> pinned_;         // die gewaehlte Zeile.
    int lastIndex_ = -1;
    std::map<std::wstring, HFONT> previewFonts_;
    std::set<std::wstring> measured_;  // schon fuer die Listenbreite gemessen.
    int droppedWidth_ = 0;
};

// Text eines Listeneintrags einer Combobox.
std::wstring ComboItemText(HWND combo, int index);

}  // namespace avtail
