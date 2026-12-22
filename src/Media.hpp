#pragma once
#include "Clip.hpp"
#include "AudioClip.hpp"
#include <chrono>
#include <memory>
#include <Geode/fmod/fmod.hpp>
#ifdef __ANDROID__
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#endif

namespace fw {
#ifdef __ANDROID__
using Format = std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)>;
struct AudioTrack {
    int fd = -1;
    AMediaExtractor* reader = nullptr;
    AMediaCodec* codec = nullptr;
    bool started = false;
    ~AudioTrack() {
        if (started) AMediaCodec_stop(codec);
        if (codec) AMediaCodec_delete(codec);
        if (reader) AMediaExtractor_delete(reader);
        if (fd >= 0) close(fd);
    }
};

inline Clip androidClip(std::string const& path, Selection range) {
    AudioTrack track;
    track.fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    struct stat st{};
    if (track.fd < 0 || fstat(track.fd, &st) || st.st_size <= 0)
        return Clip::fail("Selecciona un archivo local del celular.");
    auto* reader = track.reader = AMediaExtractor_new();
    if (!reader || AMediaExtractor_setDataSourceFd(reader, track.fd, 0, st.st_size) != AMEDIA_OK)
        return Clip::fail("No se pudo abrir el archivo.");
    Format audio(nullptr, AMediaFormat_delete);
    const char* mime = nullptr;
    for (size_t i = 0; i < AMediaExtractor_getTrackCount(reader); ++i) {
        Format f(AMediaExtractor_getTrackFormat(reader, i), AMediaFormat_delete);
        if (f && AMediaFormat_getString(f.get(), "mime", &mime) && mime &&
            std::string_view(mime).starts_with("audio/") && AMediaExtractor_selectTrack(reader, i) == AMEDIA_OK) {
            audio = std::move(f);
            break;
        }
    }
    if (!audio) return Clip::fail("El archivo no tiene una pista de audio compatible.");
    std::string type(mime);
    int64_t duration = 0;
    if (!AMediaFormat_getInt64(audio.get(), "durationUs", &duration) || duration <= 0 || duration > 86400000000LL)
        return Clip::fail("No se pudo leer la duracion de la pista.");
    int ms = static_cast<int>((duration+999) / 1000);
    if (!range.duration) return {ms, {}, {}};
    if (ms != range.duration) return Clip::fail("Vuelve a seleccionar el archivo.");
    int32_t hz = 0, channels = 0, encoding = 2;
    auto format = [&](AMediaFormat* f) {
        AMediaFormat_getInt32(f, "sample-rate", &hz);
        AMediaFormat_getInt32(f, "channel-count", &channels);
        AMediaFormat_getInt32(f, "pcm-encoding", &encoding);
    };
    format(audio.get());
    Cut cut(range);
    auto append = [&](uint8_t* p, size_t n, int64_t pts) {
        PCM pcm;
        switch (encoding) {
            case 2: pcm = PCM::S16; break;
            case 3: pcm = PCM::U8; break;
            case 4: pcm = PCM::F32; break;
            case 21: pcm = PCM::S24; break;
            case 22: pcm = PCM::S32; break;
            default: return false;
        }
        return cut.append(p, n, hz, channels, pcm, pts);
    };
    // Seek a short distance before the cut so the decoder can warm up.
    int64_t origin = std::max<int64_t>(0, AMediaExtractor_getSampleTime(reader));
    int64_t stop = (range.start + range.length) * 1000LL;
    if (range.start > 250 && AMediaExtractor_seekTo(reader, origin + (range.start - 250) * 1000LL,
        AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC) != AMEDIA_OK)
        return Clip::fail("No se pudo buscar en este archivo.");
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    if (type == "audio/raw") {
        std::vector<uint8_t> block(262144);
        while (!cut.full() && std::chrono::steady_clock::now() < deadline) {
            auto time = AMediaExtractor_getSampleTime(reader);
            if (time < 0 || time - origin >= stop) break;
            auto size = AMediaExtractor_readSampleData(reader, block.data(), block.size());
            if (size <= 0 || static_cast<size_t>(size) > block.size() ||
                !append(block.data(), size, time - origin)) return Clip::fail("PCM no compatible.");
            if (!AMediaExtractor_advance(reader)) break;
        }
        return cut.finish();
    }
    auto* decoder = track.codec = AMediaCodec_createDecoderByType(type.c_str());
    if (!decoder || AMediaCodec_configure(decoder, audio.get(), nullptr, nullptr, 0) != AMEDIA_OK ||
        AMediaCodec_start(decoder) != AMEDIA_OK) return Clip::fail("Android no pudo decodificar esta pista.");
    track.started = true;
    bool ended = false;
    while (!cut.full()) {
        if (std::chrono::steady_clock::now() >= deadline) return Clip::fail("El audio tardo demasiado. Prueba otro archivo.");
        if (!ended) {
            auto i = AMediaCodec_dequeueInputBuffer(decoder, 2000);
            if (i >= 0) {
                size_t cap = 0;
                auto* p = AMediaCodec_getInputBuffer(decoder, i, &cap);
                if (!p) return Clip::fail("No se pudo leer la pista.");
                auto time = AMediaExtractor_getSampleTime(reader);
                auto n = (time < 0 || time - origin > stop + 250000) ? -1 :
                    AMediaExtractor_readSampleData(reader, p, cap);
                ended = n < 0;
                if ((!ended && static_cast<size_t>(n) > cap) ||
                    AMediaCodec_queueInputBuffer(decoder, i, 0, ended ? 0 : n, ended ? 0 : time,
                        ended ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0) != AMEDIA_OK)
                    return Clip::fail("Pista de audio incompleta.");
                if (!ended) AMediaExtractor_advance(reader);
            }
        }
        AMediaCodecBufferInfo info{};
        auto i = AMediaCodec_dequeueOutputBuffer(decoder, &info, 2500);
        if (i == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            Format f(AMediaCodec_getOutputFormat(decoder), AMediaFormat_delete);
            if (f) {
                // Output encoding is negotiated by the decoder, not the input
                // file's compressed track. Android defaults to signed PCM16.
                encoding = 2;
                format(f.get());
            }
        } else if (i >= 0) {
            bool valid = true;
            if (info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) {
                size_t cap = 0;
                auto* p = AMediaCodec_getOutputBuffer(decoder, i, &cap);
                valid = p && info.offset >= 0 && info.size <= 4194304 &&
                    static_cast<size_t>(info.offset) <= cap && static_cast<size_t>(info.size) <= cap - info.offset &&
                    append(p + info.offset, info.size, info.presentationTimeUs - origin);
            }
            AMediaCodec_releaseOutputBuffer(decoder, i, false);
            if (!valid) return Clip::fail("El tipo de muestras no es compatible.");
            if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) break;
        } else if (i != AMEDIACODEC_INFO_TRY_AGAIN_LATER && i != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) {
            return Clip::fail("No se pudo extraer el audio.");
        }
    }
    return cut.finish();
}
#endif

// FMOD handles standalone sound files on desktop and audio-only fallbacks.
inline Clip readClip(std::string const& path, Selection range, FMOD::System* system) {
#ifdef __ANDROID__
    Clip native = androidClip(path, range);
    if (native.error.empty()) return native;
    auto error = native.error;
#else
    std::string error = "Usa un archivo de audio compatible.";
#endif
    FMOD::Sound* raw = nullptr;
    if (!system || system->createSound(path.c_str(), FMOD_OPENONLY | FMOD_ACCURATETIME | FMOD_CREATESTREAM,
        nullptr, &raw) != FMOD_OK || !raw) return Clip::fail(error);
    auto release = [](FMOD::Sound* s) { s->release(); };
    std::unique_ptr<FMOD::Sound, decltype(release)> sound(raw, release);
    unsigned ms = 0;
    if (raw->getLength(&ms, FMOD_TIMEUNIT_MS) != FMOD_OK || !ms || ms > 86400000) return Clip::fail(error);
    if (!range.duration) return {static_cast<int>(ms), {}, {}};
    float frequency = 0;
    int channels = 0;
    FMOD_SOUND_FORMAT layout;
    if (raw->getDefaults(&frequency, nullptr) != FMOD_OK || !std::isfinite(frequency) ||
        frequency < 4000 || frequency > 192000 || raw->getFormat(nullptr, &layout, &channels, nullptr) != FMOD_OK ||
        channels < 1 || channels > 16) return Clip::fail(error);
    PCM format;
    switch (layout) {
        case FMOD_SOUND_FORMAT_PCM8: format = PCM::U8; break;
        case FMOD_SOUND_FORMAT_PCM16: format = PCM::S16; break;
        case FMOD_SOUND_FORMAT_PCM24: format = PCM::S24; break;
        case FMOD_SOUND_FORMAT_PCM32: format = PCM::S32; break;
        case FMOD_SOUND_FORMAT_PCMFLOAT: format = PCM::F32; break;
        default: return Clip::fail(error);
    }
    int hz = static_cast<int>(frequency);
    int64_t pos = int64_t(range.start) * hz / 1000;
    if (pos && (pos > UINT32_MAX || raw->seekData(static_cast<unsigned>(pos)) != FMOD_OK)) return Clip::fail(error);
    Cut cut(range);
    int frame = stride(format) * channels;
    std::vector<uint8_t> block(frame * 2048);
    while (!cut.full()) {
        unsigned n = 0;
        auto result = raw->readData(block.data(), static_cast<unsigned>(block.size()), &n);
        if (!n || n > block.size()) break;
        if (!cut.append(block.data(), n, hz, channels, format, range.start * 1000LL + int64_t(cut.samples.size()) * 1000000 / hz))
            return Clip::fail(error);
        if (result != FMOD_OK || n < static_cast<unsigned>(frame)) break;
    }
    return cut.finish();
}
}
