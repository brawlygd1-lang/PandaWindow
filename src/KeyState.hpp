#pragma once
#include <unordered_set>
#include <cstddef>

namespace panda {
enum class Action { None, Jump, Next, Previous };
enum class Phase { Press, Release, Repeat };
struct Result {
    bool consume = false;
    bool jumpDown = false;
    bool jumpUp = false;
    int switchBy = 0;
};

// Store physical transitions, never OS auto-repeat. A canceled press keeps
// ownership of its eventual release, but never resumes a jump on respawn.
class KeyState {
    std::unordered_set<int> consumed;
    std::unordered_set<int> jumpKeys;
public:
    Result event(int key, Phase phase, Action action) {
        if (phase == Phase::Release) {
            bool owned = consumed.erase(key) != 0;
            bool wasJump = jumpKeys.erase(key) != 0;
            return {owned || wasJump, false, wasJump && jumpKeys.empty(), 0};
        }
        if (phase == Phase::Repeat) {
            // Consume repeats of owned physical keys, even across a reset.
            // Never convert a repeat into a press.
            return {consumed.contains(key) || action != Action::None};
        }
        if (jumpKeys.contains(key)) return {true};
        // A new non-repeat press is authoritative even if the old release
        // was lost when the keyboard or window lost focus.
        consumed.erase(key);
        if (action == Action::None) return {};
        consumed.insert(key);
        if (action == Action::Jump) {
            bool first = jumpKeys.empty();
            jumpKeys.insert(key);
            return {true, first, false, 0};
        }
        return {true, false, false, action == Action::Next ? 1 : -1};
    }

    bool cancel() {
        bool wasHeld = !jumpKeys.empty();
        jumpKeys.clear();
        return wasHeld;
    }
};

// Gameplay eligibility is evaluated from the current live level for every
// event. Nothing cached at init/onExit can prevent a later resume or restart.
constexpr bool allowsInput(bool enabled, bool inScene, bool ready,
                           bool paused, bool finished) {
    return enabled && inScene && ready && !paused && !finished;
}

// Positions include the natural start (index 0). An unknown active position
// is treated as the natural start. No externally supplied index is trusted.
inline std::size_t cycle(std::size_t count, std::size_t current, int direction) {
    if (count <= 1 || direction == 0) return 0;
    if (current >= count) current = 0;
    if (direction > 0) return current + 1 == count ? 0 : current + 1;
    return current == 0 ? count - 1 : current - 1;
}
} // namespace panda
