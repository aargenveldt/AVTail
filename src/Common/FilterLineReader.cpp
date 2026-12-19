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

FilterLineReader::Result FilterLineReader::Read(const std::vector<FilterResultEntry>& hits, std::size_t tailBytes) {
    Result result;
    result.lines.resize(hits.size());
    if (tailBytes > 0) {
        result.tails.resize(hits.size());
    }
    // Zu lesende Bytes je Treffer: die Zeile und ggf. ihr Ende.
    auto span = [tailBytes](const FilterResultEntry& hit) {
        return hit.IsMarker() ? std::int64_t{0} : static_cast<std::int64_t>(hit.lineLength + tailBytes);
    };
    if (hits.empty()) {
        return result;
    }
    if (!EnsureOpen()) {
        result.incomplete = true;
        return result;
    }

    std::size_t i = 0;
    while (i < hits.size()) {
        if (span(hits[i]) == 0) {
            ++i;
            continue;
        }
        // Block [runStart, runEnd) aus aufeinanderfolgenden, dicht
        // beieinanderliegenden Zeilen bilden.
        const std::int64_t runStart = hits[i].fileOffset;
        std::int64_t runEnd = runStart + span(hits[i]);
        std::size_t last = i;
        for (std::size_t j = i + 1; j < hits.size(); ++j) {
            if (span(hits[j]) == 0) {
                continue;
            }
            const std::int64_t end = hits[j].fileOffset + span(hits[j]);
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
            if (span(hit) == 0) {
                continue;
            }
            const std::int64_t lineEnd = hit.fileOffset + hit.lineLength;
            if (tailBytes > 0 && gotEnd > lineEnd) {
                // Hinter der Zeile: hoechstens tailBytes, das Dateiende kann frueher kommen.
                const std::byte* tail = window_.Data() + (lineEnd - runStart);
                result.tails[k].assign(tail, tail + std::min<std::int64_t>(gotEnd - lineEnd,
                                                                           static_cast<std::int64_t>(tailBytes)));
            }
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
