#pragma once

#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace tdg {

class PatternError : public std::runtime_error {
public:
    explicit PatternError(const std::string& message) : std::runtime_error(message) {}
};

enum class VariableKind {
    Line,
    Date,
    UDate,
    Time,
    UTime,
    Timestamp,
    UTimestamp,
    Thread,
    Level,
    LLevel,
    Text,
};

// Formatting for {line} and the numeric part of {thread}: as-is, or a
// minimum width with left/right alignment and space/zero padding.
struct NumberFormat {
    bool hasSpec = false;
    bool rightAlign = false;
    bool zeroPad = false;
    int width = 0;
};

struct TextFormat {
    size_t minLen = 20;
    size_t maxLen = 200;
};

// Relative weights for ERR, WRN, INF, DBG, TRC, VBS (in that order).
struct LevelWeights {
    int weights[6] = {1, 5, 50, 150, 300, 494};
};

struct ThreadFormat {
    int poolSize = 1;
    NumberFormat numberFormat;
};

struct Segment {
    bool isLiteral = false;
    std::string literalText; // pre-converted to CP1252; only set when isLiteral

    VariableKind kind = VariableKind::Text;
    NumberFormat numberFormat;   // Line
    bool lineHasStartOverride = false; // Line: true if the pattern gave a ",m" start value
    long long lineStartValue = 1;      // Line: the ",m" value, if given
    std::wstring dateTimeFormat; // Date/UDate/Time/UTime/Timestamp/UTimestamp
    ThreadFormat threadFormat;   // Thread
    std::vector<int> threadPool; // Thread: filled by InitializeThreadPools, size == poolSize
    LevelWeights levelWeights;   // Level/LLevel
    TextFormat textFormat;       // Text
};

struct CompiledPattern {
    std::vector<Segment> segments;
    bool hasTextSegment = false;
    size_t lastTextSegmentIndex = 0; // valid only if hasTextSegment
    bool hasLineStartOverride = false; // true if a {line} segment gave a ",m" start value
    long long lineStartOverride = 1;   // that segment's ",m" value (first one, if several)
};

// Parses a --pattern string into a CompiledPattern. Throws PatternError on
// malformed syntax (unknown variable, bad format spec, unbalanced braces).
CompiledPattern CompilePattern(const std::wstring& pattern);

// Draws the random thread-number pools for every {thread} segment. Must be
// called once before rendering any line.
void InitializeThreadPools(CompiledPattern& pattern, std::mt19937_64& rng);

// Runtime state carried across lines of a single generation/append run.
// lineNumber is signed since {line}'s ",m" start value (and -i/
// --initallinenumber) may be negative.
struct GenerationState {
    long long lineNumber = 1;
    std::mt19937_64 rng;
};

// One line, split into resolved pieces (literal text and non-Text variables
// already rendered) with the Text segments still empty and recorded in
// `textPieceIndices`, so their length can be decided afterwards without
// re-rolling the other random fields.
struct RenderedLine {
    std::vector<std::string> pieces;
    std::vector<size_t> textPieceIndices; // indices into `pieces`, parallel to CompiledPattern's Text segments in order
};

// Renders every non-Text part of the next line (advances state.lineNumber).
RenderedLine RenderLineSkeleton(const CompiledPattern& pattern, GenerationState& state);

// Fills in the Text segments of a skeleton produced by RenderLineSkeleton.
// If `forcedLastTextLen` is >= 0, the LAST Text segment's length is forced to
// that value, clamped to that segment's [minLen, maxLen]; every other Text
// segment (and all of them, if forcedLastTextLen < 0) gets a random length in
// its own [minLen, maxLen].
void FillTextPlaceholders(const CompiledPattern& pattern, RenderedLine& line, std::mt19937_64& rng,
                           long long forcedLastTextLen = -1);

// Total length of all currently-filled pieces (Text placeholders count as
// their current, possibly still-empty, content) - i.e. the exact byte length
// this line would occupy in the file, not counting the line terminator.
size_t RenderedLineLength(const RenderedLine& line);

std::string Concat(const RenderedLine& line);

} // namespace tdg
