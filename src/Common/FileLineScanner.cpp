#include "FileLineScanner.h"

#include <algorithm>
#include <utility>

namespace avtail {

namespace {

bool IsCancelled(const std::atomic<bool>* cancel) {
    return cancel && cancel->load();
}

}  // namespace

FileLineScanner::FileLineScanner(std::wstring path, DecoderConfig config, std::size_t blockBytes,
                                 std::size_t maxLineBytes)
    : path_(std::move(path)),
      config_(config),
      blockBytes_(std::max<std::size_t>(blockBytes, 4)),
      maxLineBytes_(std::max<std::size_t>(maxLineBytes, 1)) {}

bool FileLineScanner::EnsureOpen() {
    if (!window_.IsOpen()) {
        return window_.Open(path_);
    }
    // Die Datei kann seit dem letzten Lesen gewachsen sein - ohne Refresh()
    // klemmt SetWindow() auf die alte Groesse (wie FilterLineReader).
    static_cast<void>(window_.Refresh());
    return true;
}

FileLineScanner::Status FileLineScanner::ForEachLine(std::int64_t lineStart,
                                                     const std::function<bool(TextLine& line)>& visit,
                                                     const std::atomic<bool>* cancel) {
    if (!EnsureOpen()) {
        return Status::Failed;
    }
    // Der Dekodierer verwirft das erste Stueck, wenn er nicht am
    // Inhaltsanfang beginnt (es koennte ein Zeilenrest sein). Deshalb eine
    // Code-Einheit frueher anfangen: das ist das Ende des Terminators der
    // Vorzeile - verworfen wird dann genau dieser, und die Zeile bei
    // `lineStart` kommt vollstaendig.
    const std::int64_t contentStart = static_cast<std::int64_t>(config_.contentStartOffset);
    const std::int64_t unit = static_cast<std::int64_t>(CodeUnitSize(config_.encoding));
    const std::int64_t start = lineStart > contentStart ? lineStart - unit : contentStart;

    StreamingTextDecoder decoder(config_, maxLineBytes_);
    decoder.Reset(start, config_);
    std::int64_t position = start;
    while (true) {
        if (IsCancelled(cancel)) {
            return Status::Cancelled;
        }
        if (!window_.SetWindow(position, blockBytes_) || window_.Size() == 0) {
            break;  // Dateiende (oder Lesefehler - dann wie Dateiende).
        }
        std::vector<TextLine> lines = decoder.Feed(window_.WindowStart(), window_.Data(), window_.Size());
        for (TextLine& line : lines) {
            if (line.fileOffset < lineStart) {
                continue;
            }
            if (!visit(line)) {
                return Status::Ok;
            }
        }
        position = window_.WindowStart() + static_cast<std::int64_t>(window_.Size());
        if (window_.Size() < blockBytes_) {
            break;
        }
    }
    if (std::optional<TextLine> leftover = decoder.PendingLeftover();
        leftover && leftover->fileOffset >= lineStart && !leftover->bytes.empty()) {
        visit(*leftover);
    }
    return Status::Ok;
}

FileLineScanner::Status FileLineScanner::SeekLines(std::int64_t lineStart, std::int64_t delta, std::int64_t& result,
                                                   const std::atomic<bool>* cancel) {
    result = lineStart;
    if (delta == 0) {
        return EnsureOpen() ? Status::Ok : Status::Failed;
    }
    if (delta < 0) {
        return SeekBackward(lineStart, -delta, result, cancel);
    }
    if (!EnsureOpen()) {
        return Status::Failed;
    }
    // Vorwaerts blockweise, nur Zeilenanfaenge (FindLineStarts() - keine
    // Kopie je Zeile; Millionen Zeilen in Sekundenbruchteilen). Jeder Block
    // beginnt an einem Zeilenanfang; Zeile 0 ist die bei lineStart, das Ziel
    // Zeile `delta`, hoechstens die letzte vorhandene.
    std::int64_t remaining = delta;
    std::int64_t position = lineStart;
    std::size_t blockBytes = blockBytes_;
    while (true) {
        if (IsCancelled(cancel)) {
            return Status::Cancelled;
        }
        if (!window_.SetWindow(position, blockBytes) || window_.Size() == 0) {
            return Status::Ok;  // Dateiende: `result` ist die letzte Zeile.
        }
        const std::size_t length = window_.Size();
        const bool atEnd = window_.WindowStart() + static_cast<std::int64_t>(length) >= window_.FileSize();
        const LineStartScan scan =
            FindLineStarts(position, window_.Data(), length, config_, /*startIsLineBoundary=*/true, atEnd);
        const std::int64_t found = static_cast<std::int64_t>(scan.lineStarts.size());
        if (remaining < found) {
            result = scan.lineStarts[static_cast<std::size_t>(remaining)];
            return Status::Ok;
        }
        if (found > 0) {
            result = scan.lineStarts.back();
            remaining -= found;
            position = scan.remainderStart;
            blockBytes = blockBytes_;
        } else if (!atEnd) {
            // Keine Zeilengrenze im Block (sehr lange Zeile): groesser lesen.
            blockBytes *= 2;
            continue;
        }
        if (atEnd) {
            // Die noch nicht abgeschlossene letzte Zeile (falls vorhanden)
            // zaehlt mit - sie ist dann das Ziel, weiter geht es nicht.
            if (scan.remainderStart < window_.WindowStart() + static_cast<std::int64_t>(length)) {
                result = scan.remainderStart;
            }
            return Status::Ok;
        }
    }
}

FileLineScanner::Status FileLineScanner::SeekBackward(std::int64_t lineStart, std::int64_t count,
                                                      std::int64_t& result, const std::atomic<bool>* cancel) {
    if (!EnsureOpen()) {
        return Status::Failed;
    }
    // Rueckwaerts blockweise: FindLineStarts() liefert die Anfaenge der
    // vollstaendigen Zeilen eines Blocks [blockStart, end) - ohne das erste Stueck, sofern
    // der Block nicht am Inhaltsanfang beginnt (es koennte ein Zeilenrest
    // sein; seine Zeile findet der naechste, fruehere Block). `end` ist
    // immer ein Zeilenanfang, der Block endet also mit einem Terminator.
    const std::int64_t contentStart = static_cast<std::int64_t>(config_.contentStartOffset);
    std::int64_t end = lineStart;
    std::size_t blockBytes = blockBytes_;
    while (count > 0 && end > contentStart) {
        if (IsCancelled(cancel)) {
            return Status::Cancelled;
        }
        const std::int64_t blockStart = std::max(contentStart, end - static_cast<std::int64_t>(blockBytes));
        const std::size_t length = static_cast<std::size_t>(end - blockStart);
        if (!window_.SetWindow(blockStart, length) || window_.Size() < length) {
            return Status::Failed;
        }
        // Der Block endet an einem Zeilenanfang - ein CR am Ende ist also
        // sicher ein vollstaendiger Terminator.
        const std::vector<std::int64_t> lines =
            FindLineStarts(blockStart, window_.Data(), length, config_, /*startIsLineBoundary=*/false,
                           /*endIsLineBoundary=*/true)
                .lineStarts;
        if (lines.empty()) {
            if (blockStart == contentStart) {
                // Alles vor `end` ist eine einzige Zeile ab dem Inhaltsanfang.
                result = contentStart;
                return Status::Ok;
            }
            // Keine Zeilengrenze im Block (sehr lange Zeile): groesser lesen.
            blockBytes *= 2;
            continue;
        }
        const std::int64_t found = static_cast<std::int64_t>(lines.size());
        if (count <= found) {
            result = lines[static_cast<std::size_t>(found - count)];
            return Status::Ok;
        }
        count -= found;
        end = lines.front();
        result = end;
        blockBytes = blockBytes_;
    }
    if (count > 0) {
        result = contentStart;  // Dateianfang erreicht - die erste Zeile.
    }
    return Status::Ok;
}

}  // namespace avtail
