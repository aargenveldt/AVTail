#include "FileViewManager.h"

#include <utility>

namespace avtail {

FileViewManager::FileViewManager(std::wstring path, EncodingConfig encodingConfig,
                                  LineEndingMode lineEndingMode, std::chrono::milliseconds pollInterval,
                                  std::size_t followWindowSize, std::size_t maxLineBytes)
    : path_(std::move(path)),
      lineEndingMode_(lineEndingMode),
      handler_(path_, pollInterval, followWindowSize),
      originalEncodingConfig_(encodingConfig),
      encodingConfig_(encodingConfig),
      decoder_(DecoderConfig{}, maxLineBytes) {
    handler_.SetEventCallback([this](const FileChangeEvent& event) { OnFileChangeEvent(event); });
}

FileViewManager::~FileViewManager() {
    Stop();
}

void FileViewManager::SetLineChangeCallback(LineChangeCallback callback) {
    lineCallback_ = std::move(callback);
}

void FileViewManager::SetLineObserver(LineChangeCallback observer) {
    lineObserver_ = std::move(observer);
}

bool FileViewManager::Start() {
    const DetectedEncoding detected = DetectEncoding(path_, encodingConfig_);
    const DecoderConfig config{detected.encoding, detected.contentStartOffset, lineEndingMode_,
                                encodingConfig_.ansiCodePage};
    // Re-based to the real follow-window start once the Loaded event
    // arrives (see OnFileChangeEvent) - this only records the just-detected
    // encoding before the background thread starts.
    decoder_.Reset(0, config);
    {
        std::lock_guard<std::mutex> lock(displayConfigMutex_);
        displayConfig_ = config;
    }
    return handler_.Start();
}

void FileViewManager::Stop() {
    handler_.Stop();
}

std::vector<TextLine> FileViewManager::DisplayLines() const {
    const auto snapshot = handler_.DisplaySnapshot();
    if (!snapshot) {
        return {};
    }
    DecoderConfig config;
    {
        std::lock_guard<std::mutex> lock(displayConfigMutex_);
        config = displayConfig_;
    }
    return DecodeWindowedLines(snapshot->windowStart, snapshot->data.data(), snapshot->data.size(), config);
}

FileViewManager::DisplayWindowInfo FileViewManager::CurrentDisplayWindow() const {
    const auto snapshot = handler_.DisplaySnapshot();
    if (!snapshot) {
        return {};
    }
    DisplayWindowInfo info;
    info.start = snapshot->windowStart;
    info.end = snapshot->windowStart + static_cast<std::int64_t>(snapshot->data.size());
    info.fileSize = snapshot->fileSize;
    info.hasSnapshot = true;
    return info;
}

bool FileViewManager::IsManualMode() const {
    return handler_.IsManualMode();
}

bool FileViewManager::IsOverloaded() const {
    return handler_.IsOverloaded();
}

void FileViewManager::RequestDisplayWindow(std::int64_t offset, std::size_t length) {
    handler_.RequestDisplayWindow(offset, length);
}

void FileViewManager::ReleaseManualWindow() {
    handler_.ReleaseManualWindow();
}

void FileViewManager::SetEncodingOverride(Encoding encoding, unsigned int ansiCodePage) {
    EncodingConfig config;
    config.mode = EncodingConfig::Mode::Static;
    config.staticEncoding = encoding;
    config.ansiCodePage = ansiCodePage;

    std::lock_guard<std::mutex> lock(requestMutex_);
    pendingEncodingChange_ = PendingEncodingChange{config};
}

void FileViewManager::SetEncodingAuto() {
    EncodingConfig config = originalEncodingConfig_;
    config.mode = EncodingConfig::Mode::Auto;

    std::lock_guard<std::mutex> lock(requestMutex_);
    pendingEncodingChange_ = PendingEncodingChange{config};
}

Encoding FileViewManager::CurrentEncoding() const {
    std::lock_guard<std::mutex> lock(displayConfigMutex_);
    return displayConfig_.encoding;
}

DecoderConfig FileViewManager::CurrentDecoderConfig() const {
    std::lock_guard<std::mutex> lock(displayConfigMutex_);
    return displayConfig_;
}

void FileViewManager::OnFileChangeEvent(const FileChangeEvent& event) {
    // Applied first, on this (the background) thread, so a client-triggered
    // encoding change and the "real" event below never race with each
    // other - see SetEncodingOverride()'s/SetEncodingAuto()'s comments.
    ApplyPendingEncodingChangeIfAny();

    switch (event.kind) {
        case FileChangeKind::Loaded: {
            DecoderConfig config;
            {
                std::lock_guard<std::mutex> lock(displayConfigMutex_);
                config = displayConfig_;
            }
            const std::int64_t base = event.followSnapshot ? event.followSnapshot->windowStart : 0;
            decoder_.Reset(base, config);
            break;
        }
        case FileChangeKind::Rotated:
        case FileChangeKind::TruncatedInPlace: {
            // A same-identity in-place truncate is treated exactly like a
            // rotation for encoding purposes - some loggers truncate-and-
            // rewrite instead of renaming (docs/Decisions.md #12).
            Encoding previousEncoding;
            {
                std::lock_guard<std::mutex> lock(displayConfigMutex_);
                previousEncoding = displayConfig_.encoding;
            }
            const DetectedEncoding redetected =
                RedetectEncodingOnRotation(path_, encodingConfig_, previousEncoding);
            const DecoderConfig config{redetected.encoding, redetected.contentStartOffset, lineEndingMode_,
                                        encodingConfig_.ansiCodePage};
            const std::int64_t base = event.followSnapshot ? event.followSnapshot->windowStart : 0;
            decoder_.Reset(base, config);
            {
                std::lock_guard<std::mutex> lock(displayConfigMutex_);
                displayConfig_ = config;
            }
            break;
        }
        default:
            break;
    }

    std::vector<TextLine> newLines;
    std::optional<TextLine> pendingLeftover;
    if (event.followSnapshot) {
        newLines = decoder_.Feed(event.followSnapshot->windowStart, event.followSnapshot->data.data(),
                                  event.followSnapshot->data.size());
        pendingLeftover = decoder_.PendingLeftover();
    }
    FireLineChangeEvent(event.kind, event.fileSize, event.rapidGrowth, event.rotatedFromPath,
                         std::move(newLines), std::move(pendingLeftover));
}

void FileViewManager::ApplyPendingEncodingChangeIfAny() {
    std::optional<PendingEncodingChange> pending;
    {
        std::lock_guard<std::mutex> lock(requestMutex_);
        pending = pendingEncodingChange_;
        pendingEncodingChange_.reset();
    }
    if (!pending) {
        return;
    }

    encodingConfig_ = pending->config;
    const DetectedEncoding detected = DetectEncoding(path_, encodingConfig_);
    const DecoderConfig config{detected.encoding, detected.contentStartOffset, lineEndingMode_,
                                encodingConfig_.ansiCodePage};

    const auto followSnapshot = handler_.FollowSnapshot();
    const std::int64_t base = followSnapshot ? followSnapshot->windowStart : 0;
    decoder_.Reset(base, config);
    {
        std::lock_guard<std::mutex> lock(displayConfigMutex_);
        displayConfig_ = config;
    }

    // Everything shown from the follow stream so far may have been decoded
    // under the wrong encoding - re-sync the client from the current follow
    // window exactly like the original Loaded event (docs/Decisions.md
    // #12), rather than only affecting lines from this point forward.
    std::vector<TextLine> newLines;
    std::optional<TextLine> pendingLeftover;
    if (followSnapshot) {
        newLines = decoder_.Feed(followSnapshot->windowStart, followSnapshot->data.data(),
                                  followSnapshot->data.size());
        pendingLeftover = decoder_.PendingLeftover();
    }
    FireLineChangeEvent(FileChangeKind::Loaded, followSnapshot ? followSnapshot->fileSize : 0,
                         /*rapidGrowth=*/false, /*rotatedFromPath=*/std::wstring(), std::move(newLines),
                         std::move(pendingLeftover));
}

void FileViewManager::FireLineChangeEvent(FileChangeKind kind, std::int64_t fileSize, bool rapidGrowth,
                                           std::wstring rotatedFromPath, std::vector<TextLine> newLines,
                                           std::optional<TextLine> pendingLeftover) {
    if (!lineCallback_ && !lineObserver_) {
        return;
    }
    LineChangeEvent event;
    event.kind = kind;
    event.fileSize = fileSize;
    event.rapidGrowth = rapidGrowth;
    event.rotatedFromPath = std::move(rotatedFromPath);
    event.newLines = std::move(newLines);
    event.pendingLeftover = std::move(pendingLeftover);
    // docs/Decisions.md #17 - always read fresh off decoder_ here (this
    // method, like decoder_ itself, only ever runs on FileWatchHandler's
    // background thread - see class comment), so every event carries the
    // current status/value even when neither actually changed this cycle;
    // see LineChangeEvent's own comment on why that is the simpler contract
    // for a client to rely on.
    event.followLineLengthCapped = decoder_.IsCurrentLineTruncated();
    event.maxObservedLineBytes = decoder_.MaxObservedLineBytes();
    if (lineCallback_) {
        lineCallback_(event);
    }
    if (lineObserver_) {
        lineObserver_(event);
    }
}

}  // namespace avtail
