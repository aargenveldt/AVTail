#include "ReferenceEditing.h"

#include <cstdarg>
#include <cwchar>

#include "ChoiceDialog.h"
#include "ConfigSetReferences.h"
#include "FavoriteList.h"
#include "FilterLibraryRegistry.h"
#include "HighlightRuleList.h"
#include "ReferencePopup.h"
#include "Strings.h"
#include "resource.h"

namespace avtail {

namespace {

constexpr int kChoiceOverwrite = 1001;
constexpr int kChoiceBreak = 1002;
constexpr int kChoiceDelete = 1003;
constexpr int kChoiceCancel = 1004;

// STRINGTABLE-Text mit printf-Platzhaltern.
std::wstring Fmt(UINT id, ...) {
    const std::wstring format = LoadStr(id);
    wchar_t text[4096]{};
    va_list args;
    va_start(args, id);
    _vsnwprintf_s(text, _TRUNCATE, format.c_str(), args);
    va_end(args);
    return text;
}

}  // namespace

std::wstring JoinSetNames(const std::vector<std::wstring>& names) {
    std::wstring text;
    for (const std::wstring& name : names) {
        if (!text.empty()) {
            text += L"\n";
        }
        text += L"- " + name;
    }
    return text;
}

std::wstring ConfigSetName(const std::vector<ConfigSet>& sets, const std::wstring& id) {
    const int index = FindConfigSet(sets, id);
    return index >= 0 ? sets[static_cast<std::size_t>(index)].name : std::wstring();
}

template <typename Entry, typename List>
std::wstring ReferenceEditing<Entry, List>::OwnSetId() const {
    return context_ ? context_.ownSetId() : std::wstring();
}

template <typename Entry, typename List>
std::vector<ConfigSet> ReferenceEditing<Entry, List>::Workspace(const List& list) const {
    if (!context_) {
        return {};
    }
    std::vector<ConfigSet> sets = context_.sets();
    const int own = FindConfigSet(sets, context_.ownSetId());
    if (own >= 0) {
        SetEntries<Entry>::Of(sets[static_cast<std::size_t>(own)]) = list.Entries();
    }
    RefreshReferences(sets);
    return sets;
}

template <typename Entry, typename List>
std::vector<CheckListView::ReferenceMark> ReferenceEditing<Entry, List>::Marks(const List& list) const {
    std::vector<CheckListView::ReferenceMark> marks(list.Entries().size());
    if (!context_) {
        return marks;
    }
    const std::vector<ConfigSet> sets = Workspace(list);
    const std::wstring own = context_.ownSetId();
    for (std::size_t i = 0; i < marks.size(); ++i) {
        const Entry& entry = list.Entries()[i];
        if (entry.IsReference()) {
            marks[i].kind = CheckListView::ReferenceKind::Reference;
            marks[i].tip = FormatStr(IDS_REF_TIP_REFERENCE, ConfigSetName(sets, entry.refSet));
            continue;
        }
        const ReferenceUsage usage = FindReferences<Entry>(sets, own, {entry.id});
        if (!usage.Empty()) {
            marks[i].kind = CheckListView::ReferenceKind::Referenced;
            marks[i].tip = Fmt(IDS_REF_TIP_REFERENCED, static_cast<int>(usage.setNames.size()),
                               JoinSetNames(usage.setNames).c_str());
        }
    }
    return marks;
}

template <typename Entry, typename List>
CheckListView::ReferenceKind ReferenceEditing<Entry, List>::KindOf(const List& list, int index) const {
    if (!context_ || index < 0 || index >= static_cast<int>(list.Entries().size())) {
        return CheckListView::ReferenceKind::None;
    }
    const Entry& entry = list.Entries()[static_cast<std::size_t>(index)];
    if (entry.IsReference()) {
        return CheckListView::ReferenceKind::Reference;
    }
    return FindReferences<Entry>(Workspace(list), context_.ownSetId(), {entry.id}).Empty()
               ? CheckListView::ReferenceKind::None
               : CheckListView::ReferenceKind::Referenced;
}

template <typename Entry, typename List>
void ReferenceEditing<Entry, List>::RefreshOwn(List& list) const {
    if (!context_) {
        return;
    }
    const std::vector<ConfigSet> sets = Workspace(list);
    const int own = FindConfigSet(sets, context_.ownSetId());
    if (own < 0) {
        return;
    }
    const std::vector<Entry>& fresh = SetEntries<Entry>::Of(sets[static_cast<std::size_t>(own)]);
    for (int i = 0; i < static_cast<int>(list.Entries().size()); ++i) {
        const Entry& entry = list.Entries()[static_cast<std::size_t>(i)];
        if (!entry.IsReference()) {
            continue;
        }
        for (const Entry& candidate : fresh) {
            if (candidate.id == entry.id && candidate.refSet == entry.refSet) {
                list.ReplaceAt(i, candidate);  // eine Referenz zaehlt ohne ihren Inhalt.
                break;
            }
        }
    }
}

template <typename Entry, typename List>
bool ReferenceEditing<Entry, List>::Update(HWND owner, List& list, Entry edited) {
    const Entry* current = list.CurrentEntry();
    if (!current) {
        return false;
    }
    if (!context_) {
        list.Apply(std::move(edited));
        return true;
    }
    const std::wstring title = LoadStr(titleId_);
    const std::vector<ConfigSet> sets = Workspace(list);
    const std::wstring own = context_.ownSetId();
    if (current->IsReference()) {
        // Eine Referenz: das Original ueberschreiben (mit zweiter Warnung),
        // eine lokale Kopie mit den Aenderungen anlegen oder abbrechen.
        const std::wstring source = ConfigSetName(sets, current->refSet);
        const int choice = ShowChoiceDialog(
            owner, title, FormatStr(IDS_REF_UPDATE_REF_INSTR, source), Fmt(IDS_REF_UPDATE_REF_CONTENT, source.c_str()),
            {ChoiceButton{kChoiceOverwrite, LoadStr(IDS_REF_OVERWRITE_ORIGINAL)},
             ChoiceButton{kChoiceBreak, LoadStr(IDS_REF_BREAK)}, ChoiceButton{kChoiceCancel, LoadStr(IDS_REF_CANCEL)}},
            kChoiceCancel, kChoiceCancel);
        if (choice == kChoiceOverwrite) {
            std::vector<std::wstring> affected = FindReferences<Entry>(sets, current->refSet, {current->id}).setNames;
            affected.insert(affected.begin(), source);
            if (!ConfirmWarning(owner, title, FormatStr(IDS_REF_UPDATE_REF_CONFIRM_INSTR, source),
                                FormatStr(IDS_REF_UPDATE_REF_CONFIRM_CONTENT, JoinSetNames(affected)))) {
                return false;
            }
            edited.id = current->id;
            edited.refSet = current->refSet;
            context_.changeOthers([edited](std::vector<ConfigSet>& all) { UpdateOriginal(all, edited); });
            list.Apply(edited);  // die Kopie zeigt den neuen Inhalt.
            return true;
        }
        if (choice == kChoiceBreak) {
            list.ReplaceAt(list.Current(), MakeLocalCopy(std::move(edited), NewFilterGroupId()));
            return true;
        }
        return false;
    }
    const ReferenceUsage usage = FindReferences<Entry>(sets, own, {current->id});
    if (usage.Empty()) {
        list.Apply(std::move(edited));
        return true;
    }
    // Ein referenziertes Original: ueberschreiben (Vorgabe), die Referenzen
    // vorher zu lokalen Kopien des bisherigen Stands machen oder abbrechen.
    const int choice = ShowChoiceDialog(
        owner, title, Fmt(IDS_REF_UPDATE_ORIG_INSTR, static_cast<int>(usage.setNames.size())),
        Fmt(IDS_REF_UPDATE_ORIG_CONTENT, JoinSetNames(usage.setNames).c_str()),
        {ChoiceButton{kChoiceOverwrite, LoadStr(IDS_REF_OVERWRITE)}, ChoiceButton{kChoiceBreak, LoadStr(IDS_REF_BREAK_ALL)},
         ChoiceButton{kChoiceCancel, LoadStr(IDS_REF_CANCEL)}},
        kChoiceOverwrite, kChoiceCancel);
    if (choice == kChoiceBreak) {
        const Entry before = *current;
        context_.changeOthers([before, own](std::vector<ConfigSet>& all) {
            BreakReferences(all, own, before.id, before, NewFilterGroupId);
        });
    } else if (choice != kChoiceOverwrite) {
        return false;
    }
    list.Apply(std::move(edited));
    return true;
}

template <typename Entry, typename List>
std::optional<bool> ReferenceEditing<Entry, List>::DeleteIds(HWND owner, List& list,
                                                             const std::vector<std::wstring>& ids) {
    if (!context_) {
        return std::nullopt;
    }
    const std::vector<ConfigSet> sets = Workspace(list);
    const std::wstring own = context_.ownSetId();
    const ReferenceUsage usage = FindReferences<Entry>(sets, own, ids);
    if (usage.Empty()) {
        return std::nullopt;
    }
    // Alle referenzierten Eintraege en bloc: Gesamtzahl der Referenzen und
    // alle referenzierenden Saetze.
    const std::wstring title = LoadStr(titleId_);
    const std::wstring names = JoinSetNames(usage.setNames);
    const int choice = ShowChoiceDialog(
        owner, title, Fmt(IDS_REF_DELETE_INSTR, usage.count, static_cast<int>(usage.setNames.size())),
        Fmt(IDS_REF_DELETE_CONTENT, names.c_str()),
        {ChoiceButton{kChoiceDelete, LoadStr(IDS_REF_DELETE_ALL)}, ChoiceButton{kChoiceBreak, LoadStr(IDS_REF_BREAK_ALL)},
         ChoiceButton{kChoiceCancel, LoadStr(IDS_REF_CANCEL)}},
        kChoiceCancel, kChoiceCancel, /*warning=*/true);
    if (choice == kChoiceDelete) {
        if (!ConfirmWarning(owner, title, Fmt(IDS_REF_DELETE_CONFIRM_INSTR, usage.count),
                            FormatStr(IDS_REF_DELETE_CONFIRM_CONTENT, names))) {
            return false;
        }
        context_.changeOthers([own, ids](std::vector<ConfigSet>& all) { DeleteReferences<Entry>(all, own, ids); });
        return true;
    }
    if (choice == kChoiceBreak) {
        std::vector<Entry> originals;
        for (const Entry& entry : list.Entries()) {
            for (const std::wstring& id : ids) {
                if (entry.id == id && !entry.IsReference()) {
                    originals.push_back(entry);
                }
            }
        }
        context_.changeOthers([own, originals](std::vector<ConfigSet>& all) {
            for (const Entry& original : originals) {
                BreakReferences(all, own, original.id, original, NewFilterGroupId);
            }
        });
        return true;
    }
    return false;
}

template <typename Entry, typename List>
std::optional<bool> ReferenceEditing<Entry, List>::Delete(HWND owner, List& list) {
    std::vector<std::wstring> ids;
    if (list.MarkedCount() > 0) {
        for (int i = 0; i < static_cast<int>(list.Entries().size()); ++i) {
            if (list.IsMarked(i)) {
                ids.push_back(list.Entries()[static_cast<std::size_t>(i)].id);
            }
        }
    } else if (const Entry* current = list.CurrentEntry()) {
        ids.push_back(current->id);
    }
    // Referenzen der eigenen Liste: nur die Referenz verschwindet.
    std::vector<std::wstring> local;
    for (const std::wstring& id : ids) {
        const int index = list.IndexOf(id);
        if (index >= 0 && !list.Entries()[static_cast<std::size_t>(index)].IsReference()) {
            local.push_back(id);
        }
    }
    return DeleteIds(owner, list, local);
}

template <typename Entry, typename List>
std::optional<bool> ReferenceEditing<Entry, List>::Clear(HWND owner, List& list) {
    std::vector<std::wstring> local;
    for (const Entry& entry : list.Entries()) {
        if (!entry.IsReference()) {
            local.push_back(entry.id);
        }
    }
    return DeleteIds(owner, list, local);
}

template <typename Entry, typename List>
bool ReferenceEditing<Entry, List>::Popup(HINSTANCE instance, HWND owner, HFONT uiFont, CheckListView& view,
                                          List& list, int row, const RECT& cell) {
    if (!context_ || row < 0 || row >= static_cast<int>(list.Entries().size())) {
        return false;
    }
    const Entry entry = list.Entries()[static_cast<std::size_t>(row)];
    const std::vector<ConfigSet> sets = Workspace(list);
    const std::wstring own = context_.ownSetId();
    view.SetReferencePressed(row);
    if (entry.IsReference()) {
        const bool pressed = ReferencePopup::Run(instance, owner, uiFont, cell, LoadStr(IDS_REF_POPUP_DEFINED),
                                                 ConfigSetName(sets, entry.refSet), LoadStr(IDS_REF_BREAK));
        view.SetReferencePressed(-1);
        if (!pressed) {
            return false;
        }
        list.ReplaceAt(row, MakeLocalCopy(entry, NewFilterGroupId()));
        return true;
    }
    const ReferenceUsage usage = FindReferences<Entry>(sets, own, {entry.id});
    if (usage.Empty()) {
        view.SetReferencePressed(-1);
        return false;
    }
    std::wstring names;
    for (const std::wstring& name : usage.setNames) {
        names += (names.empty() ? L"" : L"\n") + name;
    }
    const bool pressed = ReferencePopup::Run(instance, owner, uiFont, cell, LoadStr(IDS_REF_POPUP_USED), names,
                                             LoadStr(IDS_REF_BREAK_ALL));
    view.SetReferencePressed(-1);
    if (!pressed) {
        return false;
    }
    if (!ConfirmWarning(owner, LoadStr(titleId_), Fmt(IDS_REF_BREAK_ALL_CONFIRM, static_cast<int>(usage.setNames.size())),
                        FormatStr(IDS_REF_BREAK_ALL_CONTENT, JoinSetNames(usage.setNames)))) {
        return false;
    }
    context_.changeOthers(
        [own, entry](std::vector<ConfigSet>& all) { BreakReferences(all, own, entry.id, entry, NewFilterGroupId); });
    return true;
}

template class ReferenceEditing<HighlightRuleEntry, HighlightRuleList>;
template class ReferenceEditing<FilterGroup, FavoriteList>;

}  // namespace avtail
