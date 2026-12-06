#pragma once

#include <windows.h>

#include <functional>
#include <string>

namespace avtail {

// Aktivitaetsanzeige einer laufenden Suche ([22] Find Text.md: "Der Dialog
// selber wird ausgeblendet ... Stattdessen erscheint eine
// Aktivitaetsanzeige (mit Spinner) waehrend der Suchvorgang laeuft"):
// ein kleines Kindfenster oben rechts ueber der durchsuchten Ansicht mit
// drehendem Spinner, dem Text (Zeilennummer bzw. relative Position, etwa
// alle 300 ms neu) und "Cancel". Nimmt nie den Fokus - ESC bricht ueber das
// Hauptfenster ab.
class FindActivity {
public:
    using TextProvider = std::function<std::wstring()>;
    using CancelCallback = std::function<void()>;

    FindActivity() = default;
    ~FindActivity();

    FindActivity(const FindActivity&) = delete;
    FindActivity& operator=(const FindActivity&) = delete;

    // Erzeugt das Fenster (unsichtbar) als Kind von `parent`.
    bool Create(HWND parent, HINSTANCE instance, HFONT font);
    // Zeigt die Anzeige am oberen rechten Rand von `area` (Koordinaten im
    // Elternfenster) - nach `delayMs`, damit eine kurze Suche nicht flackert.
    void Start(const RECT& area, DWORD delayMs, TextProvider text, CancelCallback cancel);
    void Stop();
    // Nach einer Groessenaenderung der Ansicht.
    void Reposition(const RECT& area);
    bool IsActive() const { return active_; }
    HWND Handle() const { return hwnd_; }

    static constexpr UINT kTextRefreshMs = 300;  // [22]: "ca. alle 300ms".

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    void Paint(HDC dc);
    void RefreshText();
    void Layout();
    SIZE Measure() const;
    int Scale(int px) const { return MulDiv(px, dpi_, 96); }

    HWND hwnd_ = nullptr;
    HWND cancel_ = nullptr;
    HWND tip_ = nullptr;
    HFONT font_ = nullptr;
    int dpi_ = 96;
    RECT area_{};
    bool active_ = false;
    bool shown_ = false;
    int frame_ = 0;       // Stellung des Spinners.
    int sinceText_ = 0;   // ms seit der letzten Textaktualisierung.
    std::wstring text_;
    TextProvider textProvider_;
    CancelCallback cancelCallback_;
};

}  // namespace avtail
