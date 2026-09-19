#include "Pattern.h"

#include <cwctype>
#include <utility>

#include "Encoding.h"
#include "TimeFormat.h"
#include "WordPool.h"

namespace tdg {

namespace {

constexpr const char* kShortLevelNames[6] = {"ERR", "WRN", "INF", "DBG", "TRC", "VBS"};
constexpr const char* kLongLevelNames[6] = {"ERROR", "WARN", "INFO", "DEBUG", "TRACE", "VERBOSE"};

bool IsAllDigits(const std::wstring& s) {
    if (s.empty()) {
        return false;
    }
    for (wchar_t c : s) {
        if (!iswdigit(c)) {
            return false;
        }
    }
    return true;
}

unsigned long ParseUInt(const std::wstring& s, const char* what) {
    if (!IsAllDigits(s)) {
        throw PatternError(std::string("invalid ") + what + ": expected a non-negative integer");
    }
    return std::wcstoul(s.c_str(), nullptr, 10);
}

long long ParseSignedInt(const std::wstring& s, const char* what) {
    const bool negative = !s.empty() && s[0] == L'-';
    if (!IsAllDigits(negative ? s.substr(1) : s)) {
        throw PatternError(std::string("invalid ") + what + ": expected an integer");
    }
    return std::wcstoll(s.c_str(), nullptr, 10);
}

NumberFormat ParseNumberFormat(const std::wstring& spec) {
    NumberFormat fmt;
    if (spec.empty()) {
        return fmt;
    }
    size_t idx = 0;
    if (spec[0] == L'-') {
        fmt.rightAlign = true;
        idx = 1;
        if (idx < spec.size() && spec[idx] == L'0') {
            fmt.zeroPad = true;
            ++idx;
        }
    }
    if (idx >= spec.size()) {
        throw PatternError("invalid number format: missing width");
    }
    fmt.width = static_cast<int>(ParseUInt(spec.substr(idx), "number format width"));
    fmt.hasSpec = true;
    return fmt;
}

TextFormat ParseTextFormat(const std::wstring& spec) {
    TextFormat fmt;
    if (spec.empty()) {
        return fmt; // default 20-200
    }
    const size_t dash = spec.find(L'-');
    if (dash == std::wstring::npos) {
        const size_t n = ParseUInt(spec, "text length");
        fmt.minLen = fmt.maxLen = n;
    } else {
        const std::wstring left = spec.substr(0, dash);
        const std::wstring right = spec.substr(dash + 1);
        const size_t lo = left.empty() ? 0 : ParseUInt(left, "text length");
        const size_t hi = right.empty() ? lo : ParseUInt(right, "text length");
        fmt.minLen = lo;
        fmt.maxLen = hi;
    }
    if (fmt.maxLen < fmt.minLen) {
        std::swap(fmt.minLen, fmt.maxLen);
    }
    return fmt;
}

ThreadFormat ParseThreadFormat(const std::wstring& spec) {
    ThreadFormat fmt;
    if (spec.empty()) {
        return fmt; // poolSize=1, default number format
    }
    const size_t colon = spec.find(L':');
    if (colon == std::wstring::npos) {
        // A bare number in {thread:n} is the pool size m, not a field width -
        // matching the intent of the documented default pattern's {thread:5}.
        fmt.poolSize = static_cast<int>(ParseUInt(spec, "thread pool size"));
        fmt.numberFormat = NumberFormat{};
    } else {
        const std::wstring poolPart = spec.substr(0, colon);
        const std::wstring widthPart = spec.substr(colon + 1);
        fmt.poolSize = poolPart.empty() ? 1 : static_cast<int>(ParseUInt(poolPart, "thread pool size"));
        fmt.numberFormat = ParseNumberFormat(widthPart);
    }
    if (fmt.poolSize < 1) {
        throw PatternError("invalid thread pool size: must be at least 1");
    }
    return fmt;
}

LevelWeights ParseLevelWeights(const std::wstring& spec) {
    LevelWeights weights;
    if (spec.empty()) {
        return weights;
    }
    size_t start = 0;
    while (start <= spec.size()) {
        const size_t comma = spec.find(L',', start);
        const std::wstring token = (comma == std::wstring::npos) ? spec.substr(start) : spec.substr(start, comma - start);
        if (token.empty()) {
            throw PatternError("invalid level weights: empty entry");
        }
        int index = -1;
        switch (token[0]) {
        case L'E': index = 0; break;
        case L'W': index = 1; break;
        case L'I': index = 2; break;
        case L'D': index = 3; break;
        case L'T': index = 4; break;
        case L'V': index = 5; break;
        default:
            throw PatternError("invalid level weights: unknown level letter (expected E, W, I, D, T or V)");
        }
        weights.weights[index] = static_cast<int>(ParseUInt(token.substr(1), "level weight"));
        if (comma == std::wstring::npos) {
            break;
        }
        start = comma + 1;
    }
    return weights;
}

Segment CompileVariable(const std::wstring& body) {
    Segment seg;
    seg.isLiteral = false;

    std::wstring identifier;
    std::wstring format;
    bool hasColon = false;
    const size_t colon = body.find(L':');
    if (colon == std::wstring::npos) {
        identifier = body;
    } else {
        identifier = body.substr(0, colon);
        format = body.substr(colon + 1);
        hasColon = true;
    }

    if (identifier == L"line") {
        seg.kind = VariableKind::Line;
        // format is "[[-[0]]n][,m]" - the ",m" start-value override must keep
        // its leading comma even with n omitted, so it can't be confused with
        // n itself; split it off before parsing the width part as before.
        const size_t comma = format.find(L',');
        const std::wstring widthPart = (comma == std::wstring::npos) ? format : format.substr(0, comma);
        seg.numberFormat = ParseNumberFormat(widthPart);
        if (comma != std::wstring::npos) {
            seg.lineHasStartOverride = true;
            seg.lineStartValue = ParseSignedInt(format.substr(comma + 1), "line start value");
        }
    } else if (identifier == L"date") {
        seg.kind = VariableKind::Date;
        seg.dateTimeFormat = hasColon ? format : L"yyyy-MM-dd";
    } else if (identifier == L"udate") {
        seg.kind = VariableKind::UDate;
        seg.dateTimeFormat = hasColon ? format : L"yyyy-MM-dd";
    } else if (identifier == L"time") {
        seg.kind = VariableKind::Time;
        seg.dateTimeFormat = hasColon ? format : L"HH:mm:ss.fff";
    } else if (identifier == L"utime") {
        seg.kind = VariableKind::UTime;
        seg.dateTimeFormat = hasColon ? format : L"HH:mm:ss.fff";
    } else if (identifier == L"timestamp") {
        seg.kind = VariableKind::Timestamp;
        seg.dateTimeFormat = hasColon ? format : L"yyyy-MM-dd HH:mm:ss.fff";
    } else if (identifier == L"utimestamp") {
        seg.kind = VariableKind::UTimestamp;
        seg.dateTimeFormat = hasColon ? format : L"yyyy-MM-dd HH:mm:ss.fff";
    } else if (identifier == L"thread") {
        seg.kind = VariableKind::Thread;
        seg.threadFormat = ParseThreadFormat(format);
    } else if (identifier == L"level") {
        seg.kind = VariableKind::Level;
        seg.levelWeights = hasColon ? ParseLevelWeights(format) : LevelWeights{};
    } else if (identifier == L"llevel") {
        seg.kind = VariableKind::LLevel;
        seg.levelWeights = hasColon ? ParseLevelWeights(format) : LevelWeights{};
    } else if (identifier == L"text") {
        seg.kind = VariableKind::Text;
        seg.textFormat = ParseTextFormat(format);
    } else {
        throw PatternError("unknown pattern variable '" + WideToAnsi(identifier) + "'");
    }

    return seg;
}

int PickLevelIndex(const LevelWeights& weights, std::mt19937_64& rng) {
    int total = 0;
    for (int w : weights.weights) {
        total += w;
    }
    if (total <= 0) {
        return 5; // all weights zero: fall back to VBS/VERBOSE
    }
    std::uniform_int_distribution<int> dist(0, total - 1);
    int r = dist(rng);
    for (int i = 0; i < 6; ++i) {
        if (r < weights.weights[i]) {
            return i;
        }
        r -= weights.weights[i];
    }
    return 5;
}

// `value` is signed so a negative {line} number renders with a leading '-',
// counted as one of the "digits" toward the minimum width, as specified.
std::string FormatNumber(long long value, const NumberFormat& fmt) {
    const bool negative = value < 0;
    const std::string sign = negative ? "-" : "";
    const std::string absDigits = negative ? std::to_string(-value) : std::to_string(value);
    const std::string digits = sign + absDigits;

    if (!fmt.hasSpec || static_cast<int>(digits.size()) >= fmt.width) {
        return digits;
    }
    const int padCount = fmt.width - static_cast<int>(digits.size());
    if (fmt.zeroPad) {
        // Zeros go between the sign and the digits (e.g. -0003), not before
        // the sign, matching printf's "%05d" convention.
        return sign + std::string(static_cast<size_t>(padCount), '0') + absDigits;
    }
    const std::string pad(static_cast<size_t>(padCount), ' ');
    return fmt.rightAlign ? (pad + digits) : (digits + pad);
}

} // namespace

CompiledPattern CompilePattern(const std::wstring& pattern) {
    CompiledPattern result;
    std::wstring literalBuffer;

    auto flushLiteral = [&]() {
        if (!literalBuffer.empty()) {
            Segment seg;
            seg.isLiteral = true;
            seg.literalText = WideToAnsi(literalBuffer);
            result.segments.push_back(std::move(seg));
            literalBuffer.clear();
        }
    };

    size_t i = 0;
    const size_t n = pattern.size();
    while (i < n) {
        const wchar_t c = pattern[i];
        if (c == L'{') {
            if (i + 1 < n && pattern[i + 1] == L'{') {
                literalBuffer += L'{';
                i += 2;
                continue;
            }
            const size_t close = pattern.find(L'}', i + 1);
            if (close == std::wstring::npos) {
                throw PatternError("unbalanced '{' in pattern");
            }
            const std::wstring body = pattern.substr(i + 1, close - i - 1);
            flushLiteral();
            result.segments.push_back(CompileVariable(body));
            i = close + 1;
            continue;
        }
        if (c == L'}') {
            if (i + 1 < n && pattern[i + 1] == L'}') {
                literalBuffer += L'}';
                i += 2;
                continue;
            }
            throw PatternError("unescaped '}' in pattern (use '}}' for a literal '}')");
        }
        literalBuffer += c;
        i += 1;
    }
    flushLiteral();

    for (size_t idx = 0; idx < result.segments.size(); ++idx) {
        const Segment& seg = result.segments[idx];
        if (seg.isLiteral) {
            continue;
        }
        if (seg.kind == VariableKind::Text) {
            result.hasTextSegment = true;
            result.lastTextSegmentIndex = idx;
        } else if (seg.kind == VariableKind::Line && seg.lineHasStartOverride && !result.hasLineStartOverride) {
            // If several {line} occurrences give conflicting ",m" values, the
            // first one found wins - patterns are expected to have just one.
            result.hasLineStartOverride = true;
            result.lineStartOverride = seg.lineStartValue;
        }
    }
    return result;
}

void InitializeThreadPools(CompiledPattern& pattern, std::mt19937_64& rng) {
    for (Segment& seg : pattern.segments) {
        if (seg.isLiteral || seg.kind != VariableKind::Thread) {
            continue;
        }
        const int m = seg.threadFormat.poolSize;
        const int roundedMax = ((m + 99) / 100) * 100;
        std::uniform_int_distribution<int> dist(1, roundedMax);
        seg.threadPool.resize(static_cast<size_t>(m));
        for (int k = 0; k < m; ++k) {
            seg.threadPool[static_cast<size_t>(k)] = dist(rng);
        }
    }
}

RenderedLine RenderLineSkeleton(const CompiledPattern& pattern, GenerationState& state) {
    RenderedLine line;
    line.pieces.reserve(pattern.segments.size());

    for (const Segment& seg : pattern.segments) {
        if (seg.isLiteral) {
            line.pieces.push_back(seg.literalText);
            continue;
        }
        switch (seg.kind) {
        case VariableKind::Line:
            line.pieces.push_back(FormatNumber(state.lineNumber, seg.numberFormat));
            break;
        case VariableKind::Date:
        case VariableKind::Time:
        case VariableKind::Timestamp:
            line.pieces.push_back(WideToAnsi(FormatDateTime(CurrentLocalTime(), seg.dateTimeFormat)));
            break;
        case VariableKind::UDate:
        case VariableKind::UTime:
        case VariableKind::UTimestamp:
            line.pieces.push_back(WideToAnsi(FormatDateTime(CurrentUtcTime(), seg.dateTimeFormat)));
            break;
        case VariableKind::Thread: {
            std::uniform_int_distribution<size_t> pick(0, seg.threadPool.size() - 1);
            const int value = seg.threadPool[pick(state.rng)];
            line.pieces.push_back(FormatNumber(static_cast<long long>(value), seg.threadFormat.numberFormat));
            break;
        }
        case VariableKind::Level:
            line.pieces.push_back(kShortLevelNames[PickLevelIndex(seg.levelWeights, state.rng)]);
            break;
        case VariableKind::LLevel:
            line.pieces.push_back(kLongLevelNames[PickLevelIndex(seg.levelWeights, state.rng)]);
            break;
        case VariableKind::Text:
            line.textPieceIndices.push_back(line.pieces.size());
            line.pieces.emplace_back(); // filled later by FillTextPlaceholders
            break;
        }
    }

    ++state.lineNumber;
    return line;
}

void FillTextPlaceholders(const CompiledPattern& pattern, RenderedLine& line, std::mt19937_64& rng,
                           long long forcedLastTextLen) {
    std::vector<const Segment*> textSegments;
    size_t lastTextOrdinal = 0;
    for (size_t idx = 0; idx < pattern.segments.size(); ++idx) {
        const Segment& seg = pattern.segments[idx];
        if (seg.isLiteral || seg.kind != VariableKind::Text) {
            continue;
        }
        if (pattern.hasTextSegment && idx == pattern.lastTextSegmentIndex) {
            lastTextOrdinal = textSegments.size();
        }
        textSegments.push_back(&seg);
    }

    for (size_t k = 0; k < line.textPieceIndices.size(); ++k) {
        const Segment& seg = *textSegments[k];
        size_t len;
        if (forcedLastTextLen >= 0 && k == lastTextOrdinal) {
            long long clamped = forcedLastTextLen;
            clamped = clamped < static_cast<long long>(seg.textFormat.minLen) ? static_cast<long long>(seg.textFormat.minLen) : clamped;
            clamped = clamped > static_cast<long long>(seg.textFormat.maxLen) ? static_cast<long long>(seg.textFormat.maxLen) : clamped;
            len = static_cast<size_t>(clamped);
        } else {
            std::uniform_int_distribution<size_t> lenDist(seg.textFormat.minLen, seg.textFormat.maxLen);
            len = lenDist(rng);
        }
        line.pieces[line.textPieceIndices[k]] = GenerateWordText(rng, len);
    }
}

size_t RenderedLineLength(const RenderedLine& line) {
    size_t total = 0;
    for (const auto& piece : line.pieces) {
        total += piece.size();
    }
    return total;
}

std::string Concat(const RenderedLine& line) {
    std::string result;
    result.reserve(RenderedLineLength(line));
    for (const auto& piece : line.pieces) {
        result += piece;
    }
    return result;
}

} // namespace tdg
