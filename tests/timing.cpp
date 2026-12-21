#include "../src/Timing.hpp"

#include <cassert>

int main() {
    using namespace fw;

    std::vector<Input> macro{
        {4, 1, true, true}, {5, 1, false, true}, {7, 1, true, false},
        {8, 1, false, false}, {11, 1, true, true}, {14, 1, true, false}
    };
    assert(validInputs(macro, 24));
    auto clicks = findClicks(macro, 24, false);
    assert(clicks.size() == 3);
    assert(clicks[0].earliest == -3 && clicks[0].latest == 2);
    assert(trialInputs(macro, clicks[0], 3).empty());
    auto shifted = trialInputs(macro, clicks[0], 2);
    assert(!shifted[0].playerOne && shifted[0].tick == 5);
    assert(shifted[1].playerOne && shifted[1].tick == 6);
    assert(shifted[2].tick == 7);

    auto holds = findClicks(macro, 24, true);
    assert(holds[0].release == 2 && holds[0].latest == 3);
    shifted = trialInputs(macro, holds[0], 3);
    assert(shifted[1].tick == 7 && shifted[3].tick == 10);
    assert(trialEnd(macro, holds[0], 3, 5, 24) == 15);
    assert(trialEnd(macro, holds[0], -2, 0, 24) == 24);
    assert(trialEnd(macro, holds[0], 3, 100, 24) == 24);

    Search search;
    assert(search.next(clicks[0], 2) == -1);
    search.observe(true);
    assert(search.next(clicks[0], 2) == -2);
    search.observe(true);
    assert(search.next(clicks[0], 2) == 1);
    search.observe(true);
    assert(search.next(clicks[0], 2) == 2);
    search.observe(false);
    assert(!search.next(clicks[0], 2));
    assert(search.window.width() == 4 && search.window.earlyCapped && !search.window.lateCapped);

    auto fixed = findClicks({{1, 1, true, true}, {1, 1, true, false}}, 2, false);
    assert(fixed.size() == 1 && fixed[0].earliest == 0 && fixed[0].latest == 0);
    assert(!validInputs({{3, 1, true, true}, {2, 1, true, false}}, 3));
    assert(bucket(1) == 0 && bucket(6) == 4 && bucket(10) == 6 && bucket(11) == 7);

    // Respawning preserves the input at the checkpoint and drops the failed suffix.
    assert(checkpointTick(14, 19) == 7);
    assert(checkpointTick(0, 19) == 0);
    assert(!checkpointTick(13, 19));
    assert(!checkpointTick(40, 19));
    auto retried = macro;
    auto held = rewindInputs(retried, *checkpointTick(14, 19));
    assert(retried.size() == 3 && retried.back().tick == 7);
    assert(!held[0] && held[3]);
    retried.push_back({8, 1, true, true});
    retried.push_back({9, 1, false, false});
    held = rewindInputs(retried, *checkpointTick(14, 19));
    assert(retried.size() == 3 && !held[0] && held[3]);
    held = rewindInputs(retried, *checkpointTick(0, 7));
    assert(retried.empty() && !held[0] && !held[3]);

    auto released = macro;
    releaseAtCheckpoint(released, 6);
    assert(released.size() == 4 && released[2].tick == 7 && !released[2].down);
    assert(released[3].tick == 7 && !released[3].down && !released[3].playerOne);
    releaseAtCheckpoint(released, 6);
    assert(released.size() == 4);
    releaseAtCheckpoint(released, 0);
    assert(released.empty());

    Click wide{0, std::nullopt, -18, 18};
    Search quick;
    for (int i = 1; i <= 10; ++i) {
        assert(quick.next(wide, 12, true) == -i);
        quick.observe(true);
    }
    assert(!quick.next(wide, 12, true));
    assert(quick.window.width() == 11 && quick.window.capped());

    Search exactlyEleven;
    Click limited{0, std::nullopt, -10, 0};
    for (int i = 1; i <= 10; ++i) {
        assert(exactlyEleven.next(limited, 12, true) == -i);
        exactlyEleven.observe(true);
    }
    assert(!exactlyEleven.next(limited, 12, true));
    assert(exactlyEleven.window.width() == 11 && !exactlyEleven.window.capped());
    assert(batchUntil(56, 60, 4) == 4);
    assert(batchUntil(58, 60, 4) == 2);
    assert(batchUntil(60, 60, 4) == 1);
}
