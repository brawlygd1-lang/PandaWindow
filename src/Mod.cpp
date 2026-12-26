#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/StartPosObject.hpp>
#include <Geode/binding/PlayerObject.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <algorithm>
#include <bit>
#include <optional>
#include <vector>
#include "KeyState.hpp"

using namespace geode::prelude;
namespace {
panda::KeyState keys;
// A pointer here owns only an outstanding PandaKeys jump. It is never
// used to decide whether a level may receive custom keyboard input.
PlayLayer* jumpOwner = nullptr;
std::optional<double> lastPress;
bool enabled = true;
std::vector<Keybind> jumpBinds, nextBinds, previousBinds;

void syncSettings() {
    auto mod = Mod::get();
    enabled = mod->getSettingValue<bool>("enabled");
    jumpBinds = mod->getSettingValue<std::vector<Keybind>>("jump");
    nextBinds = mod->getSettingValue<std::vector<Keybind>>("next");
    previousBinds = mod->getSettingValue<std::vector<Keybind>>("previous");
}

bool isCurrentLevel(PlayLayer* p) {
    return p && PlayLayer::get() == p;
}

bool isInGameScene(PlayLayer* p) {
    if (!p) return false;
    // A pause/restart can change Cocos' running flag transiently. Check
    // the actual scene hierarchy as well, not a cached "attached" pointer.
    auto scene = CCDirector::sharedDirector()->getRunningScene();
    if (scene) {
        for (CCNode* node = p; node; node = node->getParent()) {
            if (node == scene) return true;
        }
    }
    return p->isRunning();
}

// Only remove the queued press that PandaKeys itself produced, not touches,
// movement input, or any other mod's entire command queue.
void cancelJump(PlayLayer* p) {
    if (!p || p != jumpOwner) return;
    bool held = keys.cancel();
    // Relinquish ownership before calling game methods (hooks can reenter).
    jumpOwner = nullptr;
    auto pending = lastPress;
    lastPress.reset();
    if (!held) return;
    if (pending) {
        auto timestamp = *pending;
        std::erase_if(p->m_queuedButtons, [timestamp](auto const& cmd) {
            return cmd.m_isPush && !cmd.m_isPlayer2 &&
                static_cast<int>(cmd.m_button) == 1 &&
                cmd.m_timestamp == timestamp;
        });
    }
    if (p->m_player1) p->handleButton(false, 1, true);
}

void discardOtherLevel(PlayLayer* p) {
    // Never dereference a pointer left behind by a level that was destroyed.
    if (jumpOwner && jumpOwner != p) {
        keys.cancel();
        lastPress.reset();
        jumpOwner = nullptr;
    }
}

bool canPlay(PlayLayer* p) {
    if (!isCurrentLevel(p)) return false;
    // Only the live level and its own pause state control gameplay shortcuts.
    // The global IME / capture flags are not reliable indicators of gameplay
    // after Android closes a pause menu. Pause/settings already block input.
    return panda::allowsInput(enabled, isInGameScene(p), p->m_player1 && p->m_uiLayer,
        p->m_isPaused, p->m_hasCompletedLevel || p->m_levelEndAnimationStarted);
}

int match(std::vector<Keybind> const& binds, KeyboardInputData const& data) {
    int score = -1;
    for (auto const& bind : binds) {
        if (bind.key != data.key || bind.key == KEY_None || bind.key == KEY_Unknown) continue;
        auto required = bind.modifiers.value;
        if ((data.modifiers.value & required) != required) continue;
        score = std::max(score, std::popcount(static_cast<unsigned>(required)));
    }
    return score;
}

panda::Action wanted(PlayLayer* p, KeyboardInputData const& data) {
    if (!canPlay(p)) return panda::Action::None;
    // Most specific chord wins. With an exact duplicate, jump wins,
    // then next, then previous, so one key cannot cause two actions.
    int j = match(jumpBinds, data);
    int n = match(nextBinds, data);
    int b = match(previousBinds, data);
    if (std::max({j, n, b}) < 0) return panda::Action::None;
    if (j >= n && j >= b)
        return p->m_player1->m_isDead ? panda::Action::None : panda::Action::Jump;
    // Do not intercept navigation keys on ordinary levels without Start Pos.
    if (!p->m_startPosObjects || p->m_startPosObjects->count() == 0)
        return panda::Action::None;
    return n >= b ? panda::Action::Next : panda::Action::Previous;
}

void switchPosition(PlayLayer* p, int dir) {
    if (!canPlay(p) || !p->m_startPosObjects || p->m_startPosObjects->count() == 0) return;
    auto array = p->getStartPosObjectsForCurrentMode();
    if (!array || array->count() == 0) return;
    std::vector<StartPosObject*> positions;
    positions.reserve(array->count() + 1);
    for (unsigned i = 0; i < array->count(); ++i) {
        auto pos = static_cast<StartPosObject*>(array->objectAtIndex(i));
        if (pos && std::find(positions.begin(), positions.end(), pos) == positions.end())
            positions.push_back(pos);
    }
    if (positions.empty()) return;
    std::stable_sort(positions.begin(), positions.end(), [](auto a, auto b) {
        auto x = a->getPositionX(), y = b->getPositionX();
        return x == y ? a->getPositionY() < b->getPositionY() : x < y;
    });
    positions.insert(positions.begin(), nullptr);
    auto found = std::find(positions.begin(), positions.end(), p->m_startPosObject);
    if (found == positions.end() && p->m_startPosObject != nullptr) return;
    auto index = static_cast<std::size_t>(found - positions.begin());
    auto target = positions[panda::cycle(positions.size(), index, dir)];
    if (target == p->m_startPosObject) return;
    cancelJump(p);
    // The game's own switch handles Start Pos settings, retain/release,
    // checkpoint reset, camera, test mode and music synchronization.
    p->switchToStartPosObject(target);
}

bool onKeyboard(KeyboardInputData& data) {
    auto p = PlayLayer::get();
    discardOtherLevel(p);
    bool playing = canPlay(p);
    if (!playing) cancelJump(p);
    auto action = playing ? wanted(p, data) : panda::Action::None;
    auto phase = data.action == KeyboardInputData::Action::Release ? panda::Phase::Release :
        data.action == KeyboardInputData::Action::Repeat ? panda::Phase::Repeat : panda::Phase::Press;
    auto result = keys.event(static_cast<int>(data.key), phase, action);
    if (result.jumpDown && playing) {
        jumpOwner = p;
        lastPress = data.timestamp;
        p->queueButton(1, true, false, data.timestamp);
    }
    if (result.jumpUp && jumpOwner == p && playing) {
        jumpOwner = nullptr;
        lastPress.reset();
        p->queueButton(1, false, false, data.timestamp);
    }
    if (result.switchBy && playing) switchPosition(p, result.switchBy);
    // Preserve Cocos modifier state even when a physical key is consumed.
    if (result.consume) {
        if (auto d = CCKeyboardDispatcher::get()) {
            auto m = data.modifiers.value;
            d->updateModifierKeys(m & KeyboardModifier::Shift, m & KeyboardModifier::Control,
                                  m & KeyboardModifier::Alt, m & KeyboardModifier::Super);
        }
    }
    return result.consume;
}
}

class $modify(PandaKeysPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        keys.cancel();
        lastPress.reset();
        jumpOwner = nullptr;
        syncSettings();
        return true;
    }
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        if (jumpOwner == this && m_player1 && (m_player1->m_isDead ||
            (m_player2 && m_player2->m_isDead))) cancelJump(this);
    }
    void resetLevel() {
        cancelJump(this);
        PlayLayer::resetLevel();
    }
    void resetLevelFromStart() {
        cancelJump(this);
        PlayLayer::resetLevelFromStart();
    }
    void pauseGame(bool unfocused) {
        cancelJump(this);
        PlayLayer::pauseGame(unfocused);
    }
    void resume() {
        cancelJump(this);
        PlayLayer::resume();
        // No permanent registration flag can survive the pause. First new
        // key press is accepted from the current, unpaused PlayLayer.
        syncSettings();
    }
    void resumeAndRestart(bool fromStart) {
        cancelJump(this);
        PlayLayer::resumeAndRestart(fromStart);
        syncSettings();
    }
    void levelComplete() {
        cancelJump(this);
        PlayLayer::levelComplete();
    }
    void onQuit() {
        cancelJump(this);
        PlayLayer::onQuit();
    }
    void onExit() {
        cancelJump(this);
        // onExit may be part of a transition. Do not permanently disable keys.
        PlayLayer::onExit();
    }
};

$execute {
    syncSettings();
    listenForSettingChanges<bool>("enabled", [](bool) {
        cancelJump(PlayLayer::get());
        syncSettings();
    });
    auto changed = [](std::vector<Keybind> const&) {
        cancelJump(PlayLayer::get());
        syncSettings();
    };
    listenForSettingChanges<std::vector<Keybind>>("jump", changed);
    listenForSettingChanges<std::vector<Keybind>>("next", changed);
    listenForSettingChanges<std::vector<Keybind>>("previous", changed);
    // Geode 6.1 dispatches this event for Android physical keyboard and Windows.
    // Earlier event priority avoids a second native input from the same key.
    KeyboardInputEvent().listen(onKeyboard, -1000).leak();
}
