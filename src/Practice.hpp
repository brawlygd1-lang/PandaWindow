#pragma once
#include "Timing.hpp"

namespace fw {
// Recording observes the engine's input stream. It never queues a button for
// later dispatch. The journal alone rewinds when practice restores a checkpoint.
struct PracticeRecorder {
    std::array<bool, 6> held{};
    bool inCommands = false;
    bool firstStep = true;

    void restore(std::vector<Input>& inputs, int tick) {
        releaseAtCheckpoint(inputs, tick);
        *this = {};
    }

    // Pause drains the game's pending events, then releases the players
    // directly, without going through GJBaseGameLayer::handleButton.
    void pause(std::vector<Input>& inputs, int tick) {
        for (int i = 0; i < 6; ++i) {
            if (held[i]) inputs.push_back({tick + 1, i % 3 + 1, i < 3, false});
        }
        held.fill(false);
    }

    bool observe(std::vector<Input>& inputs, int tick, int button, bool p1, bool down, bool dead) {
        if (dead) return !down; // Keep native key-up and touch-up working during death.
        Input event{tick + (inCommands ? 0 : 1), button, p1, down};
        auto& previous = held[channel(event)];
        if (previous != down) {
            inputs.push_back(event);
            previous = down;
        }
        return true;
    }
};

// Checkpoint restoration can restore the jump buffer independently of the
// current button map. A release alone can also be ignored while controls are
// locked. Only clear jump state, never velocity, position or checkpoint data.
template <class Player, class Button>
void neutralizeJump(Player* player, Button jump) {
    if (!player) return;
    auto& held = player->m_holdingButtons[1];
    if (held || player->m_jumpBuffered || player->m_statePreJump || player->m_stateJumpBuffered) {
        player->releaseButton(jump);
    }
    player->m_holdingButtons[1] = false;
    player->m_jumpBuffered = false;
    player->m_wasJumpBuffered = false;
    player->m_stateJumpBuffered = false;
    player->m_statePreJump = false;
    player->m_stateRingJump = false;
}
}
