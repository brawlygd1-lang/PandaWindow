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
