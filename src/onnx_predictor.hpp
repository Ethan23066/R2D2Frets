#pragma once

#include "chart.hpp"
#include "mel_spectrogram.hpp"
#include <filesystem>

bool generate_chart_auto(
    const std::filesystem::path& audio_path,
    const std::filesystem::path& model_path,
    Chart& out_chart,
    float threshold = 0.55f,
    uint32_t min_interval_ms = 110
);
