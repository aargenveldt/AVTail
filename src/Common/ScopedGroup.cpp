#include "ScopedGroup.h"

#include <algorithm>
#include <utility>

namespace avtail {

struct ScopedGroupEvaluator::Element {
    SearchPattern prepared;  // Makros ausser {x:TRIGGER:...} expandiert.
    bool usesTrigger = false;
    bool invert = false;
    std::unique_ptr<CompiledMatcher> shared;  // ohne Bezuege: einmal fuer alle Gruppen.
};

struct ScopedGroupEvaluator::Group {
    std::uint64_t lines = 0;  // seit dem Trigger ausgewertete Zeilen.
    bool confirmed = false;
    bool hasHeldTrigger = false;
    std::uint64_t heldTrigger = 0;  // laufende Nummer in queue_.
    std::int64_t triggerOffset = 0;
    std::uint64_t triggerLine = 0;
    std::vector<std::unique_ptr<CompiledMatcher>> own;  // je Element; nullptr = shared.
};

ScopedGroupEvaluator::ScopedGroupEvaluator(const FilterProgram& program, const WordBoundaryConfig& boundaries)
    : count_(std::min<std::size_t>(program.expressions.size(), kMaxFilterExpressions)),
      maxLines_(std::max<std::uint32_t>(1, program.maxLines)),
      maxOpenGroups_(std::max<std::uint32_t>(1, program.maxOpenGroups)),
      singleOpen_(program.singleOpen),
      macroTime_(program.macroTime),
      boundaries_(boundaries) {
    terminator_ = program.hasTerminator && count_ >= 3 ? count_ - 1 : 0;
    lastGeneral_ = terminator_ != 0 ? count_ - 2 : (count_ >= 1 ? count_ - 1 : 0);
    for (std::size_t i = 0; i < count_; ++i) {
        auto element = std::make_unique<Element>();
        element->prepared = ExpandFilterMacros(program.expressions[i].pattern, macroTime_, nullptr);
        // Bezuege nur in allgemeinen Elementen und im Terminator ([20]);
        // "Invert match" nur bei allgemeinen Elementen.
        element->usesTrigger = i > 0 && ContainsTriggerReference(element->prepared.pattern);
        element->invert = i > 0 && i != terminator_ && program.expressions[i].invert;
        if (!element->usesTrigger) {
            element->shared = std::make_unique<CompiledMatcher>(element->prepared, L"Scoped group expression");
        }
        elements_.push_back(std::move(element));
    }
    if (count_ > 0) {
        triggerGroups_ = elements_.front()->shared->CaptureGroups();
    }
}

ScopedGroupEvaluator::~ScopedGroupEvaluator() = default;

bool ScopedGroupEvaluator::Matches(const Group* group, std::size_t index, const std::wstring& text) const {
    const Element& element = *elements_[index];
    const CompiledMatcher* matcher =
        group && group->own[index] ? group->own[index].get() : element.shared.get();
    if (!matcher) {
        return false;
    }
    return matcher->HasMatch(text, boundaries_) != element.invert;
}

ScopedGroupEvaluator::Held* ScopedGroupEvaluator::HeldAt(std::uint64_t serial) {
    if (serial < queueBase_ || serial - queueBase_ >= queue_.size()) {
        return nullptr;
    }
    return &queue_[static_cast<std::size_t>(serial - queueBase_)];
}

void ScopedGroupEvaluator::CloseGroup(Group& group) {
    // Unbestaetigt geschlossen: der Trigger-Fund ist kein Treffer ([20]).
    if (!group.confirmed && group.hasHeldTrigger) {
        if (Held* held = HeldAt(group.heldTrigger); held && held->state == Held::State::Pending) {
            held->state = Held::State::Drop;
        }
    }
    group.hasHeldTrigger = false;
}

void ScopedGroupEvaluator::AbortGroup(Group& group, bool tooManyOpenGroups) {
    aborts_.push_back(Abort{group.triggerOffset, group.triggerLine, tooManyOpenGroups, group.confirmed});
    CloseGroup(group);
}

void ScopedGroupEvaluator::Feed(const Line& line, const std::wstring& text,
                                const std::function<std::wstring()>& payload, std::vector<Output>& out) {
    if (count_ < 2) {
        return;
    }
    std::size_t bestGeneral = 0;  // 0 = keiner (Index 0 ist der Trigger).
    bool confirmedTerminator = false;

    // 1. Die offenen Gruppen ([20] "Ablauf je Zeile").
    for (auto it = groups_.begin(); it != groups_.end();) {
        Group& group = **it;
        ++group.lines;
        if (terminator_ != 0 && Matches(&group, terminator_, text)) {
            confirmedTerminator = confirmedTerminator || group.confirmed;
            CloseGroup(group);
            it = groups_.erase(it);
            continue;
        }
        for (std::size_t i = 1; i <= lastGeneral_; ++i) {
            if (Matches(&group, i, text)) {
                if (!group.confirmed) {
                    group.confirmed = true;
                    if (Held* held = group.hasHeldTrigger ? HeldAt(group.heldTrigger) : nullptr;
                        held && held->state == Held::State::Pending) {
                        held->state = Held::State::Hit;
                    }
                    group.hasHeldTrigger = false;
                }
                if (bestGeneral == 0 || i < bestGeneral) {
                    bestGeneral = i;
                }
                break;
            }
        }
        if (group.lines >= maxLines_) {
            // Failsafe: so viele Zeilen ohne Terminator.
            AbortGroup(group, /*tooManyOpenGroups=*/false);
            it = groups_.erase(it);
            continue;
        }
        ++it;
    }

    // 2. Der Trigger.
    std::unique_ptr<Group> opened;
    if (!(singleOpen_ && !groups_.empty())) {
        const Element& trigger = *elements_.front();
        bool hit = false;
        TriggerValues values;
        if (trigger.prepared.mode == SearchMode::Regex) {
            const std::vector<std::optional<MatchSpan>> spans = trigger.shared->FirstMatchGroups(text);
            hit = !spans.empty();
            if (hit) {
                values.byNumber.reserve(spans.size());
                for (const std::optional<MatchSpan>& span : spans) {
                    values.byNumber.push_back(span ? std::optional<std::wstring>(text.substr(span->start, span->length))
                                                   : std::nullopt);
                }
                for (const CompiledMatcher::CaptureGroup& group : triggerGroups_) {
                    if (!group.name.empty()) {
                        values.names.emplace_back(group.name, group.number);
                    }
                }
            }
        } else {
            hit = trigger.shared->HasMatch(text, boundaries_);
        }
        if (hit) {
            opened = std::make_unique<Group>();
            opened->triggerOffset = line.fileOffset;
            opened->triggerLine = line.lineNumber;
            opened->own.resize(count_);
            for (std::size_t i = 1; i < count_; ++i) {
                if (elements_[i]->usesTrigger) {
                    opened->own[i] = std::make_unique<CompiledMatcher>(
                        ExpandFilterMacros(elements_[i]->prepared, macroTime_, &values), L"Scoped group expression");
                }
            }
        }
    }

    // 3. Der Eintrag der Zeile nach Vorrang.
    std::optional<Held> held;
    if (bestGeneral != 0 || confirmedTerminator || opened) {
        held.emplace();
        FilterResultEntry& entry = held->output.entry;
        entry.fileOffset = line.fileOffset;
        entry.lineLength = line.lineLength;
        entry.lineNumber = line.lineNumber;
        entry.timeUtc = line.timeUtc;
        if (bestGeneral != 0) {
            entry.filterIndex = static_cast<int>(bestGeneral);
            held->state = Held::State::Hit;
        } else if (confirmedTerminator) {
            entry.filterIndex = static_cast<int>(terminator_);
            held->state = Held::State::Hit;
        } else {
            entry.filterIndex = 0;
            held->state = Held::State::Pending;
        }
        if (payload) {
            held->output.payload = payload();
        }
    }
    if (held) {
        const std::uint64_t serial = queueBase_ + queue_.size();
        if (opened && held->state == Held::State::Pending) {
            opened->hasHeldTrigger = true;
            opened->heldTrigger = serial;
        }
        queue_.push_back(std::move(*held));
    }
    if (opened) {
        groups_.push_back(std::move(opened));
        if (groups_.size() > maxOpenGroups_) {
            // Failsafe: die aelteste offene Gruppe weicht.
            AbortGroup(*groups_.front(), /*tooManyOpenGroups=*/true);
            groups_.pop_front();
        }
    }
    Flush(out);
}

void ScopedGroupEvaluator::Flush(std::vector<Output>& out) {
    while (!queue_.empty() && queue_.front().state != Held::State::Pending) {
        if (queue_.front().state == Held::State::Hit) {
            out.push_back(std::move(queue_.front().output));
        }
        queue_.pop_front();
        ++queueBase_;
    }
}

void ScopedGroupEvaluator::Finish(std::vector<Output>& out) {
    for (const std::unique_ptr<Group>& group : groups_) {
        CloseGroup(*group);
    }
    groups_.clear();
    Flush(out);
}

void ScopedGroupEvaluator::Reset() {
    groups_.clear();
    queueBase_ += queue_.size();
    queue_.clear();
    aborts_.clear();
}

std::vector<ScopedGroupEvaluator::Abort> ScopedGroupEvaluator::TakeAborts() {
    std::vector<Abort> result;
    result.swap(aborts_);
    return result;
}

std::optional<std::int64_t> ScopedGroupEvaluator::OldestHeldOffset() const {
    if (queue_.empty()) {
        return std::nullopt;
    }
    return queue_.front().output.entry.fileOffset;
}

}  // namespace avtail
