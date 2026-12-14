#include "AboutDialog.h"

#include <commctrl.h>
#include <shellapi.h>

#define PCRE2_CODE_UNIT_WIDTH 16
#include <pcre2.h>

#include <cwchar>
#include <string>

#include "AVTailVersion.h"
#include "ConfigStore.h"
#include "Startup.h"
#include "TomlFormat.h"
#include "Strings.h"
#include "ContextHelp.h"
#include "resource.h"

namespace avtail {

namespace {

// Eine Zeile der Modulliste. Die Versionen kommen, wo moeglich, aus den
// Makros der jeweiligen Bibliothek bzw. des Compilers - so stimmen sie auch
// nach einem vcpkg-/Compiler-Update ohne Pflege an dieser Stelle.
struct Component {
    std::wstring name;
    std::wstring version;
    std::wstring license;
    std::wstring website;
};

enum Column { kColumnName, kColumnVersion, kColumnLicense, kColumnWebsite, kColumnCount };

// Zielarchitektur dieses Builds (zur Uebersetzungszeit festgelegt).
constexpr const wchar_t* BuildArchitecture() {
#if defined(_M_ARM64)
    return L"ARM64";
#elif defined(_M_X64)
    return L"x64";
#elif defined(_M_IX86)
    return L"x86";
#else
    return L"unknown architecture";
#endif
}

std::wstring Pcre2Version() {
    return std::to_wstring(PCRE2_MAJOR) + L"." + std::to_wstring(PCRE2_MINOR);
}

std::wstring MsvcVersion() {
    // _MSC_FULL_VER: z.B. 195136231 -> "19.51.36231".
    const long full = _MSC_FULL_VER;
    wchar_t buffer[32];
    swprintf_s(buffer, L"%ld.%02ld.%ld", full / 10000000, (full / 100000) % 100, full % 100000);
    return buffer;
}

// Statisch gebunden bzw. vom System: AVTail hat (docs/Decisions.md #5)
// ausser den Windows-Systembibliotheken keine Laufzeitabhaengigkeiten.
Component ComponentAt(int index) {
    switch (index) {
        case 0:
            return {L"PCRE2 (16-bit)", Pcre2Version(), L"BSD-3-Clause WITH PCRE2-exception",
                    L"https://github.com/PCRE2Project/pcre2"};
        case 1:
            return {L"Microsoft C/C++ runtime (static)", MsvcVersion(), L"Microsoft Visual Studio license terms",
                    L"https://visualstudio.microsoft.com/license-terms/"};
        case 2:
            return {L"Windows API / Common Controls 6.0", L"\u2013", LoadStr(IDS_ABOUT_SYSTEM),
                    L"https://learn.microsoft.com/windows/win32/"};
        case 3:
            // CC BY 3.0 verlangt die Namensnennung des Urhebers - hier und in
            // third_party/fugue-icons/LICENSE-ICONS.md.
            return {L"Fugue Icons (Yusuke Kamiyamane)", L"\u2013", L"CC BY 3.0",
                    L"https://p.yusukekamiyamane.com/"};
        case 4:
            // [15]: Lesen der Konfigurationsdateien.
            return {L"toml++", cfg::TomlLibraryVersion(), L"MIT", L"https://github.com/marzer/tomlplusplus"};
        default:
            return {};
    }
}
constexpr int kComponentCount = 5;

struct AboutState {
    HFONT titleFont = nullptr;
    HFONT linkFont = nullptr;
};

// Spalte/Zeile unter einem Punkt (Client-Koordinaten der Liste); iItem < 0,
// wenn keine Zeile getroffen wurde.
LVHITTESTINFO HitTest(HWND list, POINT point) {
    LVHITTESTINFO hit{};
    hit.pt = point;
    SendMessageW(list, LVM_SUBITEMHITTEST, 0, reinterpret_cast<LPARAM>(&hit));
    return hit;
}

bool IsLinkCell(const LVHITTESTINFO& hit) {
    return hit.iItem >= 0 && hit.iItem < kComponentCount && hit.iSubItem == kColumnWebsite &&
           (hit.flags & LVHT_ONITEM) != 0 && !ComponentAt(hit.iItem).website.empty();
}

// Hand-Cursor ueber den Links - die ListView selbst kennt keine Links.
LRESULT CALLBACK ListSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
    if (msg == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT) {
        POINT point{};
        GetCursorPos(&point);
        ScreenToClient(hwnd, &point);
        if (IsLinkCell(HitTest(hwnd, point))) {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void InitDialog(HWND dialog, AboutState& state) {
    // Titel gross und fett, abgeleitet von der Dialogschrift.
    LOGFONTW logFont{};
    GetObjectW(reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0)), sizeof(logFont), &logFont);
    LOGFONTW title = logFont;
    title.lfHeight = logFont.lfHeight * 8 / 5;
    title.lfWeight = FW_BOLD;
    state.titleFont = CreateFontIndirectW(&title);
    SendDlgItemMessageW(dialog, IDC_ABOUT_NAME, WM_SETFONT, reinterpret_cast<WPARAM>(state.titleFont), FALSE);
    LOGFONTW link = logFont;
    link.lfUnderline = TRUE;
    state.linkFont = CreateFontIndirectW(&link);

    // [19]: Produktversion (Hash) und in Klammern die Dateiversion
    // (Commit-Nummer), dahinter die Architektur des Builds, z.B.
    // "1.0.0.abcdef+ (1.0.0.220), x64".
    const std::wstring version = std::wstring(AVTAIL_VERSION_WSTRING) + L" (" + AVTAIL_FILE_VERSION_WSTRING +
                                 L"), " + BuildArchitecture();
    SetDlgItemTextW(dialog, IDC_ABOUT_VERSION, FormatStr(IDS_ABOUT_VERSION, version).c_str());
    // [15] Phase 2: woher die Konfiguration stammt.
    const ConfigStoreInfo config = ActiveConfigStore().Info();
    std::wstring where = config.file ? config.configPath : LoadStr(IDS_CF_REGISTRY);
    if (config.readOnly) {
        where = FormatStr(IDS_ABOUT_READ_ONLY, where);
    }
    SetDlgItemTextW(dialog, IDC_ABOUT_CONFIG, FormatStr(IDS_ABOUT_CONFIG, where).c_str());
    SetDlgItemTextW(dialog, IDC_ABOUT_STATE,
                    config.file ? FormatStr(IDS_CF_STATE_FILE, config.statePath).c_str() : L"");

    HWND list = GetDlgItem(dialog, IDC_ABOUT_MODULES);
    SendMessageW(list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    const UINT headers[kColumnCount] = {IDS_ABOUT_COL_COMPONENT, IDS_ABOUT_COL_VERSION, IDS_ABOUT_COL_LICENSE,
                                        IDS_ABOUT_COL_WEBSITE};
    for (int column = 0; column < kColumnCount; ++column) {
        std::wstring header = LoadStr(headers[column]);
        LVCOLUMNW lvColumn{};
        lvColumn.mask = LVCF_TEXT | LVCF_SUBITEM;
        lvColumn.pszText = header.data();
        lvColumn.iSubItem = column;
        SendMessageW(list, LVM_INSERTCOLUMNW, column, reinterpret_cast<LPARAM>(&lvColumn));
    }
    for (int row = 0; row < kComponentCount; ++row) {
        Component component = ComponentAt(row);
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = row;
        item.pszText = component.name.data();
        SendMessageW(list, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));
        // Der Link wird ohne "https://" angezeigt (spart Breite); geoeffnet
        // wird die vollstaendige Adresse aus ComponentAt().
        std::wstring shownWebsite = component.website;
        const std::wstring scheme = L"https://";
        if (shownWebsite.compare(0, scheme.size(), scheme) == 0) {
            shownWebsite.erase(0, scheme.size());
        }
        std::wstring* cells[] = {&component.version, &component.license, &shownWebsite};
        for (int column = kColumnVersion; column < kColumnCount; ++column) {
            LVITEMW subItem{};
            subItem.iSubItem = column;
            subItem.pszText = cells[column - 1]->data();
            SendMessageW(list, LVM_SETITEMTEXTW, row, reinterpret_cast<LPARAM>(&subItem));
        }
    }
    for (int column = 0; column < kColumnCount; ++column) {
        SendMessageW(list, LVM_SETCOLUMNWIDTH, column, LVSCW_AUTOSIZE_USEHEADER);
    }
    SetWindowSubclass(list, &ListSubclassProc, 1, 0);
}

// Website-Spalte als Link zeichnen: blau, unterstrichen.
LRESULT OnListCustomDraw(const AboutState& state, NMLVCUSTOMDRAW& draw) {
    switch (draw.nmcd.dwDrawStage) {
        case CDDS_PREPAINT:
            return CDRF_NOTIFYITEMDRAW;
        case CDDS_ITEMPREPAINT:
            return CDRF_NOTIFYSUBITEMDRAW;
        case CDDS_ITEMPREPAINT | CDDS_SUBITEM:
            if (draw.iSubItem == kColumnWebsite) {
                draw.clrText = GetSysColor(COLOR_HOTLIGHT);
                SelectObject(draw.nmcd.hdc, state.linkFont);
                return CDRF_NEWFONT;
            }
            return CDRF_DODEFAULT;
        default:
            return CDRF_DODEFAULT;
    }
}

INT_PTR CALLBACK AboutDialogProc(HWND dialog, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<AboutState*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG:
            SetHelpTopic(dialog, L"about");  // [23]
            SetWindowLongPtrW(dialog, DWLP_USER, lParam);
            InitDialog(dialog, *reinterpret_cast<AboutState*>(lParam));
            return TRUE;
        case WM_COMMAND:
            if (LOWORD(wParam) == IDC_ABOUT_LICENSES) {
                ShowThirdPartyNotices(reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(dialog, GWLP_HINSTANCE)),
                                      dialog);
                return TRUE;
            }
            if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
                EndDialog(dialog, LOWORD(wParam));
                return TRUE;
            }
            return FALSE;
        case WM_CLOSE:  // Schliess-Symbol in der Titelzeile.
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        case WM_NOTIFY: {
            auto* header = reinterpret_cast<NMHDR*>(lParam);
            // Link auf die Projektseite (SysLink): Klick oder Enter oeffnet sie im Browser.
            if (header->idFrom == IDC_ABOUT_REPO && (header->code == NM_CLICK || header->code == NM_RETURN)) {
                const auto* link = reinterpret_cast<NMLINK*>(lParam);
                ShellExecuteW(dialog, L"open", link->item.szUrl, nullptr, nullptr, SW_SHOWNORMAL);
                return TRUE;
            }
            if (header->idFrom != IDC_ABOUT_MODULES || !state) {
                return FALSE;
            }
            if (header->code == NM_CUSTOMDRAW) {
                SetWindowLongPtrW(dialog, DWLP_MSGRESULT,
                                  OnListCustomDraw(*state, *reinterpret_cast<NMLVCUSTOMDRAW*>(lParam)));
                return TRUE;
            }
            if (header->code == NM_CLICK) {
                const auto* activate = reinterpret_cast<NMITEMACTIVATE*>(lParam);
                const LVHITTESTINFO hit = HitTest(header->hwndFrom, activate->ptAction);
                if (IsLinkCell(hit)) {
                    ShellExecuteW(dialog, L"open", ComponentAt(hit.iItem).website.c_str(), nullptr, nullptr,
                                  SW_SHOWNORMAL);
                }
                return TRUE;
            }
            return FALSE;
        }
        default:
            return FALSE;
    }
}

}  // namespace

namespace {

// RCDATA-Ressource (UTF-8) als Text mit CRLF; leer, wenn sie fehlt.
std::wstring LoadTextResource(HINSTANCE instance, int id) {
    std::wstring text;
    if (HRSRC resource = FindResourceW(instance, MAKEINTRESOURCEW(id), RT_RCDATA)) {
        const DWORD size = SizeofResource(instance, resource);
        HGLOBAL loaded = LoadResource(instance, resource);
        const char* data = loaded ? static_cast<const char*>(LockResource(loaded)) : nullptr;
        if (data && size > 0) {
            const int length = MultiByteToWideChar(CP_UTF8, 0, data, static_cast<int>(size), nullptr, 0);
            std::wstring wide(static_cast<std::size_t>(length > 0 ? length : 0), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, data, static_cast<int>(size), wide.data(), length);
            text.reserve(wide.size() + wide.size() / 32);
            for (wchar_t c : wide) {
                if (c == L'\r') {
                    continue;
                }
                if (c == L'\n') {
                    text += L"\r\n";
                } else {
                    text += c;
                }
            }
        }
    }
    return text;
}

}  // namespace

void ShowThirdPartyNotices(HINSTANCE instance, HWND owner) {
    // Erst die Lizenz von AVTail selbst (LICENSE), dann die Fremdkomponenten.
    const std::wstring license = LoadTextResource(instance, IDR_AVTAIL_LICENSE);
    const std::wstring notices = LoadTextResource(instance, IDR_THIRD_PARTY_NOTICES);
    std::wstring text;
    if (!license.empty()) {
        text = L"AVTail - License\r\n================\r\n\r\n" + license + L"\r\n\r\n";
    }
    text += notices;
    if (license.empty() || notices.empty()) {
        text += (text.empty() ? L"" : L"\r\n") + LoadStr(IDS_LICENSES_MISSING);
    }
    ShowTextPanel(owner, LoadStr(IDS_LICENSES_TITLE), text);
}

void ShowAboutDialog(HINSTANCE instance, HWND owner) {
    AboutState state;
    DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_ABOUT), owner, &AboutDialogProc,
                    reinterpret_cast<LPARAM>(&state));
    if (state.titleFont) {
        DeleteObject(state.titleFont);
    }
    if (state.linkFont) {
        DeleteObject(state.linkFont);
    }
}

}  // namespace avtail
