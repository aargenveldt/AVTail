#include "HelpActions.h"

#include <objbase.h>  // vor commdlg.h: PRINTDLGEX braucht STDMETHOD
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>

#include <algorithm>
#include <cstring>

#include "AVTailVersion.h"
#include "ClipboardHtml.h"
#include "HelpPictures.h"
#include "HelpTextView.h"
#include "Logging.h"
#include "ShellActions.h"
#include "Strings.h"
#include "resource.h"

#ifndef MSFTEDIT_CLASS
#define MSFTEDIT_CLASS L"RICHEDIT50W"
#endif

namespace avtail {

namespace {

enum : UINT { kScopeTopic = 1, kScopeSubtree, kScopeAll, kScopeSheet };

std::string ToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int size =
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

bool WriteFileBytes(const std::wstring& path, const std::string& bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
                    written == bytes.size();
    CloseHandle(file);
    return ok;
}

std::wstring SafeFileName(std::wstring name) {
    for (wchar_t& c : name) {
        if (std::wcschr(L"\\/:*?\"<>|", c) || c < 0x20) {
            c = L'_';
        }
    }
    return name.empty() ? std::wstring(L"AVTail Help") : name;
}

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

HFONT PrinterFont(HDC dc, int points, bool bold) {
    LOGFONTW font{};
    font.lfHeight = -MulDiv(points, GetDeviceCaps(dc, LOGPIXELSY), 72);
    font.lfWeight = bold ? FW_SEMIBOLD : FW_NORMAL;
    wcscpy_s(font.lfFaceName, L"Segoe UI");
    return CreateFontIndirectW(&font);
}

// Druckt `rtf` auf `dc` (Seitenraender 2 cm, Kopf- und Fusszeile).
bool PrintRtf(HDC dc, const std::string& rtf, const std::wstring& title) {
    HWND editor = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_POPUP | ES_MULTILINE, 0, 0, 100, 100, nullptr, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
    if (!editor) {
        return false;
    }
    SetHelpOleCallback(editor);  // sonst fehlen die Bilder
    StreamSource source{&rtf, 0};
    EDITSTREAM stream{};
    stream.dwCookie = reinterpret_cast<DWORD_PTR>(&source);
    stream.pfnCallback = &ReadStream;
    SendMessageW(editor, EM_STREAMIN, SF_RTF, reinterpret_cast<LPARAM>(&stream));
    // Laenge in Zeichenpositionen (mit den Strukturzeichen der Tabellen,
    // die GTL_NUMCHARS nicht mitzaehlt): das Ende der Gesamtmarkierung.
    CHARRANGE all{0, -1};
    SendMessageW(editor, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&all));
    SendMessageW(editor, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&all));
    const LONG length = all.cpMax;

    const int dpiX = GetDeviceCaps(dc, LOGPIXELSX);
    const int dpiY = GetDeviceCaps(dc, LOGPIXELSY);
    const int pageWidth = GetDeviceCaps(dc, PHYSICALWIDTH);
    const int pageHeight = GetDeviceCaps(dc, PHYSICALHEIGHT);
    const int offsetX = GetDeviceCaps(dc, PHYSICALOFFSETX);
    const int offsetY = GetDeviceCaps(dc, PHYSICALOFFSETY);
    // Raender in Geraetepunkten (2 cm), bezogen auf den bedruckbaren Bereich.
    const int marginX = MulDiv(20, dpiX * 10, 254);
    const int marginY = MulDiv(20, dpiY * 10, 254);
    const int band = MulDiv(10, dpiY * 10, 254);  // Platz fuer Kopf/Fuss (1 cm)
    RECT body{marginX - offsetX, marginY - offsetY + band, pageWidth - marginX - offsetX,
              pageHeight - marginY - offsetY - band};
    auto toTwipsX = [dpiX](int v) { return MulDiv(v, 1440, dpiX); };
    auto toTwipsY = [dpiY](int v) { return MulDiv(v, 1440, dpiY); };

    DOCINFOW info{};
    info.cbSize = sizeof(info);
    const std::wstring docName = L"AVTail - " + title;
    info.lpszDocName = docName.c_str();
    if (StartDocW(dc, &info) <= 0) {
        DestroyWindow(editor);
        return false;
    }
    HFONT headFont = PrinterFont(dc, 9, true);
    HFONT footFont = PrinterFont(dc, 8, false);
    bool ok = true;
    LONG position = 0;
    int page = 1;
    while (position < length || page == 1) {
        if (StartPage(dc) <= 0) {
            ok = false;
            break;
        }
        SetBkMode(dc, TRANSPARENT);
        HGDIOBJ old = SelectObject(dc, headFont);
        RECT head{body.left, marginY - offsetY, body.right, body.top - band / 4};
        DrawTextW(dc, title.c_str(), -1, &head, DT_LEFT | DT_BOTTOM | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, footFont);
        RECT foot{body.left, body.bottom + band / 4, body.right, pageHeight - marginY - offsetY};
        const std::wstring left = std::wstring(L"AVTail ") + AVTAIL_VERSION_WSTRING;
        DrawTextW(dc, left.c_str(), -1, &foot, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
        const std::wstring right = FormatStr(IDS_HELP_PAGE, std::to_wstring(page));
        DrawTextW(dc, right.c_str(), -1, &foot, DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, old);

        FORMATRANGE range{};
        range.hdc = dc;
        range.hdcTarget = dc;
        range.rc = RECT{toTwipsX(body.left), toTwipsY(body.top), toTwipsX(body.right), toTwipsY(body.bottom)};
        range.rcPage = RECT{0, 0, toTwipsX(pageWidth), toTwipsY(pageHeight)};
        range.chrg.cpMin = position;
        range.chrg.cpMax = -1;
        const LONG next = static_cast<LONG>(SendMessageW(editor, EM_FORMATRANGE, TRUE, reinterpret_cast<LPARAM>(&range)));
        if (EndPage(dc) <= 0) {
            ok = false;
            break;
        }
        if (next <= position) {
            break;  // kein Fortschritt (leerer Text oder Fehler)
        }
        position = next;
        ++page;
    }
    SendMessageW(editor, EM_FORMATRANGE, FALSE, 0);
    if (ok) {
        EndDoc(dc);
    } else {
        AbortDoc(dc);
    }
    DeleteObject(headFont);
    DeleteObject(footFont);
    DestroyWindow(editor);
    return ok;
}

}  // namespace

bool ChooseHelpScope(HWND owner, POINT anchor, bool sheet, HelpScope& scope) {
    HMENU menu = CreatePopupMenu();
    if (sheet) {
        AppendMenuW(menu, MF_STRING, kScopeSheet, LoadStr(IDS_HELP_SCOPE_SHEET).c_str());
    } else {
        AppendMenuW(menu, MF_STRING, kScopeTopic, LoadStr(IDS_HELP_SCOPE_TOPIC).c_str());
        AppendMenuW(menu, MF_STRING, kScopeSubtree, LoadStr(IDS_HELP_SCOPE_SUBTREE).c_str());
        AppendMenuW(menu, MF_STRING, kScopeAll, LoadStr(IDS_HELP_SCOPE_ALL).c_str());
    }
    const UINT chosen = static_cast<UINT>(
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_TOPALIGN, anchor.x, anchor.y, 0, owner,
                       nullptr));
    DestroyMenu(menu);
    switch (chosen) {
        case kScopeTopic: scope = HelpScope::Topic; return true;
        case kScopeSubtree: scope = HelpScope::Subtree; return true;
        case kScopeAll: scope = HelpScope::All; return true;
        case kScopeSheet: scope = HelpScope::Sheet; return true;
        default: return false;
    }
}

std::vector<int> TopicsForScope(const help::Document& doc, int topic, HelpScope scope) {
    switch (scope) {
        case HelpScope::Topic:
            return topic >= 0 ? std::vector<int>{topic} : std::vector<int>{};
        case HelpScope::Subtree:
        case HelpScope::Sheet:
            return doc.Subtree(topic);
        case HelpScope::All: {
            std::vector<int> all;
            for (std::size_t i = 0; i < doc.topics.size(); ++i) {
                all.push_back(static_cast<int>(i));
            }
            return all;
        }
    }
    return {};
}

void ExportHelp(HWND owner, HINSTANCE instance, const help::Document& doc, const std::vector<int>& topics,
                const std::wstring& baseName, const std::wstring& title) {
    // Filter "Name\0*.ext\0..." aus den drei Texten.
    std::wstring filter;
    const std::pair<UINT, const wchar_t*> kinds[] = {
        {IDS_HELP_FILTER_MD, L"*.md"}, {IDS_HELP_FILTER_HTML, L"*.html"}, {IDS_HELP_FILTER_RTF, L"*.rtf"}};
    for (const auto& kind : kinds) {
        filter += LoadStr(kind.first);
        filter += L'\0';
        filter += kind.second;
        filter += L'\0';
    }
    filter += L'\0';
    wchar_t path[MAX_PATH] = {};
    wcsncpy_s(path, SafeFileName(baseName).c_str(), _TRUNCATE);
    const std::wstring dialogTitle = LoadStr(IDS_HELP_EXPORT_TITLE);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = dialogTitle.c_str();
    ofn.lpstrDefExt = L"md";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) {
        return;
    }
    std::wstring file = path;
    // Endung passend zum gewaehlten Typ (der Dialog haengt nur die
    // Standard-Endung an, wenn keine angegeben wurde).
    const wchar_t* extensions[] = {L".md", L".html", L".rtf"};
    const DWORD index = std::clamp<DWORD>(ofn.nFilterIndex, 1, 3) - 1;
    const std::size_t dot = file.find_last_of(L'.');
    const std::wstring ext = dot == std::wstring::npos ? std::wstring() : file.substr(dot);
    if (_wcsicmp(ext.c_str(), L".md") != 0 && _wcsicmp(ext.c_str(), L".html") != 0 &&
        _wcsicmp(ext.c_str(), L".htm") != 0 && _wcsicmp(ext.c_str(), L".rtf") != 0) {
        file += extensions[index];
    }
    const std::size_t dot2 = file.find_last_of(L'.');
    const std::wstring finalExt = file.substr(dot2);
    std::string bytes;
    if (_wcsicmp(finalExt.c_str(), L".rtf") == 0) {
        help::RtfOptions options = HelpTextView::RtfOptionsFor(instance, 96, 9600, false);
        bytes = help::RenderRtf(doc, topics, options).rtf;
    } else if (_wcsicmp(finalExt.c_str(), L".md") == 0) {
        bytes = ToUtf8(help::RenderMarkdown(doc, topics));
    } else {
        bytes = ToUtf8(help::RenderHtml(doc, topics, title, [instance](const std::wstring& name, const std::wstring& alt) {
            return HelpPictureHtml(instance, name, alt);
        }));
    }
    if (!WriteFileBytes(file, bytes)) {
        const DWORD error = GetLastError();
        AVTAIL_LOG_WRN(L"Help export failed, error " + std::to_wstring(error));
        MessageBoxW(owner, FormatStr(IDS_HELP_EXPORT_FAILED, file).c_str(), LoadStr(IDS_HELP_TITLE).c_str(),
                    MB_OK | MB_ICONWARNING);
        return;
    }
    AVTAIL_LOG_INF(L"Help exported: " + std::to_wstring(topics.size()) + L" topics, " +
                   std::to_wstring(bytes.size()) + L" bytes");
}

void PrintHelp(HWND owner, HINSTANCE instance, const help::Document& doc, const std::vector<int>& topics,
               const std::wstring& title, const HelpTextView* view) {
    if (!HelpTextView::LoadRichEdit()) {
        MessageBoxW(owner, LoadStr(IDS_HELP_PRINT_FAILED).c_str(), LoadStr(IDS_HELP_TITLE).c_str(),
                    MB_OK | MB_ICONWARNING);
        return;
    }
    const bool selection = view && view->IsRich() && view->HasSelection();
    PRINTPAGERANGE range{1, 1};
    PRINTDLGEXW pd{};
    pd.lStructSize = sizeof(pd);
    pd.hwndOwner = owner;
    pd.Flags = PD_RETURNDC | PD_NOPAGENUMS | PD_NOCURRENTPAGE | (selection ? 0 : PD_NOSELECTION);
    pd.nMaxPageRanges = 1;
    pd.lpPageRanges = &range;
    pd.nMinPage = 1;
    pd.nMaxPage = 1;
    pd.nCopies = 1;
    pd.nStartPage = START_PAGE_GENERAL;
    const HRESULT hr = PrintDlgExW(&pd);
    auto cleanup = [&pd]() {
        if (pd.hDevMode) {
            GlobalFree(pd.hDevMode);
        }
        if (pd.hDevNames) {
            GlobalFree(pd.hDevNames);
        }
        if (pd.hDC) {
            DeleteDC(pd.hDC);
        }
    };
    if (FAILED(hr) || pd.dwResultAction != PD_RESULT_PRINT || !pd.hDC) {
        cleanup();
        return;
    }
    std::string rtf;
    if ((pd.Flags & PD_SELECTION) != 0 && view) {
        rtf = view->SelectionRtf();
    } else {
        const int printerDpi = GetDeviceCaps(pd.hDC, LOGPIXELSX);
        const int printable = GetDeviceCaps(pd.hDC, PHYSICALWIDTH) - 2 * MulDiv(20, printerDpi * 10, 254);
        help::RtfOptions options =
            HelpTextView::RtfOptionsFor(instance, 192, MulDiv(printable, 1440, printerDpi), false);
        rtf = help::RenderRtf(doc, topics, options).rtf;
    }
    HCURSOR oldCursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    const bool ok = PrintRtf(pd.hDC, rtf, title);
    SetCursor(oldCursor);
    cleanup();
    if (!ok) {
        AVTAIL_LOG_WRN(L"Help printing failed");
        MessageBoxW(owner, LoadStr(IDS_HELP_PRINT_FAILED).c_str(), LoadStr(IDS_HELP_TITLE).c_str(),
                    MB_OK | MB_ICONWARNING);
    }
}

void CopyHelpMarkdown(HWND owner, const help::Document& doc, const std::vector<help::BlockRef>& blocks) {
    CopyTextToClipboard(owner, help::MarkdownOfBlocks(doc, blocks));
}

void CopyHelpHtml(HWND owner, HINSTANCE instance, const help::Document& doc,
                  const std::vector<help::BlockRef>& blocks) {
    // Nur die gewaehlten Bloecke: ein Teil-Dokument mit diesen Bloecken.
    help::Document part;
    std::vector<int> order;
    for (const help::BlockRef& ref : blocks) {
        if (ref.topic < 0 || ref.block < 0) {
            continue;
        }
        if (order.empty() || part.topics[static_cast<std::size_t>(order.back())].id !=
                                 doc.topics[static_cast<std::size_t>(ref.topic)].id) {
            help::Topic topic;
            topic.id = doc.topics[static_cast<std::size_t>(ref.topic)].id;
            part.topics.push_back(std::move(topic));
            order.push_back(static_cast<int>(part.topics.size()) - 1);
        }
        part.topics.back().blocks.push_back(
            doc.topics[static_cast<std::size_t>(ref.topic)].blocks[static_cast<std::size_t>(ref.block)]);
    }
    const auto picture = [instance](const std::wstring& name, const std::wstring& alt) {
        return HelpPictureHtml(instance, name, alt);
    };
    const std::wstring fragment = help::RenderHtmlFragment(part, order, picture);
    const std::string html = BuildClipboardHtmlFragment(fragment);
    CopyTextToClipboard(owner, help::RenderPlain(part, order), &html);
}

void OpenExternalHelpLink(HWND owner, const std::wstring& url) {
    if (url.rfind(L"https://", 0) != 0 && url.rfind(L"http://", 0) != 0) {
        return;
    }
    if (MessageBoxW(owner, FormatStr(IDS_HELP_OPEN_LINK_Q, url).c_str(), LoadStr(IDS_HELP_TITLE).c_str(),
                    MB_YESNO | MB_ICONQUESTION) == IDYES) {
        ShellExecuteW(owner, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

}  // namespace avtail
