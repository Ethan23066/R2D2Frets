#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include "audio.hpp"

struct AudioEngine::Impl {
    ma_engine engine{};
    ma_sound sound{};
    bool engine_init = false;
    bool sound_init = false;
    uint32_t sample_rate = 44100;
};

AudioEngine::AudioEngine() : impl_(new Impl()) {}

AudioEngine::~AudioEngine() {
    shutdown();
    delete impl_;
}

bool AudioEngine::init_and_load(const std::filesystem::path& audio_path) {
    shutdown();
    if (ma_engine_init(nullptr, &impl_->engine) != MA_SUCCESS) return false;
    impl_->engine_init = true;

    if (ma_sound_init_from_file(&impl_->engine, audio_path.string().c_str(),
                                MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION,
                                nullptr, nullptr, &impl_->sound) != MA_SUCCESS) {
        shutdown();
        return false;
                                }
    impl_->sound_init = true;
    impl_->sample_rate = ma_engine_get_sample_rate(&impl_->engine);
    return true;
}

void AudioEngine::play() {
    if (impl_->sound_init) ma_sound_start(&impl_->sound);
}

void AudioEngine::set_speed(float ratio) {
    if (impl_->sound_init) ma_sound_set_pitch(&impl_->sound, ratio);
}

double AudioEngine::position_ms() const {
    if (!impl_->sound_init || impl_->sample_rate == 0) return 0.0;
    ma_uint64 cursor = 0;
    ma_sound_get_cursor_in_pcm_frames(&impl_->sound, &cursor);
    return (static_cast<double>(cursor) * 1000.0) / static_cast<double>(impl_->sample_rate);
}

bool AudioEngine::is_finished() const {
    if (!impl_->sound_init) return true;
    return ma_sound_at_end(&impl_->sound) == MA_TRUE;
}

void AudioEngine::shutdown() {
    if (!impl_) return;
    if (impl_->sound_init) {
        ma_sound_uninit(&impl_->sound);
        impl_->sound_init = false;
    }
    if (impl_->engine_init) {
        ma_engine_uninit(&impl_->engine);
        impl_->engine_init = false;
    }
}