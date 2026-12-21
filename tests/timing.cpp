#include "../src/Practice.hpp"
#include "../src/Cues.hpp"
#include <map>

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

    // Repeated deaths while holding jump, including release before respawn.
    struct Player {
        std::map<int, bool> m_holdingButtons{{1, true}};
        bool m_jumpBuffered = true, m_wasJumpBuffered = true, m_stateJumpBuffered = true;
        bool m_statePreJump = true, m_stateRingJump = true;
        int releases = 0;
        void releaseButton(int button) {
            assert(button == 1);
            ++releases; // A locked player can ignore the native release.
        }
    };
    auto checkNeutral = [](Player const& p) {
        assert(!p.m_holdingButtons.at(1) && !p.m_jumpBuffered && !p.m_wasJumpBuffered);
        assert(!p.m_stateJumpBuffered && !p.m_statePreJump && !p.m_stateRingJump);
    };
    PracticeRecorder recorder;
    std::vector<Input> route;
    assert(recorder.observe(route, 3, 1, true, true, false));
    for (int retry = 0; retry < 200; ++retry) {
        Player p1, p2;
        neutralizeJump(&p1, 1);
        neutralizeJump(&p2, 1);
        checkNeutral(p1);
        checkNeutral(p2);
        neutralizeJump(&p1, 1);
        assert(p1.releases == 1);
        assert(recorder.observe(route, 20, 1, true, false, true));
        assert(!recorder.observe(route, 20, 1, true, true, true));
        recorder.restore(route, 5);
        assert(route.size() == 2 && route.front().tick == 4 && route.back().tick == 6 && !route.back().down);
        assert(!recorder.held[0] && !recorder.held[3]);
        assert(recorder.observe(route, 5, 1, true, false, false)); // late up
        assert(route.size() == 2);
        assert(recorder.observe(route, 5, 1, true, true, false)); // immediate fresh press
        assert(route.size() == 3 && route.back().tick == 6 && route.back().down);
        recorder.inCommands = true;
        assert(!recorder.observe(route, 6, 1, true, true, false));
        assert(route.size() == 3);
        assert(recorder.observe(route, 6, 1, true, false, false));
        assert(recorder.observe(route, 6, 1, false, true, false));
        assert(route.size() == 5 && route.back().tick == 6 && !route.back().playerOne);
        assert(validInputs(route, 6));
    }
    recorder.restore(route, 0);
    assert(route.empty() && !recorder.held[0] && !recorder.held[3]);
    // Pause flushes an event for the next tick, then releases both players.
    recorder.observe(route, 2, 1, true, true, false);
    recorder.observe(route, 2, 1, false, true, false);
    recorder.pause(route, 2);
    recorder.pause(route, 2);
    assert(route.size() == 4 && !route[2].down && !route[3].down);
    assert(route[2].playerOne && !route[3].playerOne && validInputs(route, 3));
    recorder.observe(route, 3, 1, true, true, false);
    assert(route.size() == 5 && route.back().down);
    recorder.restore(route, 1);
    assert(route.empty());
    Player checkpoint;
    checkpoint.m_holdingButtons[1] = false;
    neutralizeJump(&checkpoint, 1);
    checkNeutral(checkpoint);
    assert(checkpoint.releases == 1);

    // An old keyboard repeat must not jump on respawn. P2 and a new
    // press in the exact same tick as the release still work.
    recorder.carried = {true, false};
    assert(!recorder.observe(route, 0, 1, true, true, false));
    assert(recorder.observe(route, 0, 1, false, true, false));
    assert(recorder.observe(route, 0, 1, true, false, false));
    assert(recorder.observe(route, 0, 1, true, true, false));
    assert(route.size() == 2 && !route.front().playerOne && route.back().playerOne);
    recorder.restore(route, 0);
    recorder.carried = {true, true};
    recorder.poll(false, true);
    assert(recorder.observe(route, 1, 1, true, true, false));
    assert(!recorder.observe(route, 1, 1, false, true, false));
    recorder.pause(route, 1);
    assert(!recorder.carried[1]);

    recorder.restore(route, 0);
    assert(recorder.awaitingPress[0] && recorder.awaitingPress[1]);
    recorder.inCommands = true;
    assert(recorder.observe(route, 1, 1, true, true, false, true));
    assert(!recorder.awaitingPress[0] && recorder.awaitingPress[1]);
    assert(!recorder.missingRelease(0, true));
    assert(recorder.missingRelease(0, false));
    assert(recorder.observe(route, 2, 1, true, false, false));
    assert(!recorder.missingRelease(0, false));
    assert(recorder.observe(route, 3, 1, true, true, false));
    assert(!recorder.missingRelease(0, false)); // external control has no physical signal
    assert(validInputs(route, 3));

    // A false raw flag in solo or shared dual still targets the visible cube.
    assert(primaryLane(false, false, false));
    assert(primaryLane(false, false, true));
    assert(primaryLane(false, true, false));
    assert(!primaryLane(false, true, true));
    assert(primaryLane(true, true, true));
    JumpCue cue;
    Pose air{100, 40, 1, true, false, false};
    Pose floor{128, 15, 1, false, false, false};
    Pose rise{129, 19, 2, true, true, false};
    assert(!cue.press({20, air, {1, 0}}, true));
    assert(!cue.step(21, floor, false));
    auto jump = cue.step(22, rise, false);
    assert(jump && jump->tick == 22 && jump->start.x == 128 && jump->start.y == 15);
    assert(jump->window.width() == 2 && !cue.step(23, rise, false));
    auto exact = cue.press({30, air, {}}, false);
    assert(exact && exact->tick == 30 && exact->start.x == 100);
    assert(cue.press({31, floor, {}}, true)->start.x == 128);
    assert(!cue.press({32, air, {}}, true));
    cue.released = true;
    assert(cue.step(33, air, false)->tick == 32 && !cue.finish());
    assert(!cue.press({34, air, {}}, true));
    auto orb = air;
    orb.ring = true;
    assert(cue.step(35, orb, false)->tick == 35);
    assert(!cue.press({36, air, {}}, true));
    assert(cue.step(37, floor, true)->tick == 36);
    for (int i=0; i<8; ++i) {
        constexpr int widths[] = {1, 2, 3, 4, 6, 8, 10, 11};
        assert(bucket(widths[i]) == i);
    }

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
