#include "BytePrefilter.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstring>

#include "FilterResultStore.h"

namespace avtail {

namespace {

constexpr std::size_t kNone = static_cast<std::size_t>(-1);

bool IsAsciiAlnum(wchar_t ch) {
    return (ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z');
}

wchar_t AsciiPartner(wchar_t ch) {
    if (ch >= L'a' && ch <= L'z') return static_cast<wchar_t>(ch - 32);
    if (ch >= L'A' && ch <= L'Z') return static_cast<wchar_t>(ch + 32);
    return ch;
}

unsigned char AsciiLower(unsigned char ch) {
    return (ch >= 'A' && ch <= 'Z') ? static_cast<unsigned char>(ch + 32) : ch;
}

// --- Regex: Pflicht-Literale der obersten Verkettung ---

// Hinter einer Zeichenklasse ab `i` ('['), kNone wenn sie nicht endet.
std::size_t SkipClass(const std::wstring& p, std::size_t i) {
    std::size_t j = i + 1;
    if (j < p.size() && p[j] == L'^') {
        ++j;
    }
    if (j < p.size() && p[j] == L']') {
        ++j;  // ein "]" gleich am Anfang ist ein Zeichen der Klasse.
    }
    while (j < p.size()) {
        if (p[j] == L'\\') {
            j += 2;
            continue;
        }
        if (p[j] == L'[' && j + 1 < p.size() && p[j + 1] == L':') {
            const std::size_t close = p.find(L":]", j + 2);
            if (close == std::wstring::npos) {
                return kNone;
            }
            j = close + 2;
            continue;
        }
        if (p[j] == L']') {
            return j + 1;
        }
        ++j;
    }
    return kNone;
}

// Hinter der Gruppe ab `i` ('('), kNone wenn sie nicht endet.
std::size_t SkipGroup(const std::wstring& p, std::size_t i) {
    std::size_t depth = 0;
    std::size_t j = i;
    while (j < p.size()) {
        const wchar_t ch = p[j];
        if (ch == L'\\') {
            j += 2;
            continue;
        }
        if (ch == L'[') {
            j = SkipClass(p, j);
            if (j == kNone) {
                return kNone;
            }
            continue;
        }
        if (ch == L'(') {
            ++depth;
        } else if (ch == L')') {
            if (--depth == 0) {
                return j + 1;
            }
        }
        ++j;
    }
    return kNone;
}

// Alle Folgen von Zeichen, die jeder Treffer an einem Stueck enthalten muss
// - leer, wenn das Muster dafuer zu komplex ist. Konservativ: alles, was
// nicht sicher ein Pflichtzeichen ist, beendet eine Folge oder fuehrt zum
// Abbruch (Alternative auf oberster Ebene, Inline-Optionen, \Q...\E,
// Kommentare, Verben, unbekannte Escapes).
std::vector<std::wstring> RequiredRegexRuns(const std::wstring& p) {
    if (p.find(L"\\Q") != std::wstring::npos || p.find(L"(?#") != std::wstring::npos ||
        p.find(L"(*") != std::wstring::npos) {
        return {};
    }
    std::vector<std::wstring> runs;
    std::wstring run;
    bool previousWasLiteral = false;  // das letzte Atom war das letzte Zeichen von `run`.
    auto endRun = [&] {
        if (!run.empty()) {
            runs.push_back(run);
        }
        run.clear();
        previousWasLiteral = false;
    };
    auto dropLast = [&] {
        // Ein Quantor mit Minimum 0 (bzw. unklar) macht das Zeichen davor optional.
        if (previousWasLiteral && !run.empty()) {
            run.pop_back();
        }
    };
    std::size_t i = 0;
    while (i < p.size()) {
        const wchar_t ch = p[i];
        switch (ch) {
            case L'\\': {
                if (i + 1 >= p.size()) {
                    return {};
                }
                const wchar_t escaped = p[i + 1];
                if (escaped < 0x80 && !IsAsciiAlnum(escaped)) {
                    run.push_back(escaped);  // maskiertes Sonderzeichen: das Zeichen selbst.
                    previousWasLiteral = true;
                } else if (std::wstring_view(L"dDwWsSbBAzZGhHvVRX").find(escaped) != std::wstring_view::npos) {
                    endRun();  // Klasse bzw. Anker ohne Argument.
                } else {
                    return {};
                }
                i += 2;
                break;
            }
            case L'|':
                return {};
            case L'.':
            case L'^':
            case L'$':
                endRun();
                ++i;
                break;
            case L'?':
            case L'*':
                dropLast();
                endRun();
                ++i;
                break;
            case L'+':
                endRun();  // das Zeichen davor kommt mindestens einmal vor.
                ++i;
                break;
            case L'{': {
                // Quantor (oder ein einzelnes "{") - das Zeichen davor nicht
                // mehr zaehlen, alles bis "}" uebergehen.
                dropLast();
                endRun();
                const std::size_t close = p.find(L'}', i);
                i = close == std::wstring::npos ? p.size() : close + 1;
                break;
            }
            case L'[': {
                endRun();
                i = SkipClass(p, i);
                if (i == kNone) {
                    return {};
                }
                break;
            }
            case L'(': {
                endRun();
                if (i + 1 < p.size() && p[i + 1] == L'?') {
                    // Gruppen ohne Wirkung auf den Rest des Musters; "(?i)"
                    // und Verwandte aendern die Optionen danach - kein Literal.
                    const wchar_t kind = i + 2 < p.size() ? p[i + 2] : L'\0';
                    if (std::wstring_view(L":=!<P'|>").find(kind) == std::wstring_view::npos) {
                        return {};
                    }
                }
                i = SkipGroup(p, i);
                if (i == kNone) {
                    return {};
                }
                break;
            }
            default:
                run.push_back(ch);
                previousWasLiteral = true;
                ++i;
                break;
        }
    }
    endRun();
    return runs;
}

// --- Kodieren des Literals ---

// Ein-Byte-Codepage: welches Zeichen ergibt jedes Byte (wie DecodeAnsi()).
bool SingleByteTable(unsigned int codePage, std::array<wchar_t, 256>& table) {
    const UINT cp = codePage == 0 ? CP_ACP : static_cast<UINT>(codePage);
    CPINFO info{};
    if (!GetCPInfo(cp, &info) || info.MaxCharSize != 1) {
        return false;
    }
    char bytes[256];
    for (int i = 0; i < 256; ++i) {
        bytes[i] = static_cast<char>(i);
    }
    wchar_t wide[512];
    if (MultiByteToWideChar(cp, 0, bytes, 256, wide, 512) != 256) {
        return false;
    }
    std::copy(wide, wide + 256, table.begin());
    return true;
}

std::optional<std::string> EncodeLiteral(const std::wstring& text, bool caseInsensitive, SearchMode mode,
                                         const DecoderConfig& config) {
    if (text.empty()) {
        return std::nullopt;
    }
    if (caseInsensitive) {
        for (const wchar_t ch : text) {
            if (!CaseInsensitiveAsciiIsClosed(ch, mode)) {
                return std::nullopt;
            }
        }
    }
    std::string bytes;
    if (config.encoding == Encoding::Utf8) {
        // Der eigene UTF-8-Dekodierer liefert ein Zeichen ausser U+FFFD nur
        // aus seiner kanonischen Folge; U+FFFD entsteht auch aus Ungueltigem.
        for (const wchar_t ch : text) {
            const auto u = static_cast<std::uint32_t>(ch);
            if (u == 0xFFFD || (u >= 0xD800 && u <= 0xDFFF)) {
                return std::nullopt;
            }
            if (u < 0x80) {
                bytes.push_back(static_cast<char>(u));
            } else if (u < 0x800) {
                bytes.push_back(static_cast<char>(0xC0 | (u >> 6)));
                bytes.push_back(static_cast<char>(0x80 | (u & 0x3F)));
            } else {
                bytes.push_back(static_cast<char>(0xE0 | (u >> 12)));
                bytes.push_back(static_cast<char>(0x80 | ((u >> 6) & 0x3F)));
                bytes.push_back(static_cast<char>(0x80 | (u & 0x3F)));
            }
        }
        return bytes;
    }
    if (config.encoding == Encoding::Ansi) {
        // Nur ASCII-Zeichen, die in der Codepage genau aus ihrem eigenen
        // Byte entstehen (bei Ignore case: aus ihrem oder dem des Gegenstuecks).
        std::array<wchar_t, 256> table{};
        if (!SingleByteTable(config.ansiCodePage, table)) {
            return std::nullopt;
        }
        for (const wchar_t ch : text) {
            if (static_cast<std::uint32_t>(ch) >= 0x80 || table[ch] != ch) {
                return std::nullopt;
            }
            const wchar_t partner = caseInsensitive ? AsciiPartner(ch) : ch;
            for (std::size_t b = 0; b < 256; ++b) {
                const bool decodesToIt = table[b] == ch || table[b] == partner;
                const bool isItsByte = b == ch || b == static_cast<std::size_t>(partner);
                if (decodesToIt && !isItsByte) {
                    return std::nullopt;
                }
            }
            bytes.push_back(static_cast<char>(ch));
        }
        return bytes;
    }
    return std::nullopt;
}

}  // namespace

std::optional<std::wstring> RequiredRegexLiteral(const std::wstring& pattern) {
    const std::vector<std::wstring> runs = RequiredRegexRuns(pattern);
    const auto longest = std::max_element(runs.begin(), runs.end(), [](const std::wstring& a, const std::wstring& b) {
        return a.size() < b.size();
    });
    if (longest == runs.end()) {
        return std::nullopt;
    }
    return *longest;
}

std::optional<PrefilterLiteral> FindPrefilterLiteral(const SearchPattern& pattern, const DecoderConfig& config) {
    std::vector<std::wstring> candidates;
    if (pattern.mode == SearchMode::PlainText) {
        candidates.push_back(pattern.pattern);
    } else {
        candidates = RequiredRegexRuns(pattern.pattern);
        // Laengere zuerst - je laenger, desto seltener.
        std::stable_sort(candidates.begin(), candidates.end(),
                         [](const std::wstring& a, const std::wstring& b) { return a.size() > b.size(); });
    }
    for (const std::wstring& text : candidates) {
        if (std::optional<std::string> bytes = EncodeLiteral(text, pattern.caseInsensitive, pattern.mode, config)) {
            return PrefilterLiteral{std::move(*bytes), pattern.caseInsensitive};
        }
    }
    return std::nullopt;
}

std::unique_ptr<BytePrefilter> BytePrefilter::Create(const std::vector<FilterExpression>& filters,
                                                     const DecoderConfig& config) {
    if (filters.empty() || (config.encoding != Encoding::Utf8 && config.encoding != Encoding::Ansi)) {
        return nullptr;
    }
    auto prefilter = std::unique_ptr<BytePrefilter>(new BytePrefilter());
    const std::size_t count = std::min<std::size_t>(filters.size(), kMaxFilterExpressions);
    for (std::size_t i = 0; i < count; ++i) {
        const FilterExpression& filter = filters[i];
        // Ein Ausdruck, der nie trifft (ungueltig bzw. leer), bleibt beim
        // bisherigen Weg - selten, und invertiert traefe er jede Zeile.
        if (filter.pattern.mode == SearchMode::Regex
                ? ValidateRegex(filter.pattern.pattern, filter.pattern.caseInsensitive).has_value()
                : filter.pattern.pattern.empty()) {
            return nullptr;
        }
        const std::optional<PrefilterLiteral> literal = FindPrefilterLiteral(filter.pattern, config);
        if (!literal) {
            return nullptr;
        }
        if (filter.invert && prefilter->nonCandidateResult_ < 0) {
            prefilter->nonCandidateResult_ = static_cast<int>(i);
        }
        Literal entry;
        entry.asciiCaseInsensitive = literal->asciiCaseInsensitive;
        entry.folded = literal->bytes;
        if (entry.asciiCaseInsensitive) {
            for (char& ch : entry.folded) {
                ch = static_cast<char>(AsciiLower(static_cast<unsigned char>(ch)));
            }
        }
        // Horspool: Sprungweite je (gefaltetem) Byte.
        const std::size_t m = entry.folded.size();
        std::fill(std::begin(entry.shift), std::end(entry.shift), m);
        for (std::size_t k = 0; k + 1 < m; ++k) {
            entry.shift[static_cast<unsigned char>(entry.folded[k])] = m - 1 - k;
        }
        prefilter->literals_.push_back(std::move(entry));
    }
    return prefilter;
}

void BytePrefilter::SetBlock(const std::byte* data, std::size_t length) {
    data_ = reinterpret_cast<const unsigned char*>(data);
    length_ = length;
    for (Literal& literal : literals_) {
        literal.nextValid = false;
    }
}

std::size_t BytePrefilter::Find(const Literal& literal, std::size_t from) const {
    const std::size_t m = literal.folded.size();
    const auto* pattern = reinterpret_cast<const unsigned char*>(literal.folded.data());
    if (from > length_ || length_ - from < m) {
        return kNone;
    }
    auto restEqual = [&](std::size_t at, std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            const unsigned char c = literal.asciiCaseInsensitive ? AsciiLower(data_[at + k]) : data_[at + k];
            if (c != pattern[k]) {
                return false;
            }
        }
        return true;
    };
    if (m < 3) {
        // Kurz: das erste Byte per memchr (bei Ignore case beide Formen).
        const unsigned char first = pattern[0];
        const unsigned char other = literal.asciiCaseInsensitive ? static_cast<unsigned char>(AsciiPartner(first)) : first;
        const std::size_t last = length_ - m;  // letzte moegliche Startposition.
        std::size_t i = from;
        while (i <= last) {
            const void* a = std::memchr(data_ + i, first, last - i + 1);
            const void* b = other != first ? std::memchr(data_ + i, other, last - i + 1) : nullptr;
            const unsigned char* hit = static_cast<const unsigned char*>(a);
            if (b && (!hit || b < static_cast<const void*>(hit))) {
                hit = static_cast<const unsigned char*>(b);
            }
            if (!hit) {
                return kNone;
            }
            const std::size_t at = static_cast<std::size_t>(hit - data_);
            if (restEqual(at, 1, m)) {
                return at;
            }
            i = at + 1;
        }
        return kNone;
    }
    const unsigned char lastByte = pattern[m - 1];
    std::size_t i = from;
    while (i + m <= length_) {
        unsigned char c = data_[i + m - 1];
        if (literal.asciiCaseInsensitive) {
            c = AsciiLower(c);
        }
        if (c == lastByte && restEqual(i, 0, m - 1)) {
            return i;
        }
        i += literal.shift[c];
    }
    return kNone;
}

bool BytePrefilter::LineHasCandidate(std::size_t lineStart, std::size_t lineEnd) {
    for (Literal& literal : literals_) {
        if (!literal.nextValid || (literal.next != kNone && literal.next < lineStart)) {
            literal.next = Find(literal, lineStart);
            literal.nextValid = true;
        }
        // Die erste Fundstelle ab dem Zeilenanfang - reicht sie ueber das
        // Zeilenende hinaus, tut das jede spaetere in dieser Zeile auch.
        if (literal.next != kNone && literal.next + literal.folded.size() <= lineEnd) {
            return true;
        }
    }
    return false;
}

std::wstring BytePrefilter::Describe() const {
    std::wstring text;
    for (const Literal& literal : literals_) {
        if (!text.empty()) {
            text += L", ";
        }
        text += L"'";
        for (const char ch : literal.folded) {
            const auto byte = static_cast<unsigned char>(ch);
            if (byte >= 0x20 && byte < 0x7F) {
                text.push_back(static_cast<wchar_t>(byte));
            } else {
                wchar_t hex[8];
                swprintf_s(hex, L"\\x%02X", byte);
                text += hex;
            }
        }
        text += literal.asciiCaseInsensitive ? L"' (ic)" : L"'";
    }
    return text;
}

}  // namespace avtail
