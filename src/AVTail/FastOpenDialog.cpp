#include "FastOpenDialog.h"

#include <commctrl.h>
#include <shobjidl.h>
#include <windowsx.h>

#include <algorithm>
#include <cwchar>
#include <set>
#include <vector>

#include "ConfigSetGeneralEditor.h"
#include "FileCollector.h"
#include "FilterLibraryRegistry.h"
#include "Glob.h"
#include "LongPath.h"
#include "PathMacros.h"
#include "SearchProgress.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailFastOpenDialog";
constexpr wchar_t kTextClassName[] = L"AVTailFastOpenPreview";
// Ohne WS_CLIPCHILDREN: der Rahmen "Entries" zeichnet sein Inneres nicht
// selbst (wie ConfigSetGeneralEditor).
constexpr DWORD kStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME;
constexpr DWORD kExStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 8;
constexpr int kGap = 6;
constexpr int kLabelGap = 6;
constexpr int kMinEditChars = 36;
constexpr int kMinGroupRows = 8;
constexpr int kMinEntryRows = 4;
const COLORREF kErrorColor = RGB(192, 0, 0);
const COLORREF kMatchColor = RGB(0, 112, 0);

enum : int {
    kIdApply = 3,  // OK = 1, Cancel = 2.
    kIdGroupList = 100,
    kIdNew,
    kIdCopy,
    kIdDelete,
    kIdClear,
    kIdName,
    kIdDescription,
    kIdEnabled,
    kIdBase,
    kIdBrowse,
    kIdEntryList,
    kIdAdd,
    kIdRemove,
    kIdUp,
    kIdDown,
    kIdPreview,
    kIdGlob,
    kIdRegex,
    kIdFolder,
    kIdSubfolders,
    kIdPattern,
    kIdTest,
    kIdMacro,
    kIdMacroInfo,
    kIdMacroInsert,
    kIdFolderBrowse,
    kIdView,  // [17]
};

// Rahmen gesperrter Eingabefelder: nach dem normalen Rahmen (Theme) eine
// sichtbare Linie darueber zeichnen. `data` = HBRUSH des Rahmens.
LRESULT CALLBACK DisabledEditFrameProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                       DWORD_PTR data) {
    switch (msg) {
        case WM_NCPAINT: {
            const LRESULT result = DefSubclassProc(hwnd, msg, wParam, lParam);
            if (!IsWindowEnabled(hwnd)) {
                RECT rect{};
                GetWindowRect(hwnd, &rect);
                OffsetRect(&rect, -rect.left, -rect.top);
                HDC dc = GetWindowDC(hwnd);
                FrameRect(dc, &rect, reinterpret_cast<HBRUSH>(data));
                ReleaseDC(hwnd, dc);
            }
            return result;
        }
        case WM_ENABLE: {
            const LRESULT result = DefSubclassProc(hwnd, msg, wParam, lParam);
            RedrawWindow(hwnd, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE | RDW_ERASE);
            return result;
        }
        case WM_NCDESTROY:
            RemoveWindowSubclass(hwnd, &DisabledEditFrameProc, 1);
            break;
        default:
            break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

COLORREF Blend(COLORREF a, COLORREF b, int percentB) {
    auto mix = [percentB](int x, int y) { return (x * (100 - percentB) + y * percentB) / 100; };
    return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)), mix(GetBValue(a), GetBValue(b)));
}

constexpr wchar_t kMacroInfoClassName[] = L"AVTailFastOpenMacroInfo";

// Beschreibung je Makro aus macros::Catalog() (gleiche Reihenfolge ist
// nicht noetig - Zuordnung ueber den Namen).
struct MacroText {
    const wchar_t* name;
    UINT item;
    UINT info;
    bool timeFormat;  // + IDS_FO_MACRO_TIME_FORMAT.
};
constexpr MacroText kMacroTexts[] = {
    {L"DATE", IDS_FO_MACRO_DATE_ITEM, IDS_FO_MACRO_DATE_INFO, false},
    {L"TIMESTAMP", IDS_FO_MACRO_TIMESTAMP_ITEM, IDS_FO_MACRO_TIMESTAMP_INFO, true},
    {L"TIMESTAMPUTC", IDS_FO_MACRO_UTC_ITEM, IDS_FO_MACRO_UTC_INFO, true},
};

const MacroText* FindMacroText(const wchar_t* name) {
    for (const MacroText& text : kMacroTexts) {
        if (wcscmp(text.name, name) == 0) {
            return &text;
        }
    }
    return nullptr;
}

// "&Base folder:" -> "Base folder".
std::wstring FieldName(UINT labelId) {
    std::wstring name;
    for (const wchar_t ch : LoadStr(labelId)) {
        if (ch != L'&' && ch != L':') {
            name += ch;
        }
    }
    return name;
}

std::wstring WithCrLf(const std::wstring& text) {
    std::wstring result;
    result.reserve(text.size() + text.size() / 16);
    for (const wchar_t ch : text) {
        if (ch == L'\n') {
            result += L'\r';
        }
        result += ch;
    }
    return result;
}

int Scale(HWND hwnd, int px) {
    HDC dc = GetDC(hwnd);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd, dc);
    return MulDiv(px, dpi, 96);
}

int TextWidth(HWND hwnd, HFONT font, const std::wstring& text) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    RECT rect{};
    DrawTextW(dc, text.c_str(), -1, &rect, DT_CALCRECT | DT_SINGLELINE);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(rect.right);
}

int FontHeight(HWND hwnd, HFONT font) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(metrics.tmHeight);
}

void Place(HWND hwnd, int x, int y, int width, int height) {
    SetWindowPos(hwnd, nullptr, x, y, std::max(0, width), std::max(0, height), SWP_NOZORDER | SWP_NOACTIVATE);
}

std::wstring Printf(UINT id, int number) {
    wchar_t text[1024]{};
    swprintf_s(text, LoadStr(id).c_str(), number);
    return text;
}

std::wstring Printf(UINT id, const std::wstring& text, int number) {
    std::vector<wchar_t> buffer(LoadStr(id).size() + text.size() + 32);
    swprintf_s(buffer.data(), buffer.size(), LoadStr(id).c_str(), text.c_str(), number);
    return buffer.data();
}

std::wstring Printf(UINT id, int number, const std::wstring& a, const std::wstring& b) {
    std::vector<wchar_t> buffer(LoadStr(id).size() + a.size() + b.size() + 32);
    swprintf_s(buffer.data(), buffer.size(), LoadStr(id).c_str(), number, a.c_str(), b.c_str());
    return buffer.data();
}

std::wstring Printf(UINT id, const std::wstring& a, const std::wstring& b) {
    std::vector<wchar_t> buffer(LoadStr(id).size() + a.size() + b.size() + 32);
    swprintf_s(buffer.data(), buffer.size(), LoadStr(id).c_str(), a.c_str(), b.c_str());
    return buffer.data();
}

bool FileExistsLong(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(ToExtendedLengthPath(path).c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

// --- Tooltips der Listen -------------------------------------------------------

// Ein Werkzeug je Liste, dessen Rechteck der Zeile unter der Maus folgt;
// der Text kommt per TTN_GETDISPINFO (an die Liste).
LRESULT CALLBACK ListTipProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR data) {
    auto* tip = reinterpret_cast<FastOpenDialog::ListTip*>(data);
    switch (msg) {
        case WM_MOUSEMOVE: {
            int item = -1;
            const LRESULT hit = SendMessageW(hwnd, LB_ITEMFROMPOINT, 0, lParam);
            if (HIWORD(hit) == 0) {
                item = LOWORD(hit);
            }
            if (item >= 0 && tip->textFor && tip->textFor(item).empty()) {
                item = -1;
            }
            if (item != tip->item) {
                tip->item = item;
                SendMessageW(tip->tip, TTM_POP, 0, 0);
                TTTOOLINFOW info{};
                info.cbSize = sizeof(info);
                info.hwnd = hwnd;
                info.uId = 1;
                if (item >= 0) {
                    SendMessageW(hwnd, LB_GETITEMRECT, static_cast<WPARAM>(item), reinterpret_cast<LPARAM>(&info.rect));
                }
                SendMessageW(tip->tip, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&info));
            }
            break;
        }
        case WM_MOUSEWHEEL:
        case WM_VSCROLL:
        case WM_MOUSELEAVE:
            tip->item = -2;  // beim naechsten WM_MOUSEMOVE neu bestimmen.
            break;
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->hwndFrom == tip->tip && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                tip->text = tip->item >= 0 && tip->textFor ? tip->textFor(tip->item) : std::wstring();
                info->lpszText = tip->text.data();
                return 0;
            }
            break;
        }
        case WM_NCDESTROY:
            RemoveWindowSubclass(hwnd, &ListTipProc, 1);
            break;
        default:
            break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void AttachListTip(FastOpenDialog::ListTip& tip, HWND owner, HINSTANCE instance, HWND list,
                   std::function<std::wstring(int)> textFor) {
    tip.list = list;
    tip.textFor = std::move(textFor);
    tip.tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0,
                              0, 0, owner, nullptr, instance, nullptr);
    if (!tip.tip) {
        return;
    }
    TTTOOLINFOW info{};
    info.cbSize = sizeof(info);
    info.uFlags = TTF_SUBCLASS;
    info.hwnd = list;
    info.uId = 1;
    info.lpszText = LPSTR_TEXTCALLBACKW;
    SendMessageW(tip.tip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    SendMessageW(tip.tip, TTM_SETMAXTIPWIDTH, 0, Scale(owner, 480));
    // Nach dem Tooltip eingehaengt - kommt also vor ihm an die Reihe.
    SetWindowSubclass(list, &ListTipProc, 1, reinterpret_cast<DWORD_PTR>(&tip));
}

// --- Vorschau: Text in einem modalen Fenster -----------------------------------

struct TextWindow {
    HWND hwnd = nullptr;
    HWND edit = nullptr;
    HWND close = nullptr;
    bool running = false;
    int buttonWidth = 80;
    int buttonHeight = 24;
};

void LayoutTextWindow(TextWindow& window) {
    RECT client{};
    GetClientRect(window.hwnd, &client);
    const int margin = Scale(window.hwnd, kMargin);
    const int buttonTop = client.bottom - margin - window.buttonHeight;
    Place(window.edit, margin, margin, client.right - 2 * margin, buttonTop - 2 * margin);
    Place(window.close, (client.right - window.buttonWidth) / 2, buttonTop, window.buttonWidth, window.buttonHeight);
}

LRESULT CALLBACK TextWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
    }
    auto* window = reinterpret_cast<TextWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (window) {
        switch (msg) {
            case WM_SIZE:
                if (window->edit) {
                    LayoutTextWindow(*window);
                }
                return 0;
            case WM_COMMAND:
                if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
                    window->running = false;
                    return 0;
                }
                break;
            case WM_CLOSE:
                window->running = false;
                return 0;
            case DM_GETDEFID:
                return MAKELRESULT(IDOK, DC_HASDEFID);
            default:
                break;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ShowTextWindow(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT textFont, const std::wstring& title,
                    const std::wstring& text) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &TextWindowProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kTextClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    TextWindow window;
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
    const DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
    window.hwnd = CreateWindowExW(exStyle, kTextClassName, title.c_str(), style, 0, 0, 100, 100, owner, nullptr,
                                  instance, &window);
    if (!window.hwnd) {
        return;
    }
    window.edit = CreateWindowExW(WS_EX_CLIENTEDGE, WC_EDITW, text.c_str(),
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE |
                                      ES_READONLY | ES_AUTOHSCROLL | ES_AUTOVSCROLL,
                                  0, 0, 0, 0, window.hwnd, nullptr, instance, nullptr);
    SendMessageW(window.edit, WM_SETFONT, reinterpret_cast<WPARAM>(textFont), FALSE);
    window.close = CreateWindowExW(0, WC_BUTTONW, LoadStr(IDS_FO_PREVIEW_CLOSE).c_str(),
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 0, 0, window.hwnd,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDOK)), instance, nullptr);
    SendMessageW(window.close, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), FALSE);
    window.buttonWidth = Scale(window.hwnd, 80);
    window.buttonHeight = FontHeight(window.hwnd, uiFont) + Scale(window.hwnd, 10);

    // Etwas kleiner als der Besitzer, mittig darueber.
    RECT ownerRect{};
    GetWindowRect(owner, &ownerRect);
    const int width = std::max(Scale(owner, 520), static_cast<int>(ownerRect.right - ownerRect.left) * 9 / 10);
    const int height = std::max(Scale(owner, 360), static_cast<int>(ownerRect.bottom - ownerRect.top) * 9 / 10);
    SetWindowPos(window.hwnd, nullptr, (ownerRect.left + ownerRect.right - width) / 2,
                 (ownerRect.top + ownerRect.bottom - height) / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    LayoutTextWindow(window);

    EnableWindow(owner, FALSE);
    ShowWindow(window.hwnd, SW_SHOW);
    SetFocus(window.edit);
    SendMessageW(window.edit, EM_SETSEL, 0, 0);
    window.running = true;
    MSG msg{};
    while (window.running) {
        const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
        if (result == 0) {
            PostQuitMessage(static_cast<int>(msg.wParam));
            break;
        }
        if (result == -1) {
            break;
        }
        // Esc schliesst auch aus dem mehrzeiligen Feld (IsDialogMessage
        // reicht es dort nicht als IDCANCEL weiter).
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE &&
            (msg.hwnd == window.hwnd || IsChild(window.hwnd, msg.hwnd))) {
            window.running = false;
            break;
        }
        if (!IsDialogMessageW(window.hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(owner, TRUE);
    SetActiveWindow(owner);
    DestroyWindow(window.hwnd);
}

}  // namespace

// --- Dialog --------------------------------------------------------------------

FastOpenDialog::~FastOpenDialog() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
    if (titleFont_) {
        DeleteObject(titleFont_);
    }
    if (symbolFont_) {
        DeleteObject(symbolFont_);
    }
    if (infoIcon_) {
        DestroyIcon(infoIcon_);
    }
    for (HBRUSH brush : {disabledFillBrush_, disabledFrameBrush_}) {
        if (brush) {
            DeleteObject(brush);
        }
    }
}

void FastOpenDialog::Run(HINSTANCE instance, HWND owner, HFONT uiFont, HFONT inputFont,
                         std::vector<FastOpenGroup> groups, const std::wstring& selectId,
                         const std::wstring& startDirectory, Callbacks callbacks) {
    if (hwnd_) {
        return;
    }
    instance_ = instance;
    owner_ = owner;
    uiFont_ = uiFont;
    inputFont_ = inputFont;
    startDirectory_ = startDirectory;
    callbacks_ = std::move(callbacks);
    list_.Reset(std::move(groups));
    if (!Create()) {
        return;
    }
    int index = list_.IndexOf(selectId);
    if (index < 0) {
        order_ = FastOpenSortedOrder(list_.Entries(), false);
        index = order_.empty() ? -1 : order_.front();
    }
    Select(index);

    EnableWindow(owner_, FALSE);
    SendMessageW(hwnd_, WM_CHANGEUISTATE, MAKEWPARAM(UIS_INITIALIZE, 0), 0);
    ShowWindow(hwnd_, SW_SHOW);
    SetFocus(list_.Empty() ? newButton_ : groupList_);
    running_ = true;
    MSG msg{};
    while (running_) {
        const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
        if (result == 0) {
            PostQuitMessage(static_cast<int>(msg.wParam));  // fuer die Hauptschleife.
            break;
        }
        if (result == -1) {
            break;
        }
        // Das nicht modale Infofenster der Makrohilfe: Esc schliesst es
        // (auch aus dem mehrzeiligen Feld), sonst Dialog-Tastatur.
        if (infoWindow_ && (msg.hwnd == infoWindow_ || IsChild(infoWindow_, msg.hwnd))) {
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                DestroyWindow(infoWindow_);
                continue;
            }
            if (IsDialogMessageW(infoWindow_, &msg)) {
                continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            continue;
        }
        if (!hwnd_ || (msg.hwnd != hwnd_ && !IsChild(hwnd_, msg.hwnd)) || !IsDialogMessageW(hwnd_, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    running_ = false;
    EnableWindow(owner_, TRUE);
    SetActiveWindow(owner_);
    if (hwnd_) {
        DestroyWindow(hwnd_);
    }
}

bool FastOpenDialog::Create() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &FastOpenDialog::StaticWndProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(kExStyle, kClassName, LoadStr(IDS_FO_TITLE).c_str(), kStyle, 0, 0, 100, 100, owner_, nullptr,
                    instance_, this);
    if (!hwnd_) {
        return false;
    }
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, 0);

    LOGFONTW font{};
    GetObjectW(uiFont_, sizeof(font), &font);
    font.lfWeight = FW_BOLD;
    titleFont_ = CreateFontIndirectW(&font);
    GetObjectW(inputFont_, sizeof(font), &font);
    font.lfWeight = FW_BOLD;
    symbolFont_ = CreateFontIndirectW(&font);

    auto control = [this](const wchar_t* className, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0,
                          HFONT controlFont = nullptr) {
        HWND hwnd = CreateWindowExW(exStyle, className, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(controlFont ? controlFont : uiFont_), FALSE);
        return hwnd;
    };
    // In Tab-Reihenfolge.
    listLabel_ = control(WC_STATICW, LoadStr(IDS_FO_LIST_LABEL), SS_LEFT, -1);
    groupList_ = control(WC_LISTBOXW, L"",
                         WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED |
                             LBS_HASSTRINGS,
                         kIdGroupList, WS_EX_CLIENTEDGE);
    newButton_ = control(WC_BUTTONW, LoadStr(IDS_FO_NEW), WS_TABSTOP | BS_PUSHBUTTON, kIdNew);
    copyButton_ = control(WC_BUTTONW, LoadStr(IDS_FO_COPY), WS_TABSTOP | BS_PUSHBUTTON, kIdCopy);
    deleteButton_ = control(WC_BUTTONW, LoadStr(IDS_FO_DELETE), WS_TABSTOP | BS_PUSHBUTTON, kIdDelete);
    clearButton_ = control(WC_BUTTONW, LoadStr(IDS_FO_CLEAR), WS_TABSTOP | BS_PUSHBUTTON, kIdClear);
    title_ = control(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, -1);
    SendMessageW(title_, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont_), FALSE);
    nameLabel_ = control(WC_STATICW, LoadStr(IDS_FO_NAME_LABEL), SS_LEFT, -1);
    name_ = control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdName, WS_EX_CLIENTEDGE);
    descriptionLabel_ = control(WC_STATICW, LoadStr(IDS_FO_DESCRIPTION_LABEL), SS_LEFT, -1);
    description_ = control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdDescription, WS_EX_CLIENTEDGE);
    enabled_ = control(WC_BUTTONW, LoadStr(IDS_FO_ENABLED), WS_TABSTOP | BS_AUTOCHECKBOX, kIdEnabled);
    baseLabel_ = control(WC_STATICW, LoadStr(IDS_FO_BASE_LABEL), SS_LEFT, -1);
    base_ = control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdBase, WS_EX_CLIENTEDGE, inputFont_);
    browse_ = control(WC_BUTTONW, LoadStr(IDS_FO_BROWSE), WS_TABSTOP | BS_PUSHBUTTON, kIdBrowse);
    baseStatus_ = control(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, -1);
    entriesGroup_ = control(WC_BUTTONW, LoadStr(IDS_FO_ENTRIES_GROUP), BS_GROUPBOX, -1);
    entryList_ = control(WC_LISTBOXW, L"",
                         WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT |
                             LBS_OWNERDRAWFIXED | LBS_HASSTRINGS,
                         kIdEntryList, WS_EX_CLIENTEDGE);
    addButton_ = control(WC_BUTTONW, LoadStr(IDS_FO_ADD), WS_TABSTOP | BS_PUSHBUTTON, kIdAdd);
    removeButton_ = control(WC_BUTTONW, LoadStr(IDS_FO_REMOVE), WS_TABSTOP | BS_PUSHBUTTON, kIdRemove);
    upButton_ = control(WC_BUTTONW, LoadStr(IDS_FO_MOVE_UP), WS_TABSTOP | BS_PUSHBUTTON, kIdUp);
    downButton_ = control(WC_BUTTONW, LoadStr(IDS_FO_MOVE_DOWN), WS_TABSTOP | BS_PUSHBUTTON, kIdDown);
    previewButton_ = control(WC_BUTTONW, LoadStr(IDS_FO_PREVIEW), WS_TABSTOP | BS_PUSHBUTTON, kIdPreview);
    glob_ = control(WC_BUTTONW, LoadStr(IDS_FO_GLOB), WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON, kIdGlob);
    regex_ = control(WC_BUTTONW, LoadStr(IDS_FO_REGEX), BS_AUTORADIOBUTTON, kIdRegex);
    // [17] Zielansicht: erste (Standard) oder zweite.
    viewLabel_ = control(WC_STATICW, LoadStr(IDS_FO_TARGET_VIEW), SS_RIGHT, -1);
    viewCombo_ = control(WC_COMBOBOXW, L"", WS_TABSTOP | WS_GROUP | WS_VSCROLL | CBS_DROPDOWNLIST, kIdView);
    SendMessageW(viewCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_FO_VIEW_FIRST).c_str()));
    SendMessageW(viewCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_FO_VIEW_SECOND).c_str()));
    SendMessageW(viewCombo_, CB_SETCURSEL, 0, 0);
    folderLabel_ = control(WC_STATICW, LoadStr(IDS_FO_FOLDER_LABEL), SS_LEFT, -1);
    folder_ = control(WC_EDITW, L"", WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL, kIdFolder, WS_EX_CLIENTEDGE, inputFont_);
    folderBrowse_ = control(WC_BUTTONW, LoadStr(IDS_FO_BROWSE), WS_TABSTOP | BS_PUSHBUTTON, kIdFolderBrowse);
    subfolders_ = control(WC_BUTTONW, LoadStr(IDS_FO_SUBFOLDERS), WS_TABSTOP | BS_AUTOCHECKBOX, kIdSubfolders);
    macroLabel_ = control(WC_STATICW, LoadStr(IDS_FO_MACRO_LABEL), SS_LEFT, -1);
    macroCombo_ = control(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, kIdMacro);
    for (const macros::MacroInfo& info : macros::Catalog()) {
        const MacroText* text = FindMacroText(info.name);
        SendMessageW(macroCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(text ? LoadStr(text->item).c_str() : info.name));
    }
    SendMessageW(macroCombo_, CB_SETCURSEL, 0, 0);
    macroInfo_ = control(WC_BUTTONW, L"", WS_TABSTOP | BS_PUSHBUTTON | BS_ICON, kIdMacroInfo);
    // Das Windows-Symbol "Information" (i im Kreis), klein.
    const int iconSize = GetSystemMetrics(SM_CXSMICON);
    if (SUCCEEDED(LoadIconWithScaleDown(nullptr, IDI_INFORMATION, iconSize, iconSize, &infoIcon_)) && infoIcon_) {
        SendMessageW(macroInfo_, BM_SETIMAGE, IMAGE_ICON, reinterpret_cast<LPARAM>(infoIcon_));
    } else {
        SetWindowTextW(macroInfo_, L"i");
    }
    macroInsert_ = control(WC_BUTTONW, LoadStr(IDS_FO_MACRO_INSERT), WS_TABSTOP | BS_PUSHBUTTON, kIdMacroInsert);
    patternLabel_ = control(WC_STATICW, LoadStr(IDS_FO_PATTERN_LABEL), SS_LEFT, -1);
    pattern_ = control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdPattern, WS_EX_CLIENTEDGE, inputFont_);
    status_ = control(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, -1);
    testLabel_ = control(WC_STATICW, LoadStr(IDS_FO_TEST_LABEL), SS_LEFT, -1);
    test_ = control(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdTest, WS_EX_CLIENTEDGE, inputFont_);
    result_ = control(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, -1);
    macroField_ = pattern_;
    // Gesperrte Felder sichtbar halten: etwas dunkler als der Dialog, mit
    // Rahmen (aus den Systemfarben, also auch bei anderen Farbschemata).
    disabledFill_ = Blend(GetSysColor(COLOR_BTNFACE), GetSysColor(COLOR_BTNSHADOW), 20);
    disabledFillBrush_ = CreateSolidBrush(disabledFill_);
    disabledFrameBrush_ =
        CreateSolidBrush(Blend(GetSysColor(COLOR_BTNFACE), GetSysColor(COLOR_BTNSHADOW), 70));
    for (HWND edit : {name_, description_, base_, folder_, pattern_, test_}) {
        SetWindowSubclass(edit, &DisabledEditFrameProc, 1, reinterpret_cast<DWORD_PTR>(disabledFrameBrush_));
    }
    ok_ = control(WC_BUTTONW, LoadStr(IDS_HL_OK), WS_TABSTOP | WS_GROUP | BS_DEFPUSHBUTTON, IDOK);
    apply_ = control(WC_BUTTONW, LoadStr(IDS_HL_DIALOG_APPLY), WS_TABSTOP | BS_PUSHBUTTON, kIdApply);
    cancel_ = control(WC_BUTTONW, LoadStr(IDS_HL_CANCEL), WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL);
    CheckRadioButton(hwnd_, kIdGlob, kIdRegex, kIdGlob);

    textHeight_ = FontHeight(hwnd_, uiFont_);
    editHeight_ = std::max(textHeight_, FontHeight(hwnd_, inputFont_)) + 2 * GetSystemMetrics(SM_CYEDGE) + 4;
    itemHeight_ = std::max(textHeight_, FontHeight(hwnd_, inputFont_)) + Scale(hwnd_, 4);
    SendMessageW(groupList_, LB_SETITEMHEIGHT, 0, itemHeight_);
    SendMessageW(entryList_, LB_SETITEMHEIGHT, 0, itemHeight_);
    symbolWidth_ = std::max(TextWidth(hwnd_, symbolFont_, L"*?"), TextWidth(hwnd_, symbolFont_, L".*")) +
                   Scale(hwnd_, 10);
    buttonWidth_ = Scale(hwnd_, 84);
    buttonHeight_ = textHeight_ + Scale(hwnd_, 10);
    labelWidth_ = 0;
    // Auswahlfeld der Combobox so hoch wie die Eingabefelder.
    SendMessageW(macroCombo_, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), std::max(textHeight_, editHeight_ - 6));
    for (UINT id : {IDS_FO_NAME_LABEL, IDS_FO_DESCRIPTION_LABEL, IDS_FO_BASE_LABEL, IDS_FO_FOLDER_LABEL,
                    IDS_FO_PATTERN_LABEL, IDS_FO_TEST_LABEL, IDS_FO_MACRO_LABEL}) {
        labelWidth_ = std::max(labelWidth_, TextWidth(hwnd_, uiFont_, LoadStr(id)));
    }
    labelWidth_ += Scale(hwnd_, 4);
    CreateTooltips();

    const SIZE client = MinClientSize();
    RECT frame{0, 0, client.cx, client.cy};
    AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
    const int width = frame.right - frame.left;
    const int height = frame.bottom - frame.top;
    RECT ownerRect{};
    GetWindowRect(owner_, &ownerRect);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& work = monitor.rcWork;
    const int x = std::clamp(static_cast<int>((ownerRect.left + ownerRect.right - width) / 2),
                             static_cast<int>(work.left),
                             std::max(static_cast<int>(work.left), static_cast<int>(work.right) - width));
    const int y = std::clamp(static_cast<int>((ownerRect.top + ownerRect.bottom - height) / 2),
                             static_cast<int>(work.top),
                             std::max(static_cast<int>(work.top), static_cast<int>(work.bottom) - height));
    SetWindowPos(hwnd_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    Layout();
    return true;
}

void FastOpenDialog::CreateTooltips() {
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0,
                           0, hwnd_, nullptr, instance_, nullptr);
    if (tip_) {
        SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, Scale(hwnd_, 480));
        for (HWND control : {browse_, folderBrowse_, previewButton_, glob_, regex_}) {
            TTTOOLINFOW info{};
            info.cbSize = sizeof(info);
            info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            info.hwnd = hwnd_;
            info.uId = reinterpret_cast<UINT_PTR>(control);
            info.lpszText = LPSTR_TEXTCALLBACKW;
            SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        }
    }
    if (tip_) {
        TTTOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        info.hwnd = hwnd_;
        info.uId = reinterpret_cast<UINT_PTR>(macroInsert_);
        info.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    }
    // Eigener Tooltip fuer die Makrobeschreibung: lang, also breiter und
    // lange sichtbar.
    macroTip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0,
                                0, 0, 0, hwnd_, nullptr, instance_, nullptr);
    if (macroTip_) {
        SendMessageW(macroTip_, TTM_SETMAXTIPWIDTH, 0, Scale(hwnd_, 560));
        SendMessageW(macroTip_, TTM_SETDELAYTIME, TTDT_AUTOPOP, MAKELPARAM(32000, 0));
        for (HWND control : {macroCombo_, macroInfo_}) {
            TTTOOLINFOW info{};
            info.cbSize = sizeof(info);
            info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            info.hwnd = hwnd_;
            info.uId = reinterpret_cast<UINT_PTR>(control);
            info.lpszText = LPSTR_TEXTCALLBACKW;
            SendMessageW(macroTip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        }
    }
    AttachListTip(groupTip_, hwnd_, instance_, groupList_, [this](int item) { return GroupTip(item); });
    AttachListTip(entryTip_, hwnd_, instance_, entryList_, [this](int item) { return EntryTip(item); });
}

SIZE FastOpenDialog::MinClientSize() {
    const int margin = Scale(hwnd_, kMargin);
    const int gap = Scale(hwnd_, kGap);
    const int leftWidth = 2 * buttonWidth_ + gap;
    const int editMin = TextWidth(hwnd_, inputFont_, std::wstring(kMinEditChars, L'x'));
    // Rechts: Rahmen (je margin) + Beschriftung + Feld + Buttonspalte.
    const int rightWidth = 2 * margin + labelWidth_ + Scale(hwnd_, kLabelGap) + editMin + gap + buttonWidth_;
    const int width = margin + leftWidth + margin + rightWidth + margin;
    const int leftHeight = margin + 2 * textHeight_ + gap + kMinGroupRows * itemHeight_ + 4 + gap +
                           2 * buttonHeight_ + gap + margin + buttonHeight_ + margin;
    return SIZE{width, std::max(leftHeight, Arrange(width, 0, false))};
}

void FastOpenDialog::Layout() {
    RECT client{};
    GetClientRect(hwnd_, &client);
    Arrange(client.right, client.bottom, true);
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

int FastOpenDialog::Arrange(int width, int height, bool apply) {
    const int margin = Scale(hwnd_, kMargin);
    const int gap = Scale(hwnd_, kGap);
    const int labelGap = Scale(hwnd_, kLabelGap);
    const int checkHeight = textHeight_ + Scale(hwnd_, 4);
    const int statusHeight = 2 * textHeight_;
    auto place = [apply](HWND hwnd, int x, int y, int w, int h) {
        if (apply) {
            Place(hwnd, x, y, w, h);
        }
    };
    const int buttonsTop = height - margin - buttonHeight_;
    const int bottom = buttonsTop - margin;

    // Links: Beschriftung, Liste, zwei Reihen Buttons.
    const int leftWidth = 2 * buttonWidth_ + gap;
    place(listLabel_, margin, margin, leftWidth, 2 * textHeight_);
    const int row2 = bottom - buttonHeight_;
    const int row1 = row2 - gap - buttonHeight_;
    const int listTop = margin + 2 * textHeight_ + gap;
    place(groupList_, margin, listTop, leftWidth, row1 - gap - listTop);
    place(newButton_, margin, row1, buttonWidth_, buttonHeight_);
    place(copyButton_, margin + buttonWidth_ + gap, row1, buttonWidth_, buttonHeight_);
    place(deleteButton_, margin, row2, buttonWidth_, buttonHeight_);
    place(clearButton_, margin + buttonWidth_ + gap, row2, buttonWidth_, buttonHeight_);

    // Rechts: Gruppe.
    const int x0 = margin + leftWidth + margin;
    const int right = width - margin;
    const int editX = x0 + labelWidth_ + labelGap;
    const int labelOffset = (editHeight_ - textHeight_) / 2;
    int y = margin;
    place(title_, x0, y, right - x0, textHeight_);
    y += textHeight_ + gap;
    place(nameLabel_, x0, y + labelOffset, labelWidth_, textHeight_);
    place(name_, editX, y, right - editX, editHeight_);
    y += editHeight_ + gap;
    place(descriptionLabel_, x0, y + labelOffset, labelWidth_, textHeight_);
    place(description_, editX, y, right - editX, editHeight_);
    y += editHeight_ + gap;
    place(enabled_, editX, y, right - editX, checkHeight);
    y += checkHeight + gap;
    const int browseWidth = Scale(hwnd_, 32);
    place(baseLabel_, x0, y + labelOffset, labelWidth_, textHeight_);
    place(base_, editX, y, right - editX - gap - browseWidth, editHeight_);
    place(browse_, right - browseWidth, y, browseWidth, editHeight_);
    y += editHeight_ + Scale(hwnd_, 2);
    place(baseStatus_, editX, y, right - editX, statusHeight);
    y += statusHeight + gap;

    // Rahmen "Entries".
    const int groupTop = y;
    const int inner = x0 + margin;
    const int innerRight = right - margin;
    const int innerEditX = inner + labelWidth_ + labelGap;
    y += textHeight_ + gap;
    const int listY = y;
    // Unter der Liste: Art, Ordner, Makrohilfe, Muster, Status, Testpfad,
    // Ergebnis.
    const int kindRow = std::max(checkHeight, editHeight_);  // [17] mit der Auswahl der Ansicht.
    const int below = gap + kindRow + gap + editHeight_ + gap + editHeight_ + gap + editHeight_ +
                      Scale(hwnd_, 2) + statusHeight + gap + editHeight_ + Scale(hwnd_, 2) + statusHeight + margin;
    const int columnHeight = 5 * buttonHeight_ + 4 * gap + gap;
    const int minList = std::max(kMinEntryRows * itemHeight_ + 4, columnHeight);
    const int listHeight = apply ? std::max(minList, bottom - below - listY) : minList;
    const int columnX = innerRight - buttonWidth_;
    place(entryList_, inner, listY, columnX - gap - inner, listHeight);
    int by = listY;
    for (HWND button : {addButton_, removeButton_, upButton_, downButton_}) {
        place(button, columnX, by, buttonWidth_, buttonHeight_);
        by += buttonHeight_ + gap;
    }
    place(previewButton_, columnX, listY + listHeight - buttonHeight_, buttonWidth_, buttonHeight_);
    y = listY + listHeight + gap;
    const int globWidth = TextWidth(hwnd_, uiFont_, LoadStr(IDS_FO_GLOB)) + Scale(hwnd_, 24);
    const int regexWidth = TextWidth(hwnd_, uiFont_, LoadStr(IDS_FO_REGEX)) + Scale(hwnd_, 24);
    place(glob_, innerEditX, y, globWidth, checkHeight);
    place(regex_, innerEditX + globWidth + gap, y, regexWidth, checkHeight);
    {
        const int comboWidth = std::max(TextWidth(hwnd_, uiFont_, LoadStr(IDS_FO_VIEW_FIRST)),
                                        TextWidth(hwnd_, uiFont_, LoadStr(IDS_FO_VIEW_SECOND))) +
                               Scale(hwnd_, 32);
        const int labelWidth = TextWidth(hwnd_, uiFont_, LoadStr(IDS_FO_TARGET_VIEW)) + Scale(hwnd_, 4);
        const int comboX = innerRight - comboWidth;
        place(viewCombo_, comboX, y, comboWidth, editHeight_ + 3 * itemHeight_);
        place(viewLabel_, comboX - gap - labelWidth, y + labelOffset, labelWidth, textHeight_);
    }
    y += kindRow + gap;
    const int subWidth = TextWidth(hwnd_, uiFont_, LoadStr(IDS_FO_SUBFOLDERS)) + Scale(hwnd_, 24);
    place(folderLabel_, inner, y + labelOffset, labelWidth_, textHeight_);
    const int folderWidth = innerRight - innerEditX - gap - browseWidth - gap - subWidth;
    place(folder_, innerEditX, y, folderWidth, editHeight_);
    place(folderBrowse_, innerEditX + folderWidth + gap, y, browseWidth, editHeight_);
    place(subfolders_, innerRight - subWidth, y + (editHeight_ - checkHeight) / 2, subWidth, checkHeight);
    y += editHeight_ + gap;
    // Makrohilfe direkt ueber dem Muster: Combobox, Info-Button, Insert.
    const int infoSize = editHeight_;
    const int comboWidth = std::max(Scale(hwnd_, 120), std::min(Scale(hwnd_, 300), innerRight - innerEditX -
                                                                                      2 * gap - infoSize -
                                                                                      buttonWidth_));
    place(macroLabel_, inner, y + labelOffset, labelWidth_, textHeight_);
    // Hoehe inkl. aufgeklappter Liste.
    place(macroCombo_, innerEditX, y, comboWidth, editHeight_ + 8 * itemHeight_);
    place(macroInfo_, innerEditX + comboWidth + gap, y, infoSize, infoSize);
    place(macroInsert_, innerEditX + comboWidth + gap + infoSize + gap, y, buttonWidth_, editHeight_);
    y += editHeight_ + gap;
    place(patternLabel_, inner, y + labelOffset, labelWidth_, textHeight_);
    place(pattern_, innerEditX, y, innerRight - innerEditX, editHeight_);
    y += editHeight_ + Scale(hwnd_, 2);
    place(status_, innerEditX, y, innerRight - innerEditX, statusHeight);
    y += statusHeight + gap;
    place(testLabel_, inner, y + labelOffset, labelWidth_, textHeight_);
    place(test_, innerEditX, y, innerRight - innerEditX, editHeight_);
    y += editHeight_ + Scale(hwnd_, 2);
    place(result_, innerEditX, y, innerRight - innerEditX, statusHeight);
    y += statusHeight + margin;
    place(entriesGroup_, x0, groupTop, right - x0, (apply ? std::max(y, bottom) : y) - groupTop);

    // OK, Apply und Cancel mittig (die Rueckgabe: benoetigte Hoehe).
    const int left = (width - 3 * buttonWidth_ - 2 * margin) / 2;
    const HWND buttons[3] = {ok_, apply_, cancel_};
    for (int i = 0; i < 3; ++i) {
        place(buttons[i], left + i * (buttonWidth_ + margin), buttonsTop, buttonWidth_, buttonHeight_);
    }
    return y + margin + buttonHeight_ + margin;
}

FILETIME FastOpenDialog::Now() const {
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    return now;
}

std::wstring FastOpenDialog::Text(HWND edit) const {
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(edit)) + 1, L'\0');
    GetWindowTextW(edit, text.data(), static_cast<int>(text.size()));
    text.resize(wcslen(text.c_str()));
    return text;
}

FastOpenEntry::Kind FastOpenDialog::EntryKind() const {
    return IsDlgButtonChecked(hwnd_, kIdRegex) == BST_CHECKED ? FastOpenEntry::Kind::Regex
                                                              : FastOpenEntry::Kind::Glob;
}

// --- Makrohilfe ----------------------------------------------------------------

int FastOpenDialog::SelectedMacro() const {
    const int index = static_cast<int>(SendMessageW(macroCombo_, CB_GETCURSEL, 0, 0));
    return index >= 0 && index < static_cast<int>(macros::Catalog().size()) ? index : -1;
}

std::wstring FastOpenDialog::MacroHelpText() const {
    const int index = SelectedMacro();
    if (index < 0) {
        return std::wstring();
    }
    const macros::MacroInfo& info = macros::Catalog()[static_cast<std::size_t>(index)];
    const MacroText* text = FindMacroText(info.name);
    std::wstring help = text ? LoadStr(text->info) : std::wstring(info.name);
    if (text && text->timeFormat) {
        help += L"\n\n" + LoadStr(IDS_FO_MACRO_TIME_FORMAT);
    }
    help += L"\n\n" + LoadStr(IDS_FO_MACRO_EXAMPLES);
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    for (const wchar_t* example : info.examples) {
        const macros::ExpandResult result = macros::Expand(example, macros::Target::Plain, now);
        help += L"\n  " + std::wstring(example) + L"   ->   " + (result.problem ? L"?" : result.text);
    }
    return help;
}

HWND FastOpenDialog::MacroTarget() const {
    // Das zuletzt benutzte Feld, sonst Pattern, sonst Base folder.
    for (HWND field : {macroField_, pattern_, base_}) {
        if (field && IsWindowEnabled(field)) {
            return field;
        }
    }
    return nullptr;
}

void FastOpenDialog::OnInsertMacro() {
    const int index = SelectedMacro();
    HWND field = MacroTarget();
    if (index < 0 || !field) {
        return;
    }
    const std::wstring insert = macros::Catalog()[static_cast<std::size_t>(index)].insertText;
    DWORD start = 0;
    DWORD end = 0;
    SendMessageW(field, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
    // Per Tab betreten markiert das Feld den ganzen Text; dann ans Ende
    // (die Cursorposition) statt alles zu ersetzen. Eine Teilauswahl wird
    // ersetzt.
    const DWORD length = static_cast<DWORD>(GetWindowTextLengthW(field));
    if (length > 0 && start == 0 && end >= length) {
        start = end = length;
    }
    SetFocus(field);
    SendMessageW(field, EM_SETSEL, start, end);
    SendMessageW(field, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(insert.c_str()));
}

void FastOpenDialog::OnMacroInfo() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &FastOpenDialog::MacroInfoWndProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kMacroInfoClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    if (!infoWindow_) {
        // Besitzer ist der Dialog: das Fenster bleibt vor ihm und damit vor
        // dem Hauptfenster und schliesst mit ihm.
        const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN;
        // Ohne Fenstersymbol wie die uebrigen Dialoge.
        const DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
        CreateWindowExW(exStyle, kMacroInfoClassName, L"", style, 0, 0, 100, 100, hwnd_, nullptr, instance_, this);
        if (!infoWindow_) {
            return;
        }
        // Mit Zeilenumbruch (kein ES_AUTOHSCROLL): die Absaetze sind lang.
        infoEdit_ = CreateWindowExW(WS_EX_CLIENTEDGE, WC_EDITW, L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                                        ES_AUTOVSCROLL,
                                    0, 0, 0, 0, infoWindow_, nullptr, instance_, nullptr);
        SendMessageW(infoEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(inputFont_), FALSE);
        infoClose_ = CreateWindowExW(0, WC_BUTTONW, LoadStr(IDS_FO_PREVIEW_CLOSE).c_str(),
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 0, 0, infoWindow_,
                                     reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDOK)), instance_, nullptr);
        SendMessageW(infoClose_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);

        // Rechts neben den Dialog, sonst links davon, sonst darueber.
        RECT dialog{};
        GetWindowRect(hwnd_, &dialog);
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& work = monitor.rcWork;
        const int width = std::min(Scale(hwnd_, 620), static_cast<int>(work.right - work.left));
        const int height = std::min(Scale(hwnd_, 520), static_cast<int>(work.bottom - work.top));
        int x = dialog.right;
        if (x + width > work.right) {
            x = dialog.left - width;
            if (x < work.left) {
                x = std::max(static_cast<int>(work.left), static_cast<int>(work.right) - width);
            }
        }
        const int y = std::clamp(static_cast<int>(dialog.top), static_cast<int>(work.top),
                                 std::max(static_cast<int>(work.top), static_cast<int>(work.bottom) - height));
        SetWindowPos(infoWindow_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
        LayoutMacroInfoWindow();
    }
    UpdateMacroInfoWindow();
    ShowWindow(infoWindow_, SW_SHOW);
    SetActiveWindow(infoWindow_);
    SetFocus(infoEdit_);
}

void FastOpenDialog::UpdateMacroInfoWindow() {
    if (!infoWindow_) {
        return;
    }
    const int index = SelectedMacro();
    SetWindowTextW(infoWindow_,
                   index < 0 ? L""
                             : FormatStr(IDS_FO_MACRO_INFO_TITLE,
                                         macros::Catalog()[static_cast<std::size_t>(index)].name)
                                   .c_str());
    SetWindowTextW(infoEdit_, WithCrLf(MacroHelpText()).c_str());
}

void FastOpenDialog::LayoutMacroInfoWindow() {
    if (!infoWindow_ || !infoEdit_ || !infoClose_) {
        return;
    }
    RECT client{};
    GetClientRect(infoWindow_, &client);
    const int margin = Scale(infoWindow_, kMargin);
    const int buttonTop = client.bottom - margin - buttonHeight_;
    Place(infoEdit_, margin, margin, client.right - 2 * margin, buttonTop - 2 * margin);
    Place(infoClose_, (client.right - buttonWidth_) / 2, buttonTop, buttonWidth_, buttonHeight_);
}

LRESULT CALLBACK FastOpenDialog::MacroInfoWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<FastOpenDialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->infoWindow_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<FastOpenDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) {
        switch (msg) {
            case WM_SIZE:
                self->LayoutMacroInfoWindow();
                return 0;
            case WM_COMMAND:
                if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
                    DestroyWindow(hwnd);
                    return 0;
                }
                break;
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case DM_GETDEFID:
                return MAKELRESULT(IDOK, DC_HASDEFID);
            case WM_NCDESTROY:
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
                self->infoWindow_ = nullptr;
                self->infoEdit_ = nullptr;
                self->infoClose_ = nullptr;
                break;
            default:
                break;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void FastOpenDialog::LoadCurrent() {
    const FastOpenGroup* group = Current();
    loading_ = true;
    SetWindowTextW(name_, group ? group->name.c_str() : L"");
    SetWindowTextW(description_, group ? group->description.c_str() : L"");
    CheckDlgButton(hwnd_, kIdEnabled, !group || group->enabled ? BST_CHECKED : BST_UNCHECKED);
    SetWindowTextW(base_, group ? group->baseFolder.c_str() : L"");
    loading_ = false;
    entry_ = group && !group->entries.empty() ? 0 : -1;
    LoadEntry();
    RefreshEntryList();
    UpdateBaseStatus();
}

void FastOpenDialog::LoadEntry() {
    const FastOpenGroup* group = Current();
    const FastOpenEntry* entry = group && entry_ >= 0 && entry_ < static_cast<int>(group->entries.size())
                                     ? &group->entries[static_cast<std::size_t>(entry_)]
                                     : nullptr;
    loading_ = true;
    CheckRadioButton(hwnd_, kIdGlob, kIdRegex,
                     entry && entry->kind == FastOpenEntry::Kind::Regex ? kIdRegex : kIdGlob);
    SetWindowTextW(folder_, entry ? entry->folder.c_str() : L"");
    CheckDlgButton(hwnd_, kIdSubfolders, entry && entry->recursive ? BST_CHECKED : BST_UNCHECKED);
    SendMessageW(viewCombo_, CB_SETCURSEL, entry && entry->view == 2 ? 1 : 0, 0);
    SetWindowTextW(pattern_, entry ? entry->pattern.c_str() : L"");
    loading_ = false;
    UpdateStates();
    UpdateStatus();
    RefreshTest();
}

void FastOpenDialog::StoreCurrent() {
    const FastOpenGroup* current = Current();
    if (!current) {
        return;
    }
    FastOpenGroup group = *current;
    group.name = Text(name_);
    group.description = Text(description_);
    group.enabled = IsDlgButtonChecked(hwnd_, kIdEnabled) == BST_CHECKED;
    group.baseFolder = Text(base_);
    if (entry_ >= 0 && entry_ < static_cast<int>(group.entries.size())) {
        FastOpenEntry& entry = group.entries[static_cast<std::size_t>(entry_)];
        entry.kind = EntryKind();
        entry.pattern = Text(pattern_);
        entry.folder = Text(folder_);
        entry.recursive = IsDlgButtonChecked(hwnd_, kIdSubfolders) == BST_CHECKED;
        entry.view = SendMessageW(viewCombo_, CB_GETCURSEL, 0, 0) == 1 ? 2 : 1;
    }
    list_.Apply(std::move(group));
}

void FastOpenDialog::OnFieldChanged(bool entryField) {
    if (loading_ || !Current()) {
        return;
    }
    StoreCurrent();
    RefreshGroupList();
    UpdateTitle();
    if (entryField) {
        RefreshEntryList();
        UpdateStatus();
    } else {
        UpdateBaseStatus();
        UpdateStatus();  // Expansion des Ordners.
        InvalidateRect(entryList_, nullptr, TRUE);
    }
    UpdateStates();
    RefreshTest();
}

std::wstring FastOpenDialog::DescribeCheck(const FastOpenTextCheck& check, bool folder) const {
    if (check.macro) {
        const macros::Problem& problem = *check.macro;
        const int position = static_cast<int>(problem.offset) + 1;
        switch (problem.kind) {
            case macros::Problem::Kind::Unclosed: return Printf(IDS_FO_MACRO_UNCLOSED, position);
            case macros::Problem::Kind::UnknownMacro: return Printf(IDS_FO_MACRO_UNKNOWN, problem.detail, position);
            case macros::Problem::Kind::InvalidParam: return Printf(IDS_FO_MACRO_PARAM, position);
            case macros::Problem::Kind::InvalidFormat: return Printf(IDS_FO_MACRO_FORMAT, position);
        }
    }
    if (check.syntax) {
        if (folder && check.syntax->kind == PathPatternProblem::Kind::InvalidCharacter) {
            wchar_t text[512]{};
            swprintf_s(text, LoadStr(IDS_FO_FOLDER_INVALID_CHAR).c_str(), check.syntax->character,
                       static_cast<int>(check.syntax->offset) + 1);
            return text;
        }
        return DescribePathPatternProblem(*check.syntax);
    }
    return {};
}

std::wstring FastOpenDialog::GroupProblem(const FastOpenGroup& group, int& entry, bool& nameProblem) const {
    entry = -1;
    nameProblem = false;
    const std::wstring name = TrimFastOpenName(group.name);
    const FILETIME now = Now();
    if (name.empty()) {
        nameProblem = true;
        return LoadStr(IDS_FO_NAME_EMPTY);
    }
    if (FastOpenNameTaken(list_.Entries(), name, group.id)) {
        nameProblem = true;
        return FormatStr(IDS_FO_NAME_TAKEN, name);
    }
    const FastOpenTextCheck base = CheckFastOpenFolder(group.baseFolder, now);
    if (!base.Ok()) {
        return Printf(IDS_FO_BASE_INVALID, name, DescribeCheck(base, true));
    }
    if (group.entries.empty()) {
        return FormatStr(IDS_FO_NO_ENTRIES, name);
    }
    for (std::size_t i = 0; i < group.entries.size(); ++i) {
        const FastOpenEntry& candidate = group.entries[i];
        std::wstring detail;
        if (TrimFastOpenName(candidate.pattern).empty()) {
            detail = LoadStr(IDS_FO_ENTRY_NO_PATTERN);
        } else if (const FastOpenTextCheck check = CheckFastOpenPattern(candidate.kind, candidate.pattern, now);
                   !check.Ok()) {
            detail = DescribeCheck(check, false);
        } else if (candidate.kind == FastOpenEntry::Kind::Regex) {
            const FastOpenTextCheck folder = CheckFastOpenFolder(candidate.folder, now);
            if (!folder.Ok()) {
                detail = FormatStr(IDS_FO_FOLDER_PROBLEM, DescribeCheck(folder, true));
            }
        }
        if (!detail.empty()) {
            entry = static_cast<int>(i);
            return Printf(IDS_FO_ENTRY_INVALID, entry + 1, name, detail);
        }
    }
    return {};
}

bool FastOpenDialog::ValidateCurrent() {
    const FastOpenGroup* group = Current();
    if (!group) {
        return true;
    }
    int entry = -1;
    bool nameProblem = false;
    const std::wstring problem = GroupProblem(*group, entry, nameProblem);
    if (problem.empty()) {
        return true;
    }
    MessageBoxW(hwnd_, problem.c_str(), LoadStr(IDS_FO_TITLE).c_str(), MB_OK | MB_ICONWARNING);
    if (nameProblem) {
        SetFocus(name_);
    } else if (entry >= 0) {
        SelectEntry(entry);
        SetFocus(pattern_);
    } else if (group->entries.empty()) {
        SetFocus(addButton_);
    } else {
        SetFocus(base_);
    }
    return false;
}

void FastOpenDialog::Select(int listIndex) {
    list_.SetCurrent(listIndex);
    LoadCurrent();
    RefreshGroupList();
    UpdateTitle();
    UpdateStates();
}

void FastOpenDialog::SelectEntry(int entry) {
    entry_ = entry;
    SendMessageW(entryList_, LB_SETCURSEL, static_cast<WPARAM>(entry_), 0);
    LoadEntry();
}

void FastOpenDialog::RefreshGroupList() {
    order_ = FastOpenSortedOrder(list_.Entries(), false);
    const int top = static_cast<int>(SendMessageW(groupList_, LB_GETTOPINDEX, 0, 0));
    SendMessageW(groupList_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(groupList_, LB_RESETCONTENT, 0, 0);
    int selected = -1;
    for (std::size_t row = 0; row < order_.size(); ++row) {
        const int index = order_[row];
        const FastOpenGroup& group = list_.Entries()[static_cast<std::size_t>(index)];
        std::wstring text = TrimFastOpenName(group.name);
        if (!group.enabled) {
            text = FormatStr(IDS_FO_DISABLED_MARK, text);
        }
        if (list_.EntryChanged(index)) {
            text = FormatStr(IDS_CS_CHANGED_MARK, text);
        }
        SendMessageW(groupList_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
        if (index == list_.Current()) {
            selected = static_cast<int>(row);
        }
    }
    SendMessageW(groupList_, LB_SETTOPINDEX, static_cast<WPARAM>(std::max(0, top)), 0);
    SendMessageW(groupList_, LB_SETCURSEL, static_cast<WPARAM>(selected), 0);
    SendMessageW(groupList_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(groupList_, nullptr, TRUE);
}

std::wstring FastOpenDialog::EntryText(const FastOpenEntry& entry) const {
    std::wstring text = entry.pattern;
    if (entry.kind == FastOpenEntry::Kind::Regex) {
        text = entry.folder.empty() ? entry.pattern : entry.folder + L"  \x203A  " + entry.pattern;
        if (entry.recursive) {
            text = FormatStr(IDS_FO_SUBFOLDERS_MARK, text);
        }
    }
    // [17] Zielansicht 2 in der Liste kenntlich.
    return entry.view == 2 ? FormatStr(IDS_FO_SECOND_VIEW_MARK, text) : text;
}

void FastOpenDialog::RefreshEntryList() {
    const FastOpenGroup* group = Current();
    const int top = static_cast<int>(SendMessageW(entryList_, LB_GETTOPINDEX, 0, 0));
    SendMessageW(entryList_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(entryList_, LB_RESETCONTENT, 0, 0);
    int widest = 0;
    if (group) {
        for (const FastOpenEntry& entry : group->entries) {
            const std::wstring text = EntryText(entry);
            SendMessageW(entryList_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
            widest = std::max(widest, TextWidth(hwnd_, inputFont_, text));
        }
    }
    SendMessageW(entryList_, LB_SETHORIZONTALEXTENT, static_cast<WPARAM>(symbolWidth_ + widest + Scale(hwnd_, 8)),
                 0);
    SendMessageW(entryList_, LB_SETTOPINDEX, static_cast<WPARAM>(std::max(0, top)), 0);
    SendMessageW(entryList_, LB_SETCURSEL, static_cast<WPARAM>(entry_), 0);
    SendMessageW(entryList_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(entryList_, nullptr, TRUE);
}

void FastOpenDialog::DrawGroupItem(const DRAWITEMSTRUCT& item) {
    if (item.itemID == static_cast<UINT>(-1) || item.itemID >= order_.size()) {
        return;
    }
    const FastOpenGroup& group = list_.Entries()[static_cast<std::size_t>(order_[item.itemID])];
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    FillRect(dc, &rect, GetSysColorBrush(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    const int length = static_cast<int>(SendMessageW(groupList_, LB_GETTEXTLEN, item.itemID, 0));
    std::wstring text(static_cast<std::size_t>(std::max(0, length)) + 1, L'\0');
    SendMessageW(groupList_, LB_GETTEXT, item.itemID, reinterpret_cast<LPARAM>(text.data()));
    text.resize(static_cast<std::size_t>(std::max(0, length)));
    HGDIOBJ oldFont = SelectObject(dc, uiFont_);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(selected ? COLOR_HIGHLIGHTTEXT : group.enabled ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT));
    RECT textRect{rect.left + Scale(hwnd_, 4), rect.top, rect.right - Scale(hwnd_, 2), rect.bottom};
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &textRect,
              DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, oldFont);
    if ((item.itemState & ODS_FOCUS) != 0 && (item.itemState & ODS_NOFOCUSRECT) == 0) {
        DrawFocusRect(dc, &rect);
    }
}

void FastOpenDialog::DrawEntryItem(const DRAWITEMSTRUCT& item) {
    const FastOpenGroup* group = Current();
    if (!group || item.itemID == static_cast<UINT>(-1) || item.itemID >= group->entries.size()) {
        return;
    }
    const FastOpenEntry& entry = group->entries[item.itemID];
    HDC dc = item.hDC;
    RECT rect = item.rcItem;
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    FillRect(dc, &rect, GetSysColorBrush(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    // Fehlerhafte Eintraege rot (ausser markiert).
    const FILETIME now = Now();
    bool valid = !TrimFastOpenName(entry.pattern).empty() && CheckFastOpenPattern(entry.kind, entry.pattern, now).Ok();
    if (valid && entry.kind == FastOpenEntry::Kind::Regex) {
        valid = CheckFastOpenFolder(entry.folder, now).Ok();
    }
    const COLORREF color = selected ? GetSysColor(COLOR_HIGHLIGHTTEXT) : valid ? GetSysColor(COLOR_WINDOWTEXT)
                                                                               : kErrorColor;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT symbolRect{rect.left, rect.top, rect.left + symbolWidth_, rect.bottom};
    HGDIOBJ oldFont = SelectObject(dc, symbolFont_);
    const wchar_t* symbol = entry.kind == FastOpenEntry::Kind::Regex ? L".*" : L"*?";
    DrawTextW(dc, symbol, -1, &symbolRect, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
    SelectObject(dc, inputFont_);
    const std::wstring text = EntryText(entry);
    RECT textRect{symbolRect.right, rect.top, rect.right - Scale(hwnd_, 2), rect.bottom};
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &textRect,
              DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, oldFont);
    if ((item.itemState & ODS_FOCUS) != 0 && (item.itemState & ODS_NOFOCUSRECT) == 0) {
        DrawFocusRect(dc, &rect);
    }
}

std::wstring FastOpenDialog::GroupTip(int item) const {
    if (item < 0 || item >= static_cast<int>(order_.size())) {
        return {};
    }
    const FastOpenGroup& group = list_.Entries()[static_cast<std::size_t>(order_[static_cast<std::size_t>(item)])];
    std::wstring text = TrimFastOpenName(group.name);
    if (!group.description.empty()) {
        text += L"\r\n" + group.description;
    }
    return text;
}

std::wstring FastOpenDialog::EntryTip(int item) const {
    const FastOpenGroup* group = Current();
    if (!group || item < 0 || item >= static_cast<int>(group->entries.size())) {
        return {};
    }
    const FastOpenEntry& entry = group->entries[static_cast<std::size_t>(item)];
    return LoadStr(entry.kind == FastOpenEntry::Kind::Regex ? IDS_FO_REGEX_TIP : IDS_FO_GLOB_TIP) + L"\r\n" +
           EntryText(entry);
}

void FastOpenDialog::UpdateTitle() {
    const FastOpenGroup* group = Current();
    SetWindowTextW(title_, group ? FormatStr(IDS_FO_EDITING, TrimFastOpenName(group->name)).c_str()
                                 : LoadStr(IDS_FO_NONE).c_str());
}

void FastOpenDialog::UpdateStates() {
    const FastOpenGroup* group = Current();
    const bool hasGroup = group != nullptr;
    const int count = group ? static_cast<int>(group->entries.size()) : 0;
    const bool hasEntry = hasGroup && entry_ >= 0 && entry_ < count;
    const bool regex = hasEntry && EntryKind() == FastOpenEntry::Kind::Regex;
    for (HWND control : {nameLabel_, name_, descriptionLabel_, description_, enabled_, baseLabel_, base_, browse_,
                         entryList_, addButton_}) {
        EnableWindow(control, hasGroup);
    }
    EnableWindow(previewButton_, count > 0);
    EnableWindow(removeButton_, hasEntry);
    EnableWindow(upButton_, hasEntry && entry_ > 0);
    EnableWindow(downButton_, hasEntry && entry_ + 1 < count);
    for (HWND control : {glob_, regex_, viewLabel_, viewCombo_, patternLabel_, pattern_, testLabel_, test_}) {
        EnableWindow(control, hasEntry);
    }
    for (HWND control : {folderLabel_, folder_, folderBrowse_, subfolders_}) {
        EnableWindow(control, regex);
    }
    EnableWindow(copyButton_, hasGroup);
    EnableWindow(deleteButton_, hasGroup);
    EnableWindow(clearButton_, !list_.Empty());
    EnableWindow(apply_, list_.CountChanges() > 0);
    EnableWindow(macroInsert_, MacroTarget() != nullptr);
}

void FastOpenDialog::UpdateBaseStatus() {
    const FastOpenGroup* group = Current();
    std::wstring text;
    bool error = false;
    if (group) {
        const std::wstring base = Text(base_);
        const FastOpenTextCheck check = CheckFastOpenFolder(base, Now());
        if (!check.Ok()) {
            error = true;
            text = DescribeCheck(check, true);
        } else if (base.empty()) {
            text = LoadStr(IDS_FO_BASE_EMPTY);
        } else if (check.expanded != base) {
            text = FormatStr(IDS_FO_EXPANDS_TO, check.expanded);
        } else {
            text = LoadStr(IDS_FO_BASE_HINT);
        }
    }
    baseError_ = error;
    SetWindowTextW(baseStatus_, text.c_str());
    InvalidateRect(baseStatus_, nullptr, TRUE);
}

void FastOpenDialog::UpdateStatus() {
    const FastOpenGroup* group = Current();
    std::wstring text;
    bool error = false;
    if (group && entry_ >= 0 && entry_ < static_cast<int>(group->entries.size())) {
        const FastOpenEntry::Kind kind = EntryKind();
        const std::wstring pattern = Text(pattern_);
        const FILETIME now = Now();
        const FastOpenTextCheck check = CheckFastOpenPattern(kind, pattern, now);
        const FastOpenTextCheck folder = kind == FastOpenEntry::Kind::Regex ? CheckFastOpenFolder(Text(folder_), now)
                                                                            : FastOpenTextCheck{};
        if (!check.Ok()) {
            error = true;
            text = DescribeCheck(check, false);
        } else if (!folder.Ok()) {
            error = true;
            text = FormatStr(IDS_FO_FOLDER_PROBLEM, DescribeCheck(folder, true));
        } else if (TrimFastOpenName(pattern).empty()) {
            text = LoadStr(IDS_FO_PATTERN_EMPTY);
        } else if (macros::ContainsMacro(pattern) ||
                   (kind == FastOpenEntry::Kind::Regex && folder.expanded != Text(folder_))) {
            const std::wstring expanded = kind == FastOpenEntry::Kind::Regex && !folder.expanded.empty()
                                              ? folder.expanded + L"  \x203A  " + check.expanded
                                              : check.expanded;
            text = FormatStr(IDS_FO_EXPANDS_TO, expanded);
        } else {
            text = LoadStr(kind == FastOpenEntry::Kind::Regex ? IDS_FO_REGEX_HELP : IDS_FO_GLOB_HELP);
        }
    }
    statusError_ = error;
    SetWindowTextW(status_, text.c_str());
    InvalidateRect(status_, nullptr, TRUE);
}

void FastOpenDialog::RefreshTest() {
    const FastOpenGroup* group = Current();
    std::wstring text;
    bool match = false;
    if (group && entry_ >= 0 && entry_ < static_cast<int>(group->entries.size())) {
        const std::wstring path = Text(test_);
        if (path.empty()) {
            text = LoadStr(IDS_FO_TEST_EMPTY);
        } else {
            switch (TestFastOpenEntry(*group, entry_, path, startDirectory_, Now())) {
                case FastOpenTestResult::Match:
                    match = true;
                    text = LoadStr(IDS_FO_TEST_MATCH);
                    break;
                case FastOpenTestResult::NoMatch: text = LoadStr(IDS_FO_TEST_NO_MATCH); break;
                case FastOpenTestResult::OutsideFolder: text = LoadStr(IDS_FO_TEST_OUTSIDE); break;
                case FastOpenTestResult::InSubfolder: text = LoadStr(IDS_FO_TEST_SUBFOLDER); break;
                case FastOpenTestResult::Invalid: text = LoadStr(IDS_FO_TEST_INVALID); break;
            }
        }
    }
    resultMatch_ = match;
    SetWindowTextW(result_, text.c_str());
    InvalidateRect(result_, nullptr, TRUE);
}

void FastOpenDialog::OnNew() {
    if (!ValidateCurrent()) {
        return;
    }
    FastOpenGroup group;
    group.id = NewFilterGroupId();
    if (group.id.empty()) {
        return;
    }
    group.name = UniqueFastOpenName(list_.Entries(), [](int n) {
        return n == 1 ? LoadStr(IDS_FO_NEW_NAME) : Printf(IDS_FO_NEW_NAME_N, n);
    });
    group.entries.push_back(FastOpenEntry{});  // gleich bereit fuer das erste Muster.
    list_.Add(std::move(group));
    Select(list_.Current());
    SetFocus(name_);
    SendMessageW(name_, EM_SETSEL, 0, -1);
}

void FastOpenDialog::OnCopy() {
    const FastOpenGroup* current = Current();
    if (!current || !ValidateCurrent()) {
        return;
    }
    FastOpenGroup group = *current;
    group.id = NewFilterGroupId();
    if (group.id.empty()) {
        return;
    }
    const std::wstring base = TrimFastOpenName(current->name);
    group.name = UniqueFastOpenName(list_.Entries(), [&base](int n) {
        return n == 1 ? FormatStr(IDS_CS_COPY_NAME, base) : Printf(IDS_CS_COPY_NAME_N, base, n);
    });
    list_.Add(std::move(group));
    Select(list_.Current());
    SetFocus(name_);
    SendMessageW(name_, EM_SETSEL, 0, -1);
}

void FastOpenDialog::OnDelete() {
    const FastOpenGroup* current = Current();
    if (!current) {
        return;
    }
    // Rueckfrage nur, wenn die Gruppe Eintraege hat ([13]).
    const bool hasEntries = std::any_of(current->entries.begin(), current->entries.end(),
                                        [](const FastOpenEntry& entry) { return !entry.pattern.empty(); });
    if (hasEntries &&
        MessageBoxW(hwnd_, FormatStr(IDS_FO_DELETE_CONFIRM, TrimFastOpenName(current->name)).c_str(),
                    LoadStr(IDS_FO_TITLE).c_str(), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    // Danach die in der Anzeige folgende Gruppe (sonst die davor).
    int row = -1;
    for (std::size_t i = 0; i < order_.size(); ++i) {
        if (order_[i] == list_.Current()) {
            row = static_cast<int>(i);
        }
    }
    const int nextRow = row + 1 < static_cast<int>(order_.size()) ? row + 1 : row - 1;
    const std::wstring nextId =
        nextRow >= 0 ? list_.Entries()[static_cast<std::size_t>(order_[static_cast<std::size_t>(nextRow)])].id
                     : std::wstring();
    list_.Delete();
    Select(nextId.empty() ? -1 : list_.IndexOf(nextId));
    SetFocus(groupList_);
}

void FastOpenDialog::OnClear() {
    if (list_.Empty()) {
        return;
    }
    if (MessageBoxW(hwnd_, Printf(IDS_FO_CLEAR_CONFIRM, static_cast<int>(list_.Entries().size())).c_str(),
                    LoadStr(IDS_FO_TITLE).c_str(), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    list_.Clear();
    Select(-1);
    SetFocus(newButton_);
}

void FastOpenDialog::OnAddEntry() {
    const FastOpenGroup* current = Current();
    if (!current) {
        return;
    }
    FastOpenGroup group = *current;
    const int at = entry_ >= 0 ? entry_ + 1 : static_cast<int>(group.entries.size());
    FastOpenEntry entry;
    if (entry_ >= 0 && entry_ < static_cast<int>(group.entries.size())) {
        // Art und Ordner vom aktuellen Eintrag (meist mehrere aehnliche).
        entry.kind = group.entries[static_cast<std::size_t>(entry_)].kind;
        entry.folder = group.entries[static_cast<std::size_t>(entry_)].folder;
        entry.recursive = group.entries[static_cast<std::size_t>(entry_)].recursive;
    }
    group.entries.insert(group.entries.begin() + at, entry);
    list_.Apply(std::move(group));
    entry_ = at;
    RefreshEntryList();
    LoadEntry();
    RefreshGroupList();
    UpdateStates();
    SetFocus(pattern_);
}

void FastOpenDialog::OnRemoveEntry() {
    const FastOpenGroup* current = Current();
    if (!current || entry_ < 0 || entry_ >= static_cast<int>(current->entries.size())) {
        return;
    }
    FastOpenGroup group = *current;
    group.entries.erase(group.entries.begin() + entry_);
    list_.Apply(std::move(group));
    entry_ = std::min(entry_, static_cast<int>(Current()->entries.size()) - 1);
    RefreshEntryList();
    LoadEntry();
    RefreshGroupList();
    UpdateStates();
    SetFocus(entry_ >= 0 ? entryList_ : addButton_);
}

void FastOpenDialog::OnMoveEntry(bool up) {
    const FastOpenGroup* current = Current();
    if (!current || entry_ < 0) {
        return;
    }
    const int other = up ? entry_ - 1 : entry_ + 1;
    if (other < 0 || other >= static_cast<int>(current->entries.size())) {
        return;
    }
    FastOpenGroup group = *current;
    std::swap(group.entries[static_cast<std::size_t>(entry_)], group.entries[static_cast<std::size_t>(other)]);
    list_.Apply(std::move(group));
    entry_ = other;
    RefreshEntryList();
    RefreshGroupList();
    UpdateStates();
}

std::wstring FastOpenDialog::AbsoluteBase() const {
    const FastOpenTextCheck check = CheckFastOpenFolder(Text(base_), Now());
    if (!check.Ok()) {
        return std::wstring();
    }
    return glob::MakeAbsolute(check.expanded.empty() ? startDirectory_ : check.expanded, startDirectory_);
}

namespace {

// "C:\a\b\" -> "C:\a\b" (Laufwerkswurzel "C:\" bleibt).
std::wstring WithoutTrailingSlash(std::wstring path) {
    while (path.size() > 3 && (path.back() == L'\\' || path.back() == L'/')) {
        path.pop_back();
    }
    return path;
}

// `path` relativ zu `base`, wenn es darin liegt ("" = base selbst);
// sonst unveraendert.
std::wstring RelativeIfInside(const std::wstring& path, const std::wstring& base) {
    const std::wstring p = WithoutTrailingSlash(path);
    const std::wstring b = WithoutTrailingSlash(base);
    if (b.empty()) {
        return p;
    }
    if (p.size() == b.size() && _wcsicmp(p.c_str(), b.c_str()) == 0) {
        return std::wstring();
    }
    const bool rootBase = b.back() == L'\\';  // "C:\"
    const std::size_t cut = rootBase ? b.size() : b.size() + 1;
    if (p.size() > cut && _wcsnicmp(p.c_str(), b.c_str(), b.size()) == 0 && (rootBase || p[b.size()] == L'\\')) {
        return p.substr(cut);
    }
    return p;
}

}  // namespace

void FastOpenDialog::OnBrowse(bool entryFolder) {
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return;
    }
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    // Vorgabe: der aktuelle Ordner (expandiert), falls es ihn gibt - beim
    // Regex-Ordner relativ zum Basisordner aufgeloest.
    const std::wstring base = AbsoluteBase();
    std::wstring start = base;
    if (entryFolder && !base.empty()) {
        const FastOpenTextCheck check = CheckFastOpenFolder(Text(folder_), Now());
        start = check.Ok() ? glob::MakeAbsolute(check.expanded.empty() ? base : check.expanded, base) : base;
    }
    if (!start.empty()) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
            dialog->SetFolder(item);
            item->Release();
        }
    }
    if (SUCCEEDED(dialog->Show(hwnd_))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                // EN_CHANGE uebernimmt den Wert.
                if (entryFolder) {
                    // Im Basisordner relativ: bleibt richtig, wenn der
                    // Basisordner Makros enthaelt oder verschoben wird.
                    SetWindowTextW(folder_, (base.empty() ? std::wstring(path) : RelativeIfInside(path, base)).c_str());
                } else {
                    SetWindowTextW(base_, path);
                }
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    dialog->Release();
}

void FastOpenDialog::OnPreview() {
    const FastOpenGroup* current = Current();
    if (!current) {
        return;
    }
    const FastOpenGroup group = *current;
    const FastOpenResolution resolution = ResolveFastOpenGroup(group, startDirectory_, Now());
    // OpenSpec -> Eintrag: die Specs stehen in der Reihenfolge der nicht
    // uebergangenen Eintraege.
    std::set<int> skipped;
    for (const FastOpenSkipped& skip : resolution.skipped) {
        skipped.insert(skip.entry);
    }
    std::vector<int> specEntry;
    for (int i = 0; i < static_cast<int>(group.entries.size()) && skipped.count(-1) == 0; ++i) {
        if (skipped.count(i) == 0) {
            specEntry.push_back(i);
        }
    }

    std::vector<CollectResult> results(resolution.specs.size());
    const bool completed = RunSearchWithProgress(hwnd_, instance_, [&](SearchState& state) {
        CollectOptions options;
        options.cancelled = [&state]() { return state.cancel.load(); };
        options.progress = [&state](std::size_t directories, std::size_t files) {
            state.directories = directories;
            state.files = files;
        };
        for (std::size_t i = 0; i < resolution.specs.size() && !state.cancel; ++i) {
            results[i] = CollectFiles({resolution.specs[i]}, options);
        }
    });

    std::wstring text;
    auto line = [&text](const std::wstring& value) { text += value + L"\r\n"; };
    const FastOpenTextCheck base = CheckFastOpenFolder(group.baseFolder, Now());
    const std::wstring baseFolder =
        base.Ok() ? glob::MakeAbsolute(base.expanded.empty() ? startDirectory_ : base.expanded, startDirectory_)
                  : group.baseFolder;
    line(FormatStr(IDS_FO_PREVIEW_BASE, baseFolder));
    line(L"");
    // Pfade unter dem Basisordner relativ (die Liste bleibt lesbar).
    std::wstring prefix = baseFolder;
    if (!prefix.empty() && prefix.back() != L'\\') {
        prefix += L'\\';
    }
    auto shorten = [&prefix, &base](const std::wstring& path) {
        if (base.Ok() && path.size() > prefix.size() &&
            CompareStringOrdinal(path.c_str(), static_cast<int>(prefix.size()), prefix.c_str(),
                                 static_cast<int>(prefix.size()), TRUE) == CSTR_EQUAL) {
            return path.substr(prefix.size());
        }
        return path;
    };
    std::set<std::wstring> seen;
    int total = 0;
    std::size_t spec = 0;
    for (int i = 0; i < static_cast<int>(group.entries.size()); ++i) {
        const FastOpenEntry& entry = group.entries[static_cast<std::size_t>(i)];
        const std::wstring symbol = entry.kind == FastOpenEntry::Kind::Regex ? L".*  " : L"*?  ";
        const auto skip = std::find_if(resolution.skipped.begin(), resolution.skipped.end(),
                                       [i](const FastOpenSkipped& s) { return s.entry == i || s.entry == -1; });
        if (skip != resolution.skipped.end()) {
            std::wstring reason = skip->check.Ok() ? LoadStr(IDS_FO_ENTRY_NO_PATTERN)
                                                   : DescribeCheck(skip->check, skip->field != FastOpenSkipped::Field::Pattern);
            if (skip->entry == -1) {
                reason = Printf(IDS_FO_BASE_INVALID, TrimFastOpenName(group.name), reason);
            }
            line(Printf(IDS_FO_PREVIEW_SKIPPED, i + 1, symbol + EntryText(entry), reason));
            line(L"");
            continue;
        }
        if (spec >= resolution.specs.size()) {
            break;
        }
        const OpenSpec& openSpec = resolution.specs[spec];
        const std::wstring expanded =
            openSpec.kind == OpenSpec::Kind::Regex
                ? glob::MakeAbsolute(openSpec.folder, openSpec.baseDirectory) + L"  \x203A  " + openSpec.text +
                      (openSpec.recursive ? FormatStr(IDS_FO_SUBFOLDERS_MARK, std::wstring()) : std::wstring())
                : glob::MakeAbsolute(openSpec.text, openSpec.baseDirectory);
        line(Printf(IDS_FO_PREVIEW_ENTRY, i + 1, symbol + expanded, std::wstring()));
        const CollectResult& found = results[spec];
        if (found.files.empty()) {
            line(LoadStr(IDS_FO_PREVIEW_NONE));
        }
        for (const CollectedFile& file : found.files) {
            const std::wstring shown = shorten(file.path);
            if (!seen.insert(file.path).second) {
                line(FormatStr(IDS_FO_PREVIEW_DUPLICATE, shown));
            } else if (openSpec.kind == OpenSpec::Kind::Path && !FileExistsLong(file.path)) {
                line(FormatStr(IDS_FO_PREVIEW_MISSING, shown));
            } else {
                line(L"    " + shown);
                ++total;
            }
        }
        line(L"");
        ++spec;
    }
    line(completed ? Printf(IDS_FO_PREVIEW_TOTAL, total) : LoadStr(IDS_FO_PREVIEW_CANCELLED));
    ShowTextWindow(instance_, hwnd_, uiFont_, inputFont_, FormatStr(IDS_FO_PREVIEW_TITLE, TrimFastOpenName(group.name)),
                   text);
}

bool FastOpenDialog::Commit() {
    if (!ValidateCurrent()) {
        return false;
    }
    // Die anderen Gruppen wurden beim Verlassen geprueft - bis auf Namen, die
    // inzwischen eine andere Gruppe bekommen hat.
    const std::vector<FastOpenGroup>& groups = list_.Entries();
    for (std::size_t i = 0; i < groups.size(); ++i) {
        int entry = -1;
        bool nameProblem = false;
        if (!GroupProblem(groups[i], entry, nameProblem).empty()) {
            Select(static_cast<int>(i));
            ValidateCurrent();
            return false;
        }
    }
    // Namen ohne Leerzeichen am Rand speichern.
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const std::wstring trimmed = TrimFastOpenName(groups[i].name);
        if (trimmed != groups[i].name) {
            FastOpenGroup group = groups[i];
            group.name = trimmed;
            list_.ReplaceAt(static_cast<int>(i), std::move(group));
        }
    }
    if (callbacks_.commit) {
        callbacks_.commit(list_.Entries());
    }
    list_.Rebase();
    const int entry = entry_;
    LoadCurrent();
    if (Current() && entry >= 0 && entry < static_cast<int>(Current()->entries.size())) {
        SelectEntry(entry);
    }
    RefreshGroupList();
    UpdateTitle();
    UpdateStates();
    return true;
}

void FastOpenDialog::OnOk() {
    if (Commit()) {
        running_ = false;
    }
}

void FastOpenDialog::OnCancel() {
    const int changes = list_.CountChanges();
    if (changes > 0 &&
        MessageBoxW(hwnd_, Printf(IDS_FO_CANCEL_CONFIRM, changes).c_str(), LoadStr(IDS_FO_TITLE).c_str(),
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    running_ = false;
}

LRESULT CALLBACK FastOpenDialog::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<FastOpenDialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<FastOpenDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        if (self->hwnd_ == hwnd) {
            self->hwnd_ = nullptr;
        }
        self->running_ = false;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT FastOpenDialog::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            if (ok_) {
                Layout();
            }
            return 0;
        case WM_GETMINMAXINFO: {
            if (!ok_) {
                break;
            }
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            const SIZE client = MinClientSize();
            RECT frame{0, 0, client.cx, client.cy};
            AdjustWindowRectEx(&frame, kStyle, FALSE, kExStyle);
            info->ptMinTrackSize.x = frame.right - frame.left;
            info->ptMinTrackSize.y = frame.bottom - frame.top;
            return 0;
        }
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item->hwndItem == groupList_) {
                DrawGroupItem(*item);
                return TRUE;
            }
            if (item->hwndItem == entryList_) {
                DrawEntryItem(*item);
                return TRUE;
            }
            break;
        }
        case WM_CTLCOLORSTATIC: {
            // Rueckmeldungen grau bzw. rot bei einem Fehler; das Testergebnis
            // gruen bei einem Treffer.
            HDC dc = reinterpret_cast<HDC>(wParam);
            const auto control = reinterpret_cast<HWND>(lParam);
            if (!IsWindowEnabled(control) &&
                (control == name_ || control == description_ || control == base_ || control == folder_ ||
                 control == pattern_ || control == test_)) {
                // Gesperrtes Eingabefeld: sichtbar, aber erkennbar gesperrt.
                SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
                SetBkColor(dc, disabledFill_);
                return reinterpret_cast<LRESULT>(disabledFillBrush_);
            }
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            if (control == baseStatus_) {
                SetTextColor(dc, baseError_ ? kErrorColor : GetSysColor(COLOR_GRAYTEXT));
            } else if (control == status_) {
                SetTextColor(dc, statusError_ ? kErrorColor : GetSysColor(COLOR_GRAYTEXT));
            } else if (control == result_) {
                SetTextColor(dc, resultMatch_ ? kMatchColor : GetSysColor(COLOR_GRAYTEXT));
            } else {
                SetTextColor(dc, GetSysColor(IsWindowEnabled(control) ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT));
            }
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->hwndFrom == tip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                const auto control = reinterpret_cast<HWND>(header->idFrom);
                tipText_ = control == browse_          ? LoadStr(IDS_FO_BROWSE_TIP)
                           : control == folderBrowse_  ? LoadStr(IDS_FO_FOLDER_BROWSE_TIP)
                           : control == previewButton_ ? LoadStr(IDS_FO_PREVIEW_TIP)
                           : control == glob_          ? LoadStr(IDS_FO_GLOB_TIP)
                           : control == regex_         ? LoadStr(IDS_FO_REGEX_TIP)
                                                       : std::wstring();
                if (control == macroInsert_) {
                    const HWND field = MacroTarget();
                    tipText_ = !field             ? LoadStr(IDS_FO_MACRO_INSERT_NONE)
                               : field == base_   ? FormatStr(IDS_FO_MACRO_INSERT_TIP, FieldName(IDS_FO_BASE_LABEL))
                               : field == folder_ ? FormatStr(IDS_FO_MACRO_INSERT_TIP, FieldName(IDS_FO_FOLDER_LABEL))
                                                  : FormatStr(IDS_FO_MACRO_INSERT_TIP, FieldName(IDS_FO_PATTERN_LABEL));
                }
                info->lpszText = tipText_.data();
                return 0;
            }
            if (header->hwndFrom == macroTip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                // Bei aufgeklappter Liste stoert der Tooltip nur.
                const bool dropped = SendMessageW(macroCombo_, CB_GETDROPPEDSTATE, 0, 0) != 0;
                macroTipText_ = dropped ? std::wstring() : MacroHelpText();
                info->lpszText = macroTipText_.data();
                return 0;
            }
            break;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);
            if (code == EN_SETFOCUS && (id == kIdBase || id == kIdFolder || id == kIdPattern)) {
                macroField_ = reinterpret_cast<HWND>(lParam);
                return 0;
            }
            switch (id) {
                case kIdMacroInsert: OnInsertMacro(); return 0;
                case kIdMacroInfo: OnMacroInfo(); return 0;
                case kIdMacro:
                    if (code == CBN_SELCHANGE) {
                        UpdateMacroInfoWindow();
                    }
                    return 0;
                case IDOK: OnOk(); return 0;
                case IDCANCEL: OnCancel(); return 0;
                case kIdApply: Commit(); return 0;
                case kIdNew: OnNew(); return 0;
                case kIdCopy: OnCopy(); return 0;
                case kIdDelete: OnDelete(); return 0;
                case kIdClear: OnClear(); return 0;
                case kIdAdd: OnAddEntry(); return 0;
                case kIdRemove: OnRemoveEntry(); return 0;
                case kIdUp: OnMoveEntry(true); return 0;
                case kIdDown: OnMoveEntry(false); return 0;
                case kIdBrowse: OnBrowse(false); return 0;
                case kIdFolderBrowse: OnBrowse(true); return 0;
                case kIdPreview: OnPreview(); return 0;
                case kIdName:
                case kIdDescription:
                case kIdBase:
                    if (code == EN_CHANGE) {
                        OnFieldChanged(false);
                    }
                    return 0;
                case kIdEnabled:
                    if (code == BN_CLICKED) {
                        OnFieldChanged(false);
                    }
                    return 0;
                case kIdPattern:
                case kIdFolder:
                    if (code == EN_CHANGE) {
                        OnFieldChanged(true);
                    }
                    return 0;
                case kIdGlob:
                case kIdRegex:
                case kIdSubfolders:
                    if (code == BN_CLICKED) {
                        OnFieldChanged(true);
                    }
                    return 0;
                case kIdView:
                    if (code == CBN_SELCHANGE) {
                        OnFieldChanged(true);
                    }
                    return 0;
                case kIdTest:
                    if (code == EN_CHANGE) {
                        RefreshTest();
                    }
                    return 0;
                case kIdGroupList:
                    if (code == LBN_SELCHANGE) {
                        const int row = static_cast<int>(SendMessageW(groupList_, LB_GETCURSEL, 0, 0));
                        if (row < 0 || row >= static_cast<int>(order_.size()) ||
                            order_[static_cast<std::size_t>(row)] == list_.Current()) {
                            return 0;
                        }
                        const std::wstring groupId =
                            list_.Entries()[static_cast<std::size_t>(order_[static_cast<std::size_t>(row)])].id;
                        if (!ValidateCurrent()) {
                            RefreshGroupList();  // Auswahl zurueck.
                            return 0;
                        }
                        Select(list_.IndexOf(groupId));
                    }
                    return 0;
                case kIdEntryList:
                    if (code == LBN_SELCHANGE) {
                        const int row = static_cast<int>(SendMessageW(entryList_, LB_GETCURSEL, 0, 0));
                        if (row >= 0 && row != entry_) {
                            entry_ = row;
                            LoadEntry();
                        }
                    }
                    return 0;
                default:
                    break;
            }
            break;
        }
        case WM_CLOSE:
            OnCancel();
            return 0;
        case DM_GETDEFID:
            return MAKELRESULT(IDOK, DC_HASDEFID);
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace avtail
