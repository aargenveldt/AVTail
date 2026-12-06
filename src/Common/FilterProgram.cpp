#include "FilterProgram.h"

#include <algorithm>
#include <memory>

#include "FilterResultStore.h"
#include "PathMacros.h"

namespace avtail {

namespace {

macros::Target TargetOf(const SearchPattern& pattern) {
    return pattern.mode == SearchMode::Regex ? macros::Target::Regex : macros::Target::Plain;
}

// Sucht die Gruppe zu einem Bezug - Nummer oder Name. 0 = unbekannt.
int ResolveGroupNumber(const std::wstring& param, const std::vector<CompiledMatcher::CaptureGroup>& groups) {
    if (!param.empty() && param.front() >= L'0' && param.front() <= L'9') {
        int number = 0;
        for (const wchar_t ch : param) {
            number = number * 10 + (ch - L'0');
            if (number > 100000) {
                return 0;
            }
        }
        for (const CompiledMatcher::CaptureGroup& group : groups) {
            if (group.number == number) {
                return number;
            }
        }
        return 0;
    }
    for (const CompiledMatcher::CaptureGroup& group : groups) {
        if (group.name == param) {
            return group.number;
        }
    }
    return 0;
}

std::wstring ProblemText(const macros::Problem& problem) {
    switch (problem.kind) {
        case macros::Problem::Kind::Unclosed: return L"macro without closing '}'";
        case macros::Problem::Kind::UnknownMacro: return L"unknown macro '" + problem.detail + L"'";
        case macros::Problem::Kind::InvalidParam:
            return problem.detail.empty() ? std::wstring(L"invalid macro parameter")
                                          : L"unknown trigger group '" + problem.detail + L"'";
        case macros::Problem::Kind::InvalidFormat: return L"invalid macro format";
    }
    return L"invalid macro";
}

std::wstring Position(std::size_t offset) { return L" (at position " + std::to_wstring(offset + 1) + L")"; }

}  // namespace

ScopedRole ScopedRoleOf(std::size_t index, std::size_t count, bool hasTerminator) {
    if (index == 0) {
        return ScopedRole::Trigger;
    }
    if (hasTerminator && count >= 2 && index + 1 == count) {
        return ScopedRole::Terminator;
    }
    return ScopedRole::General;
}

std::size_t ScopedGeneralCount(std::size_t count, bool hasTerminator) {
    if (count <= 1) {
        return 0;
    }
    return count - 1 - (hasTerminator ? 1 : 0);
}

bool ContainsTriggerReference(const std::wstring& text) {
    if (!macros::ContainsMacro(text)) {
        return false;
    }
    bool found = false;
    const macros::ReferenceResolver probe = [&](const std::wstring&, const std::wstring&) {
        found = true;
        return std::optional<macros::Reference>(macros::Reference{});
    };
    macros::Validate(text, probe);
    return found;
}

std::optional<MacroProblem> CheckFilterMacros(const std::wstring& text, const SearchPattern* trigger) {
    if (!macros::ContainsMacro(text)) {
        return std::nullopt;
    }
    std::optional<macros::Problem> problem;
    if (trigger) {
        // Die Gruppen des Triggers: nur ein gueltiger Regex hat welche.
        std::vector<CompiledMatcher::CaptureGroup> groups;
        if (trigger->mode == SearchMode::Regex && !trigger->pattern.empty()) {
            SearchPattern expanded = *trigger;
            const macros::ExpandResult triggerText =
                macros::Expand(trigger->pattern, macros::Target::Regex);  // DATE etc. - fuer die Gruppen egal.
            if (!triggerText.problem) {
                expanded.pattern = triggerText.text;
            }
            if (!ValidateRegex(expanded.pattern, expanded.caseInsensitive)) {
                const CompiledMatcher matcher(expanded, L"Trigger expression");
                groups = matcher.CaptureGroups();
            }
        }
        const macros::ReferenceResolver resolve = [&](const std::wstring& param, const std::wstring&) {
            return ResolveGroupNumber(param, groups) > 0 ? std::optional<macros::Reference>(macros::Reference{})
                                                         : std::nullopt;
        };
        problem = macros::Validate(text, resolve);
    } else {
        problem = macros::Validate(text);
        if (problem && problem->kind == macros::Problem::Kind::UnknownMacro &&
            macros::IsReferenceMacroName(problem->detail)) {
            return MacroProblem{L"trigger references are only allowed in a scoped group (not in the trigger)" +
                                    Position(problem->offset),
                                problem->offset};
        }
    }
    if (!problem) {
        return std::nullopt;
    }
    return MacroProblem{ProblemText(*problem) + Position(problem->offset), problem->offset};
}

std::optional<ProgramProblem> CheckFilterProgram(const FilterProgram& program) {
    const std::size_t count = program.expressions.size();
    if (count == 0) {
        return ProgramProblem{static_cast<std::size_t>(-1), L"no expression"};
    }
    if (count > kMaxFilterExpressions) {
        return ProgramProblem{static_cast<std::size_t>(-1),
                              L"more than " + std::to_wstring(kMaxFilterExpressions) + L" expressions"};
    }
    const SearchPattern* trigger = program.IsScoped() ? &program.expressions.front().pattern : nullptr;
    for (std::size_t i = 0; i < count; ++i) {
        const FilterExpression& expression = program.expressions[i];
        if (expression.pattern.pattern.empty()) {
            return ProgramProblem{i, L"empty expression"};
        }
        const bool referencesAllowed = program.IsScoped() && i > 0;
        if (const auto problem = CheckFilterMacros(expression.pattern.pattern, referencesAllowed ? trigger : nullptr)) {
            return ProgramProblem{i, problem->message};
        }
        if (expression.pattern.mode == SearchMode::Regex) {
            // Mit Platzhaltern fuer Makros pruefen: die Syntax des Regex um
            // sie herum muss stimmen.
            const std::vector<FilterExpression> display = DisplayExpressions(
                FilterProgram{program.kind, {expression}, false, 1, false, 1, program.macroTime});
            const std::wstring& text = display.front().pattern.pattern;
            if (const auto error = ValidateRegex(text, expression.pattern.caseInsensitive)) {
                return ProgramProblem{i, *error};
            }
        }
        if (program.IsScoped()) {
            const ScopedRole role = ScopedRoleOf(i, count, program.hasTerminator);
            if (role != ScopedRole::General && expression.invert) {
                return ProgramProblem{i, role == ScopedRole::Trigger ? L"\"Invert match\" is not allowed for the trigger"
                                                                     : L"\"Invert match\" is not allowed for the terminator"};
            }
        }
    }
    if (program.IsScoped() && ScopedGeneralCount(count, program.hasTerminator) == 0) {
        return ProgramProblem{static_cast<std::size_t>(-1),
                              L"a scoped group needs a trigger and at least one general expression"};
    }
    return std::nullopt;
}

SearchPattern ExpandFilterMacros(const SearchPattern& pattern, const FILETIME& now, const TriggerValues* values,
                                 bool* problem) {
    if (problem) {
        *problem = false;
    }
    if (!macros::ContainsMacro(pattern.pattern)) {
        return pattern;
    }
    const macros::ReferenceResolver resolve = [&](const std::wstring& param,
                                                  const std::wstring& macroText) -> std::optional<macros::Reference> {
        if (!values) {
            return macros::Reference{macroText, /*raw=*/true};  // fuer spaeter stehen lassen.
        }
        int number = 0;
        if (param.front() >= L'0' && param.front() <= L'9') {
            number = _wtoi(param.c_str());
        } else {
            for (const auto& [name, groupNumber] : values->names) {
                if (name == param) {
                    number = groupNumber;
                    break;
                }
            }
        }
        // Nicht beteiligte bzw. unbekannte Gruppe: leerer Text ([20]).
        if (number > 0 && static_cast<std::size_t>(number) < values->byNumber.size() &&
            values->byNumber[static_cast<std::size_t>(number)]) {
            return macros::Reference{*values->byNumber[static_cast<std::size_t>(number)], false};
        }
        return macros::Reference{};
    };
    const macros::ExpandResult result = macros::Expand(pattern.pattern, TargetOf(pattern), now, resolve);
    if (result.problem) {
        if (problem) {
            *problem = true;
        }
        return pattern;
    }
    SearchPattern expanded = pattern;
    expanded.pattern = result.text;
    return expanded;
}

std::vector<FilterExpression> DisplayExpressions(const FilterProgram& program) {
    FILETIME now = program.macroTime;
    if (now.dwHighDateTime == 0 && now.dwLowDateTime == 0) {
        GetSystemTimeAsFileTime(&now);
    }
    std::vector<FilterExpression> result;
    result.reserve(program.expressions.size());
    for (const FilterExpression& expression : program.expressions) {
        FilterExpression display = expression;
        if (macros::ContainsMacro(expression.pattern.pattern)) {
            const bool regex = expression.pattern.mode == SearchMode::Regex;
            const macros::ReferenceResolver placeholder =
                [&](const std::wstring&, const std::wstring&) -> std::optional<macros::Reference> {
                return regex ? macros::Reference{L"(?:.*?)", true} : macros::Reference{};
            };
            const macros::ExpandResult expanded =
                macros::Expand(expression.pattern.pattern, TargetOf(expression.pattern), now, placeholder);
            if (!expanded.problem) {
                display.pattern.pattern = expanded.text;
            }
        }
        result.push_back(std::move(display));
    }
    return result;
}

std::wstring CaptureGroupText(const std::wstring& regex, int number) {
    // Zaehlt die oeffnenden Klammern erfassender Gruppen: "(" ohne "?",
    // "(?<name>", "(?P<name>", "(?'name'" - nicht "(?:", "(?=", "(?<=" usw.
    // Escapes und Zeichenklassen werden uebersprungen.
    int count = 0;
    bool inClass = false;
    std::size_t start = std::wstring::npos;
    int depth = 0;
    for (std::size_t i = 0; i < regex.size(); ++i) {
        const wchar_t ch = regex[i];
        if (ch == L'\\') {
            ++i;
            continue;
        }
        if (inClass) {
            inClass = ch != L']';
            continue;
        }
        if (ch == L'[') {
            inClass = true;
            if (i + 1 < regex.size() && regex[i + 1] == L']') {
                ++i;  // "[]...]": die erste "]" gehoert zur Klasse.
            }
            continue;
        }
        if (ch == L'(') {
            if (start != std::wstring::npos) {
                ++depth;
                continue;
            }
            bool capturing = true;
            if (i + 1 < regex.size() && regex[i + 1] == L'?') {
                const std::wstring rest = regex.substr(i + 2, 2);
                capturing = (rest.size() >= 1 && rest[0] == L'\'') ||
                            (rest.size() >= 2 && rest[0] == L'<' && rest[1] != L'=' && rest[1] != L'!') ||
                            (rest.size() >= 2 && rest[0] == L'P' && rest[1] == L'<');
            } else if (i + 1 < regex.size() && regex[i + 1] == L'*') {
                capturing = false;  // "(*VERB)".
            }
            if (capturing && ++count == number) {
                start = i;
                depth = 0;
            }
            continue;
        }
        if (ch == L')' && start != std::wstring::npos) {
            if (depth == 0) {
                return regex.substr(start, i - start + 1);
            }
            --depth;
        }
    }
    return std::wstring();
}

}  // namespace avtail
