#include "ConfigExchangeDialog.h"

#include <commctrl.h>

#include <cstdint>

#include "Strings.h"
#include "ContextHelp.h"
#include "resource.h"

namespace avtail {

namespace {

enum AreaIndex : int { kAreaOptions = 0, kAreaSets = 1, kAreaFastOpen = 2 };

struct Entry {
    std::wstring id;
    std::wstring name;
};

struct State {
    bool import = false;
    std::wstring path;
    std::wstring exported;  // Import: `[file] exported` der Datei.
    bool hasArea[3] = {false, false, false};
    int optionCount = -1;  // Import: Zahl der Optionen in der Datei.
    std::vector<Entry> sets;
    std::vector<Entry> groups;
    HWND tree = nullptr;
    HTREEITEM roots[3] = {nullptr, nullptr, nullptr};
    bool syncing = false;
    ExchangeSelection result;
};

LPARAM ItemParam(int area, int index) { return static_cast<LPARAM>((area << 24) | (index + 1)); }
int AreaOf(LPARAM param) { return static_cast<int>(param >> 24); }
int IndexOf(LPARAM param) { return static_cast<int>(param & 0xFFFFFF) - 1; }

LPARAM ParamOf(HWND tree, HTREEITEM item) {
    TVITEMW info{};
    info.mask = TVIF_PARAM | TVIF_HANDLE;
    info.hItem = item;
    TreeView_GetItem(tree, &info);
    return info.lParam;
}

HTREEITEM Insert(HWND tree, HTREEITEM parent, const std::wstring& text, LPARAM param) {
    TVINSERTSTRUCTW insert{};
    insert.hParent = parent ? parent : TVI_ROOT;
    insert.hInsertAfter = TVI_LAST;
    insert.item.mask = TVIF_TEXT | TVIF_PARAM;
    insert.item.pszText = const_cast<wchar_t*>(text.c_str());
    insert.item.lParam = param;
    return TreeView_InsertItem(tree, &insert);
}

bool Checked(HWND tree, HTREEITEM item) { return TreeView_GetCheckState(tree, item) == 1; }

void SetChecked(HWND tree, HTREEITEM item, bool checked) { TreeView_SetCheckState(tree, item, checked ? TRUE : FALSE); }

void FillModeCombo(HWND combo) {
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_CX_MODE_MERGE).c_str()));
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStr(IDS_CX_MODE_REPLACE).c_str()));
    SendMessageW(combo, CB_SETCURSEL, 0, 0);
}

std::wstring StampLine(const State& state);
void CompactForExport(HWND dialog);

void Populate(HWND dialog, State& state) {
    HWND tree = state.tree;
    // TVS_CHECKBOXES erst nach dem Erzeugen setzen (Hinweis der Doku).
    SetWindowLongPtrW(tree, GWL_STYLE, GetWindowLongPtrW(tree, GWL_STYLE) | TVS_CHECKBOXES);
    state.syncing = true;
    if (state.hasArea[kAreaOptions]) {
        std::wstring text = LoadStr(IDS_CX_AREA_OPTIONS);
        if (state.optionCount >= 0) {
            wchar_t buffer[256]{};
            swprintf_s(buffer, LoadStr(IDS_CX_AREA_OPTIONS_N).c_str(), state.optionCount);
            text = buffer;
        }
        state.roots[kAreaOptions] = Insert(tree, nullptr, text, ItemParam(kAreaOptions, -1));
        SetChecked(tree, state.roots[kAreaOptions], true);
    }
    const struct {
        int area;
        UINT titleId;
        const std::vector<Entry>* entries;
    } lists[] = {{kAreaSets, IDS_CX_AREA_SETS, &state.sets}, {kAreaFastOpen, IDS_CX_AREA_FASTOPEN, &state.groups}};
    for (const auto& list : lists) {
        if (!state.hasArea[list.area]) {
            continue;
        }
        wchar_t buffer[256]{};
        swprintf_s(buffer, L"%ls (%d)", LoadStr(list.titleId).c_str(), static_cast<int>(list.entries->size()));
        HTREEITEM root = Insert(tree, nullptr, buffer, ItemParam(list.area, -1));
        state.roots[list.area] = root;
        SetChecked(tree, root, true);
        for (std::size_t i = 0; i < list.entries->size(); ++i) {
            HTREEITEM item = Insert(tree, root, (*list.entries)[i].name, ItemParam(list.area, static_cast<int>(i)));
            SetChecked(tree, item, true);
        }
        TreeView_Expand(tree, root, TVE_EXPAND);
    }
    state.syncing = false;
    if (HTREEITEM first = TreeView_GetRoot(tree)) {
        TreeView_SelectItem(tree, first);
    }

    const bool import = state.import;
    const int importOnly[] = {IDC_CX_SETS_LABEL, IDC_CX_SETS_MODE, IDC_CX_FO_LABEL, IDC_CX_FO_MODE};
    for (int id : importOnly) {
        ShowWindow(GetDlgItem(dialog, id), import ? SW_SHOW : SW_HIDE);
    }
    ShowWindow(GetDlgItem(dialog, IDC_CX_COMMENTS), import ? SW_HIDE : SW_SHOW);
    if (import) {
        FillModeCombo(GetDlgItem(dialog, IDC_CX_SETS_MODE));
        FillModeCombo(GetDlgItem(dialog, IDC_CX_FO_MODE));
        EnableWindow(GetDlgItem(dialog, IDC_CX_SETS_LABEL), state.hasArea[kAreaSets]);
        EnableWindow(GetDlgItem(dialog, IDC_CX_SETS_MODE), state.hasArea[kAreaSets]);
        EnableWindow(GetDlgItem(dialog, IDC_CX_FO_LABEL), state.hasArea[kAreaFastOpen]);
        EnableWindow(GetDlgItem(dialog, IDC_CX_FO_MODE), state.hasArea[kAreaFastOpen]);
        SetWindowTextW(dialog, LoadStr(IDS_CX_IMPORT_TITLE).c_str());
        SetDlgItemTextW(dialog, IDC_CX_INFO, FormatStr(IDS_CX_IMPORT_INFO, state.path).c_str());
        SetDlgItemTextW(dialog, IDC_CX_STAMP, StampLine(state).c_str());
        SetDlgItemTextW(dialog, IDC_CX_CHOOSE, LoadStr(IDS_CX_IMPORT_CHOOSE).c_str());
        SetDlgItemTextW(dialog, IDC_CX_NOTE, LoadStr(IDS_CX_IMPORT_NOTE).c_str());
    } else {
        CheckDlgButton(dialog, IDC_CX_COMMENTS, BST_CHECKED);
        SetWindowTextW(dialog, LoadStr(IDS_CX_EXPORT_TITLE).c_str());
        SetDlgItemTextW(dialog, IDC_CX_CHOOSE, LoadStr(IDS_CX_EXPORT_INFO).c_str());
        CompactForExport(dialog);
        SetDlgItemTextW(dialog, IDC_CX_NOTE, LoadStr(IDS_CX_EXPORT_NOTE).c_str());
    }
}

// Zeitstempel als FILETIME (UTC); ohne Offset gilt der Text als lokale Zeit.
std::optional<FILETIME> TimestampToFileTime(const exchange::TimestampParts& parts) {
    SYSTEMTIME time{};
    time.wYear = static_cast<WORD>(parts.year);
    time.wMonth = static_cast<WORD>(parts.month);
    time.wDay = static_cast<WORD>(parts.day);
    time.wHour = static_cast<WORD>(parts.hour);
    time.wMinute = static_cast<WORD>(parts.minute);
    time.wSecond = static_cast<WORD>(parts.second > 59 ? 59 : parts.second);  // Schaltsekunde.
    if (!parts.offsetMinutes) {
        SYSTEMTIME utc{};
        if (!TzSpecificLocalTimeToSystemTime(nullptr, &time, &utc)) {
            return std::nullopt;
        }
        time = utc;
    }
    FILETIME result{};
    if (!SystemTimeToFileTime(&time, &result)) {
        return std::nullopt;
    }
    if (parts.offsetMinutes) {
        ULARGE_INTEGER value{};
        value.LowPart = result.dwLowDateTime;
        value.HighPart = result.dwHighDateTime;
        value.QuadPart -= static_cast<std::int64_t>(*parts.offsetMinutes) * 60 * 10000000LL;
        result.dwLowDateTime = value.LowPart;
        result.dwHighDateTime = value.HighPart;
    }
    return result;
}

std::int64_t Ticks(const FILETIME& time) {
    ULARGE_INTEGER value{};
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return static_cast<std::int64_t>(value.QuadPart);
}

// Lokale Zeit im Format des Benutzers (kurzes Datum, Uhrzeit mit Sekunden).
std::wstring LocalTimeText(const FILETIME& utc) {
    SYSTEMTIME universal{};
    SYSTEMTIME local{};
    if (!FileTimeToSystemTime(&utc, &universal) || !SystemTimeToTzSpecificLocalTime(nullptr, &universal, &local)) {
        return std::wstring();
    }
    wchar_t date[64]{};
    wchar_t clock[64]{};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &local, nullptr, date, 64, nullptr);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, nullptr, clock, 64);
    return std::wstring(date) + L" " + clock;
}

// Import ([15] Phase 3): Zeitstempel aus der Datei; die letzte Aenderung im
// Dateisystem zusaetzlich, wenn sie mehr als 2 s davon abweicht (bzw. allein,
// wenn die Datei keinen lesbaren Zeitstempel hat).
std::wstring StampLine(const State& state) {
    std::optional<FILETIME> modified;
    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (GetFileAttributesExW(state.path.c_str(), GetFileExInfoStandard, &attributes)) {
        modified = attributes.ftLastWriteTime;
    }
    std::optional<FILETIME> exported;
    if (const std::optional<exchange::TimestampParts> parts = exchange::ParseTimestamp(state.exported)) {
        exported = TimestampToFileTime(*parts);
    }
    std::wstring line;
    if (exported) {
        line = FormatStr(IDS_CX_STAMP_EXPORTED, LocalTimeText(*exported));
    } else if (!state.exported.empty()) {
        line = FormatStr(IDS_CX_STAMP_EXPORTED, state.exported);  // nicht lesbar: wie in der Datei.
    }
    constexpr std::int64_t kTolerance = 2LL * 10000000LL;  // 2 s in 100 ns.
    const bool differs = !exported || (modified && (Ticks(*modified) - Ticks(*exported) > kTolerance ||
                                                    Ticks(*exported) - Ticks(*modified) > kTolerance));
    if (modified && differs) {
        if (!line.empty()) {
            line += L"    ";
        }
        line += FormatStr(IDS_CX_STAMP_MODIFIED, LocalTimeText(*modified));
    }
    return line;
}

// Export: ohne Datei- und Zeitstempelzeile - alles ab "Choose what..."
// rueckt an deren Stelle, der Dialog wird entsprechend kleiner.
void CompactForExport(HWND dialog) {
    HWND info = GetDlgItem(dialog, IDC_CX_INFO);
    HWND choose = GetDlgItem(dialog, IDC_CX_CHOOSE);
    RECT infoRect{};
    RECT chooseRect{};
    GetWindowRect(info, &infoRect);
    GetWindowRect(choose, &chooseRect);
    const int shift = chooseRect.top - infoRect.top;
    ShowWindow(info, SW_HIDE);
    ShowWindow(GetDlgItem(dialog, IDC_CX_STAMP), SW_HIDE);
    for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        RECT rect{};
        GetWindowRect(child, &rect);
        if (rect.top < chooseRect.top) {
            continue;
        }
        MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&rect), 2);
        SetWindowPos(child, nullptr, rect.left, rect.top - shift, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    RECT window{};
    GetWindowRect(dialog, &window);
    SetWindowPos(dialog, nullptr, window.left, window.top + shift / 2, window.right - window.left,
                 window.bottom - window.top - shift, SWP_NOZORDER | SWP_NOACTIVATE);
}

// Ein Bereich an/aus: alle Eintraege mit; ein Eintrag: der Bereich ist an,
// solange mindestens ein Eintrag an ist.
void OnCheckChanged(State& state, HTREEITEM item) {
    if (state.syncing) {
        return;
    }
    state.syncing = true;
    HWND tree = state.tree;
    const bool checked = Checked(tree, item);
    HTREEITEM parent = TreeView_GetParent(tree, item);
    if (!parent) {
        for (HTREEITEM child = TreeView_GetChild(tree, item); child; child = TreeView_GetNextSibling(tree, child)) {
            SetChecked(tree, child, checked);
        }
    } else {
        bool any = false;
        for (HTREEITEM child = TreeView_GetChild(tree, parent); child; child = TreeView_GetNextSibling(tree, child)) {
            any = any || Checked(tree, child);
        }
        SetChecked(tree, parent, any);
    }
    state.syncing = false;
}

bool Collect(HWND dialog, State& state) {
    HWND tree = state.tree;
    ExchangeSelection& result = state.result;
    result = ExchangeSelection{};
    if (state.roots[kAreaOptions]) {
        result.options = Checked(tree, state.roots[kAreaOptions]);
    }
    for (int area : {kAreaSets, kAreaFastOpen}) {
        HTREEITEM root = state.roots[area];
        if (!root || !Checked(tree, root)) {
            continue;
        }
        (area == kAreaSets ? result.configSets : result.fastOpen) = true;
        for (HTREEITEM child = TreeView_GetChild(tree, root); child; child = TreeView_GetNextSibling(tree, child)) {
            if (!Checked(tree, child)) {
                continue;
            }
            const int index = IndexOf(ParamOf(tree, child));
            if (area == kAreaSets) {
                result.setIds.insert(state.sets[static_cast<std::size_t>(index)].id);
            } else {
                result.groupIds.insert(state.groups[static_cast<std::size_t>(index)].id);
            }
        }
    }
    if (state.import) {
        auto mode = [dialog](int id) {
            return SendDlgItemMessageW(dialog, id, CB_GETCURSEL, 0, 0) == 1 ? exchange::ImportMode::Replace
                                                                             : exchange::ImportMode::Merge;
        };
        result.setsMode = mode(IDC_CX_SETS_MODE);
        result.fastOpenMode = mode(IDC_CX_FO_MODE);
    } else {
        result.comments = IsDlgButtonChecked(dialog, IDC_CX_COMMENTS) == BST_CHECKED;
    }
    return result.options || result.configSets || result.fastOpen;
}

INT_PTR CALLBACK DialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    State* state = reinterpret_cast<State*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (message) {
        case WM_INITDIALOG:
            SetHelpTopic(dialog, L"options.transfer");  // [23]
            state = reinterpret_cast<State*>(lParam);
            SetWindowLongPtrW(dialog, DWLP_USER, lParam);
            state->tree = GetDlgItem(dialog, IDC_CX_TREE);
            Populate(dialog, *state);
            return TRUE;
        case WM_NOTIFY: {
            const NMHDR* header = reinterpret_cast<const NMHDR*>(lParam);
            if (state && header->idFrom == IDC_CX_TREE && header->code == TVN_ITEMCHANGEDW) {
                const NMTVITEMCHANGE* change = reinterpret_cast<const NMTVITEMCHANGE*>(lParam);
                if ((change->uStateNew & TVIS_STATEIMAGEMASK) != (change->uStateOld & TVIS_STATEIMAGEMASK)) {
                    OnCheckChanged(*state, change->hItem);
                }
            }
            return FALSE;
        }
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDOK:
                    if (!Collect(dialog, *state)) {
                        MessageBoxW(dialog, LoadStr(IDS_CX_NOTHING).c_str(), LoadStr(IDS_APP_NAME).c_str(),
                                    MB_OK | MB_ICONINFORMATION);
                        return TRUE;
                    }
                    EndDialog(dialog, IDOK);
                    return TRUE;
                case IDCANCEL:
                    EndDialog(dialog, IDCANCEL);
                    return TRUE;
            }
            break;
    }
    return FALSE;
}

std::optional<ExchangeSelection> Run(HINSTANCE instance, HWND owner, State& state) {
    if (DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_CONFIG_EXCHANGE), owner, DialogProc,
                        reinterpret_cast<LPARAM>(&state)) != IDOK) {
        return std::nullopt;
    }
    return state.result;
}

}  // namespace

std::optional<ExchangeSelection> ShowExportSelection(HINSTANCE instance, HWND owner, const std::vector<ConfigSet>& sets,
                                                     const std::vector<FastOpenGroup>& groups) {
    State state;
    state.hasArea[kAreaOptions] = state.hasArea[kAreaSets] = state.hasArea[kAreaFastOpen] = true;
    for (const ConfigSet& set : sets) {
        state.sets.push_back({set.id, set.name});
    }
    for (const FastOpenGroup& group : groups) {
        state.groups.push_back({group.id, group.name});
    }
    return Run(instance, owner, state);
}

std::optional<ExchangeSelection> ShowImportSelection(HINSTANCE instance, HWND owner, const std::wstring& path,
                                                     const exchange::ImportData& data) {
    State state;
    state.import = true;
    state.path = path;
    state.exported = data.exported;
    state.hasArea[kAreaOptions] = data.hasOptions;
    state.optionCount = static_cast<int>(data.options.size());
    state.hasArea[kAreaSets] = data.hasConfigSets;
    state.hasArea[kAreaFastOpen] = data.hasFastOpen;
    for (const ConfigSet& set : data.configSets) {
        state.sets.push_back({set.id, set.name});
    }
    for (const FastOpenGroup& group : data.fastOpen) {
        state.groups.push_back({group.id, group.name});
    }
    return Run(instance, owner, state);
}

}  // namespace avtail
