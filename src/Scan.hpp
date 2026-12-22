#pragma once
#include "Timing.hpp"
#include <cmath>

namespace fw {
// All offsets for this press must share the prefix up to the checkpoint.
// Leave at least eight untouched physics steps for a comparison after restore.
inline int checkpointFor(int press, Click const& click, int radius, int interval) {
    int earliest = press + std::max(-radius, click.earliest);
    return std::max(0, earliest - 9) / interval * interval;
}

template<class Events>
std::size_t pastTick(Events const& events, int tick) {
    auto first = std::upper_bound(events.begin(), events.end(), tick,
        [](int t, auto const& event) { return t < event.tick; });
    return static_cast<std::size_t>(first - events.begin());
}

inline int workBudget(int base, bool turbo) {
    return turbo ? std::min(24, base * 4) : base;
}

// Six distributed snapshots, plus the rolling point and its fallback.
constexpr std::size_t scanBankLimit = 6;
constexpr int turboPrefixBatch = 24;
constexpr int turboTrialBatch = 16;

// A failed local checkpoint used to send every remaining offset of that
// click through the whole level. While retracing the first offset, keep
// one older point for the following variants, bounded to one rescue attempt.
inline int rescuePoint(int failed, int fallback) {
    int point = failed - ticksPerSecond;
    return point > fallback + ticksPerSecond / 2 ? point : 0;
}
inline int bankInterval(int end) {
    return std::max(ticksPerSecond, (end + static_cast<int>(scanBankLimit)) /
        (static_cast<int>(scanBankLimit) + 1));
}
inline int smallerBatch(int cap) {
    return cap > 12 ? 12 : cap > 4 ? 4 : 1;
}

// Count physics steps actually consumed. A restore, retry, or skipped prefix
// must never inflate the displayed speed.
struct SimRate {
    int steps = 0;
    double elapsed = 0, factor = 0;
    void account(int before, int after) { steps += std::max(0, after - before); }
    void advance(double seconds) {
        elapsed += seconds;
        if (elapsed < .5) return;
        factor = steps / (ticksPerSecond * elapsed);
        elapsed = 0;
        steps = 0;
    }
};

// Back off only temporarily after incompatible snapshots. The next section
// can still use checkpoints, even after multiple failures near one portal.
struct AnchorRecovery {
    int failures = 0;
    std::size_t resumeAt = 0;
    void reject(std::size_t index) {
        ++failures;
        resumeAt = index + (failures < 3 ? 1u : 4u);
    }
    bool ready(std::size_t index) const { return index >= resumeAt; }
    void verified() { failures = 0; resumeAt = 0; }
};

// No group crosses a proof, checkpoint capture or the first altered step.
// Inside a trial, isolate the input itself and the last steps at the end.
inline int scanBatch(int tick, int change, int stop, int end, int proof, int anchor,
                     int nextInput, bool turbo, bool single, int prefixCap = turboPrefixBatch) {
    if (single) return 1;
    if (tick < change - 1) {
        int boundary = change - 1;
        if (anchor > tick) boundary = std::min(boundary, anchor);
        if (proof > tick) boundary = std::min(boundary, proof);
        if (nextInput > tick) boundary = std::min(boundary, nextInput - 1);
        return batchUntil(tick, boundary, std::min(prefixCap, turbo ? turboPrefixBatch : 4));
    }
    if (!turbo || tick <= change + 2 || tick >= end - 8 || tick >= stop - 4) return 1;
    int boundary = std::min(stop - 4, end - 8);
    if (nextInput > tick) boundary = std::min(boundary, nextInput - 1);
    return batchUntil(tick, boundary, std::min(turboTrialBatch, prefixCap));
}

struct ScanProgress {
    std::size_t total = 0, done = 0, cached = 0;
    double seconds = 0;
    void start(std::size_t count, std::size_t existing) {
        total = count;
        done = cached = std::min(existing, count);
        seconds = 0;
    }
    float fraction() const { return total ? static_cast<float>(done) / total : 0.f; }
    std::optional<int> remaining() const {
        if (done == total) return 0;
        auto measured = done - cached;
        if (measured < 3 || seconds <= 0) return {};
        return static_cast<int>(std::min(3599999., std::ceil(seconds * (total - done) / measured)));
    }
};
}
