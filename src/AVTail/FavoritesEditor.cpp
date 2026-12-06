#include "FavoritesEditor.h"

#include <algorithm>
#include <cwchar>
#include <optional>

#include "AddReferencesDialog.h"
#include "AppSettings.h"
#include "FilterGroupDialog.h"
#include "ConfigSetReferences.h"
#include "FilterLibraryRegistry.h"
#include "Matcher.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr wchar_t kClassName[] = L"AVTailFavoritesEditor";

enum : int {
    kIdList = 100,
    kIdAdd,
    kIdApply,
    kIdEditGroup,
    kIdDelete,
    kIdClear,
    kIdMoveUp,
    kIdMoveDown,
    kIdAddReferences,
    kIdStatus = 110,
    kIdNameLabel,
    kIdName,
    kIdDescriptionLabel,
    kIdDescription,
};

// Abstaende (Pixel bei 96 dpi).
constexpr int kMargin = 8;
constexpr int kGap = 8;
constexpr int kButtonGapMin = 8;  // [12]: "schmale Luecke von 8 Pixeln".
constexpr int kLabelGap = 2;      // Beschriftung - Eingabefeld.
// [12]: Name anfangs 20x "W" breit; zusaetzliche Breite Name:Beschreibung
// = 1:3.
constexpr int kNameChars = 20;
constexpr int kNameShare = 1;
constexpr int kDescriptionShare = 3;
const COLORREF kErrorColor = RGB(192, 0, 0);

int TextWidth(HWND hwnd, HFONT font, const std::wstring& text) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    RECT rect{};
    DrawTextW(dc, text.c_str(), -1, &rect, DT_CALCRECT | DT_SINGLELINE);  // ohne das "&" der Mnemonics.
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(rect.right);
}

int TextHeight(HWND hwnd, HFONT font) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return static_cast<int>(metrics.tmHeight);
}

void Place(HWND hwnd, int x, int y, int width, int height) {
    SetWindowPos(hwnd, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

}  // namespace

FavoritesEditor::~FavoritesEditor() = default;

bool FavoritesEditor::Create(HWND parent, HINSTANCE instance, HFONT uiFont, HFONT inputFont, FilterLibrary* history) {
    instance_ = instance;
    uiFont_ = uiFont;
    inputFont_ = inputFont;
    history_ = history;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &FavoritesEditor::StaticWndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    CreateWindowExW(WS_EX_CONTROLPARENT, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0,
                    parent, nullptr, instance, this);
    if (!hwnd_) {
        return false;
    }
    CreateControls();
    UpdateStatus();
    UpdateButtons();
    return true;
}

void FavoritesEditor::CreateControls() {
    HDC dc = GetDC(hwnd_);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd_, dc);
    iconSize_ = dpi <= 108 ? 16 : dpi <= 132 ? 20 : dpi <= 168 ? 24 : 32;

    auto create = [this](const wchar_t* cls, const std::wstring& text, DWORD style, int id, DWORD exStyle = 0) {
        HWND hwnd = CreateWindowExW(exStyle, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd_,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), FALSE);
        return hwnd;
    };

    // Reihenfolge = Tab-Reihenfolge.
    listView_.Create(hwnd_, instance_, kIdList, uiFont_, inputFont_);
    listView_.SetSelectCallback([this](int index) { SelectEntry(index); });
    listView_.SetReferenceCallback([this](int row, const RECT& cell) { ShowReferencePopup(row, cell); });
    listView_.SetMarkCallback([this](int index) {
        if (index < 0) {
            list_.ToggleAllMarks();
        } else {
            list_.SetMarked(index, !list_.IsMarked(index));
        }
        RefreshList();
        UpdateButtons();
    });

    const UINT buttonTexts[kButtonCount] = {IDS_HL_ADD,   IDS_HL_APPLY,   IDS_FV_EDIT_GROUP, IDS_HL_DELETE,
                                            IDS_HL_CLEAR, IDS_HL_MOVE_UP, IDS_HL_MOVE_DOWN,  IDS_REF_ADD_FV};
    int widest = 0;
    for (int i = 0; i < kButtonCount; ++i) {
        const std::wstring text = LoadStr(buttonTexts[i]);
        buttons_[i] = create(WC_BUTTONW, text, WS_TABSTOP | BS_PUSHBUTTON, kIdAdd + i);
        widest = std::max(widest, TextWidth(hwnd_, uiFont_, text));
    }
    const int textHeight = TextHeight(hwnd_, uiFont_);
    buttonWidth_ = std::max(MulDiv(75, dpi, 96), widest + MulDiv(24, dpi, 96));
    buttonHeight_ = textHeight + MulDiv(10, dpi, 96);
    editHeight_ = textHeight + 2 * GetSystemMetrics(SM_CYEDGE) + 4;
    nameBaseWidth_ = TextWidth(hwnd_, uiFont_, std::wstring(kNameChars, L'W')) + MulDiv(8, dpi, 96);

    // Eingabe des Suchtexts/-ausdrucks: Verlauf der Filter-Eingabe, ohne
    // Favoriten (Rueckfrage zu Phase 11).
    input_ = std::make_unique<SearchInput>();
    SearchInput::Config config;
    config.inputTipId = IDS_FV_INPUT_TIP;
    config.listTipId = IDS_FV_HISTORY_TIP;
    config.labelId = IDS_FV_INPUT_LABEL;
    input_->Create(hwnd_, instance_, uiFont_, inputFont_, config);
    input_->SetLibrary(history_);
    input_->SetEventCallback([this](SearchInput::Event event) {
        if (updating_) {
            return;
        }
        if (event == SearchInput::Event::Submit) {
            ApplyOrAdd();
        }
        UpdateStatus();
        UpdateButtons();
    });

    // Statuszeile der Syntaxpruefung: Auslassungspunkte, der volle Text als
    // Tooltip (SS_NOTIFY: sonst erreicht die Maus den Tooltip nicht).
    status_ = create(WC_STATICW, L"", SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX | SS_NOTIFY, kIdStatus);

    nameLabel_ = create(WC_STATICW, LoadStr(IDS_FV_NAME_LABEL), SS_LEFT, kIdNameLabel);
    nameEdit_ = create(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdName, WS_EX_CLIENTEDGE);
    descriptionLabel_ = create(WC_STATICW, LoadStr(IDS_FV_DESCRIPTION_LABEL), SS_LEFT, kIdDescriptionLabel);
    descriptionEdit_ = create(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kIdDescription, WS_EX_CLIENTEDGE);

    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                           CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance_,
                           nullptr);
    SendMessageW(tip_, TTM_SETMAXTIPWIDTH, 0, MulDiv(500, dpi, 96));
    for (HWND tool : {status_, nameEdit_, descriptionEdit_}) {
        TOOLINFOW info{};
        info.cbSize = sizeof(info);
        info.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
        info.hwnd = hwnd_;
        info.uId = reinterpret_cast<UINT_PTR>(tool);
        info.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
    }
}

SIZE FavoritesEditor::MinSize() {
    const int buttonGap = MulDiv(kButtonGapMin, iconSize_, 16);
    const int width = 2 * MulDiv(kMargin, iconSize_, 16) + kButtonCount * buttonWidth_ + (kButtonCount - 1) * buttonGap;
    const int fixed = Arrange(width, 0, false);
    const int list = 10 * listView_.StandardRowHeight() + listView_.FrameHeight();
    return SIZE{width, fixed + list};
}

void FavoritesEditor::SetBounds(int x, int y, int width, int height) {
    SetWindowPos(hwnd_, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    Arrange(width, height, true);
}

int FavoritesEditor::Arrange(int width, int height, bool apply) {
    auto scale = [this](int px) { return MulDiv(px, iconSize_, 16); };
    const int margin = scale(kMargin);
    const int gap = scale(kGap);
    const int buttonGapMin = scale(kButtonGapMin);
    const int labelGap = scale(kLabelGap);
    const int inner = std::max(1, width - 2 * margin);
    const int minInner = kButtonCount * buttonWidth_ + (kButtonCount - 1) * buttonGapMin;
    const int textHeight = TextHeight(hwnd_, uiFont_);

    // [12]: Optionen rechtsbuendig ueber der Eingabe, links daneben die
    // Beschriftung.
    const int inputHeight = input_->Height(true);
    const int statusHeight = textHeight + labelGap;
    const int fieldsHeight = textHeight + labelGap + editHeight_;
    const int fixed = margin + gap + buttonHeight_ + gap + inputHeight + statusHeight + gap + fieldsHeight + margin;
    if (!apply) {
        return fixed;
    }

    int y = margin;
    const int listHeight = std::max(listView_.StandardRowHeight() + listView_.FrameHeight(), height - fixed);
    Place(listView_.Handle(), margin, y, inner, listHeight);
    y += listHeight + gap;

    // Buttonleiste: gleich breit, mittig; die Luecken wachsen bis auf eine
    // halbe Buttonbreite.
    const int buttonGap = std::clamp((inner - kButtonCount * buttonWidth_) / (kButtonCount - 1), buttonGapMin, buttonWidth_ / 2);
    const int buttonsWidth = kButtonCount * buttonWidth_ + (kButtonCount - 1) * buttonGap;
    int x = margin + std::max(0, (inner - buttonsWidth) / 2);
    for (HWND button : buttons_) {
        Place(button, x, y, buttonWidth_, buttonHeight_);
        x += buttonWidth_ + buttonGap;
    }
    y += buttonHeight_ + gap;

    input_->SetBounds(margin, y, inner, true);
    y += inputHeight;
    Place(status_, margin, y + labelGap / 2, inner, textHeight);
    y += statusHeight + gap;

    // Name und Beschreibung: bei Mindestbreite der Name 20x "W" (hoechstens
    // die Haelfte), die Beschreibung den Rest; was darueber hinausgeht, im
    // Verhaeltnis 1:3.
    const int available = std::max(2, inner - gap);
    const int minAvailable = std::max(2, minInner - gap);
    const int baseName = std::min(nameBaseWidth_, minAvailable / 2);
    const int extra = std::max(0, available - minAvailable);
    const int nameWidth = std::min(available - 1, baseName + extra * kNameShare / (kNameShare + kDescriptionShare));
    const int descriptionX = margin + nameWidth + gap;
    const int descriptionWidth = std::max(1, inner - nameWidth - gap);
    Place(nameLabel_, margin, y, nameWidth, textHeight);
    Place(descriptionLabel_, descriptionX, y, descriptionWidth, textHeight);
    y += textHeight + labelGap;
    Place(nameEdit_, margin, y, nameWidth, editHeight_);
    Place(descriptionEdit_, descriptionX, y, descriptionWidth, editHeight_);

    InvalidateRect(hwnd_, nullptr, TRUE);
    return fixed;
}

void FavoritesEditor::SetFavorites(std::vector<FilterGroup> favorites) {
    list_.Reset(std::move(favorites));
    updating_ = true;
    input_->LoadGroup(FilterGroup{{}, {}, {}, {FilterEntry{}}});
    SetWindowTextW(nameEdit_, L"");
    SetWindowTextW(descriptionEdit_, L"");
    updating_ = false;
    RefreshList();
    UpdateStatus();
    UpdateButtons();
}

void FavoritesEditor::AppendSavedFavorite(const FilterGroup& group) {
    if (list_.IndexOf(group.id) >= 0 || FindSameFavorite(list_.Entries(), group, std::wstring()) >= 0) {
        return;
    }
    list_.AppendUnchanged(group);
    RefreshList();
    UpdateButtons();
}

void FavoritesEditor::RefreshList() {
    std::vector<bool> marked(list_.Entries().size());
    for (std::size_t i = 0; i < marked.size(); ++i) {
        marked[i] = list_.IsMarked(static_cast<int>(i));
    }
    listView_.SetReferenceMarks(references_.Marks(list_));
    listView_.SetEntries(list_.Entries(), list_.Current(), std::move(marked));
    UpdateReferenceMark();
    if (changed_) {
        changed_();
    }
}

void FavoritesEditor::SetReferenceContext(ReferenceContext context) {
    references_.SetContext(std::move(context));
    listView_.EnableReferenceColumn();
    RefreshList();
    UpdateButtons();
}

void FavoritesEditor::UpdateReferenceMark() {
    const CheckListView::ReferenceKind kind = references_.KindOf(list_, list_.Current());
    input_->SetReferenceMark(kind == CheckListView::ReferenceKind::Reference    ? 1
                             : kind == CheckListView::ReferenceKind::Referenced ? 2
                                                                                 : 0);
}

void FavoritesEditor::ShowReferencePopup(int row, const RECT& cell) {
    if (!references_.Popup(instance_, GetAncestor(hwnd_, GA_ROOT), uiFont_, listView_, list_, row, cell)) {
        return;
    }
    references_.RefreshOwn(list_);
    RefreshList();
    UpdateButtons();
}

void FavoritesEditor::AddReferences() {
    if (!references_.Active()) {
        return;
    }
    const std::wstring own = references_.OwnSetId();
    AddReferencesDialog::Run(
        AddReferencesDialog::Kind::Favorites, instance_, GetAncestor(hwnd_, GA_ROOT), uiFont_, inputFont_,
        references_.Workspace(list_), own, [this, own](const std::wstring& source, const std::vector<std::wstring>& ids) {
            const std::vector<ConfigSet> sets = references_.Workspace(list_);
            const int index = FindConfigSet(sets, source);
            if (index < 0) {
                return;
            }
            list_.InsertAfterCurrent(
                NewReferences<FilterGroup>(list_.Entries(), own, sets[static_cast<std::size_t>(index)], ids));
            if (const FilterGroup* group = list_.CurrentEntry()) {
                LoadEntry(*group);
            }
            RefreshList();
            UpdateStatus();
            UpdateButtons();
        });
}

void FavoritesEditor::EditGroup() {
    // Der aktuelle Eintrag mit dem Stand der Eingabe (Name, Beschreibung,
    // Elemente) - ohne Eintrag die Eingabe als neue Gruppe.
    FilterGroup group = BuildGroup();
    if (const FilterGroup* current = list_.CurrentEntry()) {
        group.id = current->id;
        group.refSet = current->refSet;
        if (!input_->ShowsMultiGroup() && current->IsMulti()) {
            group.entries = current->entries;
            group.CopySettingsFrom(*current);
        }
    }
    if (group.entries.size() == 1 && group.entries.front().text.empty()) {
        group.entries.clear();
    }
    FilterGroupDialog::Params params;
    params.instance = instance_;
    params.owner = GetAncestor(hwnd_, GA_ROOT);
    params.uiFont = uiFont_;
    params.inputFont = inputFont_;
    params.history = history_;
    params.initial = group;
    params.defaultMaxLines = std::max(1, CurrentSettings().scopedMaxLines);
    const std::optional<FilterGroupDialog::Result> result = FilterGroupDialog::Run(params);
    if (!result || result->group.entries.empty()) {
        return;
    }
    // Ins Eingabefeld, dann wie Update bzw. Add (mit deren Pruefungen und
    // Rueckfragen) - wirksam mit OK/Apply des umgebenden Dialogs.
    FilterGroup edited = result->group;
    edited.refSet.clear();
    LoadEntry(edited);
    // [20] Nachtrag: "Save as new" bzw. als neue Gruppe umbenannt - Add.
    if (list_.Current() >= 0 && !result->asNew) {
        Apply();
    } else {
        Add();
    }
    UpdateStatus();
    UpdateButtons();
}

void FavoritesEditor::SelectEntry(int index) {
    list_.SetCurrent(index);
    if (const FilterGroup* group = list_.CurrentEntry()) {
        LoadEntry(*group);
    }
    RefreshList();
    UpdateStatus();
    UpdateButtons();
}

void FavoritesEditor::UpdateButtons() {
    const bool hasText = !input_->Entry().text.empty();
    const bool enabled[kButtonCount] = {hasText,          hasText && list_.Current() >= 0, true,
                                        list_.CanDelete(), list_.CanClear(),              list_.CanMoveUp(),
                                        list_.CanMoveDown(), references_.Active()};
    for (int i = 0; i < kButtonCount; ++i) {
        // Ein Button mit Fokus, der deaktiviert wird, liesse den Fokus im
        // Nichts - dann zur Liste.
        if (!enabled[i] && GetFocus() == buttons_[i]) {
            SetFocus(listView_.Handle());
        }
        EnableWindow(buttons_[i], enabled[i]);
    }
}

void FavoritesEditor::UpdateStatus() {
    // [12] Phase 11: laufende Syntaxpruefung. Regex: "gueltig" (grau) oder
    // die Fehlermeldung; Textsuche: leer. Eine Gruppe: ihr Hinweis.
    std::wstring text;
    bool error = false;
    if (input_->ShowsMultiGroup()) {
        wchar_t buffer[512]{};
        swprintf_s(buffer, LoadStr(IDS_FV_GROUP_STATUS).c_str(),
                   static_cast<int>(input_->CurrentGroup().entries.size()));
        text = buffer;
    } else {
        const FilterEntry entry = input_->Entry();
        if (entry.mode == SearchMode::Regex && !entry.text.empty()) {
            if (const std::optional<std::wstring> message = ValidateRegex(entry.text, entry.caseInsensitive)) {
                text = *message;
                error = true;
            } else {
                text = LoadStr(IDS_FV_REGEX_VALID);
            }
        }
    }
    if (text != statusText_ || error != statusError_) {
        statusText_ = text;
        statusError_ = error;
        SetWindowTextW(status_, statusText_.c_str());
        InvalidateRect(status_, nullptr, TRUE);
    }
}

void FavoritesEditor::LoadEntry(const FilterGroup& group) {
    updating_ = true;
    input_->LoadGroup(group);
    SetWindowTextW(nameEdit_, group.name.c_str());
    SetWindowTextW(descriptionEdit_, group.description.c_str());
    updating_ = false;
}

std::wstring FavoritesEditor::EditText(HWND edit) const {
    const int length = GetWindowTextLengthW(edit);
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    text.resize(static_cast<std::size_t>(GetWindowTextW(edit, text.data(), length + 1)));
    return text;
}

FilterGroup FavoritesEditor::BuildGroup() const {
    FilterGroup group;
    if (input_->ShowsMultiGroup()) {
        const FilterGroup shown = input_->CurrentGroup();
        group.entries = shown.entries;
        group.CopySettingsFrom(shown);  // [20] Typ, Terminator, Gruppeneinstellungen.
    } else {
        FilterEntry entry = input_->Entry();
        entry.wholeWord = entry.wholeWord && entry.mode == SearchMode::PlainText;
        // Die Beschreibung des Eintrags ([A1]) bleibt beim selben Ausdruck.
        if (const FilterGroup* current = list_.CurrentEntry(); current && !current->IsMulti() &&
                                                               !current->entries.empty() &&
                                                               current->entries.front().text == entry.text) {
            entry.description = current->entries.front().description;
        }
        group.entries.push_back(entry);
    }
    group.name = EditText(nameEdit_);
    group.description = EditText(descriptionEdit_);
    return group;
}

bool FavoritesEditor::HasUnappliedEdits() const {
    const FilterGroup edited = BuildGroup();
    const FilterGroup* current = list_.CurrentEntry();
    if (!current) {
        return !edited.entries.front().text.empty();
    }
    // Vergleich mit den wirksamen Optionen (ganzes Wort nur bei Textsuche).
    FilterGroup stored = *current;
    stored.refSet.clear();  // nur der Inhalt (eine Referenz ist sonst nie gleich).
    for (FilterEntry& entry : stored.entries) {
        entry.wholeWord = entry.wholeWord && entry.mode == SearchMode::PlainText;
    }
    return !SameFavorite(edited, stored);
}

bool FavoritesEditor::Validate() {
    if (input_->ShowsMultiGroup()) {
        return true;  // die Eintraege bleiben, wie sie sind.
    }
    const FilterEntry entry = input_->Entry();
    if (entry.text.empty()) {
        return false;
    }
    if (entry.mode == SearchMode::Regex) {
        if (const std::optional<std::wstring> error = ValidateRegex(entry.text, entry.caseInsensitive)) {
            input_->Flash();
            MessageBoxW(GetAncestor(hwnd_, GA_ROOT), FormatStr(IDS_HL_INVALID_REGEX, *error).c_str(),
                        LoadStr(IDS_FV_TITLE).c_str(), MB_OK | MB_ICONWARNING);
            input_->Focus();
            return false;
        }
    }
    return true;
}

bool FavoritesEditor::RejectDuplicate(const FilterGroup& group, const std::wstring& exceptId) {
    // Rueckfrage zu Phase 11: gleiche Ausdruecke und Optionen - Hinweis,
    // nicht uebernehmen, der vorhandene Favorit wird aktuell.
    const int existing = FindSameFavorite(list_.Entries(), group, exceptId);
    if (existing < 0) {
        return false;
    }
    MessageBoxW(GetAncestor(hwnd_, GA_ROOT), LoadStr(IDS_FV_DUPLICATE).c_str(), LoadStr(IDS_FV_TITLE).c_str(),
                MB_OK | MB_ICONINFORMATION);
    SelectEntry(existing);
    SetFocus(listView_.Handle());
    return true;
}

bool FavoritesEditor::ApplyOrAdd() {
    if (input_->Entry().text.empty()) {
        return false;
    }
    return list_.Current() >= 0 ? Apply() : Add();
}

bool FavoritesEditor::Add() {
    if (!Validate()) {
        return false;
    }
    FilterGroup group = BuildGroup();
    if (RejectDuplicate(group, std::wstring())) {
        return false;
    }
    group.id = NewFilterGroupId();  // [A1]: jeder Favorit hat eine GUID.
    list_.Add(std::move(group));
    input_->BeginSession();
    RefreshList();
    UpdateButtons();
    return true;
}

bool FavoritesEditor::Apply() {
    const FilterGroup* current = list_.CurrentEntry();
    if (!current || !Validate()) {
        return false;
    }
    const FilterGroup group = BuildGroup();
    if (RejectDuplicate(group, current->id)) {
        return false;
    }
    // Phase 14: bei einer Referenz bzw. einem referenzierten Eintrag mit
    // Rueckfrage.
    if (!references_.Update(GetAncestor(hwnd_, GA_ROOT), list_, group)) {
        return false;
    }
    references_.RefreshOwn(list_);
    input_->BeginSession();
    RefreshList();
    UpdateButtons();
    return true;
}

void FavoritesEditor::Delete() {
    // Phase 14: referenzieren andere Saetze betroffene Eintraege, ersetzt
    // deren Rueckfrage die gewohnte.
    if (const std::optional<bool> handled = references_.Delete(GetAncestor(hwnd_, GA_ROOT), list_)) {
        if (*handled) {
            list_.Delete();
            if (const FilterGroup* group = list_.CurrentEntry()) {
                LoadEntry(*group);
            }
            references_.RefreshOwn(list_);
            RefreshList();
            UpdateStatus();
            UpdateButtons();
        }
        return;
    }
    // Mehr als ein markierter Eintrag: Sicherheitsabfrage mit der Anzahl
    // (wie in Phase 10A).
    if (list_.MarkedCount() > 1) {
        wchar_t text[256]{};
        swprintf_s(text, LoadStr(IDS_FV_DELETE_MARKED_CONFIRM).c_str(), list_.DeleteCount());
        if (MessageBoxW(GetAncestor(hwnd_, GA_ROOT), text, LoadStr(IDS_FV_TITLE).c_str(),
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
            return;
        }
    }
    list_.Delete();
    if (const FilterGroup* group = list_.CurrentEntry()) {
        LoadEntry(*group);
    }
    RefreshList();
    UpdateStatus();
    UpdateButtons();
}

void FavoritesEditor::Clear() {
    if (const std::optional<bool> handled = references_.Clear(GetAncestor(hwnd_, GA_ROOT), list_)) {
        if (*handled) {
            list_.Clear();
            RefreshList();
            UpdateButtons();
        }
        return;
    }
    if (MessageBoxW(GetAncestor(hwnd_, GA_ROOT), LoadStr(IDS_FV_CLEAR_CONFIRM).c_str(), LoadStr(IDS_FV_TITLE).c_str(),
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    list_.Clear();
    RefreshList();
    UpdateButtons();
}

void FavoritesEditor::Move(bool up) {
    if (up) {
        list_.MoveUp();
    } else {
        list_.MoveDown();
    }
    RefreshList();
    UpdateButtons();
}

bool FavoritesEditor::HandleKey(const MSG& msg) {
    // Enter in Name/Beschreibung: wie in der Eingabezeile Update bzw. Add.
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN &&
        (msg.hwnd == nameEdit_ || msg.hwnd == descriptionEdit_)) {
        ApplyOrAdd();
        return true;
    }
    if (msg.message != WM_SYSKEYDOWN || (GetKeyState(VK_SHIFT) & 0x8000) || (GetKeyState(VK_CONTROL) & 0x8000)) {
        return false;
    }
    switch (msg.wParam) {
        case 'R': input_->ToggleOption(SearchInput::Option::Regex); return true;
        case 'T': input_->ToggleOption(SearchInput::Option::Text); return true;
        case 'C': input_->ToggleOption(SearchInput::Option::IgnoreCase); return true;
        case 'W': input_->ToggleOption(SearchInput::Option::WholeWord); return true;
        case 'I': input_->ToggleOption(SearchInput::Option::Invert); return true;
        case VK_DOWN:
            if (GetFocus() == input_->EditHandle()) {
                input_->ToggleList();
                return true;
            }
            return false;
        default: return false;
    }
}

void FavoritesEditor::OnCommand(int id, int code) {
    if (updating_) {
        return;
    }
    switch (id) {
        case kIdAdd: Add(); return;
        case kIdApply: Apply(); return;
        case kIdDelete: Delete(); return;
        case kIdClear: Clear(); return;
        case kIdMoveUp: Move(true); return;
        case kIdMoveDown: Move(false); return;
        case kIdAddReferences: AddReferences(); return;
        case kIdEditGroup: EditGroup(); return;
        case kIdName:
        case kIdDescription:
            if (code == EN_CHANGE) {
                UpdateButtons();
            }
            return;
        default: return;
    }
}

LRESULT CALLBACK FavoritesEditor::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<FavoritesEditor*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<FavoritesEditor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT FavoritesEditor::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            OnCommand(LOWORD(wParam), HIWORD(wParam));
            return 0;
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<const NMHDR*>(lParam);
            if (header->hwndFrom == tip_ && header->code == TTN_GETDISPINFOW) {
                auto* info = reinterpret_cast<NMTTDISPINFOW*>(lParam);
                const auto tool = reinterpret_cast<HWND>(header->idFrom);
                if (tool == status_) {
                    tipText_ = statusText_;  // leer = kein Tooltip.
                } else {
                    tipText_ = LoadStr(tool == nameEdit_ ? IDS_FV_NAME_TIP : IDS_FV_DESCRIPTION_TIP);
                }
                info->lpszText = tipText_.data();
                return 0;
            }
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            // Beschriftungen auf dem Hintergrund des Controls; die
            // Statuszeile grau bzw. bei einem Fehler rot.
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            if (reinterpret_cast<HWND>(lParam) == status_) {
                SetTextColor(dc, statusError_ ? kErrorColor : GetSysColor(COLOR_GRAYTEXT));
            }
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

}  // namespace avtail
