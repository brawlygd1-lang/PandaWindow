#pragma once

#include "Timing.hpp"
#include <cmath>

namespace fw {
struct Sample {
    int tick;
    float x;
    float y;
    float x2;
    float y2;
    bool dual;
};

// Strict comparison for measurement, including both players in dual.
inline bool matches(Sample const& a, Sample const& b) {
    constexpr float tolerance = 0.25f;
    return a.dual == b.dual && std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance
        && (!a.dual || (std::abs(a.x2 - b.x2) <= tolerance && std::abs(a.y2 - b.y2) <= tolerance));
}

// A sparse position sample cannot establish that a live replay has failed.
// Collect diagnostics without modifying the player, replay or measured windows.
struct ShowcaseMonitor {
    int checked = 0;
    int differences = 0;
    int firstTick = 0;
    int dualChanges = 0;
    int consecutive = 0;
    int longest = 0;

    void observe(Sample const& expected, Sample const& actual) {
        ++checked;
        if (matches(expected, actual)) {
            consecutive = 0;
            return;
        }
        if (!differences) firstTick = expected.tick;
        ++differences;
        if (expected.dual != actual.dual) ++dualChanges;
        longest = std::max(longest, ++consecutive);
    }
};

enum class PlaybackStep { Playing, Finished, Died, Timeout };

// Keep the stop decision independent of the position diagnostics.
// Full runs can finish slightly early or late. Partial runs end on their saved tick.
inline PlaybackStep playbackStep(int tick, int endTick, bool full, bool died, bool completed) {
    if (died) return PlaybackStep::Died;
    if (completed || (!full && tick >= endTick)) return PlaybackStep::Finished;
    if (full && tick >= std::min(maxTicks, endTick + 2 * ticksPerSecond)) return PlaybackStep::Timeout;
    return PlaybackStep::Playing;
}
} // namespace fw
