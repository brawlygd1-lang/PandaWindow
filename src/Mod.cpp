#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/fmod/fmod.hpp>
#include <thread>
#include <future>
#include <atomic>
#include "Media.hpp"
#include "AudioClip.hpp"
#include "AndroidSound.hpp"

#include "Replay.hpp"
#include "Practice.hpp"
#include "Cues.hpp"
#include "Scan.hpp"

#include <array>
#include <chrono>
#include <deque>

using namespace geode::prelude;

namespace {
using Clock = std::chrono::steady_clock;
constexpr double stepTime = 1.0 / fw::ticksPerSecond;
constexpr int sampleEvery = 60;

enum class Mode { Idle, Record, Baseline, Trial, Showcase };
enum class Action { Record, Save, Analyze, Showcase, Import, Export, Stop, Report, Audio };

const std::array<ccColor3B, 7> colors{{
    {255, 106, 101}, {255, 170, 90}, {255, 226, 109}, {241, 241, 251},
    {133, 245, 161}, {105, 209, 255}, {179, 153, 255}
}};
constexpr std::array<char const*, 7> bands{"1", "2", "3", "4", "5-6", "7-8", "9-10"};

struct TrailPoint {
    int tick;
    CCPoint position;
};
struct Marker {
    int tick;
    CCPoint position;
    fw::Window window;
    bool lift = false;
};

fw::Options settings() {
    auto* mod = Mod::get();
    return {
        static_cast<int>(mod->getSettingValue<int64_t>("radius")),
        static_cast<int>(mod->getSettingValue<int64_t>("lookahead")),
        mod->getSettingValue<bool>("move-release"),
        static_cast<int>(mod->getSettingValue<int64_t>("first-click")),
        static_cast<int>(mod->getSettingValue<int64_t>("last-click")),
        mod->getSettingValue<bool>("quick-measure")
    };
}

bool allowed(PlayLayer* play) {
    return play && play->m_level && !play->m_isPlatformer;
}

void alert(std::string const& message) {
    FLAlertLayer::create("Frame Window Showcase", message, "OK")->show();
}

std::uint64_t levelKey(PlayLayer* play) {
    auto const& data = play->m_level->m_levelString;
    if (data.empty()) return fw::fingerprint(play->m_level->m_levelName);
    return fw::fingerprint(std::string_view(data.data(), data.size()));
}

fw::Sample sample(PlayLayer* play, int tick) {
    auto const& p1 = play->m_player1->getPosition();
    auto const& p2 = play->m_player2 ? play->m_player2->getPosition() : CCPoint{};
    return {tick, p1.x, p1.y, p2.x, p2.y, play->m_gameState.m_isDualMode};
}

ccColor4F rgba(ccColor3B color, float alpha = 1.f) {
    return {color.r / 255.f, color.g / 255.f, color.b / 255.f, alpha};
}

// Read-only snapshots. The pause panel can show the last attempt without
// changing the HUD, writing to disk or tracking touch coordinates.
bool jumpHeld(PlayerObject const* player) {
    if (!player) return false;
    auto const& buttons = player->m_holdingButtons;
    auto it = buttons.find(1);
    return it != buttons.end() && it->second;
}

struct InputSnapshot {
    int tick = -1;
    bool touch = false, key = false, held = false, buffered = false, recorded = false;
    std::size_t queue = 0;

    std::string line(char const* label) const {
        if (tick < 0) return fmt::format("{}  -", label);
        return fmt::format("{}  t{}  T{} K{} B{} S{} M{} Q{}", label, tick,
            int(touch), int(key), int(held), int(buffered), int(recorded), queue);
    }
};

// A rolling point and one earlier fallback. Never keep a snapshot per click.
struct Backup {
    Ref<CheckpointObject> point = nullptr;
    int tick = 0;
    uint64_t seed = 0;
    unsigned command = 0;
    double delta = 0;
};
struct ScanFrame {
    fw::Sample position;
    double velocity, velocity2;
    unsigned state, state2;
};
unsigned playerState(PlayerObject* p) {
    if (!p) return 0;
    return unsigned(jumpHeld(p)) | (unsigned(p->m_isUpsideDown) << 1)
        | (unsigned(p->m_isOnGround) << 2) | (unsigned(p->m_isDashing) << 3)
        | (unsigned(p->m_isShip) << 4) | (unsigned(p->m_isDart) << 5)
        | (unsigned(p->m_isBall) << 6) | (unsigned(p->m_isRobot) << 7)
        | (unsigned(p->m_isBird) << 8) | (unsigned(p->m_isSpider) << 9)
        | (unsigned(p->m_isSwing) << 10) | (unsigned(p->m_jumpBuffered) << 11);
}

// Only exact windows up to ten get a cue.
// Counter colors stay grouped even when the adjacent clicks sound different.
constexpr std::array<char const*, 10> soundWidths{"1","2","3","4","5","6","7","8","9","10"};
std::string customKey(int band) {
    return fmt::format("custom-window-{}", band);
}

std::string defaultPath(int band) {
    return (Mod::get()->getResourcesDir() / fmt::format("window-{}.wav", fw::bucket(band + 1))).string();
}

std::filesystem::path wavePath(std::string const& name) {
    return std::filesystem::u8path((Mod::get()->getSaveDir() / name).string());
}

// Persist the assignment immediately, even if the game is later force-closed.
auto slotPath(int band) {
    return Mod::get()->getSaveDir() / fmt::format("sound-slot-{}.txt", band);
}

std::string customName(int band) {
    auto slot = file::readString(slotPath(band));
    auto name = slot.isOk() ? slot.unwrap() :
        Mod::get()->getSavedValue<std::string>(customKey(band), std::string{});
    if (name.starts_with(fmt::format("cue-{}-", band)) && name.ends_with(".wav") &&
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-.") == std::string::npos)
        return name;
    return {};
}

bool setCustomSound(int band, std::string const& name) {
    auto old = customName(band);
    auto* mod = Mod::get();
    if (file::writeStringSafe(slotPath(band), name.empty() ? std::string("original") : name).isErr())
        return false;
    mod->setSavedValue<std::string>(customKey(band), name);
    if (!old.empty() && old != name) {
        std::error_code ec;
        std::filesystem::remove(wavePath(old), ec);
    }
    return true;
}

// FMOD_CREATESAMPLE copies the WAV. No temporary file, asset-path lookup,
// async game preload or disk access at the moment of a click.
struct CustomVoice {
    struct Release {
        void operator()(FMOD::Sound* s) const { s->release(); }
    };
    std::unique_ptr<FMOD::Sound, Release> sample;
#ifdef __ANDROID__
    std::shared_ptr<const std::vector<int16_t>> pcm;
#endif
    bool personal = false;

    bool ready() const {
#ifdef __ANDROID__
        if (pcm && !pcm->empty()) return true;
#endif
        return bool(sample);
    }

    std::string load(std::string bytes) {
        auto error = fw::prepareWave(bytes);
        if (!error.empty()) return error;
        fw::trimCueLead(bytes);
#ifdef __ANDROID__
        if (fw::AndroidSound::get().warmup()) {
            pcm = std::make_shared<const std::vector<int16_t>>(fw::pcm48(bytes));
            if (!pcm->empty()) return {};
        }
        pcm.reset();
#endif
        auto* system = FMODAudioEngine::sharedEngine()->m_system;
        FMOD_CREATESOUNDEXINFO info{};
        info.cbsize = sizeof(info);
        info.length = static_cast<unsigned>(bytes.size());
        FMOD::Sound* next = nullptr;
        if (!system || system->createSound(bytes.data(), FMOD_OPENMEMORY | FMOD_CREATESAMPLE | FMOD_2D,
            &info, &next) != FMOD_OK || !next) return "No se pudo cargar el sonido en FMOD.";
        sample.reset(next);
        return {};
    }

    std::string play(bool critical = false) const {
        auto* engine = FMODAudioEngine::sharedEngine();
        float volume = std::clamp(float(Mod::get()->getSettingValue<int64_t>("cue-volume")) / 100.f, 0.f, 1.f);
        if (!(volume > 0.f)) return "Sube Volumen PandaWindow en ajustes.";
#ifdef __ANDROID__
        if (pcm && !pcm->empty()) return fw::AndroidSound::get().play(pcm, volume, critical);
#else
        (void)critical;
#endif
        FMOD::Channel* channel = nullptr;
        if (!sample || !engine->m_system ||
            engine->m_system->playSound(sample.get(), nullptr, true, &channel) != FMOD_OK || !channel)
            return "FMOD no pudo iniciar el sonido.";
        if (channel->setVolume(volume) != FMOD_OK || channel->setPaused(false) != FMOD_OK) {
            channel->stop();
            return "FMOD no pudo activar el sonido.";
        }
        return {};
    }
};

struct Session {
    PlayLayer* owner = nullptr;
    Mode mode = Mode::Idle;
    std::optional<Action> request;
    std::optional<fw::Replay> imported;
    fw::Replay replay;
    fw::Options options{};
    fw::Results results;
    std::vector<fw::Click> clicks;
    fw::TrialBuffer trial;
    fw::PracticeClock practiceClock;
    int speed = 100, countScale = 100;
    FMOD::ChannelGroup* scaledGroup = nullptr;
    float normalPitch = 1.f, appliedPitch = 1.f;

    void restorePitch() {
        if (!scaledGroup) return;
        auto* group = FMODAudioEngine::sharedEngine()->m_backgroundMusicChannel;
        float pitch = 0;
        if (group == scaledGroup && group->getPitch(&pitch) == FMOD_OK &&
            std::abs(pitch - appliedPitch) < .001f) group->setPitch(normalPitch);
        scaledGroup = nullptr;
    }

    void syncPracticeMusic() {
        if (speed == 100) { restorePitch(); return; }
        auto* group = FMODAudioEngine::sharedEngine()->m_backgroundMusicChannel;
        if (!group || scaledGroup == group) return;
        scaledGroup = nullptr;
        if (group->getPitch(&normalPitch) != FMOD_OK) return;
        appliedPitch = normalPitch * (speed / 100.f);
        if (group->setPitch(appliedPitch) == FMOD_OK) scaledGroup = group;
    }

    fw::ShowcaseMonitor monitor;
    fw::PracticeRecorder recorder;
    InputSnapshot deathState, restoredState, firstState, liveState;

    InputSnapshot snapshot() const {
        auto* ui = owner->m_uiLayer;
        auto* player = owner->m_player1;
        return {tick, ui && (ui->m_p1TouchId != -1 || ui->m_p2TouchId != -1),
            ui && (ui->m_p1Jumping || ui->m_p2Jumping), jumpHeld(player),
            player && player->m_jumpBuffered, recorder.held[0], owner->m_queuedButtons.size()};
    }

    std::string report() const {
        if (mode == Mode::Showcase) {
            if (replay.proof.empty()) return "Vista previa sin trayectoria de referencia.";
            auto audio = !hasMeasurements ? std::string("Sin mediciones") :
                sounds[0].empty() ? std::string("Sonido desactivado") :
                !soundProblem.empty() ? soundProblem :
                fmt::format("1 f: {} | 2 f: {}", voices[0].personal ? "personal" : "original",
                    voices[1].personal ? "personal" : "original");
            return fmt::format("Showcase  |  Tick {}\nMuestras con desvio: {} de {}\n"
                "Primera diferencia: {}\nMaximo consecutivo: {}\nDiferencias en dual: {}\n{}",
                tick, monitor.differences, monitor.checked,
                monitor.differences ? std::to_string(monitor.firstTick) : std::string("-"),
                monitor.longest, monitor.dualChanges, audio);
        }
        return fmt::format("PandaWindow 1.7.0  |  P1\n{}\n{}\n{}\n{}\nT toque / K tecla / B boton\nS salto / M macro / Q cola",
            deathState.line("Muerte"), restoredState.line("Retorno"),
            firstState.line("Paso 1"), liveState.line("Ultimo"));
    }
    fw::Search search;
    std::uint64_t key = 0;
    std::uint64_t replayKey = 0;
    std::size_t runInput = 0;
    std::size_t proofIndex = 0;
    std::size_t currentClick = 0;
    std::size_t scanEnd = 0;
    std::size_t displayClick = 0;
    int tick = 0;
    int stepsWithoutTick = 0;
    int trialOffset = 0;
    int trialStop = 0;
    int trialChange = 0;
    int trialPress = 0;
    int scanBudgetMs = 5;
    fw::ScanProgress progress;
    Clock::time_point lastScanFrame{};
    Ref<CheckpointObject> anchor = nullptr;
    std::vector<ScanFrame> reference;
    int anchorTick = 0, nextAnchor = 0;
    uint64_t anchorSeed = 0;
    bool turbo = false;
    fw::SimRate rate;
    fw::AnchorRecovery recovery;
    unsigned checkpointHits = 0;
    char const* anchorStatus = "Inicio";
    unsigned anchorCommand = 0;
    double anchorDelta = 0;
    Backup backup, pendingAnchor;
    std::vector<Backup> baselineAnchors;
    int bankNext = 0, bankSpacing = 0;
    int prefixBatchCap = fw::turboPrefixBatch;
    std::uint64_t skippedTicks = 0;
    int restoredAt = 0;
    int failedCaptureTick = -1;
    int rescueTick = 0;
    bool rescueUsed = false;
    bool batchWarp = false;
    bool useAnchors = false, restoredTrial = false, retryFromStart = false;
    CCLayerColor* barTrack = nullptr;
    CCLayerColor* barFill = nullptr;
    CCLabelBMFont* scanDetail = nullptr;
    int dirtyResults = 0;
    double accumulator = 0;
    Clock::time_point progressSavedAt{};
    Clock::time_point lastStatusUpdate{};
    bool testInstalled = false;
    bool oldTest = false;
    bool resetting = false;
    bool forwarding = false;
    bool restartPending = false;
    bool waitingRetry = false;
    bool scanReachedEnd = false;
    bool pauseAfterReset = false;
    bool clockMismatch = false;
    bool referenceImport = false;
    bool referenceNeedsProof = false;
    bool finishByCompletion = false;
    bool trailEnabled = true;
    bool showRec = true;
    bool showCounts = true;
    bool graphicsVisible = false;
    int plottedScale = 0;
    int countSlot = 0;
    std::vector<unsigned char> waveEdges;
    std::vector<int> warpChanges;
    float lastWarp = 1.f;
    Ref<CCLayer> coveredObjects = nullptr;

    void restoreDrawing() {
        if (coveredObjects) {
            coveredObjects->setVisible(true);
            coveredObjects = nullptr;
        }
    }
    Clock::time_point messageUntil{};
    bool singleStepTrials = false;
    bool batchedThisTrial = false;
    bool hasMeasurements = false;
    bool alignJumps = true;
    std::array<std::string, soundWidths.size()> sounds{};
    std::array<CustomVoice, soundWidths.size()> voices{};
    std::string soundProblem;
    void audioError(int band, std::string const& error) {
        if (soundProblem.empty()) {
            soundProblem = fmt::format("{} f | {}", soundWidths[band], error);
            log::warn("Showcase: {}", soundProblem);
        }
    }
    std::array<fw::JumpCue, 2> cues{};

    CCNode* hud = nullptr;
    CCLayerColor* scanBackdrop = nullptr;
    CCLayerColor* statusBackdrop = nullptr;
    CCLabelBMFont* status = nullptr;
    CCDrawNode* draw = nullptr;
    std::array<CCLabelBMFont*, 7> counts{};
    std::array<CCLabelBMFont*, 32> markerText{};
    std::array<int, 7> totals{};
    std::array<int, 7> renderedTotals{};
    std::deque<TrailPoint> trail;
    std::deque<Marker> markers;
    std::string message;
    std::string renderedStatus;

    bool active() const { return mode != Mode::Idle; }

    bool scanning() const { return mode == Mode::Baseline || mode == Mode::Trial; }

    bool busy() const { return active() || restartPending || request.has_value() || imported.has_value(); }

    void attach(PlayLayer* play) {
        if (owner == play) return;
        restorePitch();
        *this = Session{};
        owner = play;
        key = levelKey(play);
    }

    void say(std::string text) {
        message = std::move(text);
        lastStatusUpdate = {};
        messageUntil = Clock::now() + std::chrono::seconds(4);
        log::info("{}", message);
    }

    void createHud() {
        if (hud) return;
        hud = CCNode::create();
        hud->setID("frame-window-hud"_spr);
        owner->addChild(hud, 101);
        draw = CCDrawNode::create();
        draw->setVisible(false);
        hud->addChild(draw);
        scanBackdrop = CCLayerColor::create({9, 16, 30, 255});
        hud->addChild(scanBackdrop, 2);
        statusBackdrop = CCLayerColor::create({8, 12, 20, 222});
        hud->addChild(statusBackdrop, 3);
        auto size = CCDirector::sharedDirector()->getWinSize();
        auto label = [this](CCPoint pos, float scale) {
            auto* node = CCLabelBMFont::create("", "bigFont.fnt");
            node->setScale(scale);
            node->setAnchorPoint({0.f, 0.5f});
            node->setPosition(pos);
            node->setVisible(false);
            hud->addChild(node, 1);
            return node;
        };
        barTrack = CCLayerColor::create({41, 56, 79, 255});
        barFill = CCLayerColor::create({89, 228, 181, 255});
        hud->addChild(barTrack, 3);
        hud->addChild(barFill, 4);
        scanDetail = label({}, 0.32f);
        scanDetail->setZOrder(4);
        scanDetail->setAnchorPoint({0.5f, 0.5f});
        scanDetail->setColor({176, 203, 228});
        status = label({size.width * 0.5f, 34.f}, 0.37f);
        status->setAnchorPoint({0.5f, 0.5f});
        status->setZOrder(4);
        for (std::size_t i = 0; i < counts.size(); ++i) {
            counts[i] = label({12.f, size.height - 56.f - 14.f * static_cast<float>(6 - i)}, 0.36f);
            counts[i]->setColor(colors[i]);
        }
        for (auto*& node : markerText) {
            node = label({}, 0.31f);
            node->setAnchorPoint({0.5f, 0.5f});
        }
        renderedTotals.fill(-1);
    }

    void clearTimeline() {
        accumulator = 0;
        practiceClock = {};
        tick = 0;
        stepsWithoutTick = 0;
        runInput = 0;
        proofIndex = 0;
        monitor = {};
        displayClick = 0;
        cues = {};
        clockMismatch = false;
        recorder = {};
        scanReachedEnd = false;
        batchedThisTrial = false;
        pendingAnchor = {};
        restoredAt = 0;
        totals.fill(0);
        trail.clear();
        markers.clear();
    }

    void releaseAnchor() {
        anchor = nullptr;
        anchorTick = 0;
        restoredTrial = false;
    }

    void clearScan() {
        restoreDrawing();
        releaseAnchor();
        backup = {};
        pendingAnchor = {};
        baselineAnchors.clear();
        bankNext = bankSpacing = 0;
        rescueTick = 0;
        rescueUsed = batchWarp = false;
        failedCaptureTick = -1;
        prefixBatchCap = fw::turboPrefixBatch;
        skippedTicks = 0;
        std::vector<ScanFrame>().swap(reference);
        useAnchors = retryFromStart = false;
        turbo = false;
        warpChanges.clear();
        lastWarp = 1.f;
        recovery = {};
        rate = {};
        checkpointHits = nextAnchor = 0;
        anchorStatus = "Inicio";
        lastScanFrame = {};
    }

    ScanFrame frame() const {
        auto* p1 = owner->m_player1;
        auto* p2 = owner->m_gameState.m_isDualMode ? owner->m_player2 : nullptr;
        return {sample(owner, tick), p1->m_yVelocity, p2 ? p2->m_yVelocity : 0.,
            playerState(p1), playerState(p2)};
    }

    bool sameFrame() const {
        if (tick < 1 || static_cast<std::size_t>(tick) > reference.size()) return false;
        auto const& saved = reference[tick - 1];
        auto now = frame();
        return saved.position.tick == tick && matches(saved.position, now.position)
            && std::abs(saved.velocity - now.velocity) < 0.0001
            && std::abs(saved.velocity2 - now.velocity2) < 0.0001
            && saved.state == now.state && saved.state2 == now.state2;
    }

    Backup currentAnchor() const {
        return {anchor, anchorTick, anchorSeed, anchorCommand, anchorDelta};
    }

    void installAnchor(Backup const& point) {
        anchor = point.point;
        anchorTick = point.tick;
        anchorSeed = point.seed;
        anchorCommand = point.command;
        anchorDelta = point.delta;
    }

    void planAnchor() {
        nextAnchor = 0;
        if (!useAnchors || currentClick >= scanEnd) return;
        auto const& click = clicks[currentClick];
        int target = fw::checkpointFor(replay.inputs[click.press].tick, click, options.radius, 12);
        // Banks captured on the verified, unmodified run can skip the
        // long prefix even when a recent rolling snapshot fails.
        if (mode == Mode::Trial) {
            auto limit = std::min(target, trialChange - 1);
            if (anchor && anchorTick > limit) releaseAnchor();
            for (auto const& point : baselineAnchors) {
                if (point.tick <= limit && (!anchor || point.tick > anchorTick)) {
                    if (anchor && anchorTick < point.tick) backup = currentAnchor();
                    installAnchor(point);
                }
            }
        }
        if (retryFromStart || !recovery.ready(currentClick)) {
            if (anchor && anchorTick <= target) nextAnchor = anchorTick;
            if (rescueTick > nextAnchor && rescueTick <= target) nextAnchor = rescueTick;
            return;
        }
        nextAnchor = target;
        constexpr unsigned busy = 1u | (1u << 3) | (1u << 11);
        // For wave releases a held button is expected. Prefer a checkpoint
        // near the event, restoring the recorded hold before the proof.
        int limit = std::max({1, nextAnchor - (click.lift ? 12 : 120), anchorTick});
        for (int t = nextAnchor; t >= limit && static_cast<std::size_t>(t) <= reference.size(); --t) {
            auto const& f = reference[t-1];
            if (!((f.state | f.state2) & busy)) {
                nextAnchor = t;
                break;
            }
        }
    }

    std::optional<Backup> makeAnchor() {
        if (!owner->m_checkpointArray || owner->m_isPracticeMode) { anchorStatus = "Sin lista CP"; return {}; }
        if (!sameFrame()) { anchorStatus = "CP: trayectoria"; return {}; }
        auto* checkpoint = owner->createCheckpoint();
        if (!checkpoint || !checkpoint->m_player1Checkpoint) { anchorStatus = "CP: captura"; return {}; }
        unsigned command = owner->m_gameState.m_commandIndex;
        if (static_cast<unsigned>(checkpoint->m_commandIndex) != command) {
            anchorStatus = "CP: captura reloj";
            return {};
        }
        return Backup{checkpoint, tick, owner->m_randomSeed, command, owner->m_extraDelta};
    }

    void captureAnchor() {
        if (!useAnchors || !nextAnchor || tick != nextAnchor || anchorTick == tick ||
            failedCaptureTick == tick) return;
        // A point rejected at this click must not be captured for each
        // offset again. Once captured, only the newest verified fallback
        // and a small baseline bank are retained.
        auto point = makeAnchor();
        if (!point) {
            failedCaptureTick = tick;
            return;
        }
        // Never replace the checkpoint currently being verified. A snapshot
        // from a trial becomes usable only after that trial ends.
        if (mode == Mode::Trial) pendingAnchor = *point;
        else installAnchor(*point);
        anchorStatus = "CP listo";
    }

    void captureBank() {
        if (!useAnchors || !bankNext || tick < bankNext ||
            baselineAnchors.size() >= fw::scanBankLimit) return;
        auto f = reference.back();
        constexpr unsigned busy = 1u | (1u << 3) | (1u << 11);
        // Wait up to half a second for an idle frame. Never capture
        // on every step, nor create another copy of the rolling point.
        if (tick < bankNext + 120 && ((f.state | f.state2) & busy)) return;
        bankNext += bankSpacing;
        if (tick == anchorTick && anchor) {
            baselineAnchors.push_back(currentAnchor());
        } else if (auto point = makeAnchor()) {
            baselineAnchors.push_back(*point);
        }
    }

    bool restoreAnchor() {
        Ref<CCArray> list = owner->m_checkpointArray;
        if (!useAnchors || !anchor || !list || anchorTick < 1
            || anchorTick > nextAnchor || anchorTick >= trialChange || owner->m_isPracticeMode
            || static_cast<std::size_t>(anchorTick) > reference.size()) return false;
        // Use GD's reset path for objects, collision state and triggers. Only
        // expose the snapshot to GD while resetLevel is on the stack.
        clearTimeline();
        owner->m_isTestMode = true;
        owner->m_replayRandSeed = anchorSeed;
        owner->m_useReplay = true;
        resetting = true;
        list->addObject(anchor.data());
        owner->resetLevel();
        list->removeObject(anchor.data());
        auto const& saved = reference[anchorTick - 1];
        // Some paths only load the level start on reset in normal mode.
        // Ask the engine to restore the retained snapshot explicitly in that case.
        if (owner->m_player1 && !owner->m_playerDied && !owner->m_levelEndAnimationStarted &&
            (owner->m_gameState.m_commandIndex != anchorCommand ||
             !matches(saved.position, sample(owner, anchorTick)))) {
            owner->loadFromCheckpoint(anchor.data());
        }
        resetting = false;
        owner->m_useReplay = false;
        owner->m_isTestMode = true;
        owner->m_queuedButtons.clear();
        tick = anchorTick;
        if (!owner->m_player1 || owner->m_playerDied || owner->m_levelEndAnimationStarted) {
            anchorStatus = "CP: reinicio";
            return false;
        }
        if (owner->m_gameState.m_commandIndex != anchorCommand) {
            anchorStatus = "CP: reloj";
            return false;
        }
        owner->m_extraDelta = anchorDelta;
        owner->m_player1->m_holdingButtons[1] = (saved.state & 1) != 0;
        if (owner->m_player2) owner->m_player2->m_holdingButtons[1] = (saved.state2 & 1) != 0;
        // A few transient ground flags can settle on the first physics step.
        // Check position now and the full state just before the changed input.
        if (!matches(saved.position, sample(owner, tick))) { anchorStatus = "CP: posicion"; return false; }
        runInput = fw::pastTick(trial.events, tick);
        proofIndex = fw::pastTick(replay.proof, tick);
        restoredTrial = true;
        restoredAt = anchorTick;
        return true;
    }

    void rejectAnchor() {
        auto rejected = anchorTick;
        baselineAnchors.erase(std::remove_if(baselineAnchors.begin(), baselineAnchors.end(),
            [rejected](auto const& point) { return point.tick == rejected; }), baselineAnchors.end());
        releaseAnchor();
        if (backup.point && backup.tick < trialChange && backup.tick != rejected) {
            anchor = backup.point;
            anchorTick = backup.tick;
            anchorSeed = backup.seed;
            anchorCommand = backup.command;
            anchorDelta = backup.delta;
            anchorStatus = "CP anterior";
        }
        backup = {};
        rescueTick = rescueUsed ? 0 : fw::rescuePoint(rejected, anchorTick);
        rescueUsed = true;
        recovery.reject(currentClick);
        retryFromStart = true;
        singleStepTrials = false;
        nextAnchor = 0;
        // The rejected attempt has not reached search.observe(). Repeat
        // precisely that offset and preserve previously verified trials.
    }

    void resetGame() {
        if (!scanning() && mode != Mode::Showcase) return;
#ifdef __ANDROID__
        if (mode == Mode::Showcase) {
            fw::AndroidSound::get().stop();
            if (!sounds[0].empty()) fw::AndroidSound::get().warmup();
        }
#endif
        if (!testInstalled) {
            oldTest = owner->m_isTestMode;
            testInstalled = true;
        }
        clearTimeline();
        owner->m_isTestMode = true;
        owner->m_replayRandSeed = replay.seed;
        // The vanilla reset reads the replay seed when m_useReplay is set.
        // Restore normal input dispatch before running any simulated ticks.
        owner->m_useReplay = true;
        resetting = true;
        owner->resetLevelFromStart();
        resetting = false;
        owner->m_useReplay = false;
        owner->m_isTestMode = true;
        // Playback is the only mode allowed to replace native input.
        owner->m_queuedButtons.clear();
        auto resetPlaybackPlayer = [](PlayerObject* player) {
            auto jump = static_cast<PlayerButton>(1);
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
        };
        resetPlaybackPlayer(owner->m_player1);
        resetPlaybackPlayer(owner->m_player2);
        owner->m_jumping = false;
        owner->updateTestModeLabel();
    }

    void resetClean() {
        restoreTestFlag();
        resetting = true;
        owner->resetLevelFromStart();
        resetting = false;
        owner->updateTestModeLabel();
    }

    void restoreTestFlag() {
        if (!testInstalled) return;
        owner->m_isTestMode = oldTest;
        testInstalled = false;
    }

    void conclude(std::string text, bool reset) {
        if (!flushResults()) text = "No se pudieron guardar todas las ventanas medidas.";
        restorePitch();
        pauseAfterReset = scanning() && reset;
        clearScan();
        mode = Mode::Idle;
        waitingRetry = false;
        say(std::move(text));
        if (reset) restartPending = true;
    }

    bool flushResults() {
        if (!dirtyResults) return true;
        progressSavedAt = Clock::now();
        if (!fw::saveResults(key, replayKey, options, results)) return false;
        dirtyResults = 0;
        return true;
    }

    void detach() {
        restoreDrawing();
#ifdef __ANDROID__
        fw::AndroidSound::get().stop();
#endif
        restorePitch();
        if (!flushResults()) log::warn("No se pudieron guardar las ventanas medidas.");
        restoreTestFlag();
        *this = Session{};
    }

    void startRecording() {
        if (!owner->m_isPracticeMode) {
            say("Activa practica con el diamante verde y vuelve a pulsar Grabar practica.");
            return;
        }
        replay = {};
        results.clear();
        waitingRetry = false;
        restoreTestFlag();
        clearTimeline();
        resetting = true;
        owner->resetLevelFromStart();
        resetting = false;
        deathState = restoredState = firstState = liveState = {};
        if (!owner->m_isPracticeMode) {
            say("El juego salio de practica al reiniciar. Activa practica e intentalo otra vez.");
            return;
        }
        // Use the seed the game picked for this actual practice attempt.
        replay.seed = owner->m_recordSeed;
        showRec = Mod::get()->getSettingValue<bool>("record-indicator");
        speed = std::clamp(Mod::get()->getSavedValue<int>("practice-percent", 100), 10, 100);
        mode = Mode::Record;
        say("Grabando en practica...");
    }

    void resumeRecording(unsigned int commandIndex) {
        auto restored = fw::checkpointTick(commandIndex, tick);
        if (!restored) {
            conclude("El reloj del checkpoint es incompatible con la grabacion.", true);
            return;
        }
        clearTimeline();
        tick = *restored;
        waitingRetry = false;
        if (tick == 0) replay.seed = owner->m_recordSeed;
        recorder.restore(replay.inputs, tick);
        restoredState = snapshot();
        firstState = {};
    }

    void captureProof() {
        if (tick > 0 && owner->m_player1 && (replay.proof.empty() || replay.proof.back().tick < tick)) {
            replay.proof.push_back(sample(owner, tick));
        }
    }

    void saveRecording(bool complete) {
        // The normal-mode baseline will capture canonical positions.
        std::erase_if(replay.inputs, [this](auto const& input) { return input.tick > tick; });
        replay.endTick = tick;
        replay.completed = complete;
        if (!replay.seed || !fw::validInputs(replay.inputs, replay.endTick)) {
            conclude("No hay una macro utilizable. Graba al menos un click.", !complete);
            return;
        }
        auto saved = fw::saveReplay(key, replay);
        conclude(saved ? "Macro guardada. Pausa para medir." : "No se pudo guardar la macro.", !complete);
    }

    bool load(bool analyzing) {
        auto stored = fw::readReplay(key);
        if (!stored) {
            say("Graba una macro o importa un .gdr.json primero.");
            return false;
        }
        replay = std::move(*stored);
        replayKey = fw::fingerprint(fw::encode(replay));
        options = settings();
        clicks = fw::findClicks(replay.inputs, replay.endTick, options.moveRelease, true);
        results = fw::readResults(key, replayKey, options, clicks);
        if (clicks.empty()) {
            say("La macro no tiene pulsaciones de salto.");
            return false;
        }
        if (analyzing) {
            currentClick = 0;
            scanEnd = clicks.size();
            if (std::none_of(clicks.begin(), clicks.end(), [this](auto const& c) {
                return fw::inRange(c, options.first, options.last);
            })) {
                say("El rango de clicks no existe en esta macro.");
                return false;
            }
        }
        return true;
    }

    bool enterNormalMode() {
        if (owner->m_isPracticeMode) {
            restoreTestFlag();
            resetting = true;
            owner->togglePracticeMode(false);
            resetting = false;
        }
        if (owner->m_isPracticeMode) {
            say("Sal de practica con el boton de modo normal y vuelve a intentarlo.");
            return false;
        }
        if (owner->m_startPosObject) {
            say("Selecciona el inicio del nivel antes de medir o reproducir.");
            return false;
        }
        return true;
    }

    void begin(Action action) {
        if (action == Action::Save && mode == Mode::Record && !waitingRetry) {
            saveRecording(false);
            return;
        }
        if (action == Action::Stop) {
            conclude("Detenido.", active() || testInstalled);
            return;
        }
        if (action == Action::Record) {
            startRecording();
            return;
        }
        if (owner->m_useReplay || owner->m_ignoreDamage) {
            say("Desactiva el replay nativo y la invulnerabilidad.");
            return;
        }
        clearScan();
        if (!load(action == Action::Analyze)) return;
        if (action == Action::Analyze) {
            waveEdges.assign(replay.inputs.size(), 0);
            prepareProgress();
            if (currentClick == scanEnd) {
                say("Rango ya medido. Elige Showcase.");
                owner->pauseGame(false);
                return;
            }
        }
        if (!enterNormalMode()) return;
        if (action == Action::Analyze) {
            turbo = Mod::get()->getSettingValue<bool>("turbo");
            useAnchors = Mod::get()->getSettingValue<bool>("scan-checkpoints");
            anchorStatus = useAnchors ? "Inicio" : "CP apagados";
            if (useAnchors) {
                reference.reserve(replay.endTick);
                bankSpacing = fw::bankInterval(replay.endTick);
                bankNext = bankSpacing;
                baselineAnchors.reserve(fw::scanBankLimit);
            }
            planAnchor();
        }

        countSlot = std::clamp(Mod::get()->getSavedValue<int>("count-slot", 0), 0, 5);
        plottedScale = 0;
        countScale = std::clamp(Mod::get()->getSavedValue<int>("count-percent", 100), 70, 200);
        showCounts = Mod::get()->getSettingValue<bool>("show-counts");
        trailEnabled = Mod::get()->getSettingValue<bool>("trail");
        hasMeasurements = std::any_of(results.begin(), results.end(), [](auto const& window) {
            return window.has_value();
        });
        alignJumps = Mod::get()->getSettingValue<bool>("align-jumps");
        sounds = {};
        voices = {};
        soundProblem.clear();
        if (action == Action::Showcase && hasMeasurements && Mod::get()->getSettingValue<bool>("window-sound")) {
            for (std::size_t i = 0; i < sounds.size(); ++i) {
                auto band = static_cast<int>(i);
                sounds[i] = defaultPath(band);
                auto name = customName(band);
                if (!name.empty()) {
                    auto error = voices[i].load(fw::readWave(wavePath(name)));
                    if (!error.empty()) audioError(band, error);
                    else voices[i].personal = true;
                }
                if (!voices[i].ready()) {
                    auto error = voices[i].load(fw::readWave(std::filesystem::u8path(sounds[i])));
                    if (!error.empty()) {
                        audioError(band, error);
                        FMODAudioEngine::sharedEngine()->preloadEffect(sounds[i]);
                    }
                }
            }
        }
        scanBudgetMs = static_cast<int>(Mod::get()->getSettingValue<int64_t>("scan-budget"));
        scanBudgetMs = fw::workBudget(scanBudgetMs, turbo);
        singleStepTrials = false;
        progressSavedAt = Clock::now();
        referenceImport = false;
        referenceNeedsProof = replay.proof.empty();
        mode = action == Action::Analyze ? Mode::Baseline : Mode::Showcase;
        resetGame();
        say(mode == Mode::Baseline ? "Verificando la macro original..."
            : hasMeasurements ? "SHOWCASE | 240 TPS" : "Vista previa en modo normal");
    }

    void prepareProgress() {
        trial.reset(replay.inputs);
        currentClick = scanEnd;
        std::size_t total = 0, existing = 0;
        for (std::size_t i = 0; i < scanEnd; ++i) {
            if (!fw::inRange(clicks[i], options.first, options.last)) continue;
            if (results[i] && results[i]->disposition == fw::Disposition::NonWave) continue;
            ++total;
            if (results[i]) ++existing;
            else if (currentClick == scanEnd) currentClick = i;
        }
        progress.start(total, existing);
    }

    void prepareVerifiedTrials() {
        // During the canonical replay, sample the active form exactly
        // before each input. Never infer wave from a later portal or pose.
        for (std::size_t i = 0; i < clicks.size(); ++i) {
            auto const& c = clicks[i];
            if (!c.lift || c.press >= waveEdges.size()) continue;
            if (!waveEdges[c.press] && !results[i]) {
                fw::Window ignored;
                ignored.disposition = fw::Disposition::NonWave;
                results[i] = ignored;
                ++dirtyResults;
            }
        }
        prepareProgress();
        search = {};
        beginTrial();
    }

    void observeRelease(std::size_t index, fw::Input const& input) {
        if (input.button != 1 || input.down || index >= waveEdges.size()) return;
        auto* player = primary(input.playerOne) ? owner->m_player1 : owner->m_player2;
        bool shared = owner->m_gameState.m_isDualMode && primary(false);
        waveEdges[index] = (player && player->m_isDart) ||
            (shared && owner->m_player2 && owner->m_player2->m_isDart);
    }

    void beginImport() {
        clearScan();
        progress = {};
        replay = std::move(*imported);
        imported.reset();
        if (owner->m_useReplay || owner->m_ignoreDamage) {
            say("Desactiva el replay nativo y la invulnerabilidad.");
            return;
        }
        if (!enterNormalMode()) return;
        referenceImport = true;
        referenceNeedsProof = true;
        scanBudgetMs = static_cast<int>(Mod::get()->getSettingValue<int64_t>("scan-budget"));
        mode = Mode::Baseline;
        resetGame();
        say("Verificando la macro importada...");
    }

    void beginTrial() {
        while (currentClick < scanEnd) {
            if (!results[currentClick] && fw::inRange(clicks[currentClick], options.first, options.last)) {
                auto const& click = clicks[currentClick];
                if (auto next = search.next(click, options.radius, options.quick)) {
                    trialOffset = *next;
                    int originalPress = replay.inputs[click.press].tick;
                    trialPress = originalPress + trialOffset;
                    trialChange = std::min(originalPress, trialPress);
                    trialStop = fw::trialEnd(replay.inputs, click, trialOffset, options.lookahead, replay.endTick);
                    finishByCompletion = replay.completed && trialStop == replay.endTick;
                    if (finishByCompletion) trialStop = std::min(fw::maxTicks, trialStop + fw::ticksPerSecond);
                    trial.change(replay.inputs, click, trialOffset);
                    mode = Mode::Trial;
                    planAnchor();
                    restoredTrial = false;
                    if (anchor && anchorTick <= nextAnchor && anchorTick < trialChange) {
                        if (restoreAnchor()) return;
                        rejectAnchor();
                        continue;
                    }
                    resetGame();
                    return;
                }
                results[currentClick] = search.window;
                ++progress.done;
                retryFromStart = false;
                singleStepTrials = false;
                ++dirtyResults;
                if (dirtyResults >= 32 || Clock::now() - progressSavedAt >= std::chrono::seconds(1)) {
                    flushResults();
                }
            }
            ++currentClick;
            failedCaptureTick = -1;
            rescueUsed = false;
            rescueTick = 0;
            search = {};
        }
        conclude("Medicion lista. Elige Showcase.", true);
    }

    void verifyBaseline(bool died, bool completed) {
        if (referenceNeedsProof) {
            if (died) {
                conclude(fmt::format("La macro murio en normal al tick {}. Revisa ese tramo en practica.", tick), true);
                return;
            }
            if (tick == 1 || tick % sampleEvery == 0 || completed) captureProof();
            if (completed || (!replay.completed && tick >= replay.endTick)) {
                auto firstAfterEnd = std::upper_bound(replay.inputs.begin(), replay.inputs.end(), tick,
                    [](int value, fw::Input const& input) { return value < input.tick; });
                if (firstAfterEnd == replay.inputs.begin()
                    || std::any_of(firstAfterEnd, replay.inputs.end(), [](auto const& input) { return input.down; })) {
                    conclude("El final en normal no coincide con la macro.", true);
                    return;
                }
                replay.endTick = tick;
                replay.completed = completed;
                replay.inputs.erase(firstAfterEnd, replay.inputs.end());
                captureProof();
                if (!fw::saveReplay(key, replay)) {
                    conclude("No se pudo guardar la macro verificada.", true);
                } else if (referenceImport) {
                    conclude("Macro importada. Elige Medir.", true);
                } else if (load(true)) {
                    prepareVerifiedTrials();
                } else {
                    conclude(message, true);
                }
                return;
            }
            int allowance = referenceImport ? 0 : 2 * fw::ticksPerSecond;
            if (tick >= std::min(fw::maxTicks, replay.endTick + allowance)) {
                conclude("La macro no llego al final en modo normal.", true);
                return;
            }
            return;
        }
        if (died || (completed && (!replay.completed || tick != replay.endTick))
            || (tick >= replay.endTick && replay.completed != completed)) {
            conclude("La macro se desincronizo. Revisa la version del nivel y los mods activos.", true);
            return;
        }
        if (tick < replay.endTick) return;
        prepareVerifiedTrials();
    }

    bool primary(bool rawP1) const {
        return fw::primaryLane(rawP1, owner->m_levelSettings && owner->m_levelSettings->m_twoPlayerMode,
            owner->m_gameState.m_isDualMode && owner->m_player2);
    }

    // Store points in level space. Both the trail and all markers then use
    // the same camera transform, even if P2 has a different parent.
    CCPoint levelPoint(PlayerObject* player) const {
        auto* parent = player->getParent();
        auto pos = player->getPosition();
        if (!parent || !owner->m_objectLayer || parent == owner->m_objectLayer) return pos;
        return owner->m_objectLayer->convertToNodeSpace(parent->convertToWorldSpace(pos));
    }

    fw::Pose pose(PlayerObject* player) const {
        auto pt = levelPoint(player);
        bool cube = !player->m_isRobot && !player->m_isShip && !player->m_isDart && !player->m_isBird
            && !player->m_isBall && !player->m_isSpider && !player->m_isSwing && !player->m_isDashing;
        return {pt.x, pt.y, player->m_lastJumpTime, cube && !player->m_isOnGround,
            player->m_isRising, player->m_ringJumpedSincePress};
    }

    void reveal(std::optional<fw::Cue> const& cue) {
        if (!cue || !cue->window.visible()) return;
        markers.push_back({tick, {cue->start.x, cue->start.y}, cue->window, cue->lift});
    }

    void playCue(fw::Window const& window) {
        if (!window.visible()) return;
        ++totals[fw::bucket(window.width())];
        auto index = fw::soundIndex(window.width());
        if (sounds[index].empty()) return;
        if (Mod::get()->getSettingValue<int64_t>("cue-volume") <= 0) return;
        if (voices[index].ready()) {
            auto error = voices[index].play(index < 2);
            if (error.empty()) return;
            audioError(index, error);
        }
        FMODAudioEngine::sharedEngine()->playEffect(sounds[index]);
    }

    void onShowcaseInput(std::size_t index, fw::Input const& input) {
        if (!hasMeasurements || input.button != 1) return;
        bool p1 = primary(input.playerOne);
        auto& lane = cues[p1 ? 0 : 1];
        if (!input.down) lane.released = true;
        else reveal(lane.finish());
        if (displayClick >= clicks.size() || clicks[displayClick].press != index) return;
        auto const& result = results[displayClick++];
        if (!result || !result->visible()) return;
        auto* player = p1 ? owner->m_player1 : owner->m_player2;
        if (!input.down && player && !player->m_isDart && primary(false) &&
            owner->m_gameState.m_isDualMode && owner->m_player2 && owner->m_player2->m_isDart)
            player = owner->m_player2;
        if (!player) return;
        playCue(*result);
        auto at = pose(player);
        if (!input.down) reveal(fw::Cue{tick, at, *result, true});
        else reveal(lane.press({tick, at, *result}, alignJumps && result->width() > 2));
    }

    void finishStepCues(bool end) {
        for (int i = 0; i < 2; ++i) {
            auto& lane = cues[i];
            if (!lane.pending) continue;
            auto* player = i == 0 ? owner->m_player1 : owner->m_player2;
            if (!player || (i && primary(false))) reveal(lane.finish());
            else reveal(lane.step(tick, pose(player), end));
        }
    }

    int trialBatch() const {
        if (mode != Mode::Trial || owner->m_gameState.m_timeWarp != 1.f) return 1;
        int proof = proofIndex < replay.proof.size() ? replay.proof[proofIndex].tick : 0;
        int input = runInput < trial.events.size() ? trial.events[runInput].tick : 0;
        if (!warpChanges.empty()) {
            auto change = std::upper_bound(warpChanges.begin(), warpChanges.end(), tick);
            if (change != warpChanges.end() && (!input || *change < input)) input = *change;
        }
        return fw::scanBatch(tick, trialChange, trialStop, replay.endTick,
            proof, nextAnchor, input, turbo, singleStepTrials, prefixBatchCap);
    }

    bool restartTrialSingleStep() {
        if (mode != Mode::Trial) return false;
        if (restoredTrial && batchedThisTrial) {
            singleStepTrials = true;
            restartPending = true;
            return true;
        }
        if (restoredTrial) {
            anchorStatus = "CP: desvio";
            rejectAnchor();
            restartPending = true;
            return true;
        }
        if (!batchedThisTrial) return false;
        // Do not pay for the same incompatible batch size on every click.
        prefixBatchCap = fw::smallerBatch(prefixBatchCap);
        singleStepTrials = true;
        restartPending = true;
        return true;
    }

    void advanceShowcase(bool died, bool completed) {
        while (!died && proofIndex < replay.proof.size() && replay.proof[proofIndex].tick <= tick) {
            auto const& expected = replay.proof[proofIndex++];
            auto actual = sample(owner, tick);
            monitor.observe(expected, actual);
            if (monitor.firstTick == expected.tick) {
                log::info("Showcase tick {}: P1 ({}, {}) vs ({}, {}), P2 ({}, {}) vs ({}, {}), dual {} vs {}",
                    tick, actual.x, actual.y, expected.x, expected.y, actual.x2, actual.y2,
                    expected.x2, expected.y2, actual.dual, expected.dual);
            }
        }

        auto step = fw::playbackStep(tick, replay.endTick, replay.completed, died, completed);
        if (step == fw::PlaybackStep::Died || step == fw::PlaybackStep::Timeout) {
            auto reason = died ? "Muerte" : "No llego a la meta";
            auto detail = monitor.differences ? fmt::format(" | Primer desvio: {}", monitor.firstTick) : std::string{};
            conclude(fmt::format("{} en tick {}{}", reason, tick, detail), true);
            return;
        }
        bool finished = step == fw::PlaybackStep::Finished;
        finishStepCues(finished);
        if (hasMeasurements && trailEnabled && tick % 3 == 0 && (trail.empty() || trail.back().tick < tick)) {
            trail.push_back({tick, levelPoint(owner->m_player1)});
        }
        if (finished) {
            if (monitor.differences || tick != replay.endTick) {
                log::info("Showcase ended at {}/{} ticks, {} of {} samples differed, longest streak {}",
                    tick, replay.endTick, monitor.differences, monitor.checked, monitor.longest);
            }
            conclude(hasMeasurements ? "" : "Vista previa terminada. Pausa para medir.", false);
            if (!completed) owner->pauseGame(false);
        }
    }

    void afterStep() {
        if (clockMismatch) {
            if (restartTrialSingleStep()) return;
            conclude("Reloj incompatible. Desactiva CBF y otros mods de fisica.", true);
            return;
        }
        bool died = owner->m_playerDied || (owner->m_player1 && owner->m_player1->m_isDead)
            || (owner->m_gameState.m_isDualMode && owner->m_player2 && owner->m_player2->m_isDead);
        bool completed = (scanning() && scanReachedEnd) || owner->m_levelEndAnimationStarted || owner->m_hasCompletedLevel;
        if (mode == Mode::Record) {
            liveState = snapshot();
            if (died) {
                deathState = liveState;
                waitingRetry = true;
            } else if (tick > fw::maxTicks || replay.inputs.size() > fw::maxInputs) {
                conclude("La macro supero el limite de grabacion.", true);
            } else {
                if (completed) saveRecording(true);
            }
            return;
        }

        if (mode == Mode::Showcase) {
            advanceShowcase(died, completed);
            return;
        }

        // Only measurement can reject a run based on its reference samples.
        bool unmodifiedPrefix = mode == Mode::Trial && tick < trialChange;
        if ((mode == Mode::Baseline && !referenceNeedsProof) || unmodifiedPrefix) {
            while (!died && proofIndex < replay.proof.size() && replay.proof[proofIndex].tick <= tick) {
                if (!matches(replay.proof[proofIndex++], sample(owner, tick))) {
                    if (restartTrialSingleStep()) return;
                    conclude("La trayectoria no coincide con la macro guardada.", true);
                    return;
                }
            }
        }
        if (mode == Mode::Baseline) {
            if (owner->m_gameState.m_timeWarp != lastWarp) {
                warpChanges.push_back(tick);
                lastWarp = owner->m_gameState.m_timeWarp;
            }
            if (useAnchors && !died && tick > 0 && static_cast<std::size_t>(tick) > reference.size()) {
                if (static_cast<std::size_t>(tick) == reference.size() + 1) {
                    reference.push_back(frame());
                    if (!completed) {
                        if (tick == nextAnchor) captureAnchor();
                        captureBank();
                    }
                } else {
                    useAnchors = false;
                    backup = {};
                    baselineAnchors.clear();
                    anchorStatus = "CP: referencia";
                    releaseAnchor();
                }
            }
            verifyBaseline(died, completed);
        } else if (mode == Mode::Trial) {
            if (unmodifiedPrefix && !died && !completed && useAnchors) {
                if (tick == nextAnchor) captureAnchor();
                if (tick == trialChange - 1 && (restoredTrial || batchedThisTrial)) {
                    if (!sameFrame()) {
                        if (restartTrialSingleStep()) return;
                    } else if (restoredTrial && !retryFromStart && recovery.ready(currentClick)) {
                        recovery.verified();
                    }
                }
            }
            if ((died || completed) && unmodifiedPrefix) {
                if (restartTrialSingleStep()) return;
                conclude("La prueba se desincronizo antes del click modificado.", true);
                return;
            }
            if (died || completed || tick >= trialStop) {
                if (restoredTrial) {
                    ++checkpointHits;
                    skippedTicks += static_cast<unsigned>(restoredAt);
                }
                if (pendingAnchor.point) {
                    if (anchor && restoredTrial && anchorTick < pendingAnchor.tick)
                        backup = currentAnchor();
                    installAnchor(pendingAnchor);
                    pendingAnchor = {};
                }
                search.observe(!died && tick >= trialPress && (completed || !finishByCompletion));
                // Reset only after returning from the engine's update call.
                restartPending = true;
            }
        }
    }

    void render() {
        createHud();
        auto now = Clock::now();
        auto size = CCDirector::sharedDirector()->getWinSize();
        bool cover = scanning() || pauseAfterReset;
        scanBackdrop->setVisible(cover);
        bool showBar = scanning();
        barTrack->setVisible(showBar);
        barFill->setVisible(showBar);
        scanDetail->setVisible(showBar);
        if (now - lastStatusUpdate >= std::chrono::milliseconds(100)) {
            lastStatusUpdate = now;
            std::string text = (active() || now < messageUntil || cover) ? message : "";
            if (mode == Mode::Record) {
                text = showRec ? (speed == 100 ? "REC" : fmt::format("REC {}%", speed)) : "";
            } else if (mode == Mode::Baseline) {
                text = fmt::format("Verificando macro  |  {:.1f} s", tick * stepTime);
            } else if (mode == Mode::Trial) {
                text = fmt::format("Midiendo  |  {} de {}  |  {}%", progress.done, progress.total,
                    progress.total ? progress.done * 100 / progress.total : 0);
            } else if (mode == Mode::Showcase && hasMeasurements) {
                text.clear();
            }
            if (showBar) {
                bool verifying = mode == Mode::Baseline;
                float fraction = verifying ? std::min(1.f, float(tick) / std::max(1, replay.endTick))
                                           : progress.fraction();
                float width = std::min(310.f, size.width - 52.f);
                float x0 = (size.width - width) * .5f;
                float y0 = size.height * .5f;
                barTrack->setPosition({x0, y0});
                barFill->setPosition({x0, y0});
                barTrack->setContentSize({width, 5.f});
                barFill->setContentSize({width * fraction, 5.f});
                auto speed = rate.factor > 0 ? fmt::format("{:.1f}x", rate.factor) : std::string("...");
                auto label = turbo ? "Turbo" : "Medicion";
                std::string detail = fmt::format("{} {}  |  Pausa para detener", label, speed);
                if (!verifying) {
                    auto seconds = progress.remaining();
                    std::string eta = seconds ? fmt::format("Aprox. {}:{:02}", *seconds / 60, *seconds % 60)
                                              : "Estimando tiempo";
                    auto source = restoredTrial ? "Checkpoint" : anchorStatus;
                    detail = fmt::format("{} {}  |  {}  |  {}  |  CP {}  |  {}s omitidos",
                        label, speed, eta, source, checkpointHits, skippedTicks / fw::ticksPerSecond);
                }
                scanDetail->setString(detail.c_str());
                scanDetail->setScale(std::min(.34f, width / std::max(1.f, scanDetail->getContentSize().width)));
                scanDetail->setPosition({size.width * .5f, y0 - 16.f});
            }
            if (text != renderedStatus) {
                renderedStatus = std::move(text);
                status->setString(renderedStatus.c_str());
            }
            bool recording = mode == Mode::Record;
            float x = recording ? size.width - 39.f : size.width * 0.5f;
            float y = cover ? size.height * 0.5f + 25.f : (recording ? 22.f : 34.f);
            status->setColor(recording ? colors[0] : ccColor3B{255, 255, 255});
            float width = status->getContentSize().width;
            float scale = std::min(recording ? 0.32f : 0.37f, (size.width - 34.f) / std::max(1.f, width));
            status->setScale(scale);
            status->setPosition({x, y});
            float panelWidth = width * scale + 20.f;
            statusBackdrop->setContentSize({panelWidth, 19.f});
            statusBackdrop->setPosition({x - panelWidth * 0.5f, y - 9.5f});
            status->setVisible(!renderedStatus.empty());
            statusBackdrop->setVisible(!renderedStatus.empty());
        }

        bool visible = hasMeasurements && mode == Mode::Showcase;
        if (!visible && !graphicsVisible) return;
        graphicsVisible = visible;
        draw->setVisible(visible);
        draw->clear();
        for (std::size_t i = 0; i < counts.size(); ++i) {
            counts[i]->setVisible(visible && showCounts);
            if (visible && showCounts && plottedScale != countScale) {
                auto pos = fw::counterPosition(countSlot, countScale, size.width, size.height, static_cast<int>(i));
                counts[i]->setAnchorPoint({pos.right ? 1.f : 0.f, .5f});
                counts[i]->setScale(.36f * pos.factor);
                counts[i]->setPosition({pos.x, pos.y});
            }
            if (visible && showCounts && renderedTotals[i] != totals[i]) {
                counts[i]->setString(fmt::format("{}   {}", bands[i], totals[i]).c_str());
                renderedTotals[i] = totals[i];
            }
        }
        if (visible && showCounts) plottedScale = countScale;
        for (auto* node : markerText) node->setVisible(false);
        if (!visible || !owner->m_player1) return;
        CCNode* parent = owner->m_objectLayer;
        if (!parent) parent = owner->m_player1->getParent();
        if (!parent) return;
        while (!trail.empty() && tick - trail.front().tick > 190) trail.pop_front();
        while (!markers.empty() && tick - markers.front().tick > 240) markers.pop_front();

        auto screen = [&](CCPoint pt) { return hud->convertToNodeSpace(parent->convertToWorldSpace(pt)); };
        for (std::size_t i = 1; i < trail.size(); ++i) {
            auto a = screen(trail[i - 1].position);
            auto b = screen(trail[i].position);
            // A teleport should leave a break in the trail.
            float dx = a.x - b.x, dy = a.y - b.y;
            if (dx * dx + dy * dy <= 80.f * 80.f) {
                float alpha = 0.8f * (1.f - static_cast<float>(tick - trail[i].tick) / 205.f);
                draw->drawSegment(a, b, 0.7f, {1.f, 1.f, 1.f, alpha});
            }
        }
        std::size_t markerIndex = 0;
        for (auto it = markers.rbegin(); it != markers.rend() && markerIndex < markerText.size(); ++it) {
            auto pt = screen(it->position);
            if (pt.x < -22.f || pt.y < -22.f || pt.x > size.width + 22.f || pt.y > size.height + 22.f) continue;
            auto color = colors[fw::bucket(it->window.width())];
            float age = static_cast<float>(tick - it->tick);
            float opacity = std::clamp((240.f - age) / 50.f, 0.f, 1.f);
            float pulse = std::max(0.f, 1.f - age / 32.f);
            float radius = 10.f + 4.f * pulse;
            draw->drawDot(pt, radius + 1.4f, {0.02f, 0.03f, 0.07f, opacity * 0.92f});
            draw->drawDot(pt, radius, rgba(color, opacity));
            draw->drawDot(pt, radius - 1.65f, {0.035f, 0.05f, 0.085f, opacity});
            auto* node = markerText[markerIndex++];
            node->setColor(color);
            node->setOpacity(static_cast<GLubyte>(255.f * opacity));
            auto value = fmt::format("{}{}", it->lift ? "R" : "", it->window.width());
            if (value != node->getString()) node->setString(value.c_str());
            node->setScale(std::min(0.32f, 14.f / std::max(1.f, node->getContentSize().width)));
            node->setPosition(pt);
            node->setVisible(true);
        }
    }
};

Session session;

std::optional<std::string> makeCsv(PlayLayer* play) {
    auto key = levelKey(play);
    auto replay = fw::readReplay(key);
    if (!replay) return std::nullopt;
    auto opts = settings();
    auto clicks = fw::findClicks(replay->inputs, replay->endTick, opts.moveRelease, true);
    auto results = fw::readResults(key, fw::fingerprint(fw::encode(*replay)), opts, clicks);
    if (std::none_of(results.begin(), results.end(), [](auto const& window) { return window.has_value(); })) {
        return std::nullopt;
    }
    std::string csv = "click,player,tick,seconds,early_ticks,late_ticks,width_ticks,lower_bound,lookahead_ticks,event\n";
    for (std::size_t i = 0; i < clicks.size(); ++i) {
        if (!results[i] || !results[i]->visible()) continue;
        auto const& window = *results[i];
        auto const& input = replay->inputs[clicks[i].press];
        csv += fmt::format("{},{},{},{:.6f},{},{},{},{},{},{}\n", clicks[i].number,
            input.playerOne ? 1 : 2, input.tick, input.tick * stepTime,
            window.early, window.late, window.width(), window.capped(), opts.lookahead, input.down ? "press" : "wave_release");
    }
    return csv;
}
}

class $modify(ShowcaseGameLayer, GJBaseGameLayer) {
    void updateAudioVisualizer() {
        if (static_cast<GJBaseGameLayer*>(session.owner) == this && session.turbo && session.scanning()) return;
        GJBaseGameLayer::updateAudioVisualizer();
    }

    void handleButton(bool down, int button, bool playerOne) {
        auto& s = session;
        bool attached = static_cast<GJBaseGameLayer*>(s.owner) == this;
        bool automated = attached && (s.scanning() || s.mode == Mode::Showcase);
        if (automated && !s.resetting && !s.forwarding && button >= 1 && button <= 3) return;

        // Native delivery is unconditional in practice, including repeats,
        // touch-up while dead, and the restore commands generated by GD.
        GJBaseGameLayer::handleButton(down, button, playerOne);
        if (!attached || static_cast<GJBaseGameLayer*>(s.owner) != this || s.mode != Mode::Record
            || s.resetting || s.waitingRetry || m_playerDied || button < 1 || button > 3) return;
        bool lane = button == 1 ? s.primary(playerOne) : playerOne;
        s.recorder.observe(s.replay.inputs, s.tick, button, lane, down);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto& s = session;
        if (static_cast<GJBaseGameLayer*>(s.owner) != this || !s.active() || s.waitingRetry
            || s.resetting || m_playerDied || m_levelEndAnimationStarted || dt <= 0.f) {
            GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
            return;
        }
        if (isHalfTick) {
            s.clockMismatch = true;
            GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
            return;
        }
        ++s.tick;
        if (s.mode == Mode::Trial && m_gameState.m_timeWarp != 1.f) s.batchWarp = true;
        if (s.mode == Mode::Record) {
            s.recorder.inCommands = true;
            GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
            s.recorder.inCommands = false;
            if (s.recorder.firstAfterReset) {
                s.recorder.afterReset(s.replay.inputs, s.tick, jumpHeld(m_player1), jumpHeld(m_player2));
                s.firstState = s.snapshot();
            }
            if (m_gameState.m_commandIndex != 2u * static_cast<unsigned int>(s.tick)) s.clockMismatch = true;
            return;
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        s.forwarding = true;
        auto const& inputs = s.mode == Mode::Trial ? s.trial.events : s.replay.inputs;
        while (s.runInput < inputs.size() && inputs[s.runInput].tick == s.tick) {
            auto index = s.runInput++;
            auto const& input = inputs[index];
            if (s.mode == Mode::Showcase) s.onShowcaseInput(index, input);
            else if (s.mode == Mode::Baseline && !s.referenceImport) s.observeRelease(index, input);
            GJBaseGameLayer::handleButton(input.down, input.button, input.playerOne);
        }
        s.forwarding = false;
    }

    void update(float dt) {
        auto& s = session;
        if (static_cast<GJBaseGameLayer*>(s.owner) != this || s.resetting || !std::isfinite(dt)) {
            GJBaseGameLayer::update(dt);
            return;
        }
        if (s.owner->m_isPaused) return;
        s.restoreDrawing();
        auto startFrame = Clock::now();
        if (s.scanning()) {
            if (s.lastScanFrame != Clock::time_point{}) {
                auto elapsed = std::chrono::duration<double>(startFrame - s.lastScanFrame).count();
                if (s.mode == Mode::Trial) s.progress.seconds += elapsed;
                s.rate.advance(elapsed);
            }
            s.lastScanFrame = startFrame;
        }
        if (s.request) {
            auto action = *s.request;
            s.request.reset();
            s.begin(action);
        }
        if (s.imported) s.beginImport();
        if (s.restartPending) {
            s.restartPending = false;
            if (s.mode == Mode::Trial) s.beginTrial();
            else {
                s.resetClean();
                if (s.pauseAfterReset) {
                    s.pauseAfterReset = false;
                    s.messageUntil = Clock::now() + std::chrono::seconds(4);
                    s.lastStatusUpdate = {};
                    s.render();
                    s.owner->pauseGame(false);
                    return;
                }
            }
        }
        if (s.owner->m_isPaused) return;
        if (s.pauseAfterReset) {
            s.render();
            return;
        }
        if (!s.active() || s.waitingRetry) {
            GJBaseGameLayer::update(dt);
            if (static_cast<GJBaseGameLayer*>(s.owner) == this) s.render();
            return;
        }
        if (s.owner->m_isPracticeMode != (s.mode == Mode::Record)) {
            s.conclude(s.mode == Mode::Record ? "La grabacion se detuvo al salir de practica."
                : "La reproduccion se detuvo al entrar en practica.", false);
            s.render();
            return;
        }
        if (s.mode != Mode::Record && s.owner->m_ignoreDamage) {
            s.conclude("Desactiva la invulnerabilidad para medir o reproducir.", true);
            s.render();
            return;
        }

        if (s.mode == Mode::Record) {
            s.syncPracticeMusic();
            float simulated = s.practiceClock.advance(dt, s.speed);
            if (simulated > 0.f) GJBaseGameLayer::update(simulated);
            if (static_cast<GJBaseGameLayer*>(s.owner) == this) {
                if (s.mode == Mode::Record) s.afterStep();
                s.render();
            }
            return;
        }

        bool fast = s.scanning();
        if (!fast) s.accumulator += std::clamp(static_cast<double>(dt), 0.0, 0.1);
        auto deadline = startFrame + std::chrono::milliseconds(s.scanBudgetMs);
        int extraTrials = 0;
        auto initialMode = s.mode;
        int limit = fast ? (s.turbo ? 8192 : 1024) : 24;
        for (int i = 0; i < limit; ++i) {
            if (fast && i > 0 && Clock::now() >= deadline) break;
            if (!fast) {
                if (s.accumulator + 1e-7 < stepTime) break;
                s.accumulator = std::max(0.0, s.accumulator - stepTime);
            }
            auto previousTick = s.tick;
            int steps = fast ? s.trialBatch() : 1;
            s.batchedThisTrial |= steps > 1;
            s.batchWarp = false;
            GJBaseGameLayer::update(static_cast<float>(stepTime * steps));
            if (static_cast<GJBaseGameLayer*>(s.owner) != this) return;
            if (fast) s.rate.account(previousTick, s.tick);
            if (steps > 1 && (s.batchWarp || m_gameState.m_timeWarp != 1.f)) {
                // A speed trigger inside a batch can change step duration.
                // Replay this offset at single step before accepting it.
                s.singleStepTrials = true;
                s.restartPending = true;
                break;
            }
            s.stepsWithoutTick = s.tick == previousTick ? s.stepsWithoutTick + 1 : 0;
            if (s.stepsWithoutTick >= 2 * fw::ticksPerSecond) {
                if (s.restoredTrial) {
                    s.anchorStatus = "CP: detenido";
                    s.rejectAnchor();
                    s.restartPending = true;
                    break;
                }
                s.conclude("El nivel dejo de avanzar durante la macro.", true);
                break;
            }
            s.clockMismatch = s.clockMismatch || s.tick > previousTick + steps;
            s.afterStep();
            if (s.mode != initialMode || s.waitingRetry || s.owner->m_isPaused) break;
            if (s.restartPending) {
                // Reuse spare frame time, with a cap on costly native resets.
                if (s.mode != Mode::Trial || extraTrials >= (s.turbo ? 8 : 2) || Clock::now() >= deadline) break;
                ++extraTrials;
                s.restartPending = false;
                s.beginTrial();
                if (s.mode != Mode::Trial || s.restartPending) break;
            }
        }
        s.render();
        if (s.turbo && s.scanning() && !s.owner->m_isPaused &&
            s.owner->m_objectLayer && s.owner->m_objectLayer->isVisible()) {
            s.coveredObjects = s.owner->m_objectLayer;
            s.coveredObjects->setVisible(false);
        }
    }
};

class $modify(ShowcasePlayLayer, PlayLayer) {
    void updateProgressbar() {
        if (session.owner == this && session.turbo && session.scanning()) return;
        PlayLayer::updateProgressbar();
    }

    // Trials can finish several times in a second. Starting GD's normal end
    // sequence here leaves callbacks alive in the next attempt.
    void playEndAnimationToPos(CCPoint position) {
        if (session.owner == this && session.scanning()) {
            session.scanReachedEnd = true;
            return;
        }
        PlayLayer::playEndAnimationToPos(position);
    }

    void levelComplete() {
        if (session.owner == this && session.scanning()) {
            session.scanReachedEnd = true;
            return;
        }
        PlayLayer::levelComplete();
    }

    // Preserve GD's native practice restart and explicit "from start".
    // Only replay in normal mode deliberately restarts the full timeline.
    void resetLevel() {
        auto& s = session;
        if (s.owner != this || s.resetting) {
            PlayLayer::resetLevel();
            return;
        }
        if (s.mode == Mode::Showcase && !m_isPracticeMode && !m_startPosObject &&
            !m_playerDied && !s.request && !m_ignoreDamage) {
            // resetGame guards the nested native reset, reinstalls the seed,
            // clears markers, held playback inputs, counters and proof cursor.
            s.restartPending = s.pauseAfterReset = false;
            s.resetGame();
            s.lastStatusUpdate = {};
            return;
        }
        if (s.mode == Mode::Record && m_isPracticeMode) {
            s.resetting = true;
            PlayLayer::resetLevel();
            s.resumeRecording(m_gameState.m_commandIndex);
            s.resetting = false;
            return;
        }
        if (s.active()) {
            s.conclude("La macro se detuvo al reiniciar el nivel.", false);
        } else {
            s.message.clear();
            s.lastStatusUpdate = {};
        }
        s.restartPending = false;
        s.pauseAfterReset = false;
        s.restoreTestFlag();
        s.clearScan();
        s.clearTimeline();
        PlayLayer::resetLevel();
    }

    void onExit() {
        // PlayLayer invokes onExit when it opens the pause overlay too.
        if (session.owner == this) {
            session.restoreDrawing();
            session.restorePitch();
#ifdef __ANDROID__
            fw::AndroidSound::get().stop();
#endif
            if (!m_isPaused) session.detach();
            else if (session.scanning()) {
                session.lastScanFrame = {};
                // Native pause releases held inputs. Redo just the unfinished
                // offset to avoid testing a different route after resuming.
                if (session.mode == Mode::Trial) session.restartPending = true;
                if (!session.flushResults()) log::warn("Error al guardar la medicion.");
            }
            else if (session.mode == Mode::Record && !session.waitingRetry && !session.resetting) {
                session.recorder.pause(session.replay.inputs, session.tick);
            }
        }
        PlayLayer::onExit();
    }

    void onQuit() {
        if (session.owner == this) session.detach();
        PlayLayer::onQuit();
    }
};

namespace {
// The worker owns only media data. Closing the popup never leaves a callback
// pointing at a dead scene and never blocks the render thread on a join.
std::atomic_flag decoding = ATOMIC_FLAG_INIT;

class CutPopup final : public Popup {
    int band = 0;
    std::string source;
    fw::Selection selection;
    std::future<fw::Clip> result;
    bool saving = false, probing = false, positioning = false;
    int zoom = -1;
    Slider *startSlider = nullptr, *lengthSlider = nullptr;
    CCLabelBMFont *status = nullptr, *startText = nullptr, *lengthText = nullptr;
    std::string cached;
    int cachedStart = -1, cachedLength = -1;

    CCLabelBMFont* label(float y) {
        auto* node = CCLabelBMFont::create("", "bigFont.fnt");
        node->setPosition({172.f, y});
        node->setScale(.36f);
        m_mainLayer->addChild(node);
        return node;
    }
    void message(std::string const& value) {
        status->setString(value.c_str());
        status->setScale(std::min(.36f, 304.f / std::max(1.f, status->getContentSize().width)));
    }
    void button(char const* title, float x, float y, float width, int tag) {
        auto* sprite = ButtonSprite::create(title);
        auto* item = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(CutPopup::action));
        item->m_baseScale = std::min(.62f, width / std::max(1.f, sprite->getContentSize().width));
        item->setScale(item->m_baseScale);
        item->setTag(tag);
        m_buttonMenu->addChildAtPosition(item, Anchor::BottomLeft, {x, y});
    }
    int lastStart() const { return std::max(0, selection.duration - 10); }
    int low() const { return zoom < 0 ? 0 : std::max(0, zoom - 2500); }
    int high() const { return zoom < 0 ? lastStart() : std::min(lastStart(), zoom + 2500); }
    void refresh() {
        positioning = true;
        startSlider->setValue(float(selection.start - low()) / std::max(1, high() - low()));
        lengthSlider->setValue(float(selection.length) / std::max(1, selection.limit()));
        startSlider->updateBar();
        lengthSlider->updateBar();
        positioning = false;
        startText->setString(fmt::format("Inicio   {:.3f} s{}", selection.start * .001,
            zoom >= 0 ? "   (zoom)" : "").c_str());
        lengthText->setString(fmt::format("Duracion   {:.3f} s    |    Fin   {:.3f} s",
            selection.length * .001, (selection.start + selection.length) * .001).c_str());
    }
    void startMoved(CCObject*) {
        if (positioning) return;
        if (selection.duration && !result.valid())
            selection.setStart(low() + int(std::lround((high() - low()) * startSlider->getValue())));
        refresh();
    }
    void lengthMoved(CCObject*) {
        if (positioning) return;
        if (selection.duration && !result.valid())
            selection.setLength(int(std::lround(selection.limit() * lengthSlider->getValue())));
        refresh();
    }
    CustomVoice preview;
    void listenOriginal() {
        auto error = preview.load(fw::readWave(std::filesystem::u8path(defaultPath(band))));
        if (error.empty()) error = preview.play();
        message(error.empty() ? "Original  |  Reproduciendo" : error);
    }
    void listenSaved() {
        auto name = customName(band);
        if (name.empty()) {
            listenOriginal();
            return;
        }
        auto error = preview.load(fw::readWave(wavePath(name)));
        if (error.empty()) error = preview.play();
        message(error.empty() ? "Personalizado  |  Reproduciendo recorte guardado" : error);
    }
    void done() {
        if (!saving) {
            auto error = preview.load(cached);
            if (error.empty()) error = preview.play();
            message(error.empty() ? "Vista previa  |  Pulsa Guardar para aplicar" : error);
            return;
        }
        auto name = fmt::format("cue-{}-{:016x}.wav", band, fw::fingerprint(cached));
        auto dest = wavePath(name);
        auto prior = customName(band);
        if (fw::readWave(dest) != cached && !fw::writeWave(dest, cached)) {
            message("No se pudo verificar el archivo.");
            return;
        }
        auto error = preview.load(fw::readWave(dest));
        if (error.empty() && !setCustomSound(band, name)) error = "No se pudo guardar el ajuste.";
        if (!error.empty()) {
            if (prior != name) {
                std::error_code ec;
                std::filesystem::remove(dest, ec);
            }
            message(error);
            return;
        }
        error = preview.play();
        if (!error.empty()) message("Guardado  |  " + error);
        else if (!Mod::get()->getSettingValue<bool>("window-sound"))
            message("Guardado  |  Activa Sonido de frame window");
        else message(fmt::format("Guardado y verificado  |  {} f", soundWidths[band]));
    }
    void process(bool probe, bool save) {
        probing = probe;
        saving = save;
        if (!probe && !cached.empty() && cachedStart == selection.start && cachedLength == selection.length) {
            done();
            return;
        }
        if (decoding.test_and_set()) { message("Espera a que termine la lectura anterior."); return; }
        std::promise<fw::Clip> task;
        result = task.get_future();
        auto* system = FMODAudioEngine::sharedEngine()->m_system;
        std::thread([promise = std::move(task), path = source, range = selection, system, probe]() mutable {
            fw::Clip data;
            if (probe) {
                // Always probe the duration from the original file. Search
                // from the start slider (0 for a newly chosen video).
                auto metadata = fw::readClip(path, {}, system);
                if (!metadata.error.empty()) data = std::move(metadata);
                else {
                    auto deadline = Clock::now() + std::chrono::seconds(18);
                    data = fw::locateAudio(metadata.duration, range.start,
                        [&](fw::Selection segment) { return fw::readClip(path, segment, system); },
                        [&] { return Clock::now() < deadline; });
                }
            } else {
                data = fw::readClip(path, range, system);
            }
            decoding.clear();
            promise.set_value(std::move(data));
        }).detach();
        message(probe ? "Buscando el primer sonido del video..." : "Extrayendo recorte...");
    }
    void poll(float) {
        if (!result.valid() || result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        auto data = result.get();
        if (probing) {
            if (data.duration > 0) {
                auto from = selection.start;
                selection.open(data.duration);
                selection.setStart(data.selectedStart >= 0 ? data.selectedStart : from);
                if (data.selectedStart >= 0) selection.setLength(data.selectedLength);
                zoom = -1;
                cachedStart = selection.start;
                cachedLength = selection.length;
                cached = std::move(data.wave);
                refresh();
            }
            message(data.error.empty() ?
                fmt::format("Audio encontrado a {:.2f} s  |  Escuchar y Guardar", selection.start * .001) :
                data.error);
        } else {
            if (!data.error.empty()) { message(data.error); return; }
            cachedStart = selection.start;
            cachedLength = selection.length;
            cached = std::move(data.wave);
            done();
        }
    }
    void action(CCObject* sender) {
        if (result.valid()) return;
        int tag = sender->getTag();
        if (tag == 1) {
            file::FilePickOptions opts;
            opts.filters.push_back({"Audio o video", {"*.mp3","*.wav","*.ogg","*.m4a","*.aac","*.flac",
                "*.opus","*.mp4","*.mkv","*.webm","*.3gp","*.mov"}});
            Ref<CutPopup> dialog = this;
            async::spawn(file::pick(file::PickMode::OpenFile, std::move(opts)),
                [dialog](file::PickResult files) {
                    if (!dialog->getParent() || dialog->result.valid()) return;
                    if (files.isErr()) { dialog->message("No se pudo abrir el selector."); return; }
                    auto chosen = files.unwrap();
                    if (!chosen) return;
                    dialog->source = chosen->string();
                    dialog->cached.clear();
                    dialog->selection = {};
                    dialog->zoom = -1;
                    dialog->refresh();
                    dialog->process(true, false);
                });
            return;
        }
        if (tag == 2) {
            if (!setCustomSound(band, "")) { message("No se pudo restaurar."); return; }
            preview = {};
            source.clear();
            cached.clear();
            selection = {};
            zoom = -1;
            refresh();
            listenOriginal();
            return;
        }
        if (tag == 10) {
            if (source.empty()) message("Elige el video original para buscar audio.");
            else process(true, false);
            return;
        }
        if (!selection.duration) {
            if (tag == 3) listenSaved();
            else message("Elige un archivo primero.");
            return;
        }
        if (tag == 3 || tag == 4) { process(false, tag == 4); return; }
        if (tag == 5) zoom = zoom < 0 ? selection.start : -1;
        if (tag == 6 || tag == 7) selection.setStart(std::clamp(selection.start + (tag == 6 ? -10 : 10), low(), high()));
        if (tag == 8 || tag == 9) selection.setLength(selection.length + (tag == 8 ? -10 : 10));
        message("Ajuste fino   |   Botones de 10 ms");
        refresh();
    }
    bool setupPanel(int i) {
        if (!Popup::init(344.f, 292.f)) return false;
        band = i;
        setTitle(fmt::format("Sonido  |  {} {}", soundWidths[i], i == 0 ? "frame" : "frames").c_str(), "goldFont.fnt", .67f);
        status = label(249.f);
        message(customName(band).empty() ? "Original  |  Escuchar o elegir archivo" : "Personalizado  |  Escuchar o cambiar");
        button("Elegir archivo", 100, 221, 131, 1);
        button("Usar original", 244, 221, 128, 2);
        startText = label(195);
        lengthText = label(135);
        startSlider = Slider::create(this, menu_selector(CutPopup::startMoved), .99f);
        lengthSlider = Slider::create(this, menu_selector(CutPopup::lengthMoved), .99f);
        startSlider->setPosition({172, 168});
        lengthSlider->setPosition({172, 108});
        m_mainLayer->addChild(startSlider, 5);
        m_mainLayer->addChild(lengthSlider, 5);
        button("-", 35, 168, 36, 6); button("+", 309, 168, 36, 7);
        button("-", 35, 108, 36, 8); button("+", 309, 108, 36, 9);
        button("Buscar sonido", 172, 65, 156, 10);
        button("Zoom", 55, 29, 78, 5);
        button("Escuchar", 167, 29, 97, 3);
        button("Guardar", 282, 29, 90, 4);
        refresh();
        schedule(schedule_selector(CutPopup::poll), .05f);
        return true;
    }
public:
    static CutPopup* create(int band) {
        auto* dialog = new CutPopup;
        if (dialog->setupPanel(band)) { dialog->autorelease(); return dialog; }
        delete dialog;
        return nullptr;
    }
};

class CuePopup final : public Popup {
    void chooseCue(CCObject* sender) {
        if (auto* dialog = CutPopup::create(sender->getTag())) dialog->show();
    }
    bool setupPanel() {
        if (!Popup::init(344.f, 228.f)) return false;
        setTitle("Sonidos de ventana", "goldFont.fnt", .7f);
        for (int i = 0; i < static_cast<int>(soundWidths.size()); ++i) {
            int row = i / 3;
            float x = (row == 3 ? 172.f : 68.f) + (i % 3) * 104.f;
            float y = 174.f - row * 39.f;
            auto* sprite = ButtonSprite::create(fmt::format("{} {}", soundWidths[i], i == 0 ? "frame" : "frames").c_str());
            auto* item = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(CuePopup::chooseCue));
            item->m_baseScale = std::min(.64f, 94.f / std::max(1.f, sprite->getContentSize().width));
            item->setScale(item->m_baseScale);
            item->setTag(i);
            m_buttonMenu->addChildAtPosition(item, Anchor::BottomLeft, {x, y});
        }
        auto* hint = CCLabelBMFont::create("Elige un rango para cambiar o recortar su sonido", "bigFont.fnt");
        if (!Mod::get()->getSettingValue<bool>("window-sound"))
            hint->setString("Sonido de frame window desactivado en ajustes");
        hint->setScale(std::min(.31f, 276.f / std::max(1.f, hint->getContentSize().width)));
        hint->setPosition({172.f, 21.f});
        m_mainLayer->addChild(hint);
        return true;
    }
public:
    static CuePopup* create() {
        auto* dialog = new CuePopup;
        if (dialog->setupPanel()) { dialog->autorelease(); return dialog; }
        delete dialog;
        return nullptr;
    }
};

class ShowcasePopup final : public Popup {
public:
    static ShowcasePopup* create(PauseLayer* pause, PlayLayer* play) {
        auto* dialog = new ShowcasePopup;
        if (dialog->initPanel(pause, play)) {
            dialog->autorelease();
            return dialog;
        }
        delete dialog;
        return nullptr;
    }

private:
    PauseLayer* m_pause = nullptr;
    PlayLayer* m_play = nullptr;

    Slider* speedBar = nullptr;
    Slider* countBar = nullptr;
    CCLabelBMFont* speedText = nullptr;
    CCLabelBMFont* countText = nullptr;

    CCLabelBMFont* slotText = nullptr;
    static constexpr std::array<char const*, 6> slotNames{
        "Arriba izquierda", "Arriba derecha", "Medio izquierda",
        "Medio derecha", "Abajo izquierda", "Abajo derecha"
    };

    void displaySlot(int slot) {
        slotText->setString(fmt::format("Tabla: {}  >", slotNames[slot]).c_str());
        slotText->setScale(std::min(.4f, 180.f / std::max(1.f, slotText->getContentSize().width)));
    }

    void cycleSlot(CCObject*) {
        int slot = (std::clamp(Mod::get()->getSavedValue<int>("count-slot", 0), 0, 5) + 1) % 6;
        Mod::get()->setSavedValue<int>("count-slot", slot);
        displaySlot(slot);
        if (session.owner == m_play) {
            session.countSlot = slot;
            session.plottedScale = 0;
        }
    }

    void slotButton(float y) {
        auto* sprite = ButtonSprite::create("Tabla", 210, true, "bigFont.fnt", "GJ_button_04.png", 26.f, .5f);
        auto* item = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ShowcasePopup::cycleSlot));
        sprite->setString("");
        slotText = CCLabelBMFont::create("", "bigFont.fnt");
        slotText->setPosition({sprite->getContentSize().width * .5f, sprite->getContentSize().height * .5f});
        sprite->addChild(slotText, 3);
        displaySlot(std::clamp(Mod::get()->getSavedValue<int>("count-slot", 0), 0, 5));
        m_buttonMenu->addChildAtPosition(item, Anchor::BottomLeft, {170.f, y});
    }

    void changeSpeed(CCObject*) {
        auto value = fw::speedPercent(speedBar->getValue());
        speedText->setString(fmt::format("Practica  {:.2f}x", value * .01).c_str());
        Mod::get()->setSavedValue<int>("practice-percent", value);
        if (session.owner == m_play && session.mode == Mode::Record) {
            session.restorePitch();
            session.speed = value;
            session.practiceClock = {};
            session.lastStatusUpdate = {};
        }
    }

    void changeCounts(CCObject*) {
        auto value = fw::countPercent(countBar->getValue());
        countText->setString(fmt::format("Contadores  {}%", value).c_str());
        Mod::get()->setSavedValue<int>("count-percent", value);
        if (session.owner == m_play) session.countScale = value;
    }

    void sliderRow(bool practice, float y) {
        auto*& caption = practice ? speedText : countText;
        caption = CCLabelBMFont::create("", "bigFont.fnt");
        caption->setAnchorPoint({0.f, .5f});
        caption->setPosition({18.f, y});
        caption->setScale(.34f);
        m_mainLayer->addChild(caption);
        auto*& bar = practice ? speedBar : countBar;
        auto cb = practice ? menu_selector(ShowcasePopup::changeSpeed) : menu_selector(ShowcasePopup::changeCounts);
        bar = Slider::create(this, cb, .81f);
        bar->setPosition({235.f, y});
        m_mainLayer->addChild(bar, 5);
        int value = Mod::get()->getSavedValue<int>(practice ? "practice-percent" : "count-percent", 100);
        float fraction = practice ? (value - 10.f) / 90.f : (value - 70.f) / 130.f;
        bar->setValue(std::clamp(fraction, 0.f, 1.f));
        bar->updateBar();
        if (practice) changeSpeed(nullptr);
        else changeCounts(nullptr);
    }

    bool initPanel(PauseLayer* pause, PlayLayer* play) {
        if (!Popup::init(340.f, 280.f)) return false;
        setTitle("Frame Window Showcase", "goldFont.fnt", 0.69f);
        m_pause = pause;
        m_play = play;
        bool showResult = session.owner == play && !session.busy() && !session.message.empty();
        auto* help = CCLabelBMFont::create(showResult ? session.message.c_str() :
            "R = soltar wave  |  Toca Tabla para moverla", "bigFont.fnt");
        help->setScale(std::min(0.34f, 304.f / std::max(1.f, help->getContentSize().width)));
        help->setPosition({170.f, 237.f});
        m_mainLayer->addChild(help);
        bool busy = session.owner == play && session.busy();
        if (!busy || session.mode == Mode::Record) sliderRow(true, 208.f);
        if (!busy || session.mode == Mode::Showcase || session.mode == Mode::Record) {
            sliderRow(false, 176.f);
            slotButton(140.f);
        }
        if (busy) {
            if (session.mode == Mode::Record) {
                addButton(Action::Save, "Guardar tramo", {93.f, 93.f}, !session.waitingRetry);
                addButton(Action::Report, "Diagnostico", {247.f, 93.f}, true);
                addButton(Action::Stop, "Detener", {170.f, 45.f}, true);
            } else if (session.mode == Mode::Showcase) {
                addButton(Action::Stop, "Detener", {93.f, 76.f}, true);
                addButton(Action::Report, "Diagnostico", {247.f, 76.f}, true);
            } else {
                addButton(Action::Stop, "Detener", {170.f, 76.f}, true);
            }
        } else {
            addButton(Action::Record, "Grabar practica", {93.f, 99.f}, true);
            addButton(Action::Import, "Importar", {247.f, 99.f}, true);
            addButton(Action::Analyze, "Medir", {93.f, 64.f}, true);
            addButton(Action::Showcase, "Showcase", {247.f, 64.f}, true);
            addButton(Action::Export, "Exportar CSV", {93.f, 29.f}, true);
            addButton(Action::Audio, "Sonidos", {247.f, 29.f}, true);
        }
        return true;
    }

    void addButton(Action action, char const* title, CCPoint at, bool enabled) {
        auto* sprite = ButtonSprite::create(title);
        auto* item = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ShowcasePopup::choose));
        item->setTag(static_cast<int>(action));
        item->m_baseScale = std::min(0.7f, 122.f / std::max(1.f, sprite->getContentSize().width));
        item->setScale(item->m_baseScale);
        item->m_scaleMultiplier = 1.05f;
        item->setEnabled(enabled);
        if (!enabled) sprite->setOpacity(110);
        m_buttonMenu->addChildAtPosition(item, Anchor::BottomLeft, at);
    }

    void choose(CCObject* sender) {
        if (PlayLayer::get() != m_play || !allowed(m_play)) return;
        auto action = static_cast<Action>(sender->getTag());
        if (action == Action::Audio) {
            if (auto* dialog = CuePopup::create()) dialog->show();
            return;
        }
        if (action == Action::Report) {
            alert(session.report());
            return;
        }
        if (action == Action::Import) {
            importMacro();
            return;
        }
        if (action == Action::Export) {
            exportCsv();
            return;
        }
        if (action == Action::Record && (m_play->m_startPosObject || m_play->m_useReplay)) {
            alert("Abre el nivel desde 0 y desactiva el replay nativo antes de grabar.");
            return;
        }
        bool enterPractice = action == Action::Record && !m_play->m_isPracticeMode;
        session.attach(m_play);
        session.request = action;
        Ref<PauseLayer> pause = m_pause;
        onClose(nullptr);
        if (enterPractice) pause->onPracticeMode(nullptr);
        else pause->onResume(nullptr);
    }

    void importMacro() {
        Ref<PlayLayer> play = m_play;
        Ref<PauseLayer> pause = m_pause;
        file::FilePickOptions opts;
        opts.filters.push_back({"Macro GDR JSON", {"*.gdr.json", "*.json", "*.gdr"}});
        onClose(nullptr);
        async::spawn(file::pick(file::PickMode::OpenFile, std::move(opts)),
            [play, pause](file::PickResult result) {
                if (PlayLayer::get() != play.data() || !play->m_isPaused) return;
                if (result.isErr()) {
                    alert("El selector de archivos no pudo abrirse.");
                    return;
                }
                auto chosen = result.unwrap();
                if (!chosen) return;
                auto macro = fw::readGdr(*chosen);
                if (!macro) {
                    alert("El archivo debe ser un GDR en JSON con datos validos.");
                    return;
                }
                session.attach(play.data());
                if (session.busy()) return;
                session.imported = std::move(macro);
                pause->onResume(nullptr);
            });
    }

    void exportCsv() {
        auto csv = makeCsv(m_play);
        if (!csv) {
            alert("Mide al menos un click con los ajustes actuales.");
            return;
        }
        file::FilePickOptions opts;
        opts.defaultPath = fw::pathFor(levelKey(m_play), ".csv");
        opts.filters.push_back({"Tabla CSV", {"*.csv"}});
        onClose(nullptr);
        async::spawn(file::pick(file::PickMode::SaveFile, std::move(opts)),
            [csv = std::move(*csv)](file::PickResult result) {
                if (result.isErr()) {
                    alert("El selector de archivos no pudo abrirse.");
                    return;
                }
                auto path = result.unwrap();
                if (!path) return;
                alert(file::writeStringSafe(*path, csv).isOk() ? "CSV guardado." : "No se pudo escribir el CSV.");
            });
    }
};
}

class $modify(ShowcasePauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if (!allowed(PlayLayer::get())) return;
        auto* menu = CCMenu::create();
        menu->setID("frame-window-pause-menu"_spr);
        menu->setPosition({0.f, 0.f});
        auto* sprite = ButtonSprite::create("Frame Windows");
        auto* button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ShowcasePauseLayer::openPanel));
        auto size = CCDirector::sharedDirector()->getWinSize();
        button->m_baseScale = std::min(0.57f, 96.f / std::max(1.f, sprite->getContentSize().width));
        button->setScale(button->m_baseScale);
        button->m_scaleMultiplier = 1.05f;
        button->setPosition({size.width - 66.f, 23.f});
        menu->addChild(button);
        addChild(menu, 100);
    }

    void openPanel(CCObject*) {
        if (auto* play = PlayLayer::get(); allowed(play)) {
            if (auto* dialog = ShowcasePopup::create(this, play)) dialog->show();
        }
    }
};
