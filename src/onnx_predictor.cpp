#include "onnx_predictor.hpp"
#include "mel_spectrogram.hpp"
#include <algorithm>
#include <array>
#include <print>
#include <vector>

#ifdef R2D2_HAS_ONNX
#include <onnxruntime_cxx_api.h>
#endif

bool generate_chart_auto(
    const std::filesystem::path& audio_path,
    const std::filesystem::path& model_path,
    Chart& out_chart,
    float threshold,
    uint32_t min_interval_ms
) {
#ifdef R2D2_HAS_ONNX
    if (std::filesystem::exists(model_path)) {
        MelSpectrogram mel;
        if (!compute_log_mel_spectrogram(audio_path, mel) || mel.num_frames < 128) {
            return generate_spectral_chart(audio_path, out_chart);
        }

        try {
            Ort::Env env(ORT_LOGGING_LEVEL_WARNING, "R2D2Frets");

            Ort::SessionOptions options;
            options.SetIntraOpNumThreads(1);
            options.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
            options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
            options.AddConfigEntry("session.intra_op.allow_spinning", "0");

            Ort::Session session(env, model_path.c_str(), options);

            Ort::AllocatorWithDefaultOptions allocator;
            auto input_name_ptr  = session.GetInputNameAllocated(0, allocator);
            auto output_name_ptr = session.GetOutputNameAllocated(0, allocator);
            const char* input_names[]  = { input_name_ptr.get() };
            const char* output_names[] = { output_name_ptr.get() };

            constexpr uint32_t WIN_FRAMES = 128;
            constexpr uint32_t N_MELS     = 64;
            constexpr uint32_t N_LANES    = 5;

            std::vector<int64_t> input_shape = {1, 1, N_MELS, WIN_FRAMES};
            std::vector<float> input_buf(N_MELS * WIN_FRAMES, 0.0f);
            std::vector<float> full_probs(mel.num_frames * N_LANES, 0.0f);

            auto mem_info = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

            for (uint32_t start_f = 0; start_f < mel.num_frames; start_f += WIN_FRAMES) {
                std::fill(input_buf.begin(), input_buf.end(), 0.0f);
                uint32_t valid_frames = std::min(WIN_FRAMES, mel.num_frames - start_f);

                for (uint32_t f = 0; f < valid_frames; ++f) {
                    for (uint32_t m = 0; m < N_MELS; ++m) {
                        input_buf[m * WIN_FRAMES + f] = mel.data[(start_f + f) * N_MELS + m];
                    }
                }

                Ort::Value input_tensor = Ort::Value::CreateTensor<float>(
                    mem_info, input_buf.data(), input_buf.size(), input_shape.data(), input_shape.size()
                );

                auto outputs = session.Run(Ort::RunOptions{nullptr}, input_names, &input_tensor, 1, output_names, 1);
                const float* probs = outputs[0].GetTensorData<float>();

                // Lecture du tenseur [1, 5 frettes, 1, 128 frames]
                for (uint32_t lane = 0; lane < N_LANES; ++lane) {
                    for (uint32_t f = 0; f < valid_frames; ++f) {
                        full_probs[(start_f + f) * N_LANES + lane] = probs[lane * WIN_FRAMES + f];
                    }
                }
            }

            out_chart = Chart{};
            out_chart.title = audio_path.stem().string();
            out_chart.audio_path = audio_path;
            out_chart.bpm = 120.0f;

            constexpr uint32_t half_win = 25;
            uint32_t last_global_ms = 0;
            uint8_t last_lane = 2;
            int direction = 1;
            const float rel_threshold = std::max(1.15f, (1.35f / std::max(threshold, 0.1f)) * 0.50f);

            for (uint32_t f = half_win; f + half_win < mel.num_frames; ++f) {
                uint32_t time_ms = f * 10;
                if (time_ms - last_global_ms < min_interval_ms) continue;

                int best_lane = -1;
                float best_ratio = 0.0f;

                for (uint32_t lane = 0; lane < N_LANES; ++lane) {
                    float p_prev = full_probs[(f - 1) * N_LANES + lane];
                    float p_curr = full_probs[f * N_LANES + lane];
                    float p_next = full_probs[(f + 1) * N_LANES + lane];

                    if (p_curr <= p_prev || p_curr < p_next) continue;

                    float local_sum = 0.0f;
                    for (uint32_t j = f - half_win; j <= f + half_win; ++j) {
                        local_sum += full_probs[j * N_LANES + lane];
                    }
                    float local_avg = std::max(local_sum / static_cast<float>(2 * half_win + 1), 1e-4f);
                    float ratio = p_curr / local_avg;

                    if (ratio > rel_threshold && ratio > best_ratio) {
                        best_ratio = ratio;
                        best_lane = static_cast<int>(lane);
                    }
                }

                if (best_lane >= 0) {
                    uint8_t lane = static_cast<uint8_t>(best_lane);
                    if (lane == last_lane && (time_ms - last_global_ms) < 280) {
                        if (last_lane == 4) direction = -1;
                        else if (last_lane == 0) direction = 1;
                        lane = static_cast<uint8_t>(static_cast<int>(last_lane) + direction);
                    }

                    out_chart.notes.push_back(Note{
                        .time_ms = time_ms,
                        .lane = lane,
                        .duration_ms = 0
                    });
                    last_global_ms = time_ms;
                    last_lane = lane;
                }
            }

            std::println("Chart générée via ONNX Runtime ({} notes)", out_chart.notes.size());
            return true;

        } catch (const Ort::Exception& e) {
            std::println(stderr, "Erreur ONNX ({}), repli sur l'analyse spectrale...", e.what());
        }
    }
#endif

    return generate_spectral_chart(audio_path, out_chart);
}
