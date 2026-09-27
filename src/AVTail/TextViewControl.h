#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Highlighting.h"
#include "ManualWindowPlanner.h"

namespace avtail {

// AVTail's custom text-display control (docs/Decisions.md #13) - owner-drawn
// (no RichEdit/ListView underneath - see docs/Decisions.md #1 on why), no
// line wrap, native scrollbars, keyboard navigation, hardcoded default
// font/colors (no user configuration yet).
//
// --- Two independent data sources, one rendered view (docs/Decisions.md #15) ---
// The control's own class comment used to say it is "decoupled from
// FileWatchHandler/FileViewManager" and "holds its entire content in
// memory" - true of the very first cut (section 13), but no longer true
// after the FOLLOW/MANUAL split added in section 15. TextViewControl still
// has no idea what a FileViewManager or an encoding is (SetFollowLines()/
// AppendFollowLines()/ProvideManualWindow() only ever take already-decoded
// text plus the file offset each line started at - see DisplayLine), but it
// is no longer a single unboundedly growing buffer either. It now keeps two:
//
// - followLines_: a small, BOUNDED mirror of FileWatchHandler's own follow
//   (tail-tracking) window, kept up to date by SetFollowLines()/
//   AppendFollowLines() REGARDLESS of which mode is currently active (see
//   TrimFollowLinesToBudget()) - this is what makes returning to auto-scroll
//   after a manual excursion instant: the tail was never allowed to fall
//   behind while the user was looking elsewhere.
// - manualLines_: only populated while manual navigation is active, sourced
//   from an on-demand FileViewManager::RequestDisplayWindow() the caller
//   services via ProvideManualWindow() - see class comment on
//   ManualWindowRequestCallback below and docs/Decisions.md #15's
//   ManualWindowPlanner writeup for the full design (centering, the
//   reload-margin, why a reload is invisible to the user).
//
// autoScroll_ (unchanged in spirit from section 13 - the feature spec's
// "Auto-/Manuell-Modus") selects which of the two is currently rendered.
// Leaving auto-scroll and returning to it work exactly like before from a
// caller's point of view (arrow keys, PageUp/Down, the mouse wheel, the
// scrollbar - see the same default policy comment on ScrollVerticalTo() as
// section 13 had); what changed is what happens UNDER THE HOOD the instant
// that transition occurs.
//
// --- File-size-oriented scrollbar (docs/Decisions.md #15) ---
// Section 13 deliberately left the vertical scrollbar oriented to
// lines_.size() (how many lines happened to be loaded), not the file's
// actual size, as a stated simplification pending exactly this wiring. It
// is now oriented to the file's actual current byte size (SetKnownFileSize()
// keeps this current on every LineChangeEvent, in BOTH modes, so the
// scrollbar reflects a growing/shrinking file even while the user is
// looking at an unrelated, unmoving part of it) via a fixed-resolution
// SCALED position, not a raw byte offset - see UpdateVerticalScrollBar()'s
// comment on why (SCROLLINFO's nMax/nPos are 32-bit ints; file offsets are
// 64-bit). An exact, file-wide line index (which would allow a truly
// line-precise scrollbar even for a huge file) is still explicitly future
// work - see docs/Decisions.md #12's "Der Zeilen-Offset-Index".
class TextViewControl {
public:
    // One line as TextViewControl knows it: already-decoded display text
    // plus the absolute file offset its content begins at. The offset is
    // not just metadata - it is the coordinate system this whole class
    // navigates in (see class comment): unlike a plain array index, a file
    // offset stays meaningful across a follow<->manual mode switch or a
    // manual-window reload, which is what lets both happen without the
    // visible content jumping (docs/Decisions.md #15).
    struct DisplayLine {
        std::int64_t fileOffset = 0;
        std::wstring text;

        // Text-Highlighting ([10] AVTail - Text Highlighting.md,
        // docs/Decisions.md - neuer Abschnitt): bereits fertig aufgeloeste
        // Format-Segmente fuer `text`, wie von
        // avtail::CompiledHighlightRules::ComputeStyledSegments() geliefert.
        // Leer (der haeufige Fall - keine Regel trifft) heisst "ganz normal
        // im Standard-Stil zeichnen", genau wie vor Einfuehrung dieses
        // Felds - siehe PaintToBackBuffer()'s Fast-Path. TextViewControl
        // selbst kennt keine Highlighting-Regeln - das Feld kommt bereits
        // fertig berechnet vom Aufrufer (main.cpp), analog dazu, dass
        // TextViewControl auch die Text-Dekodierung selbst nicht kennt (vgl.
        // Klassenkommentar oben).
        std::vector<StyledSegment> segments;

        // Variable Zeilenhoehe ([10] AVTail - Text Highlighting.md: "Die
        // Zeilenhoehe wird dabei vom hoechsten vertikalen Platzbedarf
        // bestimmt"): lazy berechnete, gecachte Pixel-Hoehe dieser Zeile
        // ueber alle ihre Laufweiten hinweg, plus der y-Versatz der
        // gemeinsamen Grundlinie ab Zeilenanfang - siehe
        // TextViewControl::EnsureLineMetricsCached(). -1 = noch nicht
        // berechnet. `mutable`, aus demselben Grund wie `segments` oben
        // keins ist: die Berechnung passiert erst on-demand in
        // TextViewControl (const-Zugriff ueber ActiveLines()), aber die
        // Cache-Lebensdauer ist an genau diese DisplayLine-Instanz
        // gebunden - kein separates Invalidieren noetig, sie verschwindet
        // automatisch mit ihrer Zeile (Trim/Ersetzen).
        mutable int cachedHeightPx = -1;
        mutable int cachedBaselineOffsetPx = 0;
    };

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

    // --- Follow-buffer feed (docs/Decisions.md #15) ---
    // Both keep followLines_ up to date REGARDLESS of the current mode -
    // see class comment. SetFollowLines() additionally jumps to (and
    // thereby starts/resumes following) the last line if auto-scroll is
    // currently active, mirroring section 13's original SetLines() default
    // for Loaded/Rotated/TruncatedInPlace: those events hand back the
    // decoder's full re-decode of the current follow window from scratch,
    // which is indistinguishable from a freshly opened file as far as this
    // control is concerned. `fileSize` is threaded through on every call -
    // see SetKnownFileSize().
    void SetFollowLines(std::vector<DisplayLine> lines, std::int64_t fileSize);
    void AppendFollowLines(std::vector<DisplayLine> newLines, std::int64_t fileSize);

    // Updates only the scrollbar's file-size bound, touching neither
    // followLines_ nor manualLines_ - for LineChangeEvent kinds that carry
    // no new line content (Unchanged/Deleted) but do carry the file's
    // current size, and for keeping the scrollbar accurate while manual
    // mode is showing unrelated content elsewhere in the file (see class
    // comment "File-size-oriented scrollbar"). SetFollowLines()/
    // AppendFollowLines()/ProvideManualWindow() already update this
    // themselves - only needed as its own call for events that call none
    // of those.
    void SetKnownFileSize(std::int64_t fileSize);

    // --- Manual-window plumbing (docs/Decisions.md #15) ---
    // Fired whenever manual navigation needs a window loaded from disk -
    // either the instant the user leaves auto-follow (first entry into
    // manual mode - see ScrollVerticalTo()/JumpToOffset()) or, later,
    // whenever ManualWindowPlanner::OnViewportChanged() decides the
    // viewport has come within the reload margin of the currently loaded
    // manual window's edge. The callback's job is exactly one call:
    // FileViewManager::RequestDisplayWindow(offset, length) - and, once
    // that request has actually been serviced (which fires no event of its
    // own - see FileViewManager::CurrentDisplayWindow()'s comment), calling
    // ProvideManualWindow() back in here. TextViewControl deliberately has
    // no reference to FileViewManager itself (see docs/Decisions.md #13's
    // "bewusste Vereinfachung", carried forward): it only ever asks for a
    // byte range and later receives decoded lines for one.
    using ManualWindowRequestCallback = std::function<void(std::int64_t offset, std::size_t length)>;
    void SetManualWindowRequestCallback(ManualWindowRequestCallback callback);

    // Fired the moment manual mode ends and auto-scroll resumes (reaching
    // the file's true current end, by any means - see ScrollVerticalTo()'s
    // default-policy comment) - the caller's job is
    // FileViewManager::ReleaseManualWindow(), handing the display window
    // back to mirroring the follow window (docs/Decisions.md #11/#12).
    // Fired only for an actual manual->follow transition, never
    // spuriously - see ResumeFollowing()'s guard.
    using ManualWindowReleaseCallback = std::function<void()>;
    void SetManualWindowReleaseCallback(ManualWindowReleaseCallback callback);

    // docs/Decisions.md #17 - "Robustheit bei extrem langen Zeilen": fired
    // whenever ManualWindowPlanner::IsStalled() changes value - i.e. edge-
    // triggered, not on every check - so a client can update a status
    // display (e.g. "keine Zeilengrenze in der Naehe gefunden") without
    // having to poll or de-duplicate itself. `stalled == true` means manual
    // navigation has given up finding a line boundary in the current
    // direction after Config::maxConsecutiveEmptyReloads attempts (a single
    // line spans at least that many half-windows with no terminator
    // anywhere in it); `false` means it is navigable again - either a
    // reload succeeded, or the user left manual mode entirely (see
    // ResumeFollowing(), which always reports false on the way out).
    using ManualStallStatusChangedCallback = std::function<void(bool stalled)>;
    void SetManualStallStatusChangedCallback(ManualStallStatusChangedCallback callback);

    // Delivers a previously requested manual window's decoded content
    // (windowStart/windowEnd are the RAW byte bounds actually served - not
    // necessarily lines.front()/back().fileOffset, since a window's first/
    // last line can itself be a dropped fragment; TextViewControl needs the
    // true bounds to know whether scrolling further would even need
    // another reload, see CanReachFileStart()/CanReachFileEnd() usage in
    // ScrollVerticalTo()). If this control has since left manual mode again
    // (e.g. the user hit Ctrl+End before this request landed), the call is
    // a no-op other than updating fileSize_ - there is nothing left to
    // swap in for. Otherwise performs the "seamless swap" central to
    // docs/Decisions.md #15: the exact file offset currently at the top of
    // the viewport is preserved across the swap (re-located in the new
    // data), so nothing visibly moves even though the underlying buffer
    // was just replaced.
    void ProvideManualWindow(std::vector<DisplayLine> lines, std::int64_t windowStart,
                              std::int64_t windowEnd, std::int64_t fileSize);

    // Whether the view currently follows the end of the content ("Auto
    // mode" in the feature spec). Also flips as a side effect of vertical
    // scrolling (see ScrollVerticalTo()'s comment) to match the spec's
    // stated *default* policies for both mode transitions. Making either
    // transition independently configurable (the spec's non-default policy
    // option) is deferred - see docs/Decisions.md #13.
    bool IsAutoScroll() const { return autoScroll_; }
    void SetAutoScroll(bool enabled);

    // [10] AVTail - Text Highlighting.md, Abschnitt "Optionen fuer das
    // Highlighting": wie eine Zeile mit unterschiedlich hohen Laufweiten
    // (verschiedene Schriftgroessen/-arten durch Highlighting-Regeln)
    // vertikal ausgerichtet wird, sobald ihre Hoehe dadurch variiert - siehe
    // EnsureLineMetricsCached()/DrawStyledLine() in der .cpp fuer die beiden
    // grundverschiedenen Berechnungen. Anwendungsweite Einstellung (keine
    // Konfigurationsschicht/UI dafuer bisher, siehe docs/ToDo.md) -
    // `SharedBaseline` ist der in [10] spezifizierte Standard.
    enum class VerticalAlignment {
        // Alle Laufweiten teilen sich eine gemeinsame Grundlinie (maxAscent
        // separat von maxDescent maximiert) - siehe docs/Decisions.md #18.
        SharedBaseline,
        // Trivialer Ansatz (Auftraggeber-Entscheidung): kein
        // Grundlinien-Ausgleich. Die Zeilenhoehe ist schlicht das groesste
        // tmHeight aller in der Zeile benutzten Fonts; jeder Lauf wird
        // bezogen auf sein EIGENES tmHeight vertikal in dieser Box
        // zentriert. Bei stark unterschiedlichen Ascent-/Descent-
        // Verhaeltnissen zwischen den Fonts einer Zeile wirkt das optisch
        // unruhig (keine gemeinsame Grundlinie mehr) - das ist hier bewusst
        // in Kauf genommen, nicht ausgeglichen.
        Centered,
    };
    VerticalAlignment GetVerticalAlignment() const { return verticalAlignment_; }
    // Invalidiert den Hoehen-/Grundlinien-Cache aller aktuell geladenen
    // Zeilen (followLines_ UND manualLines_ - beide koennen Segmente mit
    // gecachten Werten unter der ALTEN Ausrichtung tragen) und stoesst ein
    // Neuzeichnen an. Kein Aufrufer heute (main.cpp setzt keinen anderen
    // Wert als den Default) - vorbereitet fuer die kuenftige
    // Konfigurationsschicht.
    void SetVerticalAlignment(VerticalAlignment mode);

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

    // Text-Highlighting-Rendering (docs/Decisions.md - neuer Abschnitt): ein
    // Segment-Stil ist weiterhin optional-feldig (siehe StyledSegment) - erst
    // hier, beim tatsaechlichen Zeichnen, werden fehlende Felder gegen
    // font_/kTextColor/kBackgroundColor aufgeloest. `FontKey` identifiziert
    // eine konkrete GDI-Schriftart (Familie + Punktgroesse + Dekoration);
    // ResolveFont() erzeugt sie lazy per CreateFontIndirectW() und haelt sie
    // im Cache fuer die Fensterlebensdauer (Freigabe in OnDestroy()) - eine
    // neue Regel-Konfiguration erzeugt ohnehin ein neues TextViewControl-
    // Fenster nicht, aber die Anzahl unterschiedlicher, tatsaechlich
    // benutzter Stile ist durch die Regelanzahl begrenzt, nie durch die
    // Zeilenzahl.
    struct FontKey {
        std::wstring family;
        int pointSizeTenths = 0;  // Punktgroesse * 10, um float-Rundung als Map-Key zu vermeiden.
        Decoration decoration = Decoration::None;
        bool operator<(const FontKey& other) const;
    };
    // const, weil auch von der (const) Scroll-Arithmetik unten ueber
    // EnsureLineMetricsCached() erreicht - highlightFontCache_ ist deshalb
    // `mutable` (ein reiner Speicher-Cache, keine beobachtbare Zustands-
    // aenderung). EnsureFont() wird hier bewusst NICHT aufgerufen (waere ein
    // echter, nicht nur Cache-Zustand, den man dafuer mutable machen
    // muesste) - font_ ist zu diesem Zeitpunkt immer schon gueltig, da
    // SetFollowLines() selbst EnsureFont() als ersten Schritt aufruft, bevor
    // ueberhaupt eine DisplayLine existiert, die hier ankommen koennte.
    HFONT ResolveFont(const HighlightStyle& style) const;
    void DrawStyledLine(HDC dc, int y, const DisplayLine& line, int width);

    mutable std::map<FontKey, HFONT> highlightFontCache_;

    // Variable Zeilenhoehe (docs/Decisions.md - Text-Highlighting-Abschnitt,
    // Nachtrag "variable Zeilenhoehe"): fuellt DisplayLine::cachedHeightPx/
    // cachedBaselineOffsetPx einmalig. Fast-Path fuer unstilisierte Zeilen
    // (segments.empty()): Hoehe ist trivial lineHeightPx_/fontAscentPx_,
    // keine GDI-Messung noetig - das macht CountLinesForward()/
    // FindTopIndexForBottom() unten fuer den unveraenderten Fall (keine
    // Regel setzt eine abweichende Schriftgroesse) exakt gleichwertig zur
    // alten festen Anzahl*lineHeightPx_-Arithmetik. Sonst: ueber alle in der
    // Zeile tatsaechlich benutzten Fonts (ResolveFont()) TEXTMETRICW
    // einholen und Ascent/Descent GETRENNT maximieren (nicht nur tmHeight
    // insgesamt - sonst verschiebt sich die gemeinsame Grundlinie falsch,
    // wenn ein Font einen groesseren Ascent, ein anderer einen groesseren
    // Descent hat als die uebrigen). `dc` optional (nullptr = eigenes
    // GetDC(hwnd_)/ReleaseDC()) - Aufrufer mit bereits vorhandenem DC
    // (Rendering) vermeiden so ein zusaetzliches GetDC-Paar pro Zeile, ein
    // mehrzeiliger Scroll-Arithmetik-Durchlauf (CountLinesForward() etc.)
    // holt sich stattdessen selbst EIN DC fuer den ganzen Durchlauf.
    void EnsureLineMetricsCached(const DisplayLine& line, HDC dc = nullptr) const;
    int LineHeightPx(const DisplayLine& line, HDC dc = nullptr) const;
    int LineBaselineOffsetPx(const DisplayLine& line, HDC dc = nullptr) const;

    // Vorwaerts-/Rueckwaerts-Zeilenzaehlung ueber variable Hoehen - die neue
    // Grundlage von VisibleLineCount()/MaxTopIndex() (siehe dort). Beide
    // zaehlen mindestens eine Zeile, auch wenn schon die erste allein
    // budgetPx sprengt (gleiche Floor-Semantik wie die bisherige
    // max(1, ...)-Formel).
    int CountLinesForward(int startIndex, int budgetPx) const;
    int FindTopIndexForBottom(int budgetPx) const;
    // Die alte max(1, clientHeightPx_/lineHeightPx_)-Formel - nur noch
    // Fallback fuer ActiveLines().empty() (z.B. direkt nach Create(), bevor
    // die erste Zeile geladen ist), wo es nichts zu durchlaufen gibt, aber
    // UpdateVerticalScrollBar()s Bytes-Schaetzung weiterhin eine grobe
    // Zeilenzahl braucht.
    int FlatLineCountEstimate() const;

    // Ordinary, incremental vertical scrolling: `newTopIndex` is an index
    // into the CURRENTLY active buffer (followLines_ while auto-scrolling,
    // manualLines_ in manual mode) - same shape every caller (OnKeyDown,
    // OnVScroll, OnMouseWheel, OnSize, AppendFollowLines) already computed
    // in section 13, unchanged. See the .cpp for the mode-transition and
    // manual-reload-margin logic layered underneath this in section 15.
    void ScrollVerticalTo(int newTopIndex);

    // A JUMP to an arbitrary file offset, as opposed to an incremental
    // move - used for Ctrl+Home (offset 0), and for a scrollbar-thumb drag
    // (SB_THUMBTRACK/SB_THUMBPOSITION), which can land anywhere in the file
    // in one step, not just one line away from wherever the view currently
    // is. See the .cpp for why this needs different handling from
    // ScrollVerticalTo() (the target is very likely not even in the
    // currently loaded buffer at all).
    void JumpToOffset(std::int64_t targetOffset);

    // Ctrl+End: always exactly SetAutoScroll(true)'s effect (reaching the
    // end always means "resume following", regardless of how you got
    // there - same default policy as ordinary scrolling), spelled out as
    // its own name at that call site for clarity.
    void JumpToEnd();

    // Shared by the "scrolled down to the file's true current end"
    // detection inside ScrollVerticalTo() and by SetAutoScroll(true)/
    // JumpToEnd(): leaves manual mode (if it was active - see the
    // ManualWindowReleaseCallback guard inside), resumes rendering
    // followLines_, and re-pins the view to its end.
    void ResumeFollowing();

    // Compares manualPlanner_.IsStalled() against the last value reported
    // via ManualStallStatusChangedCallback and fires the callback only if
    // it changed (docs/Decisions.md #17) - called after every
    // OnWindowServiced() (inside ProvideManualWindow()) and from
    // ResumeFollowing(), the only two places the planner's stalled state
    // can possibly change.
    void ReportManualStallStatusIfChanged();

    void ScrollHorizontalTo(int newLeftPx);
    int VisibleLineCount() const;
    // Highest index `topLineIndex_` may take within the CURRENTLY active
    // buffer, purely from its loaded size (not file-wide - see class
    // comment; a manual buffer's true "is this the file's real end"
    // question is answered separately, by LoadedReachesFileEnd()).
    int MaxTopIndex() const;
    int MaxHorizontalScroll() const;

    // Whether the currently active buffer's loaded bounds happen to reach
    // the file's real, current end - i.e. whether scrolling past
    // MaxTopIndex() would need another disk read at all, or whether there
    // is genuinely nothing more that way right now. Always true in follow
    // mode (the follow window's end, by construction, IS the file's
    // current end). The symmetric "reached the real file START" question
    // needs no equivalent helper: ManualWindowPlanner::OnViewportChanged()
    // already refuses to reload toward an edge that is already offset 0
    // (see its own comment), so scrolling simply stops at index 0 of
    // whatever is loaded with no further action needed - there is no
    // "leave manual mode" policy tied to reaching the start the way there
    // is for reaching the end.
    bool LoadedReachesFileEnd() const;

    // The buffer currently driving rendering/scrolling - followLines_ or
    // manualLines_, selected by autoScroll_. See class comment.
    const std::vector<DisplayLine>& ActiveLines() const { return autoScroll_ ? followLines_ : manualLines_; }

    // Drops complete lines from the FRONT of followLines_ until its byte
    // span (last line's offset minus first line's offset) no longer
    // exceeds a small multiple of ManualWindowPlanner::Config::windowSize -
    // see AppendFollowLines()'s .cpp comment for why this only runs while
    // auto-scrolling (so it can never trim anything currently visible) and
    // why it exists at all (section 13's original AppendLines() had no
    // such bound and simply grew forever for the lifetime of a follow
    // session - see docs/Decisions.md #15).
    void TrimFollowLinesToBudget();

    // Locates, by binary search (both buffers are always kept sorted
    // ascending by fileOffset - each is either a full re-decode or an
    // append/prepend, never reordered), the index of the line closest to
    // `offset` without overshooting past the end - the mechanism behind
    // every "keep the same file position visible across a buffer swap"
    // moment (mode transitions, manual-window reloads, ProvideManualWindow()).
    static int FindLineIndexForOffset(const std::vector<DisplayLine>& lines, std::int64_t offset);

    // The file offset of the line at `index`, clamped into `lines`' valid
    // range - 0 for an empty `lines` (std::clamp() itself requires lo <=
    // hi, so `index` cannot simply be clamped against [0, lines.size()-1]
    // when lines.size() is 0; every "which offset should the view be
    // centered/preserved on" call site in this file goes through this
    // helper instead of repeating that guard inline).
    static std::int64_t OffsetAtClampedIndex(const std::vector<DisplayLine>& lines, int index);

    void ResizeBackBuffer(int width, int height);
    void ReleaseBackBuffer();
    void PaintToBackBuffer(HDC dc, int width, int height);

    HWND hwnd_ = nullptr;
    HFONT font_ = nullptr;
    int lineHeightPx_ = 0;
    int charWidthPx_ = 0;
    // font_'s ascent (TEXTMETRICW::tmAscent) - the reference baseline offset
    // within a row that every highlighted run aligns to (docs/Decisions.md -
    // "gemeinsame Grundlinie" per [10]), see DrawStyledLine().
    int fontAscentPx_ = 0;

    // See VerticalAlignment/SetVerticalAlignment() above.
    VerticalAlignment verticalAlignment_ = VerticalAlignment::SharedBaseline;

    std::vector<DisplayLine> followLines_;
    std::vector<DisplayLine> manualLines_;
    int topLineIndex_ = 0;  // index into ActiveLines().
    int maxLineWidthPx_ = 0;  // measured over ActiveLines() only - see RecomputeMaxLineWidth().

    std::int64_t fileSize_ = 0;

    // Raw byte bounds of manualLines_ as last served by ProvideManualWindow() -
    // NOT necessarily manualLines_.front()/back().fileOffset (see that
    // method's comment). Only meaningful while manualWindowLoaded_ is true.
    std::int64_t manualWindowStart_ = 0;
    std::int64_t manualWindowEnd_ = 0;
    bool manualWindowLoaded_ = false;

    ManualWindowPlanner manualPlanner_;
    ManualWindowRequestCallback manualWindowRequestCallback_;
    ManualWindowReleaseCallback manualWindowReleaseCallback_;
    ManualStallStatusChangedCallback manualStallStatusChangedCallback_;
    // See ReportManualStallStatusIfChanged() - the last value actually
    // delivered to manualStallStatusChangedCallback_, so it only fires on
    // an actual change.
    bool lastReportedManualStall_ = false;

    // Set by JumpToOffset() for the duration of an outstanding manual-window
    // request that was triggered by a JUMP (as opposed to incremental
    // scrolling): ProvideManualWindow() re-centers on this offset rather
    // than on topLineIndex_'s current position, which - for a jump - points
    // at content the swap is specifically trying to get AWAY from (see
    // JumpToOffset()'s .cpp comment).
    std::optional<std::int64_t> pendingJumpOffset_;

    int horizontalScrollPx_ = 0;
    bool autoScroll_ = true;

    int clientWidthPx_ = 0;
    int clientHeightPx_ = 0;

    // Double-buffer to avoid flicker: WM_ERASEBKGND is suppressed, and
    // WM_PAINT repaints every pixel of this buffer from scratch before
    // blitting it in one BitBlt(). Recreated whenever the client area size
    // changes. (Unrelated to the manual-window "double buffering" described
    // in the class comment/docs/Decisions.md #15 - this one is a GDI
    // rendering technique, that one is about not disrupting the visible
    // scroll position while a background disk read is in flight. Same word,
    // two different problems, both solved in this class.)
    HDC backBufferDc_ = nullptr;
    HBITMAP backBufferBitmap_ = nullptr;
    HBITMAP backBufferOldBitmap_ = nullptr;
    int backBufferWidthPx_ = 0;
    int backBufferHeightPx_ = 0;
};

}  // namespace avtail
