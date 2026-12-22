#pragma once
#include "AudioClip.hpp"
#ifdef __ANDROID__
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include <array>
#include <memory>
#include <vector>

namespace fw {
// A small, reusable pool of Android media players. Audio is independent of
// GD's paused mixer, and queued PCM remains alive until the player stops.
class AndroidSound {
    using Buffer = std::shared_ptr<const std::vector<int16_t>>;
    struct Voice {
        SLObjectItf object = nullptr;
        SLPlayItf play = nullptr;
        SLAndroidSimpleBufferQueueItf queue = nullptr;
        SLVolumeItf volume = nullptr;
        Buffer held;
        uint64_t order = 0;
        bool critical = false;
        bool running = false;

        void destroy() {
            if (object) (*object)->Destroy(object);
            object = nullptr; play = nullptr; queue = nullptr; volume = nullptr;
            held.reset();
            running = critical = false;
        }
        ~Voice() { destroy(); }
        bool stop() {
            if (!object) return true;
            if (!play || !queue || (*play)->SetPlayState(play, SL_PLAYSTATE_STOPPED) != SL_RESULT_SUCCESS ||
                (*queue)->Clear(queue) != SL_RESULT_SUCCESS) {
                destroy();
                return false;
            }
            held.reset();
            running = critical = false;
            return true;
        }
        bool start() {
            if (running) return true;
            running = play && (*play)->SetPlayState(play, SL_PLAYSTATE_PLAYING) == SL_RESULT_SUCCESS;
            return running;
        }
        bool available() const {
            if (!held) return true;
            SLAndroidSimpleBufferQueueState state{};
            return queue && (*queue)->GetState(queue, &state) == SL_RESULT_SUCCESS && state.count == 0;
        }
    };

    SLObjectItf engine = nullptr, mix = nullptr;
    SLEngineItf api = nullptr;
    std::array<Voice, 4> voices{};
    uint64_t counter = 0;

    bool initialize() {
        if (api && mix) return true;
        if (slCreateEngine(&engine, 0, nullptr, 0, nullptr, nullptr) == SL_RESULT_SUCCESS &&
            (*engine)->Realize(engine, SL_BOOLEAN_FALSE) == SL_RESULT_SUCCESS &&
            (*engine)->GetInterface(engine, SL_IID_ENGINE, &api) == SL_RESULT_SUCCESS &&
            (*api)->CreateOutputMix(api, &mix, 0, nullptr, nullptr) == SL_RESULT_SUCCESS &&
            (*mix)->Realize(mix, SL_BOOLEAN_FALSE) == SL_RESULT_SUCCESS) return true;
        if (mix) (*mix)->Destroy(mix);
        if (engine) (*engine)->Destroy(engine);
        engine = nullptr; mix = nullptr; api = nullptr;
        return false;
    }
    bool create(Voice& v) {
        if (v.object) return true;
        if (!initialize()) return false;
        SLDataLocator_AndroidSimpleBufferQueue locator{SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 1};
        SLDataFormat_PCM pcm{SL_DATAFORMAT_PCM, 1, SL_SAMPLINGRATE_48,
            SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
            SL_SPEAKER_FRONT_CENTER, SL_BYTEORDER_LITTLEENDIAN};
        SLDataSource src{&locator, &pcm};
        SLDataLocator_OutputMix output{SL_DATALOCATOR_OUTPUTMIX, mix};
        SLDataSink sink{&output, nullptr};
        SLInterfaceID ids[]{SL_IID_ANDROIDSIMPLEBUFFERQUEUE, SL_IID_VOLUME, SL_IID_ANDROIDCONFIGURATION};
        SLboolean required[]{SL_BOOLEAN_TRUE, SL_BOOLEAN_TRUE, SL_BOOLEAN_FALSE};
        if ((*api)->CreateAudioPlayer(api, &v.object, &src, &sink, 3, ids, required) != SL_RESULT_SUCCESS) {
            v.destroy();
            return false;
        }
        SLAndroidConfigurationItf config = nullptr;
        if ((*v.object)->GetInterface(v.object, SL_IID_ANDROIDCONFIGURATION, &config) == SL_RESULT_SUCCESS && config) {
            SLint32 stream = SL_ANDROID_STREAM_MEDIA;
            (*config)->SetConfiguration(config, SL_ANDROID_KEY_STREAM_TYPE, &stream, sizeof(stream));
        }
        if ((*v.object)->Realize(v.object, SL_BOOLEAN_FALSE) == SL_RESULT_SUCCESS &&
            (*v.object)->GetInterface(v.object, SL_IID_PLAY, &v.play) == SL_RESULT_SUCCESS &&
            (*v.object)->GetInterface(v.object, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &v.queue) == SL_RESULT_SUCCESS &&
            (*v.object)->GetInterface(v.object, SL_IID_VOLUME, &v.volume) == SL_RESULT_SUCCESS) return true;
        v.destroy();
        return false;
    }
public:
    static AndroidSound& get() { static AndroidSound output; return output; }
    ~AndroidSound() {
        for (auto& v : voices) v.destroy();
        if (mix) (*mix)->Destroy(mix);
        if (engine) (*engine)->Destroy(engine);
    }

    bool warmup() {
        if (!initialize()) return false;
        int count = 0;
        for (auto& v : voices) if (create(v)) {
            // Open the stream before the first rhythm event. An empty
            // buffer queue stays idle until PCM is enqueued.
            v.start();
            ++count;
        }
        return count != 0;
    }
    void stop() {
        for (auto& v : voices) v.stop();
    }
    std::string play(Buffer pcm, float gain, bool critical = false) {
        if (!pcm || pcm->empty()) return "PCM vacio.";
        if (!(gain > 0.f)) return "Sube Volumen PandaWindow en ajustes.";
        Voice* chosen = nullptr;
        // A new tight click supersedes the previous tight clip. Ordinary
        // clicks never interrupt a tight clip, even if all players are busy.
        if (critical) for (auto& v : voices) {
            if (v.object && v.critical && !v.available()) {
                chosen = &v;
                break;
            }
        }
        if (!chosen) for (auto& v : voices) {
            if (v.object && v.available()) { chosen = &v; break; }
        }
        if (!chosen) for (auto& v : voices) {
            if (v.object && !v.critical && (!chosen || v.order < chosen->order)) chosen = &v;
        }
        if (!chosen) {
            bool havePlayer = false;
            for (auto& v : voices) havePlayer |= v.object != nullptr;
            // If there is no ordinary voice, dropping an ordinary sound
            // is preferable to playing it later or interrupting 1/2f.
            if (havePlayer) return {};
            if (!warmup()) return "Android no pudo abrir la salida de audio.";
            for (auto& v : voices) if (v.object) { chosen = &v; break; }
        }
        if (!chosen) return "No hay reproductor de audio disponible.";
        auto& v = *chosen;
        // An already drained queue does not need STOP -> CLEAR -> PLAY,
        // which can add an Android mixer startup delay on every click.
        if (!v.available() && !v.stop() && !create(v)) return "No se pudo reiniciar la salida Android.";
        auto millibel = static_cast<SLmillibel>(std::max(-9600.f, 2000.f * std::log10(std::min(gain, 1.f))));
        v.held = std::move(pcm);
        v.order = ++counter;
        v.critical = critical;
        if ((*v.volume)->SetVolumeLevel(v.volume, millibel) != SL_RESULT_SUCCESS ||
            (*v.queue)->Enqueue(v.queue, v.held->data(), static_cast<SLuint32>(v.held->size() * sizeof(int16_t))) != SL_RESULT_SUCCESS ||
            !v.start()) {
            v.destroy();
            return "Android no pudo iniciar el clip.";
        }
        return {};
    }
};
}
#endif
