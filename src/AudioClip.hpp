#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <optional>
#include "Clip.hpp"

namespace fw {
// PandaWindow writes a fixed 44-byte PCM header, mono signed 16-bit LE.
// Bound the read before allocating or passing user data to the audio engine.
constexpr std::size_t maxWaveBytes = 44 + 2 * 192000 * 5;
inline std::string readWave(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    auto size = static_cast<std::streamoff>(in.tellg());
    if (size < 48 || size > static_cast<std::streamoff>(maxWaveBytes)) return {};
    std::string data(static_cast<std::size_t>(size), '\0');
    in.seekg(0);
    if (!in.read(data.data(), size)) return {};
    return data;
}

inline bool writeWave(std::filesystem::path const& path, std::string const& data) {
    if (data.size() < 48 || data.size() > maxWaveBytes) return false;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out || !out.write(data.data(), static_cast<std::streamsize>(data.size()))) return false;
    out.close();
    return out && readWave(path) == data;
}

inline bool validWave(std::string_view wave) {
    auto bytes = wave;
    auto u32 = [&](unsigned offset) {
        uint32_t v;
        std::memcpy(&v, wave.data() + offset, 4);
        return v;
    };
    if (bytes.size() < 48 || bytes.size() > maxWaveBytes || bytes.size() % 2 ||
        !bytes.starts_with("RIFF") || bytes.substr(8, 8) != "WAVEfmt " ||
        u32(4) != bytes.size() - 8 || u32(16) != 16 || u32(20) != 0x00010001 ||
        u32(24) < 4000 || u32(24) > 192000 || u32(28) != 2 * u32(24) ||
        u32(32) != 0x00100002 || bytes.substr(36, 4) != "data" ||
        u32(40) != bytes.size() - 44 || u32(40) > 10 * u32(24))
        return false;
    return true;
}

inline int16_t waveSample(std::string_view wave, std::size_t i) {
    int16_t v;
    std::memcpy(&v, wave.data() + 44 + 2 * i, 2);
    return v;
}

inline int waveRate(std::string_view wave) {
    uint32_t v;
    std::memcpy(&v, wave.data() + 24, 4);
    return static_cast<int>(v);
}

// Detect actual signal over a short interval, skipping leading silence.
inline std::optional<int> firstAudibleMs(std::string_view wave) {
    if (!validWave(wave)) return {};
    auto n = (wave.size() - 44) / 2;
    int rate = waveRate(wave);
    int peak = 0;
    for (std::size_t i = 0; i < n; ++i) peak = std::max(peak, std::abs(int(waveSample(wave, i))));
    if (peak < 10) return {};
    int threshold = std::max(10, peak / 50);
    for (std::size_t i = 0; i < n; ++i)
        if (std::abs(int(waveSample(wave, i))) >= threshold)
            return static_cast<int>(i * 1000 / rate);
    return {};
}

inline std::string prepareWave(std::string& wave) {
    if (!validWave(wave)) return "Recorte incompleto. Vuelve a elegir el video.";
    std::string_view bytes(wave);
    auto sample = [&](std::size_t i) {
        int16_t v;
        std::memcpy(&v, wave.data() + i, 2);
        return static_cast<int>(v);
    };
    int peak = 0;
    for (std::size_t i = 44; i < bytes.size(); i += 2)
        peak = std::max(peak, std::abs(sample(i)));
    if (peak < 10) return "Recorte en silencio. Ajusta Inicio o Duracion.";
    // Lift quiet videos, including clips from older versions, in memory only.
    if (peak < 21000) {
        float gain = std::min(32.f, 21000.f / peak);
        for (std::size_t i = 44; i < bytes.size(); i += 2) {
            auto v = static_cast<int16_t>(std::lround(sample(i) * gain));
            std::memcpy(wave.data() + i, &v, 2);
        }
    }
    return {};
}

// Align the attack without modifying the user's saved clip. Keep up to
// five milliseconds of lead-in to avoid cutting its first transient.
inline void trimCueLead(std::string& wave) {
    auto first = firstAudibleMs(wave);
    if (!first || *first <= 5) return;
    auto frames = static_cast<std::size_t>(*first - 5) * waveRate(wave) / 1000;
    wave.erase(44, frames * 2);
    auto riff = static_cast<uint32_t>(wave.size() - 8);
    auto data = static_cast<uint32_t>(wave.size() - 44);
    std::memcpy(wave.data() + 4, &riff, 4);
    std::memcpy(wave.data() + 40, &data, 4);
}

// All native players use one known format. The normalized WAV is retained
// on disk, and converted to 48 kHz mono PCM once per load, not per click.
inline std::vector<int16_t> pcm48(std::string_view wave) {
    if (!validWave(wave)) return {};
    int rate = waveRate(wave);
    std::size_t n = (wave.size() - 44) / 2;
    std::size_t length = (n * 48000 + rate - 1) / rate;
    std::vector<int16_t> out(length);
    for (std::size_t i = 0; i < length; ++i) {
        auto src = uint64_t(i) * rate;
        auto index = std::min<std::size_t>(src / 48000, n - 1);
        auto next = std::min(index + 1, n - 1);
        auto fraction = static_cast<int>(src % 48000);
        out[i] = static_cast<int16_t>((int64_t(waveSample(wave, index)) * (48000 - fraction)
            + int64_t(waveSample(wave, next)) * fraction) / 48000);
    }
    return out;
}

// Read only bounded 5-second intervals. Overlap prevents an impact near the
// end of a block from being missed by the clip's fade-out.
template<class Decode, class KeepGoing>
Clip locateAudio(int duration, int from, Decode decode, KeepGoing keepGoing) {
    Selection range;
    range.open(duration);
    range.setStart(from);
    int start = range.start;
    int end = std::min(duration, start + 60000);
    for (int at = start; at < end; at += 4500) {
        if (!keepGoing()) break;
        range.setStart(at);
        range.setLength(std::min(maxClipMs, end - at));
        auto candidate = decode(range);
        if (!candidate.error.empty()) {
            candidate.duration = duration;
            return candidate;
        }
        auto first = firstAudibleMs(candidate.wave);
        if (!first) continue;
        // Keep a short lead-in but include the entire audible effect.
        int chosen = std::max(start, at + *first - 30);
        range.setStart(chosen);
        range.setLength(maxClipMs);
        if (range.start != at || range.length != std::min(maxClipMs, end - at))
            candidate = decode(range);
        if (!candidate.error.empty()) {
            candidate.duration = duration;
            return candidate;
        }
        if (!firstAudibleMs(candidate.wave)) {
            return {duration, {}, "El recorte sigue en silencio. Ajusta Inicio."};
        }
        candidate.duration = duration;
        candidate.selectedStart = range.start;
        candidate.selectedLength = range.length;
        return candidate;
    }
    return {duration, {}, "Sin sonido en la busqueda. Ajusta Inicio y vuelve a buscar."};
}
}
