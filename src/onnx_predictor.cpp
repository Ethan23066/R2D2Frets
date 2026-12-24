#include "onnx_predictor.hpp"
#include "mel_spectrogram.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <print>
#include <vector>

#ifdef R2D2_HAS_HAILO
#include <hailo/hailort.hpp>
#endif

#ifdef R2D2_HAS_ONNX
#include <onnxruntime_cxx_api.h>
#endif

namespace {

constexpr uint32_t WIN_FRAMES = 128;
constexpr uint32_t N_MELS     = 64;
constexpr uint32_t N_LANES    = 5;

void decode_probs_to_chart(
    const std::filesystem::path& audio_path,
    const MelSpectrogram& mel,
    const std::vector<float>& full_probs,
    Chart& out_chart,
    float /*threshold*/,
    uint32_t min_interval_ms
) {
    out_chart = Chart{};
    out_chart.title = audio_path.stem().string();
    out_chart.audio_path = audio_path;
    out_chart.bpm = 120.0f;

    constexpr uint32_t half_win = 25;
    uint32_t last_global_ms = 0;
    uint8_t last_lane = 2;
    int direction = 1;

    // Rythme fluide et plaisant : ne garde que les vrais temps forts espacés d'au moins 260 ms
    const float rel_threshold = 1.11f;
    const uint32_t effective_min_ms = std::max<uint32_t>(min_interval_ms, 260);

    for (uint32_t f = half_win; f + half_win < mel.num_frames; ++f) {
        uint32_t time_ms = f * 10;
        if (time_ms < last_global_ms + effective_min_ms) continue;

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
            if (lane == last_lane && (time_ms - last_global_ms) < 420) {
                if (last_lane == 4) direction = -1;
                else if (last_lane == 0) direction = 1;
                lane = static_cast<uint8_t>(static_cast<int>(last_lane) + direction);
            }

            // Mesurer la durée de maintien (sustain) en frames de 10 ms
            float p_peak = full_probs[f * N_LANES + best_lane];
            float sustain_floor = p_peak * 0.88f;
            uint32_t end_f = f + 1;
            while (end_f + 1 < mel.num_frames && (end_f - f) < 220 &&
                   full_probs[end_f * N_LANES + best_lane] >= sustain_floor) {
                end_f++;
            }

            uint32_t raw_dur_ms = (end_f - f) * 10;
            uint32_t duration_ms = (raw_dur_ms >= 300) ? raw_dur_ms : 0;

            out_chart.notes.push_back(Note{
                .time_ms = time_ms,
                .lane = lane,
                .duration_ms = duration_ms
            });

            // Laisse respirer la piste après une note longue
            last_global_ms = time_ms + duration_ms;
            last_lane = lane;
        }
    }
}

#ifdef R2D2_HAS_HAILO
bool run_hailo_hef(const std::filesystem::path& hef_path, const MelSpectrogram& mel, std::vector<float>& full_probs) {
    auto vdevice = hailort::VDevice::create();
    if (!vdevice) return false;

    auto infer_model = vdevice.value()->create_infer_model(hef_path.string());
    if (!infer_model) return false;

    infer_model.value()->input()->set_format_type(HAILO_FORMAT_TYPE_FLOAT32);
    infer_model.value()->output()->set_format_type(HAILO_FORMAT_TYPE_FLOAT32);

    auto configured = infer_model.value()->configure();
    if (!configured) return false;

    auto bindings = configured.value().create_bindings();
    if (!bindings) return false;

    std::vector<float> in_buf(N_MELS * WIN_FRAMES, 0.0f);
    std::vector<float> out_buf(N_LANES * WIN_FRAMES, 0.0f);
    bindings.value().input()->set_buffer(hailort::MemoryView(in_buf.data(), in_buf.size() * sizeof(float)));
    bindings.value().output()->set_buffer(hailort::MemoryView(out_buf.data(), out_buf.size() * sizeof(float)));

    full_probs.assign(mel.num_frames * N_LANES, 0.0f);
    for (uint32_t start_f = 0; start_f < mel.num_frames; start_f += WIN_FRAMES) {
        std::fill(in_buf.begin(), in_buf.end(), 0.0f);
        uint32_t valid = std::min(WIN_FRAMES, mel.num_frames - start_f);
        for (uint32_t m = 0; m < N_MELS; ++m) {
            for (uint32_t f = 0; f < valid; ++f) in_buf[m * WIN_FRAMES + f] = mel.data[(start_f + f) * N_MELS + m];
        }
        if (configured.value().run(bindings.value(), std::chrono::milliseconds(1000)) != HAILO_SUCCESS) return false;
        for (uint32_t f = 0; f < valid; ++f) {
            for (uint32_t lane = 0; lane < N_LANES; ++lane) full_probs[(start_f + f) * N_LANES + lane] = out_buf[f * N_LANES + lane];
        }
    }
    return true;
}
#endif

} // namespace

bool generate_chart_auto(
    const std::filesystem::path& audio_path,
    const std::filesystem::path& model_path,
    Chart& out_chart,
    float threshold,
    uint32_t min_interval_ms
) {
    MelSpectrogram mel;
    bool has_mel = compute_log_mel_spectrogram(audio_path, mel) && mel.num_frames >= WIN_FRAMES;

#ifdef R2D2_HAS_HAILO
    std::filesystem::path hef_path = model_path.parent_path() / "r2d2frets.hef";
    if (has_mel && std::filesystem::exists(hef_path)) {
        std::vector<float> full_probs;
        if (run_hailo_hef(hef_path, mel, full_probs)) {
            decode_probs_to_chart(audio_path, mel, full_probs, out_chart, threshold, min_interval_ms);
            std::println("Chart générée via NPU Hailo-10H ({} notes)", out_chart.notes.size());
            return true;
        }
    }
#endif

#ifdef R2D2_HAS_ONNX
    if (has_mel && std::filesystem::exists(model_path)) {
        try {
            Ort::Env env(ORT_LOGGING_LEVEL_WARNING, "R2D2Frets");
            Ort::SessionOptions opts;
            opts.SetIntraOpNumThreads(1);
            opts.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
            opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
            opts.AddConfigEntry("session.intra_op.allow_spinning", "0");

            Ort::Session session(env, model_path.c_str(), opts);
            Ort::AllocatorWithDefaultOptions alloc;
            auto in_name  = session.GetInputNameAllocated(0, alloc);
            auto out_name = session.GetOutputNameAllocated(0, alloc);
            const char* in_names[]  = {in_name.get()};
            const char* out_names[] = {out_name.get()};

            std::vector<int64_t> shape = {1, 1, N_MELS, WIN_FRAMES};
            std::vector<float> in_buf(N_MELS * WIN_FRAMES, 0.0f);
            std::vector<float> full_probs(mel.num_frames * N_LANES, 0.0f);
            auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

            for (uint32_t start_f = 0; start_f < mel.num_frames; start_f += WIN_FRAMES) {
                std::fill(in_buf.begin(), in_buf.end(), 0.0f);
                uint32_t valid = std::min(WIN_FRAMES, mel.num_frames - start_f);
                for (uint32_t f = 0; f < valid; ++f) {
                    for (uint32_t m = 0; m < N_MELS; ++m) in_buf[m * WIN_FRAMES + f] = mel.data[(start_f + f) * N_MELS + m];
                }
                Ort::Value tensor = Ort::Value::CreateTensor<float>(mem, in_buf.data(), in_buf.size(), shape.data(), shape.size());
                auto outputs = session.Run(Ort::RunOptions{nullptr}, in_names, &tensor, 1, out_names, 1);
                const float* probs = outputs[0].GetTensorData<float>();
                for (uint32_t lane = 0; lane < N_LANES; ++lane) {
                    for (uint32_t f = 0; f < valid; ++f) full_probs[(start_f + f) * N_LANES + lane] = probs[lane * WIN_FRAMES + f];
                }
            }

            decode_probs_to_chart(audio_path, mel, full_probs, out_chart, threshold, min_interval_ms);
            std::println("Chart générée via ONNX Runtime ({} notes)", out_chart.notes.size());
            return true;
        } catch (const Ort::Exception& e) {
            std::println(stderr, "Erreur ONNX ({}), repli spectral...", e.what());
        }
    }
#endif

    return generate_spectral_chart(audio_path, out_chart);
}
