#include "../src/KeyState.hpp"
#include <cassert>
#include <iostream>
using namespace panda;

int main() {
    KeyState s;
    auto e = [&](int k, Phase p, Action a = Action::None) { return s.event(k,p,a); };
    assert(!e(1, Phase::Press).consume);
    assert(!e(1, Phase::Release).consume);
    auto first = e(10, Phase::Press, Action::Jump);
    assert(first.consume && first.jumpDown && !first.jumpUp);
    auto repeat = e(10, Phase::Repeat, Action::Jump);
    assert(repeat.consume && !repeat.jumpDown);
    assert(!e(10, Phase::Press, Action::Jump).jumpDown);
    assert(!e(11, Phase::Press, Action::Jump).jumpDown);
    assert(!e(10, Phase::Release).jumpUp);
    assert(e(11, Phase::Release).jumpUp);
    assert(e(20, Phase::Press, Action::Next).switchBy == 1);
    assert(e(20, Phase::Repeat, Action::Next).switchBy == 0);
    assert(e(20, Phase::Release).consume);
    assert(e(21, Phase::Press, Action::Previous).switchBy == -1);
    assert(e(21, Phase::Release).consume);
    assert(e(10, Phase::Press, Action::Jump).jumpDown);
    assert(s.cancel());
    assert(!s.cancel());
    assert(e(10, Phase::Repeat, Action::Jump).consume);
    assert(!e(10, Phase::Repeat, Action::Jump).jumpDown);
    auto release = e(10, Phase::Release);
    assert(release.consume && !release.jumpUp);
    assert(e(10, Phase::Press, Action::Jump).jumpDown);
    assert(s.cancel());
    assert(e(10, Phase::Press, Action::Jump).jumpDown); // lost key-up
    assert(e(10, Phase::Release).jumpUp);
    assert(!e(10, Phase::Repeat, Action::Jump).jumpDown);
    assert(cycle(4, 0, -1) == 3);
    assert(cycle(4, 3, 1) == 0);
    assert(cycle(4, 1, 1) == 2);
    assert(cycle(4, 2, -1) == 1);
    assert(cycle(4, 99, 1) == 1);
    assert(cycle(0, 1, 1) == 0);
    // Regression: pause (with held jump), resume, pause-restart, scene
    // transition, and re-entry must not permanently disable any action.
    KeyState lifecycle;
    bool inScene = true, paused = false;
    auto input = [&](int key, Phase phase, Action action) {
        bool active = allowsInput(true, inScene, true, paused, false);
        if (!active) lifecycle.cancel();
        return lifecycle.event(key, phase, active ? action : Action::None);
    };
    assert(input(42, Phase::Press, Action::Jump).jumpDown);
    paused = true;
    assert(lifecycle.cancel());
    assert(!input(42, Phase::Repeat, Action::Jump).jumpDown);
    assert(!input(42, Phase::Release, Action::Jump).jumpUp);
    assert(!input(43, Phase::Press, Action::Next).consume);
    paused = false;  // resume
    assert(input(42, Phase::Press, Action::Jump).jumpDown);
    assert(input(42, Phase::Release, Action::Jump).jumpUp);
    assert(input(43, Phase::Press, Action::Next).switchBy == 1);
    assert(input(43, Phase::Release, Action::Next).consume);
    paused = true;
    lifecycle.cancel();
    inScene = false;  // transition during pause -> restart
    assert(!input(44, Phase::Press, Action::Previous).consume);
    paused = false;
    inScene = true;
    assert(input(44, Phase::Press, Action::Previous).switchBy == -1);
    assert(input(44, Phase::Release, Action::Previous).consume);
    assert(input(42, Phase::Press, Action::Jump).jumpDown);
    assert(input(42, Phase::Release, Action::Jump).jumpUp);
    assert(!allowsInput(false, true, true, false, false));
    assert(!allowsInput(true, true, false, false, false));
    assert(!allowsInput(true, true, true, false, true));
    std::cout << "All PandaKeys state tests passed\n";
}
