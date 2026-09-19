#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace avtail {

// AVTail's custom text-display control (docs/Decisions.md #13) - first,
// minimal cut. Owner-drawn (no RichEdit/ListView underneath - see
// docs/Decisions.md #1 on why), no line wrap, native scrollbars, keyboard
// navigation, hardcoded default font/colors (no user configuration yet).
//
// Deliberately decoupled from FileWatchHandler/FileViewManager for now: it
// only ever sees the lines handed to it via SetLines()/AppendLines(), never
// a file path or an encoding, and holds its entire content in memory (no
// windowed/sparse loading yet). Wiring it up to a real watched file - which
// also means marshalling FileWatchHandler's background-thread callback onto
// the UI thread - is the deliberate next step; see docs/Decisions.md #13
// "Noch offen" for this and everything else from the feature spec not yet
// covered here (search highlighting, selection/clipboard, the status-icon
// margin, column view, per-character line selection, user-configurable
// font/colors).
class TextViewControl {
public:
    TextViewControl();
    ~TextViewControl();

    TextViewControl(const TextViewControl&) = delete;
    TextViewControl& operator=(const TextViewControl&) = delete;

    // Registers the window class once per process - safe to call more than
    // once (a static guard makes repeats a no-op), so callers do not need
    // to coordinate this among themselves. Also called by Create().
    static void RegisterWindowClass(HINSTANCE instance);

    // Creates the child window. `id` is the child-window ID (HMENU slot) -
    // unused today (no WM_COMMAND notifications are sent yet), but a normal
    // Win32 child window needs one regardless.
    HWND Create(HWND parent, HINSTANCE instance, int id, int x, int y, int width, int height);

    HWND Handle() const { return hwnd_; }

    // Replaces the entire content, as if a different/freshly opened file
    // were now being shown: resets both scroll positions and re-measures
    // the horizontal extent from scratch, then jumps to (and starts
    // following) the last line - mirroring `tail`'s own default of opening
    // at, and following, the end of a file, rather than starting at the
    // top like a plain text viewer would.
    void SetLines(std::vector<std::wstring> lines);

    // Adds lines to the end of the existing content - the shape a future
    // FileViewManager::LineChangeEvent::newLines hand-off will take. If
    // auto-scroll is currently enabled, the view follows the new content
    // (scrolls to keep the last line visible); otherwise the current
    // vertical position is left untouched and only the scrollbar's range
    // grows.
    void AppendLines(std::vector<std::wstring> newLines);

    // Whether the view currently follows the end of the content ("Auto
    // mode" in the feature spec). Also flips as a side effect of vertical
    // scrolling (see the .cpp's ScrollVerticalTo() comment) to match the
    // spec's stated *default* policies for both mode transitions. Making
    // either transition independently configurable (the spec's non-default
    // policy options) is deferred - see docs/Decisions.md #13.
    bool IsAutoScroll() const { return autoScroll_; }
    void SetAutoScroll(bool enabled);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void OnCreate();
    void OnDestroy();
    void OnSize(int width, int height);
    void OnPaint();
    void OnVScroll(WPARAM wParam);
    void OnHScroll(WPARAM wParam);
    void OnKeyDown(WPARAM key);
    void OnMouseWheel(short wheelDelta);

    void EnsureFont();
    void RecomputeMaxLineWidth();
    void UpdateVerticalScrollBar();
    void UpdateHorizontalScrollBar();
    void ScrollVerticalTo(int newTopLine);
    void ScrollHorizontalTo(int newLeftPx);
    int VisibleLineCount() const;
    int MaxTopLine() const;
    int MaxHorizontalScroll() const;
    void ResizeBackBuffer(int width, int height);
    void ReleaseBackBuffer();
    void PaintToBackBuffer(HDC dc, int width, int height);

    HWND hwnd_ = nullptr;
    HFONT font_ = nullptr;
    int lineHeightPx_ = 0;
    int charWidthPx_ = 0;

    std::vector<std::wstring> lines_;
    int maxLineWidthPx_ = 0;

    int topLine_ = 0;
    int horizontalScrollPx_ = 0;
    bool autoScroll_ = true;

    int clientWidthPx_ = 0;
    int clientHeightPx_ = 0;

    // Double-buffer to avoid flicker: WM_ERASEBKGND is suppressed, and
    // WM_PAINT repaints every pixel of this buffer from scratch before
    // blitting it in one BitBlt(). Recreated whenever the client area size
    // changes.
    HDC backBufferDc_ = nullptr;
    HBITMAP backBufferBitmap_ = nullptr;
    HBITMAP backBufferOldBitmap_ = nullptr;
    int backBufferWidthPx_ = 0;
    int backBufferHeightPx_ = 0;
};

}  // namespace avtail
