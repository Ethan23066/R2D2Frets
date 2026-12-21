#pragma once
#include <filesystem>
#include <vector>

bool export_moe10_onnx(
    const std::filesystem::path& output_path,
    const std::vector<float>& w1,
    const std::vector<float>& b1,
    const std::vector<float>& w2,
    const std::vector<float>& b2
);

bool build_starter_onnx_model(const std::filesystem::path& output_path);

// Entraîne les 10 Workers (w1, b1) et la fusion (w2, b2) avec Adam pendant target_seconds (par défaut 180s = 3 min)
bool train_and_build_onnx_model(
    const std::vector<std::filesystem::path>& audio_files,
    const std::filesystem::path& output_path,
    int target_seconds = 180,
    float learning_rate = 0.004f
);
