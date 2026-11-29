#include "FilterLineReader.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace avtail {

FilterLineReader::FilterLineReader(std::wstring path) : path_(std::move(path)) {}

bool FilterLineReader::EnsureOpen() {
    if (!window_.IsOpen()) {
        return window_.Open(path_);
    }
    // Groessenaenderung/Rotation seit dem letzten Lesen nachziehen - ohne
    // Refresh() klemmt SetWindow() auf die alte Dateigroesse. Ein Fehler
    // hier laesst den bisherigen Zustand unangetastet (siehe
    // FileWindow::Refresh()) - dann wird eben mit dem alten Stand gelesen.
    static_cast<void>(window_.Refresh());
    return true;
}

FilterLineReader::Result FilterLineReader::Read(const std::vector<FilterResultEntry>& hits) {
    Result result;
    result.lines.resize(hits.size());
    if (hits.empty()) {
        return result;
    }
    if (!EnsureOpen()) {
        result.incomplete = true;
        return result;
    }

    std::size_t i = 0;
    while (i < hits.size()) {
        if (hits[i].IsMarker() || hits[i].lineLength == 0) {
            ++i;
            continue;
        }
        // Block [runStart, runEnd) aus aufeinanderfolgenden, dicht
        // beieinanderliegenden Zeilen bilden.
        const std::int64_t runStart = hits[i].fileOffset;
        std::int64_t runEnd = runStart + hits[i].lineLength;
        std::size_t last = i;
        for (std::size_t j = i + 1; j < hits.size(); ++j) {
            if (hits[j].IsMarker() || hits[j].lineLength == 0) {
                continue;
            }
            const std::int64_t end = hits[j].fileOffset + hits[j].lineLength;
            if (hits[j].fileOffset - runEnd > static_cast<std::int64_t>(kMaxGapBytes) ||
                end - runStart > static_cast<std::int64_t>(kMaxRunBytes)) {
                break;
            }
            runEnd = std::max(runEnd, end);
            last = j;
        }

        ++result.readCalls;
        const bool ok = window_.SetWindow(runStart, static_cast<std::size_t>(runEnd - runStart));
        const std::int64_t gotEnd = ok ? window_.WindowStart() + static_cast<std::int64_t>(window_.Size()) : runStart;
        for (std::size_t k = i; k <= last; ++k) {
            const FilterResultEntry& hit = hits[k];
            if (hit.IsMarker() || hit.lineLength == 0) {
                continue;
            }
            const std::int64_t lineEnd = hit.fileOffset + hit.lineLength;
            const std::int64_t available = std::min(lineEnd, gotEnd) - hit.fileOffset;
            if (available < static_cast<std::int64_t>(hit.lineLength)) {
                result.incomplete = true;
            }
            if (available > 0) {
                const std::byte* src = window_.Data() + (hit.fileOffset - runStart);
                result.lines[k].assign(src, src + available);
            }
        }
        i = last + 1;
    }
    return result;
}

}  // namespace avtail
