#include "Highlighting.h"

#define PCRE2_CODE_UNIT_WIDTH 16
#include <pcre2.h>

#include <algorithm>
#include <cstdint>

#include "Logging.h"

namespace avtail {

namespace detail {
void Pcre2Code16Deleter::operator()(void* code) const {
    if (code) {
        pcre2_code_free(static_cast<pcre2_code*>(code));
    }
}
void Pcre2MatchData16Deleter::operator()(void* matchData) const {
    if (matchData) {
        pcre2_match_data_free(static_cast<pcre2_match_data*>(matchData));
    }
}
}  // namespace detail

namespace {

using Pcre2CodePtr = std::unique_ptr<void, detail::Pcre2Code16Deleter>;
using Pcre2MatchDataPtr = std::unique_ptr<void, detail::Pcre2MatchData16Deleter>;

// PCRE2_UTF: der Zeilentext liegt bereits als valides UTF-16 vor (siehe
// TextDecoder::DecodeLineText() - Kodierungsfehler werden dort schon durch
// U+FFFD ersetzt), PCRE2_UCP macht \w/\d/\s/\b sowie die Gross-/
// Kleinschreibungs-Faltung Unicode-bewusst statt nur ASCII, PCRE2_MULTILINE
// ist der in [10] spezifizierte Standard (^/$ an jedem Zeilenumbruch) -
// siehe Highlighting.h's Klassenkommentar zu dieser Design-Entscheidung.
constexpr std::uint32_t kBaseCompileOptions = PCRE2_UTF | PCRE2_UCP | PCRE2_MULTILINE;

Pcre2CodePtr CompilePattern(const std::wstring& pattern, bool caseInsensitive) {
    std::uint32_t options = kBaseCompileOptions;
    if (caseInsensitive) {
        options |= PCRE2_CASELESS;
    }
    int errorCode = 0;
    PCRE2_SIZE errorOffset = 0;
    pcre2_code* code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern.c_str()), PCRE2_ZERO_TERMINATED, options,
                                      &errorCode, &errorOffset, nullptr);
    if (!code) {
        PCRE2_UCHAR errorBuffer[256];
        pcre2_get_error_message(errorCode, errorBuffer, 256);
        AVTAIL_LOG_WRN(L"Highlighting-Regel mit ungueltigem regulaeren Ausdruck uebersprungen: \"" + pattern +
                       L"\" (" + std::wstring(reinterpret_cast<const wchar_t*>(errorBuffer)) + L")");
        return nullptr;
    }
    return Pcre2CodePtr(code);
}

Pcre2MatchDataPtr CreateMatchData(const Pcre2CodePtr& code) {
    if (!code) {
        return nullptr;
    }
    return Pcre2MatchDataPtr(pcre2_match_data_create_from_pattern(static_cast<pcre2_code*>(code.get()), nullptr));
}

// Alle nicht ueberlappenden Treffer von `code`/`matchData` in `subject`,
// vorzeitig abgebrochen nach dem ersten, wenn `stopAtFirst`. Ein leerer
// Treffer (Nullbreiten-Muster) wuerde ohne die `+1`-Behandlung unten die
// Suche an derselben Position endlos wiederholen.
std::vector<MatchSpan> RunRegex(pcre2_code* code, pcre2_match_data* matchData, const std::wstring& subjectStr,
                                 bool stopAtFirst) {
    std::vector<MatchSpan> matches;
    PCRE2_SPTR subject = reinterpret_cast<PCRE2_SPTR>(subjectStr.data());
    const auto subjectLength = static_cast<PCRE2_SIZE>(subjectStr.size());
    PCRE2_SIZE startOffset = 0;
    while (startOffset <= subjectLength) {
        int rc = pcre2_match(code, subject, subjectLength, startOffset, 0, matchData, nullptr);
        if (rc < 0) {
            break;  // PCRE2_ERROR_NOMATCH or a genuine error - either way, nothing more to find.
        }
        PCRE2_SIZE* ov = pcre2_get_ovector_pointer(matchData);
        matches.push_back(MatchSpan{static_cast<std::size_t>(ov[0]), static_cast<std::size_t>(ov[1] - ov[0])});
        if (stopAtFirst) {
            break;
        }
        startOffset = ov[1] > ov[0] ? ov[1] : ov[1] + 1;
    }
    return matches;
}

std::wstring FoldUpper(const std::wstring& s) {
    std::wstring folded = s;
    if (!folded.empty()) {
        CharUpperBuffW(folded.data(), static_cast<DWORD>(folded.size()));
    }
    return folded;
}

// Komplement der (als sortiert/nicht ueberlappend vorausgesetzten) `matches`
// innerhalb von [0, lineLength) - siehe [10], Abschnitt "Fund invertieren".
// Wird nur aufgerufen, wenn `matches` bereits nicht-leer ist (siehe
// CompiledHighlightRules::FindMatches()) - bei null Rohtreffern liefert der
// Aufrufer direkt eine leere Liste zurueck, nicht das Komplement der
// leeren Menge (das waere faelschlich die gesamte Zeile, siehe [10]).
std::vector<MatchSpan> InvertMatches(const std::vector<MatchSpan>& matches, std::size_t lineLength) {
    std::vector<MatchSpan> complement;
    std::size_t cursor = 0;
    for (const MatchSpan& m : matches) {
        if (m.start > cursor) {
            complement.push_back(MatchSpan{cursor, m.start - cursor});
        }
        cursor = std::max(cursor, m.start + m.length);
    }
    if (cursor < lineLength) {
        complement.push_back(MatchSpan{cursor, lineLength - cursor});
    }
    return complement;
}

bool StylesEqual(const HighlightStyle& a, const HighlightStyle& b) {
    return a.foreground == b.foreground && a.background == b.background && a.fontFamily == b.fontFamily &&
           a.fontSize == b.fontSize && a.decoration == b.decoration;
}

}  // namespace

void ApplyOverlay(HighlightStyle& base, const HighlightStyle& overlay) {
    if (overlay.foreground) base.foreground = overlay.foreground;
    if (overlay.background) base.background = overlay.background;
    if (overlay.fontFamily) base.fontFamily = overlay.fontFamily;
    if (overlay.fontSize) base.fontSize = overlay.fontSize;
    if (overlay.decoration) base.decoration = overlay.decoration;
}

CompiledHighlightRules::CompiledHighlightRules(std::vector<HighlightRule> rulesInPriorityOrder,
                                                WordBoundaryConfig wordBoundaries)
    : wordBoundaries_(std::move(wordBoundaries)) {
    rules_.reserve(rulesInPriorityOrder.size());
    for (HighlightRule& rule : rulesInPriorityOrder) {
        CompiledRule compiled;
        if (rule.mode == SearchMode::Regex) {
            compiled.code = CompilePattern(rule.pattern, rule.caseInsensitive);
            compiled.matchData = CreateMatchData(compiled.code);
        }
        compiled.rule = std::move(rule);
        rules_.push_back(std::move(compiled));
    }

    // Die drei Wortgrenzen-Klassifikationsmuster - siehe Header-Kommentar
    // auf whitespaceClassCode_ zur Begruendung, warum PCRE2 statt CRT.
    whitespaceClassCode_ = CompilePattern(L"\\p{Z}", false);
    punctuationClassCode_ = CompilePattern(L"\\p{P}", false);
    controlClassCode_ = CompilePattern(L"\\p{Cc}", false);
    // Alle drei Muster matchen hoechstens ein Zeichen - eine gemeinsame
    // match_data (dimensioniert nach dem groessten Bedarf) reicht.
    classClassifyMatchData_ = Pcre2MatchDataPtr(pcre2_match_data_create(1, nullptr));
}

CompiledHighlightRules::~CompiledHighlightRules() = default;

bool CompiledHighlightRules::IsSeparatorChar(wchar_t ch) const {
    if (wordBoundaries_.separatorChars.find(ch) != std::wstring::npos) {
        return true;
    }
    auto matchesClass = [&](const Pcre2CodePtr& classCode) {
        if (!classCode) {
            return false;
        }
        int rc = pcre2_match(static_cast<pcre2_code*>(classCode.get()), reinterpret_cast<PCRE2_SPTR>(&ch), 1, 0, 0,
                              static_cast<pcre2_match_data*>(classClassifyMatchData_.get()), nullptr);
        return rc >= 0;
    };
    if (wordBoundaries_.includeWhitespaceClass && matchesClass(whitespaceClassCode_)) return true;
    if (wordBoundaries_.includePunctuationClass && matchesClass(punctuationClassCode_)) return true;
    if (wordBoundaries_.includeControlClass && matchesClass(controlClassCode_)) return true;
    return false;
}

std::vector<MatchSpan> CompiledHighlightRules::FindMatches(const std::wstring& line, const CompiledRule& compiled,
                                                            bool stopAtFirst) const {
    const HighlightRule& rule = compiled.rule;
    // Invertierung braucht die vollstaendige Rohtreffermenge, um das
    // Komplement korrekt zu bilden - die "nur Existenz pruefen"-Abkuerzung
    // gilt nur ohne Invertierung (siehe Header-Kommentar auf FindMatches()).
    const bool stopAtFirstRaw = stopAtFirst && !rule.invert;

    std::vector<MatchSpan> rawMatches;
    if (rule.mode == SearchMode::Regex) {
        if (!compiled.code) {
            return {};  // Kompilierfehler - Regel bleibt wirkungslos (siehe Konstruktor).
        }
        rawMatches = RunRegex(static_cast<pcre2_code*>(compiled.code.get()),
                               static_cast<pcre2_match_data*>(compiled.matchData.get()), line, stopAtFirstRaw);
    } else {
        if (rule.pattern.empty()) {
            return {};
        }
        const std::wstring haystack = rule.caseInsensitive ? FoldUpper(line) : line;
        const std::wstring needle = rule.caseInsensitive ? FoldUpper(rule.pattern) : rule.pattern;
        std::size_t pos = 0;
        while (pos <= haystack.size()) {
            const std::size_t found = haystack.find(needle, pos);
            if (found == std::wstring::npos) {
                break;
            }
            const MatchSpan span{found, needle.size()};
            bool accept = true;
            if (rule.wholeWord) {
                const bool beforeOk = span.start == 0 || IsSeparatorChar(line[span.start - 1]);
                const std::size_t endPos = span.start + span.length;
                const bool afterOk = endPos == line.size() || IsSeparatorChar(line[endPos]);
                accept = beforeOk && afterOk;
            }
            if (accept) {
                rawMatches.push_back(span);
                if (stopAtFirstRaw) {
                    break;
                }
            }
            pos = found + (needle.empty() ? 1 : needle.size());
        }
    }

    if (!rule.invert) {
        return rawMatches;
    }
    if (rawMatches.empty()) {
        return {};  // [10]: kein Vorkommen -> kein Treffer, nicht "ganze Zeile".
    }
    return InvertMatches(rawMatches, line.size());
}

std::vector<StyledSegment> CompiledHighlightRules::ComputeStyledSegments(const std::wstring& line) const {
    // Phase 1: erste (hoechstpriorisierte) G-Regel mit Treffer ermitteln -
    // [10], Abschnitt "Anzeigemodi": "nur bis zum ersten Treffer
    // beruecksichtigt werden". Sobald gefunden, zaehlen keine weiteren
    // G-Regeln mehr fuer den Zeilen-Look.
    std::optional<std::size_t> winningG;
    for (std::size_t i = 0; i < rules_.size(); ++i) {
        if (rules_[i].rule.scope != RuleScope::WholeLine) {
            continue;
        }
        if (!FindMatches(line, rules_[i], /*stopAtFirst=*/true).empty()) {
            winningG = i;
            break;
        }
    }

    // Phase 2: in-scope F-Treffer sammeln. Vor der gewinnenden G-Regel (bzw.
    // alle, falls keine gewann): immer. Ab/nach ihr: nur bei highlightAlways.
    struct Layer {
        std::size_t priorityIndex;
        MatchSpan span;
        const HighlightStyle* style;
    };
    std::vector<Layer> layers;
    for (std::size_t i = 0; i < rules_.size(); ++i) {
        const HighlightRule& rule = rules_[i].rule;
        if (rule.scope != RuleScope::Matches) {
            continue;
        }
        if (winningG && i >= *winningG && !rule.highlightAlways) {
            continue;
        }
        for (const MatchSpan& m : FindMatches(line, rules_[i], /*stopAtFirst=*/false)) {
            layers.push_back(Layer{i, m, &rule.style});
        }
    }

    if (!winningG && layers.empty()) {
        return {};  // Kein Regel-Treffer ueberhaupt -> globale Standardeinstellungen (siehe [10]).
    }

    // Phase 3: Sweep ueber alle Grenzpunkte (Zeilenanfang/-ende plus jede
    // F-Trefferspanne) - jedes so entstehende, atomare Teilintervall liegt
    // fuer jede Spanne entweder komplett innerhalb oder komplett ausserhalb
    // (nie halb ueberlappend), da die Grenzpunkte genau aus den
    // Spannengrenzen gebildet werden.
    std::vector<std::size_t> boundaries{0, line.size()};
    for (const Layer& l : layers) {
        boundaries.push_back(l.span.start);
        boundaries.push_back(l.span.start + l.span.length);
    }
    std::sort(boundaries.begin(), boundaries.end());
    boundaries.erase(std::unique(boundaries.begin(), boundaries.end()), boundaries.end());

    std::vector<StyledSegment> result;
    for (std::size_t bi = 0; bi + 1 < boundaries.size(); ++bi) {
        const std::size_t p = boundaries[bi];
        const std::size_t q = boundaries[bi + 1];

        HighlightStyle style;
        bool anyContribution = false;
        if (winningG) {
            style = rules_[*winningG].rule.style;
            anyContribution = true;
        }

        std::vector<const Layer*> covering;
        for (const Layer& l : layers) {
            if (l.span.start <= p && q <= l.span.start + l.span.length) {
                covering.push_back(&l);
            }
        }
        // Aufsteigende Prioritaet zuerst (= absteigender Listenindex), damit
        // die hoechste Prioritaet (kleinster Index) zuletzt - und damit
        // gewinnend - angewendet wird (siehe [10], Stil-Layering).
        std::sort(covering.begin(), covering.end(),
                  [](const Layer* a, const Layer* b) { return a->priorityIndex > b->priorityIndex; });
        for (const Layer* l : covering) {
            ApplyOverlay(style, *l->style);
            anyContribution = true;
        }

        if (!anyContribution) {
            continue;  // reine Standard-Region - kein Segment noetig.
        }
        if (!result.empty() && result.back().start + result.back().length == p &&
            StylesEqual(result.back().style, style)) {
            result.back().length += (q - p);
        } else {
            result.push_back(StyledSegment{p, q - p, style});
        }
    }
    return result;
}

}  // namespace avtail
