#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace fw {
constexpr int maxClipMs = 5000;
struct Selection {
    int duration = 0, start = 0, length = 0;
    void setStart(int ms) {
        start = std::clamp(ms, 0, std::max(0, duration - 10));
        setLength(length);
    }
    int limit() const { return std::min(maxClipMs, duration - start); }
    void setLength(int ms) {
        length = std::clamp(ms, std::min(10, limit()), limit());
    }
    void open(int ms) {
        duration = std::max(0, ms);
        start = 0;
        setLength(duration);
    }
};

struct Clip {
    int duration = 0;
    std::string wave;
    std::string error;
    int selectedStart = -1, selectedLength = 0;
    static Clip fail(std::string message) { return {0, {}, std::move(message)}; }
};

enum class PCM { U8, S16, S24, S32, F32 };
inline int stride(PCM format) {
    return format == PCM::U8 ? 1 : format == PCM::S16 ? 2 : format == PCM::S24 ? 3 : 4;
}
inline float amplitude(uint8_t const* src, PCM format) {
    if (format == PCM::U8) return (src[0] - 128) / 128.f;
    if (format == PCM::S16) {
        int16_t v; std::memcpy(&v, src, 2); return v / 32768.f;
    }
    if (format == PCM::F32) {
        float v; std::memcpy(&v, src, 4);
        return std::isfinite(v) ? std::clamp(v, -1.f, 1.f) : 0.f;
    }
    int32_t v = 0;
    int bytes = stride(format);
    std::memcpy(reinterpret_cast<uint8_t*>(&v) + 4 - bytes, src, bytes);
    return v / 2147483648.f;
}

// Decoders provide little-endian interleaved samples. Keep only the chosen
// interval, in mono. Memory use is bounded independently of the video length.
struct Cut {
    Selection range;
    int rate = 0;
    std::vector<float> samples, left;
    explicit Cut(Selection s) : range(s) {}
    bool full() const { return rate && int64_t(samples.size()) >= int64_t(range.length) * rate / 1000; }
    bool append(uint8_t const* data, std::size_t bytes, int hz, int channels, PCM format, int64_t timeUs) {
        if (!data || hz < 4000 || hz > 192000 || channels < 1 || channels > 16 ||
            (rate && rate != hz) || timeUs < -10000000 || timeUs > 90000000000LL) return false;
        rate = hz;
        int width = stride(format);
        int frame = channels * width;
        // Preserve presentation timestamps, including gaps at the start of a
        // video. Ignore repeated samples if adjacent buffers overlap.
        int64_t offset = std::llround((timeUs - range.start * 1000LL) * hz / 1000000.0);
        int64_t limit = int64_t(range.length) * hz / 1000;
        int64_t count = std::min<int64_t>(bytes / frame, limit - offset);
        int64_t skip = std::max<int64_t>(0, int64_t(samples.size()) - offset);
        if (skip >= count) return true;
        if (offset > int64_t(samples.size())) {
            samples.resize(static_cast<std::size_t>(offset), 0.f);
            if (channels == 2) left.resize(samples.size(), 0.f);
        }
        for (int64_t i = skip; i < count && !full(); ++i) {
            float f = amplitude(data + i * frame, format);
            if (channels == 2) left.push_back(f);
            for (int c = 1; c < channels; ++c) f += amplitude(data + i * frame + c * width, format);
            samples.push_back(f / channels);
        }
        return true;
    }
    Clip finish() const {
        if (!rate || samples.size() < 2) return Clip::fail("Sin audio en el intervalo. Prueba otro inicio.");
        std::string out;
        auto number = [&](uint32_t v, int n) {
            for (int i = 0; i < n; ++i) out.push_back(static_cast<char>((v >> (i*8)) & 255));
        };
        auto bytes = static_cast<uint32_t>(2 * samples.size());
        out.reserve(44 + bytes);
        out += "RIFF"; number(36 + bytes, 4); out += "WAVEfmt "; number(16, 4);
        number(1, 2); number(1, 2); number(rate, 4); number(rate * 2, 4);
        number(2, 2); number(16, 2); out += "data"; number(bytes, 4);
        // Some stereo effects have opposite polarity. Mixing those two channels
        // would erase the hit. Use the left channel when the mix collapses.
        auto peakOf = [](auto const& track) {
            float value = 0.f;
            for (float v : track) value = std::max(value, std::abs(v));
            return value;
        };
        float monoPeak = peakOf(samples);
        bool cancel = left.size() == samples.size() && monoPeak < .08f * peakOf(left);
        auto const& track = cancel ? left : samples;
        // Avoid quantizing a very quiet effect into zero samples. Cap the
        // gain so numerical decoder noise is not promoted to full volume.
        float peak = std::max(.002f, cancel ? peakOf(left) : monoPeak);
        for (std::size_t i = 0; i < samples.size(); ++i) {
            float fade = std::min({1.f, i * 2000.f / rate, (samples.size() - 1 - i) * 150.f / rate});
            number(static_cast<uint16_t>(std::lround(track[i] * fade * 21300.f / peak)), 2);
        }
        return {range.duration, std::move(out), {}};
    }
};
}
