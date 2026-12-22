#pragma once

#include "Showcase.hpp"

#include <Geode/utils/file.hpp>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace fw {
struct Replay {
    int endTick = 0;
    bool completed = false;
    std::uint64_t seed = 13950119;
    std::vector<Input> inputs;
    std::vector<Sample> proof;
};

struct Options {
    int radius;
    int lookahead;
    bool moveRelease;
    int first;
    int last;
    bool quick;
};

using Results = std::vector<std::optional<Window>>;

inline std::uint64_t fingerprint(std::string_view value) {
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char byte : value) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    return hash;
}

inline auto pathFor(std::uint64_t levelKey, std::string_view extension) {
    return geode::Mod::get()->getSaveDir() / fmt::format("{:016x}{}", levelKey, extension);
}

inline std::string encode(Replay const& replay) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "FWS1 " << replay.endTick << ' ' << replay.completed << ' ' << replay.seed
        << ' ' << replay.inputs.size() << ' ' << replay.proof.size() << '\n';
    for (auto const& input : replay.inputs) {
        out << input.tick << ' ' << input.button << ' ' << input.playerOne << ' ' << input.down << '\n';
    }
    out << std::setprecision(9);
    for (auto const& point : replay.proof) {
        out << point.tick << ' ' << point.x << ' ' << point.y << ' '
            << point.x2 << ' ' << point.y2 << ' ' << point.dual << '\n';
    }
    return std::move(out).str();
}

inline std::optional<Replay> decode(std::string const& bytes) {
    Replay replay;
    std::istringstream in(bytes);
    in.imbue(std::locale::classic());
    std::string version;
    std::size_t inputCount = 0;
    std::size_t proofCount = 0;
    if (!(in >> version >> replay.endTick >> replay.completed >> replay.seed >> inputCount >> proofCount)
        || version != "FWS1" || !replay.seed || inputCount > maxInputs || proofCount > maxTicks / 60 + 2) {
        return std::nullopt;
    }
    replay.inputs.resize(inputCount);
    for (auto& input : replay.inputs) {
        if (!(in >> input.tick >> input.button >> input.playerOne >> input.down)) return std::nullopt;
    }
    if (!validInputs(replay.inputs, replay.endTick)) return std::nullopt;

    replay.proof.resize(proofCount);
    int previous = 0;
    for (auto& point : replay.proof) {
        if (!(in >> point.tick >> point.x >> point.y >> point.x2 >> point.y2 >> point.dual)
            || point.tick <= previous || point.tick > replay.endTick
            || !std::isfinite(point.x) || !std::isfinite(point.y)
            || !std::isfinite(point.x2) || !std::isfinite(point.y2)) return std::nullopt;
        previous = point.tick;
    }
    return replay;
}

inline std::optional<Replay> readReplay(std::uint64_t key) {
    auto read = geode::utils::file::readString(pathFor(key, ".fws"));
    return read.isOk() ? decode(read.unwrap()) : std::nullopt;
}

inline bool saveReplay(std::uint64_t key, Replay const& replay) {
    return geode::utils::file::writeStringSafe(pathFor(key, ".fws"), encode(replay)).isOk();
}

inline std::optional<Replay> readGdr(asp::fs::PathView path) {
    auto json = geode::utils::file::readJson(path);
    if (json.isErr()) return std::nullopt;
    auto const& root = json.unwrap();
    auto data = root.get("inputs");
    if (data.isErr()) return std::nullopt;
    auto inputs = data.unwrap().asArray();
    if (inputs.isErr() || inputs.unwrap().empty() || inputs.unwrap().size() > maxInputs) return std::nullopt;

    Replay replay;
    replay.completed = true;
    auto rate = root.get<double>("framerate").unwrapOr(240.0);
    auto duration = root.get<double>("duration").unwrapOr(0.0);
    auto seed = root.get<std::uint64_t>("seed").unwrapOr(replay.seed);
    if (!std::isfinite(rate) || rate < 1 || rate > 10000
        || !std::isfinite(duration) || duration < 0 || duration > maxTicks / ticksPerSecond) return std::nullopt;
    if (seed) replay.seed = seed;

    for (auto const& entry : inputs.unwrap()) {
        auto frame = entry.get<std::int64_t>("frame");
        auto button = entry.get<int>("btn");
        auto playerTwo = entry.get<bool>("2p");
        auto down = entry.get<bool>("down");
        if (frame.isErr() || button.isErr() || playerTwo.isErr() || down.isErr() || frame.unwrap() < 0) {
            return std::nullopt;
        }
        double tick = static_cast<double>(frame.unwrap()) * ticksPerSecond / rate;
        if (tick > maxTicks || button.unwrap() < 1 || button.unwrap() > 3) return std::nullopt;
        replay.inputs.push_back({
            std::max(1, static_cast<int>(std::lround(tick))), button.unwrap(), !playerTwo.unwrap(), down.unwrap()
        });
    }
    auto tail = static_cast<int>(std::ceil(duration * ticksPerSecond));
    replay.endTick = std::min(maxTicks, std::max(tail, replay.inputs.back().tick) + 10 * ticksPerSecond);
    return validInputs(replay.inputs, replay.endTick) ? std::optional(std::move(replay)) : std::nullopt;
}

inline Results readResults(std::uint64_t key, std::uint64_t replayKey, Options const& options, std::vector<Click> const& clicks) {
    auto count = clicks.size();
    Results results(count);
    auto read = geode::utils::file::readString(pathFor(key, ".windows"));
    if (read.isErr()) return results;
    std::istringstream in(read.unwrap());
    std::string version;
    std::uint64_t storedKey = 0;
    int radius = 0, lookahead = 0;
    bool moveRelease = false;
    if (!(in >> version >> storedKey >> radius >> lookahead >> moveRelease)
        || (version != "FWW1" && version != "FWW2" && version != "FWW3") || storedKey != replayKey || radius != options.radius
        || lookahead != options.lookahead || moveRelease != options.moveRelease) return results;
    bool quick = false;
    if (version != "FWW1" && !(in >> quick)) return results;
    // Old rows refer to press ordinals only. Interleaving new release
    // events must never attach a cached press to a different input.
    std::vector<std::size_t> presses;
    if (version != "FWW3") {
        for (std::size_t i = 0; i < count; ++i)
            if (!clicks[i].lift) presses.push_back(i);
    }
    std::size_t index;
    Window window;
    while (in >> index >> window.early >> window.late >> window.earlyCapped >> window.lateCapped) {
        int status = 0;
        if (version == "FWW3") {
            if (!(in >> status) || status < 0 || status > 1) return Results(count);
        } else {
            if (index >= presses.size()) return Results(count);
            index = presses[index];
        }
        if (index >= count || window.early < 0 || window.early > radius
            || window.late < 0 || window.late > radius) return Results(count);
        window.disposition = static_cast<Disposition>(status);
        if (window.disposition == Disposition::NonWave && !clicks[index].lift) continue;
        if (quick && !options.quick && window.capped()) continue;
        results[index] = window;
    }
    return results;
}

inline bool saveResults(std::uint64_t key, std::uint64_t replayKey, Options const& options, Results const& results) {
    std::ostringstream out;
    out << "FWW3 " << replayKey << ' ' << options.radius << ' ' << options.lookahead << ' '
        << options.moveRelease << ' ' << options.quick << '\n';
    for (std::size_t i = 0; i < results.size(); ++i) {
        if (!results[i]) continue;
        auto const& window = *results[i];
        out << i << ' ' << window.early << ' ' << window.late << ' '
            << window.earlyCapped << ' ' << window.lateCapped << ' ' << static_cast<int>(window.disposition) << '\n';
    }
    return geode::utils::file::writeStringSafe(pathFor(key, ".windows"), std::move(out).str()).isOk();
}
}
