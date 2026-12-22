#pragma once
#include "Timing.hpp"

namespace fw {
// The raw input lane is not a reliable player ID in single-control levels.
// A second sprite can exist even if GD is not rendering a second player.
constexpr bool primaryLane(bool p1, bool twoPlayer, bool dual) {
    return p1 || !twoPlayer || !dual;
}

struct Pose {
    float x = 0, y = 0;
    double jumpTime = 0;
    bool airborneCube = false;
    bool rising = false;
    bool ring = false;
};

struct Cue {
    int tick;
    Pose start;
    Window window;
};

// A buffered press stays paired with its own measured window. Resolve once,
// at takeoff. A tap with no resulting jump stays at the actual press point.
struct JumpCue {
    static constexpr int maxAlignmentTicks = 8;
    std::optional<Cue> pending;
    Pose previous{};
    bool released = false;

    std::optional<Cue> finish() {
        auto result = pending;
        pending.reset();
        released = false;
        return result;
    }

    std::optional<Cue> press(Cue cue, bool align) {
        previous = cue.start;
        pending = cue;
        released = false;
        return align && previous.airborneCube ? std::nullopt : finish();
    }

    std::optional<Cue> step(int tick, Pose next, bool end) {
        if (!pending) return {};
        if (tick - pending->tick > maxAlignmentTicks) return finish();
        bool jump = next.jumpTime != previous.jumpTime || (next.ring && !previous.ring);
        if (jump) {
            pending->start = previous;
            pending->tick = tick;
            return finish();
        }
        if (released || end) return finish();
        previous = next;
        return {};
    }
};
}
