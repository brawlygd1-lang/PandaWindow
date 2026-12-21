#pragma once
#include "Timing.hpp"

namespace fw {
// Recording observes the engine's input stream. It never queues a button for
// later dispatch. The journal alone rewinds when practice restores a checkpoint.
struct PracticeRecorder {
    // A touch or keyboard key held across the reset may generate repeat
    // notifications. Keep the gate per lane and open it on release, even
    // if the release arrives during the same physics tick as the next tap.
    std::array<bool, 2> carried{};

    void poll(bool p1, bool p2) {
        carried[0] = carried[0] && p1;
        carried[1] = carried[1] && p2;
    }

    std::array<bool, 6> held{};
    bool inCommands = false;
    std::array<bool, 2> awaitingPress{};
    std::array<bool, 2> fromDevice{};

    // Only infer a missing release if we actually observed the corresponding
    // physical key/touch. Software inputs have no UILayer state to consult.
    bool missingRelease(int i, bool physical) const {
        return fromDevice[i] && held[3 * i] && !physical;
    }

    void restore(std::vector<Input>& inputs, int tick) {
        releaseAtCheckpoint(inputs, tick);
        *this = {};
        awaitingPress.fill(true);
    }

    // Pause drains the game's pending events, then releases the players
    // directly, without going through GJBaseGameLayer::handleButton.
    void pause(std::vector<Input>& inputs, int tick) {
        for (int i = 0; i < 6; ++i) {
            if (held[i]) inputs.push_back({tick + 1, i % 3 + 1, i < 3, false});
        }
        held.fill(false);
        carried.fill(false);
        fromDevice.fill(false);
        awaitingPress.fill(true);
    }

    bool observe(std::vector<Input>& inputs, int tick, int button, bool p1, bool down, bool dead, bool physical = false) {
        if (button == 1) {
            auto& blocked = carried[p1 ? 0 : 1];
            if (!down) blocked = false;
            if (blocked) return false;
        }
        if (dead) return !down; // Keep native key-up and touch-up working during death.
        Input event{tick + (inCommands ? 0 : 1), button, p1, down};
        auto& previous = held[channel(event)];
        if (down && previous) return false;
        if (button == 1) {
            int i = p1 ? 0 : 1;
            if (down) awaitingPress[i] = false;
            fromDevice[i] = down && physical;
        }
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
