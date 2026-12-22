#include "../src/Showcase.hpp"
#include "../src/Practice.hpp"
#include "../src/Cues.hpp"
#include "../src/Scan.hpp"
#include "../src/Clip.hpp"
#include "../src/AudioClip.hpp"


#include <cassert>

int main() {
    using namespace fw;
    // Both lanes, overlapping holds and duplicate ups. Each release
    // has its own range and keeps the press's original range selection.
    {
        std::vector<Input> route{{2,1,true,true},{4,1,false,true},{7,1,true,false},
            {8,1,true,false},{9,1,false,false},{10,1,true,true},{11,1,true,false}};
        auto edges = findClicks(route, 30, true, true);
        assert(edges.size() == 6);
        assert(edges[0].release == 2 && edges[1].release == 4);
        assert(edges[2].lift && edges[2].press == 2 && !edges[2].release && edges[2].number == 1);
        assert(edges[2].earliest == -4 && edges[2].latest == 0);
        assert(edges[3].lift && edges[3].number == 2 && edges[3].press == 4);
        assert(inRange(edges[3],2,2) && !inRange(edges[2],2,2));
        assert(edges[5].lift && edges[5].earliest == 0 && edges[5].latest == 19);
        auto changed = trialInputs(route,edges[2],-4);
        assert(changed[0].tick==2 && changed[1].tick==3 && !changed[1].down && changed[2].tick==4);
        assert(trialInputs(route, edges[2], -5).empty());
        assert(trialInputs(route, edges[2], 1).empty());
        assert(trialEnd(route, edges[2], -1, 5, 30)==12);
        Window ignored;
        ignored.disposition = Disposition::NonWave;
        assert(!ignored.visible());
        for (int width=1; width<=121; ++width) {
            Window w{width-1,0};
            assert(w.visible()==(width<=10));
            w.earlyCapped = true;
            assert(!w.visible());
        }
        for (int slot=0; slot<6; ++slot) for (int percent: {70,100,200}) {
            float y = 0;
            for (int row=0; row<7; ++row) {
                auto p = counterPosition(slot,percent,640,320,row);
                assert(p.y>y && p.y<280 && p.x==(slot%2 ? 628.f : 12.f));
                assert(p.right==bool(slot%2));
                y = p.y;
            }
        }
        assert(rescuePoint(1000,0)==760 && rescuePoint(1000,750)==0);
        // Even a disconnected island at +/- 5 cannot hide a tight edge.
        for (int e=0;e<=12;++e) for(int l=0;l<=12;++l) {
            Search exact;
            Click edge{0,{},-13,13,1,true};
            int left=0,right=0;
            while(auto offset=exact.next(edge,12,true)){
                if (*offset<0) { ++left; assert(*offset == -left); }
                else { ++right; assert(*offset == right); }
                exact.observe(*offset >= -e && *offset <= l);
            }
            assert(exact.window.width()==std::min(e+l+1,11));
            assert(exact.window.visible()==(e+l+1<=10));
        }
    }
    // A sparse mismatch, even at a dual transition, must not cancel Showcase.
    {
        Sample saved{60, 50.f, 70.f, 20.f, 80.f, false};
        Sample now = saved;
        ShowcaseMonitor monitor;
        now.x += .25f;
        assert(matches(saved, now));
        monitor.observe(saved, now);
        now.x += .01f;
        assert(!matches(saved, now)); // measurement still rejects this sample
        saved.tick = now.tick = 120;
        monitor.observe(saved, now);
        saved.tick = now.tick = 180;
        now.dual = true;
        monitor.observe(saved, now);
        assert(monitor.firstTick == 120 && monitor.dualChanges == 1 && monitor.longest == 2);
        saved.dual = true;
        now.x = saved.x;
        monitor.observe(saved, now);
        assert(!monitor.consecutive);
        now.y2 += 4;
        assert(!matches(saved, now));
        monitor.observe(saved, now);
        assert(monitor.checked == 5 && monitor.differences == 3 && monitor.longest == 2);
        monitor = {};
        assert(!monitor.checked && !monitor.firstTick);

        constexpr int end = 240 * ticksPerSecond;
        for (int t = 1; t <= end; ++t) {
            if (t % 60 == 0) {
                saved.tick = now.tick = t;
                monitor.observe(saved, now);
            }
            assert(playbackStep(t, end, true, false, false) == PlaybackStep::Playing);
        }
        assert(monitor.differences == end / 60);
        assert(playbackStep(end - 1, end, true, false, true) == PlaybackStep::Finished);
        assert(playbackStep(end + 1, end, true, false, true) == PlaybackStep::Finished);
        assert(playbackStep(end, end, false, false, false) == PlaybackStep::Finished);
        assert(playbackStep(120, end, true, true, false) == PlaybackStep::Died);
        assert(playbackStep(end, end, false, true, true) == PlaybackStep::Died);
        assert(playbackStep(end + 480, end, true, false, false) == PlaybackStep::Timeout);
        assert(playbackStep(maxTicks, maxTicks, true, false, false) == PlaybackStep::Timeout);
    }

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

    // A checkpoint can precede the jump, contain a hold, or be at zero.
    // The recorder can only edit its journal. Commands from GD remain authoritative.
    PracticeRecorder recorder;
    auto route = macro;
    recorder.restore(route, 6);
    assert(route.size() == 2 && recorder.held[0] && recorder.held[3]);
    recorder.inCommands = true;
    recorder.observe(route, 7, 1, true, false);
    recorder.afterReset(route, 7, false, true);
    assert(route.size() == 3 && !route.back().down && recorder.held[3]);
    recorder.afterReset(route, 8, false, false);
    assert(route.size() == 3); // the fallback only runs once
    recorder.restore(route, 6);
    recorder.afterReset(route, 7, false, false);
    assert(route.size() == 4 && route[2].tick == 7 && !route[2].down && !route[3].down);
    recorder.restore(route, 0);
    assert(route.empty() && !recorder.held[0] && !recorder.held[3]);
    recorder.afterReset(route, 1, true, true);
    assert(route.empty()); // a state sample cannot invent a press

    // The death suffix must disappear at each retry. A genuine new tap at
    // the first tick takes priority over a stale player-state snapshot.
    recorder.observe(route, 3, 1, true, true);
    for (int retry = 0; retry < 200; ++retry) {
        recorder.restore(route, 5);
        assert(route.size() == 1 && route.front().tick == 4);
        recorder.inCommands = true;
        recorder.observe(route, 6, 1, true, false);
        recorder.observe(route, 6, 1, true, true);
        recorder.observe(route, 6, 1, true, true);
        recorder.afterReset(route, 6, false, false);
        assert(route.size() == 3 && route[1].tick == 6 && !route[1].down);
        assert(route.back().down && route.back().tick == 6);
        recorder.observe(route, 7, 1, true, false);
        recorder.observe(route, 7, 1, false, true);
        assert(route.size() == 5 && !route.back().playerOne && validInputs(route, 7));
    }
    recorder.restore(route, 0);
    recorder.observe(route, 2, 1, true, true);
    recorder.observe(route, 2, 1, false, true);
    recorder.pause(route, 2);
    recorder.pause(route, 2);
    assert(route.size() == 4 && !route[2].down && !route[3].down);
    assert(route[2].playerOne && !route[3].playerOne && validInputs(route, 3));
    recorder.observe(route, 3, 1, true, true);
    assert(route.size() == 5 && route.back().down);
    recorder.restore(route, 1);
    assert(route.empty());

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
    assert(!cue.press({40, air, {1,0}}, true));
    for (int t=41; t<=48; ++t) assert(!cue.step(t, air, false));
    auto expired = cue.step(49, rise, false);
    assert(expired && expired->tick == 40 && expired->start.x == air.x);
    assert(!cue.step(50, rise, false));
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

    assert(workBudget(5, false) == 5 && workBudget(5, true) == 20);
    assert(workBudget(1, true) == 4 && workBudget(8, true) == 24);
    SimRate rate;
    rate.account(0, 240);
    rate.advance(.25);
    assert(rate.factor == 0);
    rate.account(240, 0);
    rate.account(3000, 3240);
    rate.advance(.25);
    assert(rate.factor == 4.0);
    rate.advance(.5);
    assert(rate.factor == 0);
    AnchorRecovery retry;
    assert(retry.ready(0));
    retry.reject(0);
    assert(!retry.ready(0) && retry.ready(1));
    retry.reject(1);
    retry.reject(2);
    assert(!retry.ready(5) && retry.ready(6));
    retry.verified();
    retry.reject(6);
    assert(retry.ready(7));
    Search pending;
    assert(pending.next(wide, 12, true) == -1);
    pending.observe(true);
    assert(pending.next(wide, 12, true) == -2);
    assert(pending.next(wide, 12, true) == -2 && pending.window.early == 1);

    for (bool turbo : {true, false}) {
        assert(scanBatch(0, 80, 200, 300, 60, 48, 30, turbo, false) == (turbo ? turboPrefixBatch : 4));
        assert(scanBatch(0, 80, 200, 300, 60, 48, 30, turbo, true) == 1);
        for (int t = 0; t < 200; ++t) {
            int n = scanBatch(t, 80, 200, 300, 60, 48, t < 30 ? 30 : 123, turbo, false);
            assert(n >= 1 && n <= (turbo ? turboPrefixBatch : 4));
            for (int boundary : {29, 30, 48, 60, 79, 80, 122, 123, 196, 200})
                if (t < boundary) assert(t + n <= boundary);
            if ((t >= 79 && t <= 82) || t >= 196 || (!turbo && t >= 79)) assert(n == 1);
        }
    }
    assert(scanBatch(130, 80, 200, 300, 60, 48, 0, true, false) == turboTrialBatch);
    assert(scanBatch(130, 80, 200, 139, 60, 48, 0, true, false) == 1);

    assert(scanBankLimit == 6 && bankInterval(240) == 240);
    assert(bankInterval(240 * 240) == 8229);
    assert(smallerBatch(turboPrefixBatch) == 12 && smallerBatch(12) == 4 && smallerBatch(4) == 1);
    assert(scanBatch(0, 80, 200, 300, 60, 48, 30, true, false, 4) == 4);
    assert(scanBatch(0, 80, 200, 300, 60, 48, 30, true, false, 1) == 1);
    // Model a full-prefix fallback with frequent proof checks and inputs.
    // Compare the number of outer engine update calls, not wall-clock time.
    auto countCalls = [](int cap) {
        int n = 0;
        for (int t=0; t<14400;) {
            int proof = (t/60+1)*60;
            int nextInput = (t/80+1)*80;
            t += scanBatch(t,14401,14600,14600,proof,0,nextInput,true,false,cap);
            ++n;
        }
        return n;
    };
    assert(countCalls(turboPrefixBatch) < countCalls(12));
    ScanProgress progress;
    progress.start(169, 20);
    assert(!progress.remaining());
    progress.done += 3;
    progress.seconds = 6.;
    assert(progress.remaining() == 292);
    assert(progress.fraction() > .13f && progress.fraction() < .14f);
    progress.start(10, 10);
    assert(progress.remaining() == 0 && progress.fraction() == 1.f);
    progress.start(9, 4);
    assert(!progress.remaining() && progress.seconds == 0);

    // Checkpoint is strictly before even the earliest legal move.
    for (int press = 1; press <= 14400; ++press) {
        Click c{0, std::nullopt, -std::min(press-1, 60), 60};
        for (int radius : {1, 12, 60}) {
            int at = checkpointFor(press, c, radius, 60);
            assert(at >= 0 && at % 60 == 0);
            assert(at == 0 || at + 8 < press + std::max(-radius, c.earliest));
        }
    }
    assert(pastTick(macro, 3) == 0 && pastTick(macro, 7) == 3);
    assert(pastTick(macro, 20) == macro.size());
    // Local reordering must match the old stable full sort, including
    // simultaneous presses, two-player overlaps and shifted releases.
    std::vector<Input> pattern;
    for (int i = 0; i < 20; ++i) {
        int t = 20 + 30*i;
        pattern.push_back({t, 1, true, true});
        pattern.push_back({t, 1, false, true});
        pattern.push_back({t+2, 1, false, false});
        pattern.push_back({t+8, 1, true, false});
    }
    TrialBuffer reusable;
    reusable.reset(pattern);
    std::vector<Input> fast;
    for (bool move : {false, true}) {
        for (auto const& c : findClicks(pattern, 640, move)) {
            for (int d = c.earliest; d <= c.latest; ++d) {
                auto expected = pattern;
                expected[c.press].tick += d;
                if (c.release) expected[*c.release].tick += d;
                std::stable_sort(expected.begin(), expected.end(),
                    [](auto const& a, auto const& b){ return a.tick < b.tick; });
                prepareTrial(fast, pattern, c, d);
                reusable.change(pattern, c, d);
                assert(reusable.events.size() == expected.size());
                assert(fast.size() == expected.size());
                for (std::size_t i=0; i<fast.size(); ++i) {
                    assert(fast[i].tick == expected[i].tick && channel(fast[i]) == channel(expected[i]));
                    assert(fast[i].down == expected[i].down);
                    auto const& actual = reusable.events[i];
                    assert(actual.tick == expected[i].tick && channel(actual) == channel(expected[i]));
                    assert(actual.down == expected[i].down);
                }
                int anchor = checkpointFor(pattern[c.press].tick, c, 60, 60);
                assert(pastTick(fast, anchor) == pastTick(pattern, anchor));
            }
        }
    }

    assert(speedPercent(0.f) == 10 && speedPercent(1.f) == 100);
    assert(countPercent(0.f) == 70 && countPercent(1.f) == 200);
    for (int percent = 10; percent <= 100; percent += 5) {
        assert(speedPercent((percent - 10) / 90.f) == percent);
        for (int fps : {60, 90, 120, 144}) {
            PracticeClock clock;
            double ticks = 0;
            for (int i = 0; i < 60 * fps; ++i)
                ticks += clock.advance(1.f / fps, percent) * ticksPerSecond;
            assert(std::abs(ticks - 14400 * percent / 100.) < 1.01);
        }
    }
    for (int percent = 70; percent <= 200; percent += 5)
        assert(countPercent((percent - 70) / 130.f) == percent);

    // Four-minute, 1200-click macro. Toggle early/late, then verify the
    // original event list and that each subsequent trial undoes its predecessor.
    std::vector<Input> longRun;
    for (int t = 24; t < 57600; t += 48) {
        longRun.push_back({t, 1, true, true});
        longRun.push_back({t+15, 1, true, false});
    }
    reusable.reset(longRun);
    auto longClicks = findClicks(longRun, 57600, false);
    assert(longClicks.size() == 1200);
    auto* storage = reusable.events.data();
    for (auto const& c : longClicks) {
        for (int offset : {-1,-2,-3,-4,-5,1,2,3,4,5}) {
            reusable.change(longRun, c, offset);
            assert(reusable.events.data() == storage);
            assert(reusable.events[c.press].tick == longRun[c.press].tick + offset);
            if (c.press) assert(reusable.events[c.press-2].tick == longRun[c.press-2].tick);
            assert(reusable.last - reusable.first == 1);
        }
    }
    reusable.reset(longRun);
    assert(reusable.events.back().tick == longRun.back().tick);
    PracticeRecorder log;
    log.restore(longRun, 0);
    assert(longRun.empty());
    log.observe(longRun, 0, 1, true, true);
    assert(longRun.size() == 1 && longRun[0].tick == 1);

    for (int i = 1; i <= 121; ++i) {
        assert(soundIndex(i) == std::min(i, 11) - 1);
        assert(bucket(soundIndex(i) + 1) == bucket(i));
    }

    Selection clip;
    clip.open(240000);
    assert(clip.length == 5000 && clip.start == 0);
    clip.setLength(30000);
    assert(clip.length == 5000);
    clip.setStart(239925);
    assert(clip.length == 75);
    clip.setStart(300000);
    assert(clip.start == 239990 && clip.length == 10);
    clip.open(500);
    clip.setStart(100);
    clip.setLength(200);
    Cut cut(clip);
    std::vector<int16_t> stereo(48000, 0);
    for (int i = 4800; i < 14400; ++i) stereo[i*2] = 10000;
    auto* data = reinterpret_cast<uint8_t const*>(stereo.data());
    assert(cut.append(data, 24000, 48000, 2, PCM::S16, 0));
    assert(cut.append(data+24000, 72000, 48000, 2, PCM::S16, 125000));
    assert(cut.full() && cut.samples.size() == 9600);
    for (auto f : cut.samples) assert(f == 5000.f/32768);
    auto wave = cut.finish();
    assert(wave.wave.size() == 44+19200 && wave.wave.starts_with("RIFF"));
    assert(wave.wave.substr(8,4) == "WAVE" && wave.wave.substr(36,4) == "data");
    assert(wave.wave[44] == 0 && wave.wave.back() == 0);
    assert(!Cut(clip).finish().error.empty());
    assert(!cut.append(nullptr, 4, 48000, 1, PCM::U8, 0));
    // Imported clips contain embedded NULs. Validate the complete file before
    // replacing a previous assignment, and never accept a silent selection.
    auto quiet = wave.wave;
    assert(prepareWave(quiet).empty());
    auto invalid = quiet.substr(0, quiet.size()-2);
    assert(!prepareWave(invalid).empty());
    invalid = quiet;
    invalid[0] = 'x';
    assert(!prepareWave(invalid).empty());
    invalid = quiet;
    std::fill(invalid.begin()+44, invalid.end(), 0);
    assert(!prepareWave(invalid).empty());

    Selection sel;
    sel.open(100);
    Cut opposite(sel);
    for (int i=0; i<4800; ++i) {
        stereo[2*i] = i % 20 < 10 ? 1000 : -1000;
        stereo[2*i+1] = -stereo[2*i];
    }
    assert(opposite.append(data, 19200, 48000, 2, PCM::S16, 0));
    auto second = opposite.finish().wave;
    assert(prepareWave(second).empty());
    assert(second.size() == 44 + 9600);
    std::array<std::string,11> voices{};
    voices[soundIndex(1)] = quiet;
    voices[soundIndex(2)] = second;
    assert(voices[soundIndex(Window{0,0}.width())] == quiet);
    assert(voices[soundIndex(Window{1,0}.width())] == second);
    assert(voices[soundIndex(Window{0,1}.width())] == second);
    assert(voices[soundIndex(Window{1,1}.width())].empty());

    // Synthetic video with no sound in the initial 7 seconds. The search
    // crosses the five-second boundary, picks the attack, and retains it.
    auto fakeDecoder = [](Selection range) {
        Cut clip(range);
        std::vector<int16_t> audio(48000 * range.length / 1000);
        for (std::size_t i=0;i<audio.size();++i) {
            auto ms = range.start + i / 48;
            if (ms >= 7210 && ms < 7850) audio[i] = i % 70 < 35 ? 1000 : -1000;
        }
        assert(clip.append(reinterpret_cast<uint8_t*>(audio.data()), audio.size()*2,
            48000, 1, PCM::S16, range.start*1000LL));
        return clip.finish();
    };
    auto detected = locateAudio(10000, 0, fakeDecoder, []{return true;});
    assert(detected.error.empty());
    assert(detected.selectedStart >= 7175 && detected.selectedStart <= 7210);
    assert(firstAudibleMs(detected.wave).value() < 50);
    assert(pcm48(detected.wave).size() == (detected.wave.size()-44)/2);
    auto trimmed = detected.wave;
    trimCueLead(trimmed);
    assert(validWave(trimmed) && firstAudibleMs(trimmed).value() <= 6);
    assert(trimmed.size() < detected.wave.size());
    auto fixedTrim = trimmed;
    trimCueLead(fixedTrim);
    assert(fixedTrim == trimmed);
    assert(!locateAudio(7000, 0, fakeDecoder, []{return true;}).error.empty());
    assert(!locateAudio(10000, 0, fakeDecoder, []{return false;}).error.empty());

    // Timestamp gaps are preserved and repeated buffers don't shift the sound.
    Selection gapRange; gapRange.open(100);
    Cut gap(gapRange);
    std::vector<int16_t> shortAudio(480, 12000);
    auto* bytes = reinterpret_cast<uint8_t*>(shortAudio.data());
    assert(gap.append(bytes, 960, 48000, 1, PCM::S16, 40000));
    assert(gap.samples.size()==2400 && gap.samples[1919]==0 && gap.samples[1920]>0);
    assert(gap.append(bytes, 960, 48000, 1, PCM::S16, 40000));
    assert(gap.samples.size()==2400);
    assert(firstAudibleMs(gap.finish().wave).value() == 40);
    Cut lowRate(gapRange);
    assert(lowRate.append(bytes, 960, 8000, 1, PCM::S16, 0));
    assert(pcm48(lowRate.finish().wave).size()==2880);
}
