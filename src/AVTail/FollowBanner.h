#pragma once

#include <windows.h>

#include <functional>
#include <string>

namespace avtail {

// Hinweisleiste am unteren Rand der Hauptansicht, solange ein Tab nicht folgt
// ([14] "Hinweis in der Hauptansicht"): "Follow Tail paused - Ctrl+End or
// click to resume", bei neuen Daten seit dem Ende des Folgens deren Groesse.
// Ein Klick nimmt das Folgen wieder auf. Die Hintergrundfarbe ist die
// Pausenfarbe der Einstellungen, aufgehellt; im Hochkontrastmodus die
// Systemfarben.
class FollowBanner {
public:
    FollowBanner() = default;
    ~FollowBanner();

    FollowBanner(const FollowBanner&) = delete;
    FollowBanner& operator=(const FollowBanner&) = delete;

    bool Create(HWND parent, HINSTANCE instance, HFONT font);
    void SetClickCallback(std::function<void()> callback) { clicked_ = std::move(callback); }

    HWND Handle() const { return hwnd_; }
    int Height() const { return height_; }
    // Neue Daten seit dem Ende des Folgens in Byte (0 = keine).
    void SetNewBytes(std::int64_t bytes);
    // Farben aus den Einstellungen neu lesen.
    void Refresh() { InvalidateRect(hwnd_, nullptr, TRUE); }

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    void Paint(HDC dc);

    HWND hwnd_ = nullptr;
    HFONT font_ = nullptr;
    int height_ = 0;
    std::int64_t newBytes_ = 0;
    bool pressed_ = false;
    std::function<void()> clicked_;
};

}  // namespace avtail
