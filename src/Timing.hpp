#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace fw {
constexpr int ticksPerSecond = 240;
constexpr int maxTicks = 10 * 60 * ticksPerSecond;
constexpr std::size_t maxInputs = 20000;

struct Input {
    int tick;
    int button;
    bool playerOne;
    bool down;
};

struct Click {
    std::size_t press;
    std::optional<std::size_t> release;
    int earliest;
    int latest;
    std::size_t number = 0; // 1-based press number, shared with its own release
    bool lift = false;
};

enum class Disposition { Measured, NonWave };

struct Window {
    int early = 0;
    int late = 0;
    bool earlyCapped = false;
    bool lateCapped = false;
    Disposition disposition = Disposition::Measured;

    bool visible() const {
        return disposition == Disposition::Measured && !capped() && width() >= 1 && width() <= 10;
    }

    int width() const { return early + late + 1; }
    bool capped() const { return earlyCapped || lateCapped; }
};

inline int channel(Input const& input) {
    return (input.playerOne ? 0 : 3) + input.button - 1;
}

inline std::optional<int> checkpointTick(unsigned int commandIndex, int recordedTick) {
    // GD advances the command index by two per full physics step.
    if (recordedTick < 0 || commandIndex % 2 != 0 || commandIndex / 2 > static_cast<unsigned int>(recordedTick)) {
        return std::nullopt;
    }
    return static_cast<int>(commandIndex / 2);
}

inline std::array<bool, 6> rewindInputs(std::vector<Input>& inputs, int tick) {
    auto end = std::upper_bound(inputs.begin(), inputs.end(), tick,
        [](int value, Input const& input) { return value < input.tick; });
    inputs.erase(end, inputs.end());

    std::array<bool, 6> held{};
    for (auto const& input : inputs) held[channel(input)] = input.down;
    return held;
}

inline int batchUntil(int tick, int boundary, int limit) {
    return std::clamp(boundary - tick, 1, limit);
}

inline bool validInputs(std::vector<Input> const& inputs, int endTick) {
    if (inputs.empty() || inputs.size() > maxInputs || endTick < 1 || endTick > maxTicks) {
        return false;
    }
    int previous = 1;
    for (auto const& input : inputs) {
        if (input.tick < previous || input.tick > endTick || input.button < 1 || input.button > 3) {
            return false;
        }
        previous = input.tick;
    }
    return true;
}

inline std::vector<Click> findClicks(std::vector<Input> const& inputs, int endTick, bool moveRelease, bool lifts = false) {
    // Neighbouring events on the same button bound how far the press can move.
    // Events from the other player keep their original order and timing.
    std::optional<std::size_t> next[6]{};
    std::optional<std::size_t> following[6]{};
    int previous[6]{};
    std::size_t held[6]{}, number = 0;
    std::vector<Click> clicks;
    std::vector<std::optional<std::size_t>> nextEvent(inputs.size());
    std::vector<std::optional<std::size_t>> eventAfterNext(inputs.size());
    for (std::size_t i = inputs.size(); i-- > 0;) {
        auto key = channel(inputs[i]);
        nextEvent[i] = next[key];
        eventAfterNext[i] = following[key];
        following[key] = next[key];
        next[key] = i;
    }
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        auto const& input = inputs[i];
        auto key = channel(input);
        if (input.down && input.button == 1) {
            auto nextSame = nextEvent[i];
            auto paired = moveRelease && nextSame && !inputs[*nextSame].down
                ? nextSame : std::nullopt;
            auto barrier = paired ? eventAfterNext[i] : nextSame;
            int lastMovingTick = paired ? inputs[*paired].tick : input.tick;
            int lower = std::max(1, previous[key] + 1) - input.tick;
            int upper = (barrier ? inputs[*barrier].tick - 1 : endTick) - lastMovingTick;
            held[key] = ++number;
            clicks.push_back({i, paired, std::min(0, lower), std::max(0, upper), number, false});
        } else if (lifts && input.button == 1 && !input.down && held[key]) {
            // Shift the up edge independently. Do not cross the originating
            // press or the next event on this lane, even with dual controls.
            int lower = previous[key] + 1 - input.tick;
            int upper = (nextEvent[i] ? inputs[*nextEvent[i]].tick - 1 : endTick) - input.tick;
            clicks.push_back({i, {}, std::min(0, lower), std::max(0, upper), held[key], true});
            held[key] = 0;
        }
        previous[key] = input.tick;
    }
    return clicks;
}

// Keep a working copy for the scan. Undo only the last reordered interval.
// reset() also runs when the verified baseline replaces an equal-sized macro.
struct TrialBuffer {
    std::vector<Input> events;
    std::size_t first = 0, last = 0;

    void reset(std::vector<Input> const& original) {
        events = original;
        first = last = 0;
    }

    void change(std::vector<Input> const& original, Click const& click, int offset) {
        if (offset < click.earliest || offset > click.latest) {
            events.clear();
            first = last = 0;
            return;
        }
        if (events.size() != original.size()) reset(original);
        if (first < last)
            std::copy(original.begin() + first, original.begin() + last, events.begin() + first);
        auto release = click.release.value_or(click.press);
        first = click.press;
        last = release + 1;
        events[first].tick += offset;
        if (click.release) events[release].tick += offset;
        // Move across adjacent events only. Equal ticks retain their file order.
        if (offset < 0) {
            while (first && events[first - 1].tick > events[click.press].tick) --first;
        } else {
            while (last < events.size() && events[last].tick < events[release].tick) ++last;
        }
        if (last - first > 1) {
            std::stable_sort(events.begin() + first, events.begin() + last,
                [](auto const& a, auto const& b) { return a.tick < b.tick; });
        }
    }
};

inline void prepareTrial(std::vector<Input>& changed, std::vector<Input> const& original,
    Click const& click, int offset) {
    TrialBuffer trial;
    trial.change(original, click, offset);
    changed.swap(trial.events);
}

inline std::vector<Input> trialInputs(std::vector<Input> const& original, Click const& click, int offset) {
    std::vector<Input> changed;
    prepareTrial(changed, original, click, offset);
    return changed;
}

inline int trialEnd(std::vector<Input> const& original, Click const& click,
    int offset, int lookahead, int endTick) {
    if (lookahead == 0) {
        return endTick;
    }
    int tick = original[click.release.value_or(click.press)].tick;
    return std::min(endTick, tick + std::max(0, offset) + lookahead);
}

inline bool inRange(Click const& c, int first, int last) {
    return c.number >= static_cast<std::size_t>(first) &&
        (!last || c.number <= static_cast<std::size_t>(last));
}

inline int soundIndex(int width) { return std::clamp(width, 1, 11) - 1; }

inline int bucket(int width) {
    if (width <= 4) return width - 1;
    if (width <= 6) return 4;
    if (width <= 8) return 5;
    if (width <= 10) return 6;
    return 7;
}

struct Search {
    int side = -1;
    int distance = 1;
    Window window;

    // Try outward from the reference click, stopping at the first failure on each side.
    std::optional<int> next(Click const& click, int radius, bool quick = false) {
        if (quick && side <= 1 && window.width() >= 11) {
            if (side < 0) window.earlyCapped |= window.early < -click.earliest;
            window.lateCapped |= window.late < click.latest;
            side = 3;
        }
        while (side <= 1) {
            int available = side < 0 ? -click.earliest : click.latest;
            if (distance <= std::min(available, radius)) {
                return side * distance;
            }
            if (distance > radius && available > radius) {
                if (side < 0) window.earlyCapped = true;
                else window.lateCapped = true;
            }
            advanceSide();
        }
        return std::nullopt;
    }

    void observe(bool survived) {
        if (!survived) {
            advanceSide();
            return;
        }
        if (side < 0) window.early = distance;
        else window.late = distance;
        ++distance;
    }

private:
    void advanceSide() {
        side += 2;
        distance = 1;
    }
};
}
