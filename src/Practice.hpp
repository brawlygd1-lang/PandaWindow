#pragma once
#include "Timing.hpp"

namespace fw {
// Only practice recording consumes scaled time. Accumulate fractions instead
// of rounding every display frame up to a physics tick at low speeds.
struct PracticeClock {
    double remainder = 0;
    float advance(float dt, int percent) {
        if (percent >= 100) { remainder = 0; return dt; }
        if (dt <= 0) return 0;
        remainder += std::min(dt, .1f) * (std::clamp(percent, 10, 100) / 100.) * ticksPerSecond;
        int whole = static_cast<int>(remainder);
        remainder -= whole;
        return static_cast<float>(whole) / ticksPerSecond;
    }
};

inline int speedPercent(float value) {
    return 10 + 5 * static_cast<int>(std::clamp(value, 0.f, 1.f) * 18.f + .5f);
}
inline int countPercent(float value) {
    return 70 + 5 * static_cast<int>(std::clamp(value, 0.f, 1.f) * 26.f + .5f);
}

// This journal has no reference to a game layer, a player, or the input queue.
// Its methods return no routing decision. Only the macro is edited.
struct PracticeRecorder {
    std::array<bool, 6> held{};
    bool inCommands = false;
    bool firstAfterReset = false;
    std::array<bool, 2> jumpSeen{};

    void restore(std::vector<Input>& inputs, int tick) {
        held = rewindInputs(inputs, tick);
        inCommands = false;
        firstAfterReset = true;
        jumpSeen.fill(false);
    }

    void edge(std::vector<Input>& inputs, int when, int button, bool p1, bool down) {
        Input event{when, button, p1, down};
        auto& previous = held[channel(event)];
        if (previous == down) return;
        previous = down;
        inputs.push_back(event);
    }

    void observe(std::vector<Input>& inputs, int tick, int button, bool p1, bool down) {
        if (firstAfterReset && button == 1) jumpSeen[p1 ? 0 : 1] = true;
        edge(inputs, tick + (inCommands ? 0 : 1), button, p1, down);
    }

    // Some builds release a restored hold without another handleButton call.
    // Only close stale journal entries. A checkpoint cannot create a new click.
    void afterReset(std::vector<Input>& inputs, int tick, bool p1, bool p2) {
        if (!firstAfterReset) return;
        firstAfterReset = false;
        if (!jumpSeen[0] && !p1) edge(inputs, tick, 1, true, false);
        if (!jumpSeen[1] && !p2) edge(inputs, tick, 1, false, false);
    }

    // Vanilla pause releases the players directly. Mirror that in the file.
    void pause(std::vector<Input>& inputs, int tick) {
        for (int i = 0; i < 6; ++i) {
            if (held[i]) edge(inputs, tick + 1, i % 3 + 1, i < 3, false);
        }
    }
};
}
