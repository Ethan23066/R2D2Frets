#pragma once
#include <cstdint>
#include <filesystem>

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    bool init_and_load(const std::filesystem::path& audio_path);
    void play();
    void set_speed(float ratio);
    double position_ms() const;
    bool is_finished() const;
    void shutdown();

private:
    struct Impl;
    Impl* impl_ = nullptr;
};
