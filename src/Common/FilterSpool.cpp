#include "FilterSpool.h"

#include <utility>

#include "FilterCellFormat.h"
#include "LogText.h"
#include "Logging.h"

namespace avtail {

namespace {

std::wstring SectionTime(std::uint64_t timeUtc) {
    FilterResultEntry entry;
    entry.timeUtc = timeUtc;
    return FormatFilterTimeIso(entry, /*tenths=*/false);
}

// "#1 "abc" (regex, ignore case)" - fuer die Marke in Text/Spalten.
std::wstring DescribeExpressions(const std::vector<FilterExpression>& filters) {
    std::wstring text;
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const FilterExpression& filter = filters[i];
        if (i > 0) {
            text += L", ";
        }
        text += L"#" + std::to_wstring(i + 1) + L" \"" + filter.pattern.pattern + L"\"";
        std::wstring options;
        auto add = [&options](const wchar_t* option) {
            options += options.empty() ? L"" : L", ";
            options += option;
        };
        if (filter.pattern.mode == SearchMode::Regex) {
            add(L"regex");
        }
        if (filter.pattern.caseInsensitive) {
            add(L"ignore case");
        }
        if (filter.pattern.wholeWord && filter.pattern.mode == SearchMode::PlainText) {
            add(L"whole word");
        }
        if (filter.invert) {
            add(L"invert");
        }
        if (!options.empty()) {
            text += L" (" + options + L")";
        }
    }
    return text;
}

std::wstring JsonBool(bool value) { return value ? L"true" : L"false"; }

std::wstring JsonExpressions(const std::vector<FilterExpression>& filters) {
    std::wstring json = L"[";
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const FilterExpression& filter = filters[i];
        json += (i > 0 ? L"," : L"");
        json += L"{\"pattern\":\"" + JsonEscape(filter.pattern.pattern) + L"\",\"regex\":" +
                JsonBool(filter.pattern.mode == SearchMode::Regex) + L",\"ignoreCase\":" +
                JsonBool(filter.pattern.caseInsensitive) + L",\"wholeWord\":" +
                JsonBool(filter.pattern.wholeWord && filter.pattern.mode == SearchMode::PlainText) +
                L",\"invert\":" + JsonBool(filter.invert) + L"}";
    }
    return json + L"]";
}

std::wstring FolderOf(const std::wstring& path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring(L".") : path.substr(0, slash + 1);
}

std::optional<std::uint64_t> FreeBytes(const std::wstring& path) {
    ULARGE_INTEGER available{};
    if (!GetDiskFreeSpaceExW(FolderOf(path).c_str(), &available, nullptr, nullptr)) {
        return std::nullopt;
    }
    return available.QuadPart;
}

}  // namespace

std::wstring FilterSpoolStopKey(FilterSpoolStop reason) {
    switch (reason) {
        case FilterSpoolStop::None: return L"none";
        case FilterSpoolStop::User: return L"user";
        case FilterSpoolStop::TabClosed: return L"tabClosed";
        case FilterSpoolStop::MaxSize: return L"maxSize";
        case FilterSpoolStop::MaxDuration: return L"maxDuration";
        case FilterSpoolStop::LowDisk: return L"lowDisk";
        case FilterSpoolStop::WriteError: return L"writeError";
    }
    return L"none";
}

std::wstring FilterSpoolStopText(FilterSpoolStop reason) {
    switch (reason) {
        case FilterSpoolStop::None: return L"";
        case FilterSpoolStop::User: return L"by the user";
        case FilterSpoolStop::TabClosed: return L"tab closed";
        case FilterSpoolStop::MaxSize: return L"maximum file size reached";
        case FilterSpoolStop::MaxDuration: return L"maximum duration reached";
        case FilterSpoolStop::LowDisk: return L"not enough free disk space";
        case FilterSpoolStop::WriteError: return L"write error";
    }
    return L"";
}

std::wstring FormatSpoolSection(FilterExportFormat format, const FilterSpoolSection& section) {
    const std::wstring time = SectionTime(section.timeUtc);
    if (format == FilterExportFormat::JsonLines) {
        if (section.event == FilterSpoolEvent::Lost) {
            return L"{\"type\":\"marker\",\"kind\":\"gap\",\"time\":\"" + time + L"\",\"lost\":" +
                   std::to_wstring(section.count) + L"}";
        }
        std::wstring json = L"{\"type\":\"section\",\"event\":\"";
        switch (section.event) {
            case FilterSpoolEvent::Start:
                json += L"start\",\"time\":\"" + time + L"\",\"file\":\"" + JsonEscape(section.file) +
                        L"\",\"filters\":" + JsonExpressions(section.filters);
                break;
            case FilterSpoolEvent::Filter:
                json += L"filter\",\"time\":\"" + time + L"\",\"filters\":" + JsonExpressions(section.filters);
                break;
            case FilterSpoolEvent::Rotated:
            case FilterSpoolEvent::Truncated:
                json += L"rollover\",\"time\":\"" + time + L"\",\"kind\":\"" +
                        (section.event == FilterSpoolEvent::Rotated ? L"rotated" : L"truncated") + L"\"";
                break;
            case FilterSpoolEvent::Encoding:
                json += L"encoding\",\"time\":\"" + time + L"\",\"encoding\":\"" + JsonEscape(section.encoding) + L"\"";
                break;
            case FilterSpoolEvent::Stop:
                json += L"stop\",\"time\":\"" + time + L"\",\"reason\":\"" + FilterSpoolStopKey(section.reason) +
                        L"\",\"hits\":" + std::to_wstring(section.count);
                break;
            case FilterSpoolEvent::Lost:
                break;
        }
        return json + L"}";
    }
    std::wstring what;
    switch (section.event) {
        case FilterSpoolEvent::Start:
            what = L"spool started, file " + section.file + L", filter " + DescribeExpressions(section.filters);
            break;
        case FilterSpoolEvent::Filter:
            what = L"filter changed to " + DescribeExpressions(section.filters);
            break;
        case FilterSpoolEvent::Rotated:
            what = L"file rotated";
            break;
        case FilterSpoolEvent::Truncated:
            what = L"file truncated";
            break;
        case FilterSpoolEvent::Encoding:
            what = L"encoding changed to " + section.encoding;
            break;
        case FilterSpoolEvent::Lost:
            what = std::to_wstring(section.count) + L" hit(s) lost, the spool could not keep up";
            break;
        case FilterSpoolEvent::Stop:
            what = L"spool stopped (" + FilterSpoolStopText(section.reason) + L"), " +
                   std::to_wstring(section.count) + L" hit(s) written";
            break;
    }
    // Zeilenwechsel und TABs (Ausdruecke) wuerden die Zeile bzw. Spalten
    // zerteilen.
    for (wchar_t& c : what) {
        if (c == L'\r' || c == L'\n' || c == L'\t') {
            c = L' ';
        }
    }
    return L"--- AVTail " + time + L": " + what + L" ---";
}

// --- FilterSpool ---

FilterSpool::FilterSpool(FilterSpoolConfig config, NotifyCallback notify)
    : config_(std::move(config)), notify_(std::move(notify)) {
    nextScope_ = config_.source.groupScope;
    nextMaxGroupColumns_ = config_.source.maxGroupColumns;
    nextTimeTenths_ = config_.timeTenths;
}

FilterSpool::~FilterSpool() {
    // Regulaer hat der Besitzer Stop() gerufen (und die Engine kennt den Sink
    // nicht mehr). Hier nur noch den Thread beenden - ohne die Engine.
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!stopRequested_) {
            stopRequested_ = true;
            requestedReason_ = FilterSpoolStop::TabClosed;
        }
    }
    snapshot_.cancel = true;
    wakeCv_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
}

std::uint64_t FilterSpool::NowUtc() {
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    return (std::uint64_t{now.dwHighDateTime} << 32) | now.dwLowDateTime;
}

bool FilterSpool::Start(LineFilterEngine* engine) {
    auto fail = [this](FilterSpoolStop reason, std::wstring error) {
        std::lock_guard<std::mutex> lock(mutex_);
        status_.running = false;
        status_.stop = reason;
        status_.error = std::move(error);
        return false;
    };
    if (config_.limits.minFreeBytes > 0) {
        const std::optional<std::uint64_t> free = FreeBytes(config_.path);
        if (free && *free < config_.limits.minFreeBytes) {
            return fail(FilterSpoolStop::LowDisk, std::to_wstring(*free >> 20) + L" MiB free");
        }
    }
    groups_ = std::make_unique<FilterGroupExtractor>(config_.source.filters, config_.source.groupScope,
                                                     config_.source.maxGroupColumns);
    timeTenths_ = config_.timeTenths;
    const FilterExportColumns columns =
        MakeExportColumns(config_.lineTitle, config_.timeTitle, config_.textTitle, config_.source.filters,
                          config_.source.groupScope, config_.source.maxGroupColumns, timeTenths_);
    if (!writer_.Open(config_.path, config_.options, columns)) {
        return fail(FilterSpoolStop::WriteError, writer_.Error());
    }
    FilterSpoolSection start;
    start.event = FilterSpoolEvent::Start;
    start.timeUtc = NowUtc();
    start.file = config_.source.sourcePath;
    start.filters = config_.source.filters;
    if (!writer_.WriteHeader() || !writer_.WriteLine(FormatSpoolSection(writer_.Options().format, start)) ||
        !writer_.Flush()) {
        const std::wstring error = writer_.Error();
        writer_.Close();
        return fail(FilterSpoolStop::WriteError, error);
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_ = FilterSpoolStatus{};
        status_.running = true;
        status_.startedTick = GetTickCount64();
        status_.fileSize = writer_.FileSize();
    }
    engine_ = engine;
    if (engine_) {
        engine_->SetHitSink(shared_from_this());
    }
    AVTAIL_LOG_INF(L"Spool started: " + log::Quote(config_.path));
    thread_ = std::thread([this, engine] { Main(engine); });
    return true;
}

void FilterSpool::Stop(FilterSpoolStop reason) {
    // Zuerst abmelden: danach kommt nichts mehr hinzu.
    if (engine_) {
        engine_->SetHitSink(nullptr);
        engine_ = nullptr;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!stopRequested_) {
            stopRequested_ = true;
            requestedReason_ = reason;
        }
    }
    snapshot_.cancel = true;
    wakeCv_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void FilterSpool::SetNextRun(FilterGroupScope scope, std::size_t maxGroupColumns, bool timeTenths) {
    std::lock_guard<std::mutex> lock(mutex_);
    nextScope_ = scope;
    nextMaxGroupColumns_ = maxGroupColumns;
    nextTimeTenths_ = timeTenths;
}

void FilterSpool::OnEncodingChanged(std::wstring encodingName) {
    Item item;
    item.kind = Item::Kind::Encoding;
    item.encoding = std::move(encodingName);
    Push(std::move(item));
}

FilterSpoolStatus FilterSpool::Status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

void FilterSpool::OnFilterStarted(const std::vector<FilterExpression>& filters) {
    Item item;
    item.kind = Item::Kind::Filter;
    item.filters = filters;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        item.scope = nextScope_;
        item.maxGroupColumns = nextMaxGroupColumns_;
        item.timeTenths = nextTimeTenths_;
    }
    Push(std::move(item));
}

void FilterSpool::OnFileRollover(bool truncated) {
    Item item;
    item.kind = Item::Kind::Rollover;
    item.truncated = truncated;
    Push(std::move(item));
}

void FilterSpool::OnTailEntries(const std::vector<FilterResultEntry>& entries, const std::vector<std::wstring>& texts) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopRequested_ || !status_.running) {
            return;
        }
        if (queuedEntries_ + entries.size() > kMaxQueuedEntries) {
            // Der Schreib-Thread kommt nicht mit (langsames Ziel): verwerfen
            // und als Luecke vermerken ([18] "Konnte der Spool nicht mithalten").
            for (const FilterResultEntry& entry : entries) {
                lostPending_ += entry.IsMarker() ? 0 : 1;
            }
            return;
        }
        Item item;
        item.entries = entries;
        item.texts = texts;
        queuedEntries_ += entries.size();
        queue_.push_back(std::move(item));
    }
    wakeCv_.notify_all();
}

void FilterSpool::Push(Item item) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopRequested_ || !status_.running) {
            return;
        }
        queue_.push_back(std::move(item));
    }
    wakeCv_.notify_all();
}

void FilterSpool::Main(LineFilterEngine* engine) {
    // "Write current results first": die Liste, wie sie jetzt ist - danach
    // nur T-Treffer, die nicht schon darin standen.
    if (config_.writeCurrentFirst && engine) {
        const FilterExportOutcome outcome = ExportFilterResults(*engine, config_.source, writer_, snapshot_);
        if (outcome == FilterExportOutcome::WriteFailed) {
            autoError_ = writer_.Error();
            Finish(FilterSpoolStop::WriteError);
            return;
        }
        if (outcome == FilterExportOutcome::Done) {
            dedupeUntil_ = snapshot_.lastOffset;
        }
        if (!AfterWrite()) {
            Finish(autoStop_);
            return;
        }
        PublishStatus();
    }
    std::uint64_t lastCheck = GetTickCount64();
    for (;;) {
        std::deque<Item> items;
        std::uint64_t lost = 0;
        bool stopping = false;
        FilterSpoolStop reason = FilterSpoolStop::None;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wakeCv_.wait_for(lock, std::chrono::milliseconds(kCheckIntervalMs),
                             [this] { return !queue_.empty() || lostPending_ > 0 || stopRequested_; });
            items.swap(queue_);
            queuedEntries_ = 0;
            lost = lostPending_;
            lostPending_ = 0;
            stopping = stopRequested_;
            reason = requestedReason_;
        }
        bool ok = true;
        for (Item& item : items) {
            if (!Process(item)) {
                ok = false;
                break;
            }
        }
        if (ok && lost > 0) {
            FilterSpoolSection section;
            section.event = FilterSpoolEvent::Lost;
            section.count = lost;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                status_.lostHits += lost;
            }
            ok = WriteSection(section);
        }
        if (ok && !writer_.Flush()) {
            autoError_ = writer_.Error();
            autoStop_ = FilterSpoolStop::WriteError;
            ok = false;
        }
        const std::uint64_t now = GetTickCount64();
        if (ok && now - lastCheck >= kCheckIntervalMs) {
            lastCheck = now;
            ok = CheckLimits(++checks_ % kDiskCheckEvery == 0);
        }
        if (!ok) {
            Finish(autoStop_);
            return;
        }
        if (stopping) {
            Finish(reason);
            return;
        }
        if (!items.empty() || lost > 0) {
            PublishStatus();
        }
    }
}

bool FilterSpool::Process(Item& item) {
    switch (item.kind) {
        case Item::Kind::Entries:
            for (std::size_t i = 0; i < item.entries.size(); ++i) {
                const FilterResultEntry& entry = item.entries[i];
                if (dedupeUntil_ && entry.fileOffset <= *dedupeUntil_) {
                    continue;  // stand schon in der Momentaufnahme.
                }
                bool written = true;
                if (entry.IsMarker()) {
                    written = writer_.WriteMarker(FilterExportMarker::Gap);
                } else {
                    const std::wstring& text = i < item.texts.size() ? item.texts[i] : std::wstring();
                    written = writer_.WriteHit(entry, text, groups_->Extract(entry.filterIndex, text));
                }
                if (!written) {
                    autoError_ = writer_.Error();
                    autoStop_ = FilterSpoolStop::WriteError;
                    return false;
                }
                if (!AfterWrite()) {
                    return false;
                }
            }
            return true;
        case Item::Kind::Filter: {
            dedupeUntil_.reset();
            groups_ = std::make_unique<FilterGroupExtractor>(item.filters, item.scope, item.maxGroupColumns);
            timeTenths_ = item.timeTenths;
            FilterSpoolSection section;
            section.event = FilterSpoolEvent::Filter;
            section.filters = item.filters;
            if (!WriteSection(section)) {
                return false;
            }
            // Spalten: neue Gruppenspalten - eine neue Kopfzeile nach der Marke.
            writer_.SetColumns(MakeExportColumns(config_.lineTitle, config_.timeTitle, config_.textTitle, item.filters,
                                                 item.scope, item.maxGroupColumns, item.timeTenths));
            if (!writer_.WriteHeader(/*force=*/true)) {
                autoError_ = writer_.Error();
                autoStop_ = FilterSpoolStop::WriteError;
                return false;
            }
            return AfterWrite();
        }
        case Item::Kind::Rollover: {
            dedupeUntil_.reset();
            FilterSpoolSection section;
            section.event = item.truncated ? FilterSpoolEvent::Truncated : FilterSpoolEvent::Rotated;
            return WriteSection(section);
        }
        case Item::Kind::Encoding: {
            FilterSpoolSection section;
            section.event = FilterSpoolEvent::Encoding;
            section.encoding = item.encoding;
            return WriteSection(section);
        }
    }
    return true;
}

bool FilterSpool::WriteSection(FilterSpoolSection section) {
    section.timeUtc = NowUtc();
    if (!writer_.WriteLine(FormatSpoolSection(writer_.Options().format, section))) {
        autoError_ = writer_.Error();
        autoStop_ = FilterSpoolStop::WriteError;
        return false;
    }
    return AfterWrite();
}

bool FilterSpool::AfterWrite() {
    if (writer_.FileSize() >= config_.limits.maxFileBytes) {
        autoStop_ = FilterSpoolStop::MaxSize;
        return false;
    }
    return true;
}

bool FilterSpool::CheckLimits(bool checkDisk) {
    std::uint64_t started = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        started = status_.startedTick;
    }
    if (config_.limits.maxDurationMs > 0 && GetTickCount64() - started >= config_.limits.maxDurationMs) {
        autoStop_ = FilterSpoolStop::MaxDuration;
        return false;
    }
    if (checkDisk && config_.limits.minFreeBytes > 0) {
        const std::optional<std::uint64_t> free = FreeBytes(config_.path);
        if (free && *free < config_.limits.minFreeBytes) {
            autoError_ = std::to_wstring(*free >> 20) + L" MiB free";
            autoStop_ = FilterSpoolStop::LowDisk;
            return false;
        }
    }
    return true;
}

void FilterSpool::Finish(FilterSpoolStop reason) {
    // Abschlussmarke - nach einem Schreibfehler nicht mehr.
    if (reason != FilterSpoolStop::WriteError && writer_.IsOpen()) {
        FilterSpoolSection section;
        section.event = FilterSpoolEvent::Stop;
        section.timeUtc = NowUtc();
        section.reason = reason;
        section.count = writer_.HitCount();
        writer_.WriteLine(FormatSpoolSection(writer_.Options().format, section));
    }
    if (!writer_.Close() && reason != FilterSpoolStop::WriteError) {
        autoError_ = writer_.Error();
        reason = FilterSpoolStop::WriteError;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_.running = false;
        status_.stop = reason;
        status_.error = autoError_;
        status_.hits = writer_.HitCount();
        status_.fileSize = writer_.FileSize();
        stopRequested_ = true;  // spaeter Eintreffendes wird verworfen.
        queue_.clear();
    }
    AVTAIL_LOG_INF(L"Spool stopped (" + FilterSpoolStopKey(reason) + L"): " + log::Quote(config_.path) + L", " +
                   std::to_wstring(writer_.HitCount()) + L" hit(s)" +
                   (autoError_.empty() ? L"" : L", " + autoError_));
    if (notify_) {
        notify_();
    }
}

void FilterSpool::PublishStatus() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_.hits = writer_.HitCount();
        status_.fileSize = writer_.FileSize();
    }
    if (notify_) {
        notify_();
    }
}

}  // namespace avtail
