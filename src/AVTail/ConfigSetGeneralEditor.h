#pragma once

#include <windows.h>

#include <functional>
#include <string>

#include "ConfigSet.h"

namespace avtail {

// Text der Syntaxrueckmeldung zu einem ungueltigen Namensmuster (auch im
// Fast-Open-Dialog).
std::wstring DescribePathPatternProblem(const PathPatternProblem& problem);

// Seite "General" des Dialogs der Konfigurationssaetze ([12] GUI (in
// Phasen).md, Phase 13; docs/Decisions.md #42): Name, Beschreibung, "Show in
// selection lists" und das Namensmuster (Checkbox, Glob/Regex, Muster mit
// laufender Syntaxpruefung, Testfeld). Beim [default] Satz sind Name,
// Checkbox und Muster gesperrt; ein Hinweis erklaert warum.
class ConfigSetGeneralEditor {
public:
    // Was ein Testpfad ergibt: welcher Satz beim Oeffnen gewaehlt wuerde
    // (mit den aktuellen Eingaben dieses Satzes) - und ob es dieser ist.
    struct Choice {
        bool thisSet = false;
        std::wstring name;
    };
    struct Callbacks {
        std::function<void()> changed;
        std::function<Choice(const std::wstring& path)> choose;
    };

    ConfigSetGeneralEditor() = default;
    ~ConfigSetGeneralEditor();

    ConfigSetGeneralEditor(const ConfigSetGeneralEditor&) = delete;
    ConfigSetGeneralEditor& operator=(const ConfigSetGeneralEditor&) = delete;

    // `uiFont`/`inputFont` gehoeren dem Aufrufer (`inputFont` fuer Muster
    // und Testpfad).
    bool Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont);
    void SetCallbacks(Callbacks callbacks) { callbacks_ = std::move(callbacks); }

    HWND Handle() const { return hwnd_; }
    SIZE MinSize();
    void SetBounds(int x, int y, int width, int height);

    // Zeigt `set` (der Testpfad bleibt).
    void Load(const ConfigSet& set);
    // Uebernimmt die Eingaben in `set` (Name ohne Leerzeichen am Rand).
    void Store(ConfigSet& set) const;
    // Das Testergebnis neu bestimmen (z.B. nach einer Aenderung der
    // Reihenfolge).
    void RefreshTest();
    void FocusName();

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateControls();
    int Arrange(int width, bool apply);
    void OnCommand(int id, int code);
    void UpdateStates();
    void UpdateStatus();
    PatternMode Mode() const;
    std::wstring Text(HWND edit) const;

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT inputFont_ = nullptr;
    Callbacks callbacks_;
    bool isDefault_ = false;
    bool updating_ = false;

    HWND note_ = nullptr;
    HWND nameLabel_ = nullptr;
    HWND name_ = nullptr;
    HWND descriptionLabel_ = nullptr;
    HWND description_ = nullptr;
    HWND visible_ = nullptr;
    HWND group_ = nullptr;
    HWND enabled_ = nullptr;
    HWND glob_ = nullptr;
    HWND regex_ = nullptr;
    HWND patternLabel_ = nullptr;
    HWND pattern_ = nullptr;
    HWND status_ = nullptr;
    HWND testLabel_ = nullptr;
    HWND test_ = nullptr;
    HWND result_ = nullptr;
    bool statusError_ = false;
    bool resultMatch_ = false;

    int textHeight_ = 16;
    int editHeight_ = 22;
    int labelWidth_ = 80;
    int noteHeight_ = 32;
    int statusHeight_ = 32;
};

}  // namespace avtail
