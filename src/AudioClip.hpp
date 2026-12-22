#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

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

inline std::string prepareWave(std::string& wave) {
    std::string_view bytes(wave);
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
        return "Recorte incompleto. Vuelve a elegir el video.";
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
}
