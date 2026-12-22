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

        void destroy() {
            if (object) (*object)->Destroy(object);
            object = nullptr; play = nullptr; queue = nullptr; volume = nullptr;
            held.reset();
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
            return true;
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
        for (auto& v : voices) if (create(v)) ++count;
        return count != 0;
    }
    void stop() {
        for (auto& v : voices) v.stop();
    }
    std::string play(Buffer pcm, float gain) {
        if (!pcm || pcm->empty()) return "PCM vacio.";
        if (!(gain > 0.f)) return "Sube Volumen PandaWindow en ajustes.";
        Voice* chosen = nullptr;
        for (auto& v : voices) {
            if (v.object && v.available()) { chosen = &v; break; }
        }
        if (!chosen) for (auto& v : voices) {
            if (v.object && (!chosen || v.order < chosen->order)) chosen = &v;
        }
        if (!chosen) {
            if (!warmup()) return "Android no pudo abrir la salida de audio.";
            for (auto& v : voices) if (v.object) { chosen = &v; break; }
        }
        if (!chosen) return "No hay reproductor de audio disponible.";
        auto& v = *chosen;
        if (!v.stop() && !create(v)) return "No se pudo reiniciar la salida Android.";
        auto millibel = static_cast<SLmillibel>(std::max(-9600.f, 2000.f * std::log10(std::min(gain, 1.f))));
        v.held = std::move(pcm);
        v.order = ++counter;
        if ((*v.volume)->SetVolumeLevel(v.volume, millibel) != SL_RESULT_SUCCESS ||
            (*v.queue)->Enqueue(v.queue, v.held->data(), static_cast<SLuint32>(v.held->size() * sizeof(int16_t))) != SL_RESULT_SUCCESS ||
            (*v.play)->SetPlayState(v.play, SL_PLAYSTATE_PLAYING) != SL_RESULT_SUCCESS) {
            v.destroy();
            return "Android no pudo iniciar el clip.";
        }
        return {};
    }
};
}
#endif
