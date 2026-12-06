#include "HelpTextView.h"

#include <commctrl.h>
#include <ole2.h>
#include <richedit.h>
#include <richole.h>

#include <algorithm>
#include <climits>
#include <cstring>

#include "HelpPictures.h"
#include "Logging.h"

#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif
#ifndef MSFTEDIT_CLASS
#define MSFTEDIT_CLASS L"RICHEDIT50W"
#endif

namespace avtail {

namespace {

constexpr COLORREF kMatchBackground = RGB(255, 225, 80);

struct StreamSource {
    const std::string* text;
    std::size_t position;
};

DWORD CALLBACK ReadStream(DWORD_PTR cookie, LPBYTE buffer, LONG size, LONG* read) {
    auto* source = reinterpret_cast<StreamSource*>(cookie);
    const std::size_t left = source->text->size() - source->position;
    const std::size_t count = std::min<std::size_t>(left, static_cast<std::size_t>(size));
    std::memcpy(buffer, source->text->data() + source->position, count);
    source->position += count;
    *read = static_cast<LONG>(count);
    return 0;
}

DWORD CALLBACK WriteStream(DWORD_PTR cookie, LPBYTE buffer, LONG size, LONG* written) {
    auto* target = reinterpret_cast<std::string*>(cookie);
    target->append(reinterpret_cast<const char*>(buffer), static_cast<std::size_t>(size));
    *written = size;
    return 0;
}

// Minimaler IRichEditOleCallback: ohne GetNewStorage verwirft RichEdit die
// Bilder (\pict) beim Einlesen. Ein Objekt fuer alle Controls, ohne
// Referenzzaehlung (lebt bis zum Programmende).
class OleCallback final : public IRichEditOleCallback {
public:
    STDMETHODIMP QueryInterface(REFIID riid, void** object) override {
        if (!object) {
            return E_POINTER;
        }
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IRichEditOleCallback)) {
            *object = static_cast<IRichEditOleCallback*>(this);
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 1; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP GetNewStorage(LPSTORAGE* storage) override {
        if (!storage) {
            return E_POINTER;
        }
        *storage = nullptr;
        ILockBytes* bytes = nullptr;
        HRESULT result = CreateILockBytesOnHGlobal(nullptr, TRUE, &bytes);
        if (FAILED(result)) {
            return result;
        }
        result = StgCreateDocfileOnILockBytes(bytes, STGM_SHARE_EXCLUSIVE | STGM_CREATE | STGM_READWRITE, 0, storage);
        bytes->Release();
        return result;
    }
    STDMETHODIMP GetInPlaceContext(LPOLEINPLACEFRAME*, LPOLEINPLACEUIWINDOW*, LPOLEINPLACEFRAMEINFO) override {
        return E_NOTIMPL;
    }
    STDMETHODIMP ShowContainerUI(BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP QueryInsertObject(LPCLSID, LPSTORAGE, LONG) override { return S_OK; }
    STDMETHODIMP DeleteObject(LPOLEOBJECT) override { return S_OK; }
    STDMETHODIMP QueryAcceptData(LPDATAOBJECT, CLIPFORMAT*, DWORD, BOOL, HGLOBAL) override { return S_OK; }
    STDMETHODIMP ContextSensitiveHelp(BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP GetClipboardData(CHARRANGE*, DWORD, LPDATAOBJECT*) override { return E_NOTIMPL; }
    STDMETHODIMP GetDragDropEffect(BOOL drag, DWORD, LPDWORD effect) override {
        if (!drag && effect) {
            *effect = DROPEFFECT_NONE;  // schreibgeschuetzt: nichts hineinziehen
        }
        return S_OK;
    }
    STDMETHODIMP GetContextMenu(WORD, LPOLEOBJECT, CHARRANGE*, HMENU*) override { return E_NOTIMPL; }
};

}  // namespace

void SetHelpOleCallback(HWND richEdit) {
    static OleCallback callback;
    SendMessageW(richEdit, EM_SETOLECALLBACK, 0, reinterpret_cast<LPARAM>(&callback));
}

bool HelpTextView::LoadRichEdit() {
    static int state = -1;  // -1 unbekannt, 0 nicht verfuegbar, 1 geladen
    if (state >= 0) {
        return state == 1;
    }
    // Nur aus System32 ([23] "Laden von Msftedit.dll"); ohne KB2533623
    // (Windows 7) kennt LoadLibraryEx das Flag nicht - dann mit vollem Pfad.
    HMODULE module = LoadLibraryExW(L"msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    DWORD error = module ? ERROR_SUCCESS : GetLastError();
    if (!module && error == ERROR_INVALID_PARAMETER) {
        wchar_t system[MAX_PATH] = {};
        const UINT length = GetSystemDirectoryW(system, MAX_PATH);
        if (length > 0 && length < MAX_PATH) {
            const std::wstring path = std::wstring(system, length) + L"\\msftedit.dll";
            module = LoadLibraryW(path.c_str());
            error = module ? ERROR_SUCCESS : GetLastError();
        }
    }
    state = module ? 1 : 0;
    if (module) {
        // Bilder (\pict) legt RichEdit als statische OLE-Objekte an; dafuer
        // muss OLE auf dem UI-Thread initialisiert sein (main.cpp ruft nur
        // CoInitializeEx). Bleibt bis zum Programmende bestehen.
        const HRESULT ole = OleInitialize(nullptr);
        if (FAILED(ole)) {
            AVTAIL_LOG_WRN(L"Help: OleInitialize failed (" + std::to_wstring(static_cast<long>(ole)) +
                           L") - pictures may be missing");
        }
        AVTAIL_LOG_DBG(L"Help: Msftedit.dll loaded");
    } else {
        AVTAIL_LOG_WRN(L"Help: Msftedit.dll could not be loaded (error " + std::to_wstring(error) +
                       L") - plain text display");
    }
    return module != nullptr;
}

HelpTextView::~HelpTextView() {
    if (hwnd_ && IsWindow(hwnd_)) {
        RemoveWindowSubclass(hwnd_, &HelpTextView::SubclassProc, 1);
    }
}

bool HelpTextView::Create(HWND parent, HINSTANCE instance, int id) {
    instance_ = instance;
    rich_ = LoadRichEdit();
    const DWORD style = WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE | ES_READONLY |
                        ES_AUTOVSCROLL | ES_NOHIDESEL;
    hwnd_ = CreateWindowExW(WS_EX_CLIENTEDGE, rich_ ? MSFTEDIT_CLASS : L"EDIT", L"", style, 0, 0, 10, 10, parent,
                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    if (!hwnd_ && rich_) {
        AVTAIL_LOG_WRN(L"Help: RichEdit window could not be created, error " + std::to_wstring(GetLastError()));
        rich_ = false;
        hwnd_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", style, 0, 0, 10, 10, parent,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    }
    if (!hwnd_) {
        return false;
    }
    if (rich_) {
        SetHelpOleCallback(hwnd_);
        SendMessageW(hwnd_, EM_SETEVENTMASK, 0, ENM_LINK);
        SendMessageW(hwnd_, EM_SETTARGETDEVICE, 0, 0);  // Umbruch an der Fensterbreite
        SendMessageW(hwnd_, EM_SETUNDOLIMIT, 0, 0);
        const int margin = MulDiv(10, Dpi(), 96);
        SendMessageW(hwnd_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(margin, margin));
    } else {
        SendMessageW(hwnd_, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
    }
    SetWindowSubclass(hwnd_, &HelpTextView::SubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
    return true;
}

int HelpTextView::Dpi() const {
    HDC dc = GetDC(nullptr);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(nullptr, dc);
    return dpi > 0 ? dpi : 96;
}

help::RtfOptions HelpTextView::RtfOptionsFor(HINSTANCE instance, int dpi, int widthTwips, bool markers) {
    help::RtfOptions options;
    // Schrift wie die Oberflaeche (Segoe UI, sonst die Meldungsschrift).
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0) &&
        metrics.lfMessageFont.lfFaceName[0] != L'\0') {
        options.fontFace = metrics.lfMessageFont.lfFaceName;
    }
    options.pointSize = 10;
    options.widthTwips = widthTwips;
    options.markers = markers;
    options.picture = [instance, dpi](const std::wstring& name) { return HelpPictureRtf(instance, name, dpi); };
    return options;
}

void HelpTextView::Show(const help::Document& doc, const std::vector<int>& topics, bool childLinks) {
    doc_ = &doc;
    topics_ = topics;
    links_.clear();
    blocks_.clear();
    matches_.clear();
    currentMatch_ = -1;
    if (!rich_) {
        SetWindowTextW(hwnd_, help::RenderPlain(doc, topics).c_str());
        SendMessageW(hwnd_, EM_SETSEL, 0, 0);
        SendMessageW(hwnd_, EM_SCROLLCARET, 0, 0);
        return;
    }
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int dpi = Dpi();
    const int zoom = std::max(10, zoom_);
    const int widthTwips = MulDiv(std::max(200L, client.right - client.left) - MulDiv(24, dpi, 96), 1440 * 100,
                                  dpi * zoom);
    help::RtfOptions options = RtfOptionsFor(instance_, dpi, widthTwips, true);
    options.childLinks = childLinks && topics.size() == 1;
    const help::RtfResult result = help::RenderRtf(doc, topics, options);

    SendMessageW(hwnd_, WM_SETREDRAW, FALSE, 0);
    StreamSource source{&result.rtf, 0};
    EDITSTREAM stream{};
    stream.dwCookie = reinterpret_cast<DWORD_PTR>(&source);
    stream.pfnCallback = &ReadStream;
    SendMessageW(hwnd_, EM_STREAMIN, SF_RTF, reinterpret_cast<LPARAM>(&stream));

    // Marken auswerten und entfernen. Gesucht wird mit EM_FINDTEXTEXW, weil
    // das Zeichenpositionen liefert: der Text aus EM_GETTEXTRANGE laesst die
    // Strukturzeichen von Tabellen weg, seine Indizes passen dort nicht.
    // Die Marken werden in Dokumentreihenfolge entfernt; die gefundene
    // Position ist damit schon die endgueltige.
    SendMessageW(hwnd_, EM_SETREADONLY, FALSE, 0);
    // FR_DOWN | FR_MATCHCASE (commdlg.h, durch WIN32_LEAN_AND_MEAN nicht eingebunden).
    constexpr WPARAM kFindDownMatchCase = 0x1 | 0x4;
    const wchar_t kinds[3] = {help::kLinkStart, help::kLinkEnd, help::kBlockStart};
    auto findMarker = [this](wchar_t c, long from) {
        wchar_t what[2] = {c, L'\0'};
        FINDTEXTEXW find{};
        find.chrg.cpMin = from;
        find.chrg.cpMax = -1;
        find.lpstrText = what;
        return static_cast<long>(
            SendMessageW(hwnd_, EM_FINDTEXTEXW, kFindDownMatchCase, reinterpret_cast<LPARAM>(&find)));
    };
    long next[3] = {findMarker(kinds[0], 0), findMarker(kinds[1], 0), findMarker(kinds[2], 0)};
    std::vector<long> linkStarts;
    std::vector<long> linkEnds;
    std::vector<long> blockStarts;
    for (;;) {
        int kind = -1;
        for (int k = 0; k < 3; ++k) {
            if (next[k] >= 0 && (kind < 0 || next[k] < next[kind])) {
                kind = k;
            }
        }
        if (kind < 0) {
            break;
        }
        const long pos = next[kind];
        (kind == 0 ? linkStarts : kind == 1 ? linkEnds : blockStarts).push_back(pos);
        CHARRANGE range{pos, pos + 1};
        SendMessageW(hwnd_, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&range));
        SendMessageW(hwnd_, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(L""));
        for (long& n : next) {
            if (n > pos) {
                --n;
            }
        }
        next[kind] = findMarker(kinds[kind], pos);
    }
    for (std::size_t i = 0; i < linkStarts.size() && i < linkEnds.size() && i < result.links.size(); ++i) {
        links_.push_back(LinkRange{linkStarts[i], linkEnds[i], result.links[i]});
    }
    for (std::size_t i = 0; i < blockStarts.size() && i < result.blocks.size(); ++i) {
        blocks_.emplace_back(blockStarts[i], result.blocks[i]);
    }
    for (const LinkRange& link : links_) {
        CHARRANGE range{link.start, link.end};
        SendMessageW(hwnd_, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&range));
        CHARFORMAT2W format{};
        format.cbSize = sizeof(format);
        format.dwMask = CFM_LINK;
        format.dwEffects = CFE_LINK;
        SendMessageW(hwnd_, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&format));
    }
    SendMessageW(hwnd_, EM_SETREADONLY, TRUE, 0);
    CHARRANGE start{0, 0};
    SendMessageW(hwnd_, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&start));
    SendMessageW(hwnd_, EM_SETZOOM, static_cast<WPARAM>(zoom_), 100);
    SendMessageW(hwnd_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hwnd_, nullptr, TRUE);
    SendMessageW(hwnd_, WM_VSCROLL, SB_TOP, 0);
}

std::wstring HelpTextView::FullText() const {
    if (!rich_) {
        const int length = GetWindowTextLengthW(hwnd_);
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        GetWindowTextW(hwnd_, text.data(), length + 1);
        text.resize(static_cast<std::size_t>(length));
        return text;
    }
    GETTEXTLENGTHEX query{GTL_NUMCHARS | GTL_PRECISE, 1200};
    const LRESULT length = SendMessageW(hwnd_, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&query), 0);
    if (length <= 0) {
        return {};
    }
    // GT_RAWTEXT: mit den Strukturzeichen der Tabellen, damit die Indizes
    // Zeichenpositionen sind (Suchtreffer, Hervorhebung). Aeltere RichEdit-
    // Versionen ignorieren das Flag; dann liegen Treffer hinter Tabellen
    // ggf. etwas daneben.
    const std::size_t capacity = static_cast<std::size_t>(length) * 2 + 256;
    std::wstring text(capacity, L'\0');
    GETTEXTEX get{};
    get.cb = static_cast<DWORD>(capacity * sizeof(wchar_t));
    get.flags = GT_RAWTEXT;
    get.codepage = 1200;
    const LRESULT copied =
        SendMessageW(hwnd_, EM_GETTEXTEX, reinterpret_cast<WPARAM>(&get), reinterpret_cast<LPARAM>(text.data()));
    text.resize(std::min(capacity - 1, static_cast<std::size_t>(std::max<LRESULT>(0, copied))));
    return text;
}

int HelpTextView::Highlight(const FilterEntry& query, const WordBoundaryConfig& boundaries) {
    if (!matches_.empty() && doc_) {
        // Alte Hervorhebungen weg: neu aufbauen.
        const std::vector<int> topics = topics_;
        Show(*doc_, topics, topics.size() == 1);
    }
    matches_.clear();
    currentMatch_ = -1;
    if (query.text.empty()) {
        return 0;
    }
    matches_ = help::FindAll(FullText(), query, boundaries);
    if (rich_ && !matches_.empty()) {
        SendMessageW(hwnd_, WM_SETREDRAW, FALSE, 0);
        CHARFORMAT2W format{};
        format.cbSize = sizeof(format);
        format.dwMask = CFM_BACKCOLOR;
        format.crBackColor = kMatchBackground;
        for (const help::TextRange& match : matches_) {
            CHARRANGE range{match.start, match.start + match.length};
            SendMessageW(hwnd_, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&range));
            SendMessageW(hwnd_, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&format));
        }
        CHARRANGE start{0, 0};
        SendMessageW(hwnd_, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&start));
        SendMessageW(hwnd_, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(hwnd_, nullptr, TRUE);
    }
    NextMatch(true);
    return static_cast<int>(matches_.size());
}

bool HelpTextView::NextMatch(bool forward) {
    if (matches_.empty()) {
        return false;
    }
    const int count = static_cast<int>(matches_.size());
    if (currentMatch_ < 0) {
        currentMatch_ = forward ? 0 : count - 1;
    } else {
        currentMatch_ = (currentMatch_ + (forward ? 1 : count - 1)) % count;
    }
    const help::TextRange& match = matches_[static_cast<std::size_t>(currentMatch_)];
    if (rich_) {
        CHARRANGE range{match.start, match.start + match.length};
        SendMessageW(hwnd_, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&range));
    } else {
        SendMessageW(hwnd_, EM_SETSEL, static_cast<WPARAM>(match.start), match.start + match.length);
    }
    SendMessageW(hwnd_, EM_SCROLLCARET, 0, 0);
    return true;
}

void HelpTextView::SetZoom(int percent) {
    zoom_ = std::clamp(percent, 25, 400);
    if (rich_) {
        SendMessageW(hwnd_, EM_SETZOOM, static_cast<WPARAM>(zoom_), 100);
    }
}

int HelpTextView::Zoom() const {
    if (rich_) {
        int numerator = 0;
        int denominator = 0;
        if (SendMessageW(hwnd_, EM_GETZOOM, reinterpret_cast<WPARAM>(&numerator), reinterpret_cast<LPARAM>(&denominator)) &&
            numerator > 0 && denominator > 0) {
            return MulDiv(numerator, 100, denominator);
        }
        return 100;
    }
    return zoom_;
}

bool HelpTextView::HasSelection() const {
    if (rich_) {
        CHARRANGE range{};
        SendMessageW(hwnd_, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&range));
        return range.cpMin != range.cpMax;
    }
    DWORD start = 0;
    DWORD end = 0;
    SendMessageW(hwnd_, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
    return start != end;
}

void HelpTextView::Copy() {
    SendMessageW(hwnd_, WM_COPY, 0, 0);
}

void HelpTextView::SelectAll() {
    SendMessageW(hwnd_, EM_SETSEL, 0, -1);
}

std::vector<help::BlockRef> HelpTextView::SelectedBlocks() const {
    std::vector<help::BlockRef> out;
    if (!doc_) {
        return out;
    }
    long selStart = 0;
    long selEnd = 0;
    if (rich_) {
        CHARRANGE range{};
        SendMessageW(hwnd_, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&range));
        selStart = range.cpMin;
        selEnd = range.cpMax;
    }
    if (!rich_ || blocks_.empty() || selStart == selEnd) {
        for (int topic : topics_) {
            const help::Topic& t = doc_->topics[static_cast<std::size_t>(topic)];
            for (std::size_t b = 0; b < t.blocks.size(); ++b) {
                out.push_back(help::BlockRef{topic, static_cast<int>(b)});
            }
        }
        return out;
    }
    for (std::size_t i = 0; i < blocks_.size(); ++i) {
        const long begin = blocks_[i].first;
        const long end = i + 1 < blocks_.size() ? blocks_[i + 1].first : LONG_MAX;
        if (begin < selEnd && end > selStart) {
            out.push_back(blocks_[i].second);
        }
    }
    return out;
}

std::string HelpTextView::SelectionRtf() const {
    std::string out;
    if (!rich_) {
        return out;
    }
    EDITSTREAM stream{};
    stream.dwCookie = reinterpret_cast<DWORD_PTR>(&out);
    stream.pfnCallback = &WriteStream;
    SendMessageW(hwnd_, EM_STREAMOUT, SF_RTF | SFF_SELECTION, reinterpret_cast<LPARAM>(&stream));
    return out;
}

bool HelpTextView::HandleNotify(const NMHDR* header) {
    if (!header || header->hwndFrom != hwnd_ || header->code != EN_LINK) {
        return false;
    }
    const auto* link = reinterpret_cast<const ENLINK*>(header);
    if (link->msg != WM_LBUTTONUP) {
        return false;
    }
    // Kein Sprung, wenn gerade markiert wurde.
    CHARRANGE selection{};
    SendMessageW(hwnd_, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    if (selection.cpMin != selection.cpMax) {
        return false;
    }
    for (const LinkRange& range : links_) {
        if (link->chrg.cpMin < range.end && link->chrg.cpMax > range.start) {
            if (onLink) {
                const std::wstring target = range.target;
                onLink(target);
            }
            return true;
        }
    }
    return false;
}

LRESULT CALLBACK HelpTextView::SubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                            DWORD_PTR data) {
    auto* self = reinterpret_cast<HelpTextView*>(data);
    switch (msg) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (self->onKey && self->onKey(msg, wParam)) {
                return 0;
            }
            break;
        case WM_CHAR:
            // Schreibgeschuetzt: keine Zeichen, kein Warnton.
            return 0;
        case WM_CONTEXTMENU:
            if (self->onContextMenu) {
                POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
                if (point.x == -1 && point.y == -1) {
                    RECT rect{};
                    GetWindowRect(hwnd, &rect);
                    point = POINT{rect.left + 20, rect.top + 20};
                }
                self->onContextMenu(point);
                return 0;
            }
            break;
        case WM_NCDESTROY:
            RemoveWindowSubclass(hwnd, &HelpTextView::SubclassProc, id);
            self->hwnd_ = nullptr;
            break;
        default:
            break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

}  // namespace avtail
