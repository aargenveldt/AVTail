#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace avtail {

// Kurzer Hinweis unten rechts im Hauptfenster ([13], Rueckfrage zu Punkt 16):
// ein eigenes Popup-Fenster, das nie den Fokus nimmt. Es blendet sich nach
// etwa 6 s aus, steht still, solange die Maus darauf zeigt, und schliesst
// sich bei einem Klick. Es gibt immer nur einen Toast; ein neuer ersetzt den
// alten. Keine Windows-Benachrichtigungen (WinRT): sie brauchen eine
// AppUserModelID und laufen nicht unter Windows 7.
class Toast {
public:
    Toast() = default;
    ~Toast();

    Toast(const Toast&) = delete;
    Toast& operator=(const Toast&) = delete;

    // Zeigt den Hinweis (ersetzt einen sichtbaren). Bei mehr als
    // kMaxLines Zeilen folgen "... and n more".
    void Show(HWND owner, HINSTANCE instance, HFONT font, HFONT boldFont, const std::wstring& title,
              const std::vector<std::wstring>& lines);
    // Nach Bewegen oder Groessenaenderung des Hauptfensters.
    void Reposition();
    void Close();
    bool IsVisible() const { return hwnd_ != nullptr; }

    static constexpr std::size_t kMaxLines = 5;

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    void Paint();
    void Tick();
    SIZE Measure();

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    HFONT font_ = nullptr;
    HFONT boldFont_ = nullptr;
    std::wstring title_;
    std::vector<std::wstring> lines_;
    SIZE size_{};
    int remainingMs_ = 0;
    bool hovered_ = false;
};

}  // namespace avtail
