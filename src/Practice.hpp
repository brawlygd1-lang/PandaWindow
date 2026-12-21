#pragma once
#include "Timing.hpp"

namespace fw {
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
