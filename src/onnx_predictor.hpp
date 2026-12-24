#pragma once
#include "chart.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>

struct TrainerState {
    float rel_threshold = 1.11f;
    uint32_t min_interval_ms = 260;
    float learned_scroll_speed = 0.012f;
    uint32_t songs_trained = 0;

    void save(const std::filesystem::path& p = "onnx_trainer.cfg") const {
        std::ofstream f(p);
        if (f) f << rel_threshold << " " << min_interval_ms << " " << learned_scroll_speed << " " << songs_trained << "\n";
    }

    void load(const std::filesystem::path& p = "onnx_trainer.cfg") {
        std::ifstream f(p);
        if (f) f >> rel_threshold >> min_interval_ms >> learned_scroll_speed >> songs_trained;
    }
};

bool generate_chart_auto(
    const std::filesystem::path& audio_path,
    const std::filesystem::path& model_path,
    Chart& out_chart,
    TrainerState& trainer
);
