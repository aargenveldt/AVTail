#pragma once

#include <algorithm>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace avtail {

// Bearbeitungsmodell der Listen in den Bearbeitungsdialogen ([12] GUI (in
// Phasen).md, Phase 10/10A/11; docs/Decisions.md #34, #40, #41) - ohne
// Fensterbezug, damit es in AVTailSmokeTests geprueft werden kann.
//
// Eine Liste mit aktuellem Eintrag, Markierungen und den Operationen der
// Buttonleiste (Add, Update, Delete, Clear, Move up/down). Merkt sich den
// Stand beim Oeffnen, um die Aenderungen fuer die Rueckfragen zu zaehlen.
//
// `Entry` braucht eine eindeutige `id` (std::wstring). `Traits` liefert
//   static bool Valid(const Entry&)              - darf hinzugefuegt werden,
//   static bool Same(const Entry&, const Entry&) - inhaltlich gleich (fuer
//                                                  die Zaehlung).
// Update ersetzt den Inhalt des aktuellen Eintrags; die Id bleibt.
template <typename Entry, typename Traits>
class EditableList {
public:
    // Neuer Ausgangsstand (Dialog geoeffnet); kein aktueller Eintrag.
    void Reset(std::vector<Entry> entries) {
        baseline_ = entries;
        entries_ = std::move(entries);
        moved_.clear();
        marked_.clear();
        current_ = -1;
    }
    // Neuer Ausgangsstand fuer CountChanges() (Apply des Dialogs) - aktueller
    // Eintrag und Markierungen bleiben.
    void Rebase() {
        baseline_ = entries_;
        moved_.clear();
    }

    const std::vector<Entry>& Entries() const { return entries_; }
    bool Empty() const { return entries_.empty(); }
    int Current() const { return current_; }
    // -1 = keiner; sonst auf die Liste begrenzt.
    void SetCurrent(int index) {
        current_ = index < 0 || entries_.empty() ? -1 : std::min(index, static_cast<int>(entries_.size()) - 1);
    }
    const Entry* CurrentEntry() const { return current_ >= 0 ? &entries_[static_cast<std::size_t>(current_)] : nullptr; }
    int IndexOf(const std::wstring& id) const {
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].id == id) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    // Markierungen (Checkboxen der Liste, [12] Phase 10A) - unabhaengig vom
    // aktuellen Eintrag, per Id (ueberleben das Verschieben). Sind Eintraege
    // markiert, wirken Delete, Move up und Move down auf sie, sonst auf den
    // aktuellen Eintrag. Markierungen zaehlen nicht als Aenderung.
    bool IsMarked(int index) const {
        return index >= 0 && index < static_cast<int>(entries_.size()) &&
               marked_.count(entries_[static_cast<std::size_t>(index)].id) != 0;
    }
    void SetMarked(int index, bool marked) {
        if (index < 0 || index >= static_cast<int>(entries_.size())) {
            return;
        }
        const std::wstring& id = entries_[static_cast<std::size_t>(index)].id;
        if (marked) {
            marked_.insert(id);
        } else {
            marked_.erase(id);
        }
    }
    int MarkedCount() const { return static_cast<int>(marked_.size()); }
    bool AllMarked() const { return !entries_.empty() && MarkedCount() == static_cast<int>(entries_.size()); }
    std::vector<bool> MarkFlags() const {
        std::vector<bool> flags(entries_.size());
        for (std::size_t i = 0; i < flags.size(); ++i) {
            flags[i] = marked_.count(entries_[i].id) != 0;
        }
        return flags;
    }
    // Kopf-Checkbox: sind Markierungen vorhanden, alle entfernen, sonst alle
    // markieren.
    void ToggleAllMarks() {
        if (!marked_.empty()) {
            marked_.clear();
            return;
        }
        for (const Entry& entry : entries_) {
            marked_.insert(entry.id);
        }
    }

    // Add: hinter dem aktuellen Eintrag, ohne einen solchen am Ende; der
    // neue Eintrag wird aktuell. `entry.id` muss gesetzt sein.
    bool CanAdd(const Entry& entry) const { return Traits::Valid(entry); }
    void Add(Entry entry) {
        if (!CanAdd(entry)) {
            return;
        }
        const std::size_t at = current_ >= 0 ? static_cast<std::size_t>(current_) + 1 : entries_.size();
        entries_.insert(entries_.begin() + static_cast<std::ptrdiff_t>(at), std::move(entry));
        current_ = static_cast<int>(at);
    }
    // Von aussen schon gespeichert (z.B. Strg+D der Filteransicht bei offenem
    // Favoriten-Dialog): ans Ende anhaengen, auch in den Ausgangsstand - der
    // Eintrag zaehlt nicht als Aenderung, Cancel verwirft ihn nicht. Aktueller
    // Eintrag und Markierungen bleiben.
    void AppendUnchanged(Entry entry) {
        baseline_.push_back(entry);
        entries_.push_back(std::move(entry));
    }

    // Update ("Apply" bis Phase 10A): Inhalt des aktuellen Eintrags ersetzen
    // (die Id bleibt).
    bool CanApply(const Entry& entry) const { return current_ >= 0 && CanAdd(entry); }
    void Apply(Entry entry) {
        if (!CanApply(entry)) {
            return;
        }
        Entry& target = entries_[static_cast<std::size_t>(current_)];
        entry.id = target.id;
        target = std::move(entry);
    }

    // Eintrag `index` durch `entry` ersetzen - auch mit anderer Id (Phase 14:
    // Break Reference macht aus der Referenz eine lokale Kopie mit neuer Id;
    // das zaehlt als Loeschen und Hinzufuegen). Eine Markierung wandert mit.
    void ReplaceAt(int index, Entry entry) {
        if (index < 0 || index >= static_cast<int>(entries_.size())) {
            return;
        }
        Entry& target = entries_[static_cast<std::size_t>(index)];
        if (target.id != entry.id && marked_.erase(target.id) != 0) {
            marked_.insert(entry.id);
        }
        target = std::move(entry);
    }
    // Mehrere Eintraege hinter dem aktuellen einfuegen, ohne einen solchen am
    // Ende (Add References, Phase 14); der letzte eingefuegte wird aktuell.
    void InsertAfterCurrent(std::vector<Entry> entries) {
        if (entries.empty()) {
            return;
        }
        const std::size_t at = current_ >= 0 ? static_cast<std::size_t>(current_) + 1 : entries_.size();
        const std::size_t count = entries.size();
        entries_.insert(entries_.begin() + static_cast<std::ptrdiff_t>(at), std::make_move_iterator(entries.begin()),
                        std::make_move_iterator(entries.end()));
        current_ = static_cast<int>(at + count - 1);
    }

    // Delete: mit Markierungen alle markierten Eintraege - danach ist der
    // erste verbleibende hinter dem ersten markierten aktuell, ohne einen
    // solchen der davor. Ohne Markierungen der aktuelle Eintrag - danach ist
    // der folgende aktuell, ohne einen solchen der davor.
    bool CanDelete() const { return !marked_.empty() || current_ >= 0; }
    // Anzahl der Eintraege, die Delete entfernt.
    int DeleteCount() const {
        if (!marked_.empty()) {
            return MarkedCount();
        }
        return current_ >= 0 ? 1 : 0;
    }
    void Delete() {
        if (!CanDelete()) {
            return;
        }
        if (marked_.empty()) {
            entries_.erase(entries_.begin() + current_);
            if (current_ >= static_cast<int>(entries_.size())) {
                current_ = static_cast<int>(entries_.size()) - 1;  // kein folgender: der davor (oder keiner).
            }
            return;
        }
        int first = -1;
        for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
            if (IsMarked(i)) {
                first = i;
                break;
            }
        }
        std::wstring next;
        for (int i = first + 1; i < static_cast<int>(entries_.size()) && next.empty(); ++i) {
            if (!IsMarked(i)) {
                next = entries_[static_cast<std::size_t>(i)].id;
            }
        }
        if (next.empty() && first > 0) {
            next = entries_[static_cast<std::size_t>(first - 1)].id;  // davor ist nichts markiert.
        }
        std::vector<Entry> kept;
        for (Entry& entry : entries_) {
            if (marked_.count(entry.id) == 0) {
                kept.push_back(std::move(entry));
            }
        }
        entries_ = std::move(kept);
        marked_.clear();
        current_ = next.empty() ? -1 : IndexOf(next);
    }
    bool CanClear() const { return !entries_.empty(); }
    void Clear() {
        entries_.clear();
        marked_.clear();
        current_ = -1;
    }

    // Move up/down: mit Markierungen ruecken alle markierten Eintraege um
    // einen Platz, soweit vor (bzw. hinter) ihnen noch ein nicht markierter
    // steht - sie bleiben markiert, ihre Reihenfolge untereinander bleibt.
    // Der aktuelle Eintrag bleibt derselbe (wandert ggf. mit).
    bool CanMoveUp() const {
        if (marked_.empty()) {
            return current_ > 0;
        }
        for (int i = 1; i < static_cast<int>(entries_.size()); ++i) {
            if (IsMarked(i) && !IsMarked(i - 1)) {
                return true;
            }
        }
        return false;
    }
    bool CanMoveDown() const {
        if (marked_.empty()) {
            return current_ >= 0 && current_ + 1 < static_cast<int>(entries_.size());
        }
        for (int i = 0; i + 1 < static_cast<int>(entries_.size()); ++i) {
            if (IsMarked(i) && !IsMarked(i + 1)) {
                return true;
            }
        }
        return false;
    }
    void MoveUp() {
        if (!CanMoveUp()) {
            return;
        }
        if (marked_.empty()) {
            const auto index = static_cast<std::size_t>(current_);
            moved_.insert(entries_[index].id);
            std::swap(entries_[index], entries_[index - 1]);
            --current_;
            return;
        }
        const std::wstring currentId = CurrentId();
        // Von vorn: jeder markierte Eintrag mit einem nicht markierten davor
        // tauscht mit diesem - ein Block am Listenanfang bleibt stehen.
        for (std::size_t i = 1; i < entries_.size(); ++i) {
            if (IsMarked(static_cast<int>(i)) && !IsMarked(static_cast<int>(i) - 1)) {
                moved_.insert(entries_[i].id);
                std::swap(entries_[i], entries_[i - 1]);
            }
        }
        current_ = currentId.empty() ? -1 : IndexOf(currentId);
    }
    void MoveDown() {
        if (!CanMoveDown()) {
            return;
        }
        if (marked_.empty()) {
            const auto index = static_cast<std::size_t>(current_);
            moved_.insert(entries_[index].id);
            std::swap(entries_[index], entries_[index + 1]);
            ++current_;
            return;
        }
        const std::wstring currentId = CurrentId();
        for (std::size_t i = entries_.size() - 1; i-- > 0;) {
            if (IsMarked(static_cast<int>(i)) && !IsMarked(static_cast<int>(i) + 1)) {
                moved_.insert(entries_[i].id);
                std::swap(entries_[i], entries_[i + 1]);
            }
        }
        current_ = currentId.empty() ? -1 : IndexOf(currentId);
    }

    // Veraenderte, hinzugefuegte und geloeschte Eintraege seit Reset()/
    // Rebase() - inhaltlich geaendert, neu, entfernt, oder per Move
    // verschoben (die Position bestimmt die Prioritaet; Phase 10, Rueckfrage
    // 6). Verschobene zaehlen nicht mehr, sobald die urspruengliche
    // Reihenfolge wieder hergestellt ist.
    int CountChanges() const {
        std::map<std::wstring, const Entry*> original;
        for (const Entry& entry : baseline_) {
            original[entry.id] = &entry;
        }
        // Reihenfolge der noch vorhandenen urspruenglichen Eintraege - vorher
        // und jetzt.
        std::vector<std::wstring> before;
        std::vector<std::wstring> after;
        std::set<std::wstring> present;
        for (const Entry& entry : entries_) {
            present.insert(entry.id);
            if (original.count(entry.id) != 0) {
                after.push_back(entry.id);
            }
        }
        for (const Entry& entry : baseline_) {
            if (present.count(entry.id) != 0) {
                before.push_back(entry.id);
            }
        }
        const bool reordered = before != after;
        int changes = 0;
        for (const Entry& entry : entries_) {
            const auto it = original.find(entry.id);
            if (it == original.end()) {
                ++changes;  // hinzugefuegt.
            } else if (!Traits::Same(entry, *it->second)) {
                ++changes;  // veraendert.
            } else if (reordered && moved_.count(entry.id) != 0) {
                ++changes;  // verschoben.
            }
        }
        for (const Entry& entry : baseline_) {
            if (present.count(entry.id) == 0) {
                ++changes;  // geloescht.
            }
        }
        return changes;
    }

    // Gehoert der Eintrag `index` zu CountChanges() (neu, inhaltlich
    // geaendert oder verschoben)? Fuer das Aenderungskennzeichen der Liste
    // (Stern im Dialog der Konfigurationssaetze).
    bool EntryChanged(int index) const {
        if (index < 0 || index >= static_cast<int>(entries_.size())) {
            return false;
        }
        const Entry& entry = entries_[static_cast<std::size_t>(index)];
        const Entry* original = nullptr;
        for (const Entry& candidate : baseline_) {
            if (candidate.id == entry.id) {
                original = &candidate;
                break;
            }
        }
        if (original == nullptr || !Traits::Same(entry, *original)) {
            return true;
        }
        return moved_.count(entry.id) != 0 && Reordered();
    }

private:
    bool Reordered() const {
        std::set<std::wstring> originalIds;
        for (const Entry& entry : baseline_) {
            originalIds.insert(entry.id);
        }
        std::set<std::wstring> present;
        std::vector<std::wstring> after;
        for (const Entry& entry : entries_) {
            present.insert(entry.id);
            if (originalIds.count(entry.id) != 0) {
                after.push_back(entry.id);
            }
        }
        std::vector<std::wstring> before;
        for (const Entry& entry : baseline_) {
            if (present.count(entry.id) != 0) {
                before.push_back(entry.id);
            }
        }
        return before != after;
    }

    std::wstring CurrentId() const {
        return current_ >= 0 ? entries_[static_cast<std::size_t>(current_)].id : std::wstring();
    }

    std::vector<Entry> baseline_;
    std::vector<Entry> entries_;
    std::set<std::wstring> moved_;
    std::set<std::wstring> marked_;  // Ids der markierten Eintraege.
    int current_ = -1;
};

}  // namespace avtail
