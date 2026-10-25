#include "ActivityMeter.h"

namespace avtail {

void ActivityMeter::OnLinesAppended(std::int64_t nowMs, std::size_t lines) {
    OnChange(nowMs);
    if (lines == 0) {
        return;
    }
    samples_.emplace_back(nowMs, lines);
    windowLines_ += static_cast<std::int64_t>(lines);
    Prune(nowMs);
}

void ActivityMeter::OnChange(std::int64_t nowMs) {
    changed_ = true;
    lastChangeMs_ = nowMs;
}

void ActivityMeter::OnOverload(std::int64_t nowMs) {
    OnChange(nowMs);
    overloaded_ = true;
    lastOverloadMs_ = nowMs;
}

bool ActivityMeter::IsIdle(std::int64_t nowMs) const {
    return !changed_ || nowMs - lastChangeMs_ > config_.idleMs;
}

int ActivityMeter::LitBars(std::int64_t nowMs) {
    Prune(nowMs);
    if (IsIdle(nowMs)) {
        return kIdle;
    }
    if (overloaded_ && nowMs - lastOverloadMs_ <= config_.windowMs) {
        return kBars;
    }
    if (windowLines_ == 0) {
        return 0;
    }
    const double linesPerSecond = static_cast<double>(windowLines_) * 1000.0 / static_cast<double>(config_.windowMs);
    int lit = 1;
    for (double threshold : config_.thresholds) {
        if (linesPerSecond <= threshold) {
            return lit;
        }
        ++lit;
    }
    return kBars;
}

void ActivityMeter::Prune(std::int64_t nowMs) {
    while (!samples_.empty() && nowMs - samples_.front().first > config_.windowMs) {
        windowLines_ -= static_cast<std::int64_t>(samples_.front().second);
        samples_.pop_front();
    }
}

}  // namespace avtail
