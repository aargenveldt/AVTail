#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "FastOpen.h"

namespace avtail {

// Verwaltungsdialog der Fast-Open-Gruppen ([13] "Bearbeitungsdialog fuer
// Fast Open Gruppen") - modal, angelehnt an den Dialog der
// Konfigurationssaetze:
//
// - links die Gruppen nach Name sortiert ("*" = ungespeicherte Aenderungen,
//   deaktivierte grau mit "(disabled)"; Tooltip: Name und Beschreibung),
//   darunter New, Copy, Delete und Clear;
// - rechts Name, Beschreibung, "Enabled", Basisordner und die Eintraege
//   (Liste mit den Symbolen "*?" / ".*", Add, Remove, Move up/down,
//   Preview) - darunter der aktuelle Eintrag: Glob/Regex, Ordner mit "..."
//   und "Include subfolders" (nur Regex; gesperrt sichtbar), Muster mit
//   laufender Rueckmeldung
//   (Makros, Syntax, expandierter Wert) und ein Testpfad;
// - direkt ueber dem Muster die Makrohilfe ([13] "Makrohilfe im
//   Bearbeitungsdialog"):
//   Combobox der Makros, Info-Button (Tooltip; Klick oeffnet ein nicht
//   modales Infofenster) und "Insert" - fuegt in das zuletzt benutzte
//   Makrofeld (Pattern, Folder, Base folder) an der Cursorposition ein;
// - unten OK, Apply und Cancel fuer alle Gruppen.
//
// Eingaben wirken sofort auf die bearbeitete Gruppe bzw. den Eintrag (keine
// Update-Buttons); geprueft wird beim Verlassen der Gruppe und bei OK/Apply.
class FastOpenDialog {
public:
    struct Callbacks {
        std::function<void(const std::vector<FastOpenGroup>& groups)> commit;
    };

    FastOpenDialog() = default;
    ~FastOpenDialog();

    FastOpenDialog(const FastOpenDialog&) = delete;
    FastOpenDialog& operator=(const FastOpenDialog&) = delete;

    // Modal (eigene Nachrichtenschleife, `owner` gesperrt). `startDirectory`:
    // Bezug eines leeren bzw. relativen Basisordners (Testpfad, Preview).
    void Run(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont, std::vector<FastOpenGroup> groups,
             const std::wstring& selectId, const std::wstring& startDirectory, Callbacks callbacks);

    // Fuer die Tooltips der Listen (ListTip in FastOpenDialog.cpp).
    struct ListTip {
        HWND list = nullptr;
        HWND tip = nullptr;
        int item = -1;
        std::wstring text;
        std::function<std::wstring(int item)> textFor;
    };

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    bool Create();
    void CreateTooltips();
    SIZE MinClientSize();
    int Arrange(int width, int height, bool apply);
    void Layout();

    FILETIME Now() const;
    const FastOpenGroup* Current() const { return list_.CurrentEntry(); }
    // Laedt die aktuelle Gruppe bzw. den aktuellen Eintrag in die Felder.
    void LoadCurrent();
    void LoadEntry();
    // Uebernimmt die Felder in die aktuelle Gruppe (samt Eintrag).
    void StoreCurrent();
    void OnFieldChanged(bool entryField);
    // Name, Eintraege und Basisordner der aktuellen Gruppe; false = bleiben.
    bool ValidateCurrent();
    // Problem der Gruppe `group` als Meldung (leer = gueltig); `entry` =
    // der beanstandete Eintrag (-1: keiner).
    std::wstring GroupProblem(const FastOpenGroup& group, int& entry, bool& nameProblem) const;
    void Select(int listIndex);
    void SelectEntry(int entry);

    void RefreshGroupList();
    void RefreshEntryList();
    void DrawGroupItem(const DRAWITEMSTRUCT& item);
    void DrawEntryItem(const DRAWITEMSTRUCT& item);
    std::wstring GroupTip(int item) const;
    std::wstring EntryTip(int item) const;
    std::wstring EntryText(const FastOpenEntry& entry) const;
    void UpdateTitle();
    void UpdateStates();
    void UpdateBaseStatus();
    void UpdateStatus();
    void RefreshTest();
    std::wstring DescribeCheck(const FastOpenTextCheck& check, bool folder) const;

    void OnNew();
    void OnCopy();
    void OnDelete();
    void OnClear();
    void OnAddEntry();
    void OnRemoveEntry();
    void OnMoveEntry(bool up);
    // Ordnerauswahl fuer den Basisordner bzw. (entryFolder) den Ordner des
    // Regex-Eintrags - der wird relativ eingetragen, wenn er im Basisordner
    // liegt.
    void OnBrowse(bool entryFolder);
    // Absoluter Basisordner (expandiert; leer = Startverzeichnis), leer bei
    // ungueltiger Angabe.
    std::wstring AbsoluteBase() const;
    void OnPreview();
    bool Commit();
    void OnOk();
    void OnCancel();

    std::wstring Text(HWND edit) const;
    FastOpenEntry::Kind EntryKind() const;

    // Makrohilfe.
    int SelectedMacro() const;
    // Beschreibung, Parameter, Formate und live expandierte Beispiele des
    // gewaehlten Makros ("\n" als Zeilenwechsel).
    std::wstring MacroHelpText() const;
    // Feld, in das "Insert" einfuegt (nullptr: keins bedienbar).
    HWND MacroTarget() const;
    void OnInsertMacro();
    void OnMacroInfo();
    void UpdateMacroInfoWindow();
    void LayoutMacroInfoWindow();
    static LRESULT CALLBACK MacroInfoWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT inputFont_ = nullptr;
    HFONT titleFont_ = nullptr;
    HFONT symbolFont_ = nullptr;
    // Gesperrte Eingabefelder: Fuellung und Rahmen, damit sie sichtbar
    // bleiben (Windows fuellt sie mit der Dialogfarbe, der Rahmen ist
    // unter Windows 11 kaum zu sehen).
    COLORREF disabledFill_ = RGB(224, 224, 224);
    HBRUSH disabledFillBrush_ = nullptr;
    HBRUSH disabledFrameBrush_ = nullptr;
    Callbacks callbacks_;
    std::wstring startDirectory_;
    bool running_ = false;
    bool loading_ = false;

    FastOpenGroupList list_;
    std::vector<int> order_;  // Zeile der Gruppenliste -> Index in list_.
    int entry_ = -1;          // Aktueller Eintrag der aktuellen Gruppe.

    HWND listLabel_ = nullptr;
    HWND groupList_ = nullptr;
    HWND newButton_ = nullptr;
    HWND copyButton_ = nullptr;
    HWND deleteButton_ = nullptr;
    HWND clearButton_ = nullptr;
    HWND title_ = nullptr;
    HWND nameLabel_ = nullptr;
    HWND name_ = nullptr;
    HWND descriptionLabel_ = nullptr;
    HWND description_ = nullptr;
    HWND enabled_ = nullptr;
    HWND baseLabel_ = nullptr;
    HWND base_ = nullptr;
    HWND browse_ = nullptr;
    HWND baseStatus_ = nullptr;
    HWND entriesGroup_ = nullptr;
    HWND entryList_ = nullptr;
    HWND addButton_ = nullptr;
    HWND removeButton_ = nullptr;
    HWND upButton_ = nullptr;
    HWND downButton_ = nullptr;
    HWND previewButton_ = nullptr;
    HWND glob_ = nullptr;
    HWND regex_ = nullptr;
    HWND folderLabel_ = nullptr;
    HWND folder_ = nullptr;
    HWND folderBrowse_ = nullptr;
    HWND subfolders_ = nullptr;
    HWND viewLabel_ = nullptr;  // [17] Zielansicht des Eintrags.
    HWND viewCombo_ = nullptr;
    HWND patternLabel_ = nullptr;
    HWND pattern_ = nullptr;
    HWND status_ = nullptr;
    HWND testLabel_ = nullptr;
    HWND test_ = nullptr;
    HWND result_ = nullptr;
    HWND macroLabel_ = nullptr;
    HWND macroCombo_ = nullptr;
    HWND macroInfo_ = nullptr;    // Info-Button ("i" im Kreis).
    HWND macroInsert_ = nullptr;
    HWND macroTip_ = nullptr;     // Tooltips von Combobox und Info-Button.
    std::wstring macroTipText_;
    HWND macroField_ = nullptr;   // Zuletzt fokussiertes Makrofeld.
    HICON infoIcon_ = nullptr;
    HWND infoWindow_ = nullptr;   // Nicht modales Infofenster (Besitzer: Dialog).
    HWND infoEdit_ = nullptr;
    HWND infoClose_ = nullptr;
    HWND ok_ = nullptr;
    HWND apply_ = nullptr;
    HWND cancel_ = nullptr;
    HWND tip_ = nullptr;  // Tooltips der Buttons.
    std::wstring tipText_;
    ListTip groupTip_;
    ListTip entryTip_;

    bool baseError_ = false;
    bool statusError_ = false;
    bool resultMatch_ = false;

    int buttonWidth_ = 80;
    int buttonHeight_ = 24;
    int textHeight_ = 16;
    int editHeight_ = 22;
    int labelWidth_ = 80;
    int itemHeight_ = 20;
    int symbolWidth_ = 24;
};

}  // namespace avtail
