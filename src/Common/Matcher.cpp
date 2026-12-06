#include "Matcher.h"

#include <windows.h>

#define PCRE2_CODE_UNIT_WIDTH 16
#include <pcre2.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string_view>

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
// ist der in [10] spezifizierte Standard (^/$ an jedem Zeilenumbruch).
constexpr std::uint32_t kBaseCompileOptions = PCRE2_UTF | PCRE2_UCP | PCRE2_MULTILINE;

Pcre2CodePtr CompilePattern(const std::wstring& pattern, bool caseInsensitive, const wchar_t* logContext) {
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
        AVTAIL_LOG_WRN(std::wstring(logContext) + L" skipped, invalid regular expression \"" + pattern +
                       L"\": " + std::wstring(reinterpret_cast<const wchar_t*>(errorBuffer)) + L" at offset " +
                       std::to_wstring(errorOffset));
        return nullptr;
    }
    return Pcre2CodePtr(code);
}

// [21] Ansatz 3: Schwelle fuer die JIT-Kompilierung (siehe Matcher.h).
std::atomic<std::uint32_t> g_regexJitThreshold{kDefaultRegexJitThreshold};

// Ein pcre2_match mit Rueckfall: reicht der JIT-Stack (Standard 32 KiB) fuer
// eine Zeile nicht, wird sie ohne JIT erneut geprueft - mit demselben
// Ergebnis, das die Suche ohne JIT gehabt haette. Ohne JIT-Code ist
// PCRE2_NO_JIT wirkungslos und der Fehler kommt nicht vor.
int MatchRegex(pcre2_code* code, PCRE2_SPTR subject, PCRE2_SIZE length, PCRE2_SIZE startOffset,
               std::uint32_t options, pcre2_match_data* matchData) {
    int rc = pcre2_match(code, subject, length, startOffset, options, matchData, nullptr);
    if (rc == PCRE2_ERROR_JIT_STACKLIMIT) {
        rc = pcre2_match(code, subject, length, startOffset, options | PCRE2_NO_JIT, matchData, nullptr);
    }
    return rc;
}

void JitCompile(pcre2_code* code) {
    const int rc = pcre2_jit_compile(code, PCRE2_JIT_COMPLETE);
    if (rc != 0) {
        // Z.B. kein ausfuehrbarer Speicher: es bleibt beim Interpreter.
        // Einmal je Prozess protokolliert, die Ursache ist meist dieselbe.
        static std::atomic<bool> logged{false};
        if (!logged.exchange(true)) {
            PCRE2_UCHAR errorBuffer[256];
            pcre2_get_error_message(rc, errorBuffer, 256);
            AVTAIL_LOG_INF(L"Regex JIT unavailable, searching without it: " +
                           std::wstring(reinterpret_cast<const wchar_t*>(errorBuffer)));
        }
    }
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
    // PCRE2_UTF prueft bei jedem pcre2_match() die GANZE Zeile auf gueltiges
    // UTF-16 - bei vielen Treffern in einer langen Zeile quadratisch (1 MB,
    // 16.000 Treffer: Sekunden; docs/Decisions.md #30). Geprueft wird deshalb
    // nur beim ersten Aufruf; danach PCRE2_NO_UTF_CHECK, wie von PCRE2 fuer
    // wiederholtes Suchen im selben Text vorgesehen. Voraussetzung: jeder
    // weitere Startpunkt liegt auf einer Zeichengrenze (siehe unten).
    std::uint32_t matchOptions = 0;
    while (startOffset <= subjectLength) {
        int rc = MatchRegex(code, subject, subjectLength, startOffset, matchOptions, matchData);
        if (rc < 0) {
            break;  // PCRE2_ERROR_NOMATCH or a genuine error (incl. invalid UTF-16) - nothing more to find.
        }
        matchOptions = PCRE2_NO_UTF_CHECK;
        PCRE2_SIZE* ov = pcre2_get_ovector_pointer(matchData);
        matches.push_back(MatchSpan{static_cast<std::size_t>(ov[0]), static_cast<std::size_t>(ov[1] - ov[0])});
        if (stopAtFirst) {
            break;
        }
        if (ov[1] > ov[0]) {
            startOffset = ov[1];
        } else {
            // Leerer Treffer: ein ganzes Zeichen weiter - bei einem
            // Ersatzpaar beide Haelften, sonst laege der naechste Start mitten
            // im Zeichen (mit PCRE2_NO_UTF_CHECK undefiniert).
            startOffset = ov[1] + 1;
            if (startOffset < subjectLength && subject[startOffset - 1] >= 0xD800 &&
                subject[startOffset - 1] <= 0xDBFF && subject[startOffset] >= 0xDC00 && subject[startOffset] <= 0xDFFF) {
                ++startOffset;
            }
        }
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

}  // namespace

namespace {

std::uint32_t AsciiPartnerOf(std::uint32_t a) {
    if (a >= 'a' && a <= 'z') return a - 32;
    if (a >= 'A' && a <= 'Z') return a + 32;
    return a;
}

// Je Zeichen bei Bedarf berechnet und gemerkt (0 = noch offen, 1 = ja,
// 2 = nein) - der Vorfilter fragt nur die Zeichen seiner Literale ab.
struct CaselessClosureCache {
    std::mutex mutex;
    std::array<std::uint8_t, 128> text{};
    std::array<std::uint8_t, 128> regex{};
    std::vector<wchar_t> upper;  // CharUpperBuffW je BMP-Zeichen.
    std::wstring all;            // alle Zeichen ausser ASCII, als UTF-16.
};

// Text: jedes Zeichen der BMP einzeln gefaltet (ohne Ersatzhaelften); `a`
// ist abgeschlossen, wenn kein anderes Zeichen als es selbst und sein
// ASCII-Gegenstueck auf dieselbe Faltung kommt.
bool TextClosed(CaselessClosureCache& cache, std::uint32_t a) {
    if (cache.upper.empty()) {
        cache.upper.resize(0x10000);
        for (std::uint32_t u = 0; u < 0x10000; ++u) {
            wchar_t ch = static_cast<wchar_t>(u);
            if (u < 0xD800 || u > 0xDFFF) {
                CharUpperBuffW(&ch, 1);
            }
            cache.upper[u] = ch;
        }
    }
    for (std::uint32_t u = 0; u < 0x10000; ++u) {
        if (u != a && u != AsciiPartnerOf(a) && (u < 0xD800 || u > 0xDFFF) && cache.upper[u] == cache.upper[a]) {
            return false;
        }
    }
    return true;
}

// Regex: das Zeichen allein mit PCRE2_CASELESS gegen alle Zeichen
// ausserhalb von ASCII (alle Ebenen) und gegen die ASCII-Zeichen ausser ihm
// selbst und seinem Gegenstueck.
bool RegexClosed(CaselessClosureCache& cache, std::uint32_t a) {
    if (cache.all.empty()) {
        cache.all.reserve(0x220000);
        for (std::uint32_t cp = 0x80; cp <= 0x10FFFF; ++cp) {
            if (cp >= 0xD800 && cp <= 0xDFFF) {
                continue;
            }
            if (cp < 0x10000) {
                cache.all.push_back(static_cast<wchar_t>(cp));
            } else {
                const std::uint32_t value = cp - 0x10000;
                cache.all.push_back(static_cast<wchar_t>(0xD800 + (value >> 10)));
                cache.all.push_back(static_cast<wchar_t>(0xDC00 + (value & 0x3FF)));
            }
        }
    }
    wchar_t pattern[16];
    swprintf_s(pattern, L"\\x{%x}", a);
    Pcre2CodePtr code = CompilePattern(pattern, /*caseInsensitive=*/true, L"Prefilter check");
    Pcre2MatchDataPtr matchData = CreateMatchData(code);
    if (!code || !matchData) {
        return false;
    }
    auto matches = [&](const wchar_t* subject, std::size_t length) {
        return pcre2_match(static_cast<pcre2_code*>(code.get()), reinterpret_cast<PCRE2_SPTR>(subject), length, 0, 0,
                           static_cast<pcre2_match_data*>(matchData.get()), nullptr) >= 0;
    };
    for (std::uint32_t b = 0; b < 128; ++b) {
        const wchar_t ch = static_cast<wchar_t>(b);
        if (b != a && b != AsciiPartnerOf(a) && matches(&ch, 1)) {
            return false;
        }
    }
    return !matches(cache.all.data(), cache.all.size());
}

}  // namespace

bool CaseInsensitiveAsciiIsClosed(wchar_t ch, SearchMode mode) {
    const auto a = static_cast<std::uint32_t>(ch);
    if (a >= 128) {
        return false;
    }
    static CaselessClosureCache cache;
    std::lock_guard<std::mutex> lock(cache.mutex);
    std::uint8_t& state = mode == SearchMode::Regex ? cache.regex[a] : cache.text[a];
    if (state == 0) {
        state = (mode == SearchMode::Regex ? RegexClosed(cache, a) : TextClosed(cache, a)) ? 1 : 2;
    }
    return state == 1;
}

WordBoundaryClassifier::WordBoundaryClassifier(WordBoundaryConfig config) : config_(std::move(config)) {
    whitespaceClassCode_ = CompilePattern(L"\\p{Z}", false, L"Wortgrenzen-Klasse");
    punctuationClassCode_ = CompilePattern(L"\\p{P}", false, L"Wortgrenzen-Klasse");
    controlClassCode_ = CompilePattern(L"\\p{Cc}", false, L"Wortgrenzen-Klasse");
    // Alle drei Muster matchen hoechstens ein Zeichen - eine gemeinsame
    // match_data (dimensioniert nach dem groessten Bedarf) reicht.
    matchData_ = Pcre2MatchDataPtr(pcre2_match_data_create(1, nullptr));
}

WordBoundaryClassifier::~WordBoundaryClassifier() = default;

bool WordBoundaryClassifier::IsSeparatorChar(wchar_t ch) const {
    if (config_.separatorChars.find(ch) != std::wstring::npos) {
        return true;
    }
    auto matchesClass = [&](const Pcre2CodePtr& classCode) {
        if (!classCode) {
            return false;
        }
        int rc = pcre2_match(static_cast<pcre2_code*>(classCode.get()), reinterpret_cast<PCRE2_SPTR>(&ch), 1, 0, 0,
                              static_cast<pcre2_match_data*>(matchData_.get()), nullptr);
        return rc >= 0;
    };
    if (config_.includeWhitespaceClass && matchesClass(whitespaceClassCode_)) return true;
    if (config_.includePunctuationClass && matchesClass(punctuationClassCode_)) return true;
    if (config_.includeControlClass && matchesClass(controlClassCode_)) return true;
    return false;
}

std::wstring DescribeSearchPattern(const SearchPattern& pattern) {
    std::wstring text = pattern.mode == SearchMode::Regex ? L"regex \"" : L"text \"";
    text += pattern.pattern + L"\"";
    if (pattern.caseInsensitive) {
        text += L", ignore case";
    }
    if (pattern.wholeWord && pattern.mode == SearchMode::PlainText) {
        text += L", whole word";
    }
    return text;
}

CompiledMatcher::CompiledMatcher(SearchPattern pattern, const wchar_t* logContext) : pattern_(std::move(pattern)) {
    if (pattern_.mode == SearchMode::Regex) {
        code_ = CompilePattern(pattern_.pattern, pattern_.caseInsensitive, logContext);
        matchData_ = CreateMatchData(code_);
        if (code_) {
            auto* code = static_cast<pcre2_code*>(code_.get());
            std::uint32_t captureCount = 0;
            pcre2_pattern_info(code, PCRE2_INFO_CAPTURECOUNT, &captureCount);
            captureGroups_.resize(captureCount);
            for (std::uint32_t i = 0; i < captureCount; ++i) {
                captureGroups_[i].number = static_cast<int>(i + 1);
            }
            // Namenstabelle (16 Bit): je Eintrag eine Codeunit Gruppennummer,
            // dann der nullterminierte Name; nach Namen sortiert. Bei (?J)
            // kann ein Name mehrere Nummern haben - jede Nummer hat aber
            // hoechstens einen Namen.
            std::uint32_t nameCount = 0;
            std::uint32_t entrySize = 0;
            PCRE2_SPTR table = nullptr;
            pcre2_pattern_info(code, PCRE2_INFO_NAMECOUNT, &nameCount);
            pcre2_pattern_info(code, PCRE2_INFO_NAMEENTRYSIZE, &entrySize);
            pcre2_pattern_info(code, PCRE2_INFO_NAMETABLE, &table);
            for (std::uint32_t i = 0; table && i < nameCount; ++i) {
                PCRE2_SPTR entry = table + static_cast<std::size_t>(i) * entrySize;
                const std::uint32_t number = entry[0];
                if (number >= 1 && number <= captureCount) {
                    captureGroups_[number - 1].name = reinterpret_cast<const wchar_t*>(entry + 1);
                }
            }
        }
    } else {
        foldedNeedle_ = pattern_.caseInsensitive ? FoldUpper(pattern_.pattern) : pattern_.pattern;
    }
}

CompiledMatcher::~CompiledMatcher() = default;

void SetRegexJitThreshold(std::uint32_t matchCalls) {
    g_regexJitThreshold.store(matchCalls, std::memory_order_relaxed);
}

std::uint32_t RegexJitThreshold() {
    return g_regexJitThreshold.load(std::memory_order_relaxed);
}

void CompiledMatcher::CountRegexCall() const {
    if (jitAttempted_ || !code_) {
        return;
    }
    const std::uint32_t threshold = RegexJitThreshold();
    if (threshold == kRegexJitNever) {
        return;
    }
    if (regexCalls_ < threshold) {
        ++regexCalls_;
        return;
    }
    jitAttempted_ = true;
    JitCompile(static_cast<pcre2_code*>(code_.get()));
}

bool CompiledMatcher::IsJitCompiled() const {
    if (!code_) {
        return false;
    }
    std::size_t jitSize = 0;
    return pcre2_pattern_info(static_cast<pcre2_code*>(code_.get()), PCRE2_INFO_JITSIZE, &jitSize) == 0 &&
           jitSize > 0;
}

std::optional<std::wstring> ValidateRegex(const std::wstring& pattern, bool caseInsensitive,
                                          std::size_t* errorOffset) {
    std::uint32_t options = kBaseCompileOptions;
    if (caseInsensitive) {
        options |= PCRE2_CASELESS;
    }
    int errorCode = 0;
    PCRE2_SIZE offset = 0;
    pcre2_code* code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern.c_str()), pattern.size(), options,
                                     &errorCode, &offset, nullptr);
    if (code) {
        pcre2_code_free(code);
        return std::nullopt;
    }
    PCRE2_UCHAR buffer[256];
    pcre2_get_error_message(errorCode, buffer, 256);
    if (errorOffset) {
        *errorOffset = static_cast<std::size_t>(offset);
    }
    return std::wstring(reinterpret_cast<const wchar_t*>(buffer)) + L" (at position " +
           std::to_wstring(static_cast<std::size_t>(offset) + 1) + L")";
}

bool CompiledMatcher::IsValid() const {
    return pattern_.mode == SearchMode::Regex ? code_ != nullptr : !pattern_.pattern.empty();
}

std::vector<std::optional<MatchSpan>> CompiledMatcher::FirstMatchGroups(const std::wstring& line) const {
    std::vector<std::optional<MatchSpan>> groups;
    if (pattern_.mode != SearchMode::Regex || !code_) {
        return groups;
    }
    CountRegexCall();
    auto* matchData = static_cast<pcre2_match_data*>(matchData_.get());
    const int rc = MatchRegex(static_cast<pcre2_code*>(code_.get()), reinterpret_cast<PCRE2_SPTR>(line.data()),
                              static_cast<PCRE2_SIZE>(line.size()), 0, 0, matchData);
    if (rc < 0) {
        return groups;
    }
    // rc == 0 hiesse: ovector zu klein - kann mit match_data_create_from_
    // pattern nicht vorkommen. Gruppen oberhalb von rc-1 waren nicht beteiligt.
    const PCRE2_SIZE* ov = pcre2_get_ovector_pointer(matchData);
    const std::size_t pairs = captureGroups_.size() + 1;
    const std::size_t valid = rc > 0 ? std::min<std::size_t>(static_cast<std::size_t>(rc), pairs) : 1;
    groups.resize(pairs);
    for (std::size_t i = 0; i < valid; ++i) {
        if (ov[2 * i] != PCRE2_UNSET && ov[2 * i + 1] >= ov[2 * i]) {
            groups[i] = MatchSpan{static_cast<std::size_t>(ov[2 * i]),
                                  static_cast<std::size_t>(ov[2 * i + 1] - ov[2 * i])};
        }
    }
    return groups;
}

std::vector<MatchSpan> CompiledMatcher::FindMatches(const std::wstring& line, bool stopAtFirst,
                                                     const WordBoundaryClassifier& boundaries) const {
    if (pattern_.mode == SearchMode::Regex) {
        if (!code_) {
            return {};  // Kompilierfehler - Muster bleibt wirkungslos (siehe Konstruktor).
        }
        CountRegexCall();
        return RunRegex(static_cast<pcre2_code*>(code_.get()), static_cast<pcre2_match_data*>(matchData_.get()),
                        line, stopAtFirst);
    }

    std::vector<MatchSpan> matches;
    if (foldedNeedle_.empty()) {
        return matches;
    }
    const std::wstring haystack = pattern_.caseInsensitive ? FoldUpper(line) : line;
    std::size_t pos = 0;
    while (pos <= haystack.size()) {
        const std::size_t found = haystack.find(foldedNeedle_, pos);
        if (found == std::wstring::npos) {
            break;
        }
        const MatchSpan span{found, foldedNeedle_.size()};
        bool accept = true;
        if (pattern_.wholeWord) {
            const bool beforeOk = span.start == 0 || boundaries.IsSeparatorChar(line[span.start - 1]);
            const std::size_t endPos = span.start + span.length;
            const bool afterOk = endPos == line.size() || boundaries.IsSeparatorChar(line[endPos]);
            accept = beforeOk && afterOk;
        }
        if (accept) {
            matches.push_back(span);
            if (stopAtFirst) {
                break;
            }
        }
        pos = found + foldedNeedle_.size();
    }
    return matches;
}

bool CompiledMatcher::HasMatch(const wchar_t* text, std::size_t length,
                               const WordBoundaryClassifier& boundaries) const {
    if (pattern_.mode == SearchMode::Regex) {
        if (!code_) {
            return false;  // Kompilierfehler - Muster bleibt wirkungslos (siehe Konstruktor).
        }
        // Wie der erste Aufruf in RunRegex(): ab 0, mit UTF-Pruefung.
        CountRegexCall();
        const int rc = MatchRegex(static_cast<pcre2_code*>(code_.get()), reinterpret_cast<PCRE2_SPTR>(text),
                                  static_cast<PCRE2_SIZE>(length), 0, 0,
                                  static_cast<pcre2_match_data*>(matchData_.get()));
        return rc >= 0;
    }

    if (foldedNeedle_.empty()) {
        return false;
    }
    std::wstring_view haystack(text, length);
    if (pattern_.caseInsensitive) {
        // Dieselbe Faltung wie FoldUpper(), nur ohne neuen String je Zeile.
        foldBuffer_.assign(text, length);
        if (!foldBuffer_.empty()) {
            CharUpperBuffW(foldBuffer_.data(), static_cast<DWORD>(foldBuffer_.size()));
        }
        haystack = foldBuffer_;
    }
    const std::wstring_view needle(foldedNeedle_);
    // Dieselbe Folge von Fundstellen wie FindMatches() (nicht ueberlappend) -
    // bei "ganzes Wort" entscheidet sie, welche Stellen geprueft werden.
    std::size_t pos = 0;
    while (pos <= haystack.size()) {
        const std::size_t found = haystack.find(needle, pos);
        if (found == std::wstring_view::npos) {
            return false;
        }
        if (!pattern_.wholeWord) {
            return true;
        }
        const bool beforeOk = found == 0 || boundaries.IsSeparatorChar(text[found - 1]);
        const std::size_t endPos = found + needle.size();
        const bool afterOk = endPos == length || boundaries.IsSeparatorChar(text[endPos]);
        if (beforeOk && afterOk) {
            return true;
        }
        pos = found + needle.size();
    }
    return false;
}

}  // namespace avtail
