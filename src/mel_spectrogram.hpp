#pragma once

#include "chart.hpp"
#include <cstdint>
#include <filesystem>
#include <vector>

struct MelSpectrogram {
    uint32_t sample_rate = 44100;
    uint32_t hop_size = 441;     // 10 ms par frame à 44100 Hz
    uint32_t n_mels = 64;        // 64 bandes fréquentielles Mel
    uint32_t num_frames = 0;     // Nombre de frames temporelles
    std::vector<float> data;     // Taille : num_frames * n_mels
};

bool compute_log_mel_spectrogram(const std::filesystem::path& audio_path, MelSpectrogram& out_mel);

bool generate_spectral_chart(
    const std::filesystem::path& audio_path,
    Chart& out_chart,
    float sensitivity = 1.12f,
    uint32_t min_interval_ms = 90
);
