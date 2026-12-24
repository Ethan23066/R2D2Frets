#include "onnx_predictor.hpp"
#include "mel_spectrogram.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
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

uint32_t refine_note_ms(const MelSpectrogram& mel, uint32_t approx_ms) {
    uint32_t cf = approx_ms / 10;
    if (cf < 2 || cf + 2 >= mel.num_frames) return approx_ms;

    auto energy = [&](uint32_t f) {
        float s = 0.0f;
        for (uint32_t m = 0; m < N_MELS; ++m) s += mel.data[f * N_MELS + m];
        return s;
    };
    float ep = energy(cf - 1), ec = energy(cf), en = energy(cf + 1);
    float denom = ep - 2.0f * ec + en;
    if (std::abs(denom) <= 1e-5f) return approx_ms;

    float delta = std::clamp(0.5f * (ep - en) / denom, -0.5f, 0.5f);
    int exact_ms = static_cast<int>(approx_ms) + static_cast<int>(std::round(delta * 10.0f));
    return static_cast<uint32_t>(std::max(0, exact_ms));
}

void decode_probs_with_live_tester(
    const std::filesystem::path& audio_path,
    const MelSpectrogram& mel,
    const std::vector<float>& full_probs,
    Chart& out_chart,
    TrainerState& trainer
) {
    out_chart = Chart{};
    out_chart.title = audio_path.stem().string();
    out_chart.audio_path = audio_path;
    out_chart.bpm = 120.0f;

    constexpr uint32_t half_win = 25;
    uint32_t last_global_ms = 0;
    uint8_t last_lane = 2;
    int direction = 1;

    float cur_threshold = trainer.rel_threshold;
    uint32_t cur_min_ms = trainer.min_interval_ms;
    bool tester_calibrated = false;

    for (uint32_t f = half_win; f + half_win < mel.num_frames; ++f) {
        uint32_t time_ms = f * 10;
        if (time_ms < last_global_ms + cur_min_ms) continue;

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

            if (ratio > cur_threshold && ratio > best_ratio) {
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

            float p_peak = full_probs[f * N_LANES + best_lane];
            float sustain_floor = p_peak * 0.88f;
            uint32_t end_f = f + 1;
            while (end_f + 1 < mel.num_frames && (end_f - f) < 220 &&
                   full_probs[end_f * N_LANES + best_lane] >= sustain_floor) {
                end_f++;
            }

            uint32_t raw_dur_ms = (end_f - f) * 10;
            uint32_t duration_ms = (raw_dur_ms >= 300) ? raw_dur_ms : 0;
            uint32_t exact_ms = refine_note_ms(mel, time_ms);

            out_chart.notes.push_back(Note{
                .time_ms = exact_ms,
                .lane = lane,
                .duration_ms = duration_ms
            });

            last_global_ms = exact_ms + duration_ms;
            last_lane = lane;

            if (!tester_calibrated && out_chart.notes.size() == 20) {
                tester_calibrated = true;

                std::vector<uint32_t> ioi;
                for (size_t i = 1; i < 20; ++i) {
                    uint32_t dt = out_chart.notes[i].time_ms - out_chart.notes[i - 1].time_ms;
                    if (dt >= 200 && dt <= 1200) ioi.push_back(dt);
                }

                float bpm = 120.0f;
                if (!ioi.empty()) {
                    std::sort(ioi.begin(), ioi.end());
                    uint32_t med_ms = ioi[ioi.size() / 2];
                    bpm = 60000.0f / static_cast<float>(med_ms);
                    while (bpm < 85.0f) bpm *= 2.0f;
                    while (bpm > 175.0f) bpm *= 0.5f;
                }
                out_chart.bpm = bpm;
                trainer.learned_scroll_speed = std::clamp(0.0115f * (bpm / 120.0f), 0.0085f, 0.0175f);

                double span_sec = std::max(1.0, static_cast<double>(out_chart.notes[19].time_ms - out_chart.notes[0].time_ms) / 1000.0);
                double nps_20 = 19.0 / span_sec;

                if (nps_20 > 2.8) {
                    cur_threshold = std::min(1.22f, cur_threshold + 0.02f);
                    cur_min_ms = std::min<uint32_t>(340, cur_min_ms + 20);
                } else if (nps_20 < 1.8) {
                    cur_threshold = std::max(1.04f, cur_threshold - 0.02f);
                    cur_min_ms = std::max<uint32_t>(210, cur_min_ms - 20);
                }

                trainer.rel_threshold = cur_threshold;
                trainer.min_interval_ms = cur_min_ms;
                trainer.songs_trained++;
                trainer.save();

                std::println("  [Testeur 20 notes] Tempo={:.1f} BPM ({:.2f} n/s) -> Suite: seuil={:.3f}, écart={}ms, vitesse={:.4f}",
                             bpm, nps_20, cur_threshold, cur_min_ms, trainer.learned_scroll_speed);
            }
        }
    }

    uint32_t last_slowmo_ms = 0;
    for (size_t i = 0; i + 3 < out_chart.notes.size(); ++i) {
        uint32_t span_ms = out_chart.notes[i + 3].time_ms - out_chart.notes[i].time_ms;
        if (span_ms < 980 && (out_chart.notes[i].time_ms - last_slowmo_ms) > 8000) {
            out_chart.notes[i].is_slowmo = true;
            last_slowmo_ms = out_chart.notes[i].time_ms;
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
    TrainerState& trainer
) {
    auto t0 = std::chrono::steady_clock::now();
    MelSpectrogram mel;
    bool has_mel = compute_log_mel_spectrogram(audio_path, mel) && mel.num_frames >= WIN_FRAMES;

#ifdef R2D2_HAS_HAILO
    std::filesystem::path hef_path = model_path.parent_path() / "r2d2frets.hef";
    if (has_mel && std::filesystem::exists(hef_path)) {
        std::vector<float> full_probs;
        if (run_hailo_hef(hef_path, mel, full_probs)) {
            decode_probs_with_live_tester(audio_path, mel, full_probs, out_chart, trainer);
            std::println("Chart générée via NPU Hailo-10H ({} notes)", out_chart.notes.size());
            return true;
        }
    }
#endif

#ifdef R2D2_HAS_ONNX
    if (has_mel && std::filesystem::exists(model_path)) {
        try {
            static Ort::Env env(ORT_LOGGING_LEVEL_WARNING, "R2D2Frets");
            Ort::SessionOptions opts;
            opts.SetIntraOpNumThreads(0);
            opts.SetInterOpNumThreads(0);
            opts.SetExecutionMode(ExecutionMode::ORT_PARALLEL);
            opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);

            Ort::Session session(env, model_path.c_str(), opts);
            Ort::AllocatorWithDefaultOptions alloc;
            auto in_name  = session.GetInputNameAllocated(0, alloc);
            auto out_name = session.GetOutputNameAllocated(0, alloc);
            const char* in_names[]  = {in_name.get()};
            const char* out_names[] = {out_name.get()};

            uint32_t num_windows = (mel.num_frames + WIN_FRAMES - 1) / WIN_FRAMES;
            std::vector<int64_t> shape = {static_cast<int64_t>(num_windows), 1, N_MELS, WIN_FRAMES};
            std::vector<float> batch_in(static_cast<size_t>(num_windows) * N_MELS * WIN_FRAMES, 0.0f);

            for (uint32_t w = 0; w < num_windows; ++w) {
                uint32_t start_f = w * WIN_FRAMES;
                uint32_t valid = std::min(WIN_FRAMES, mel.num_frames - start_f);
                size_t w_offset = static_cast<size_t>(w) * N_MELS * WIN_FRAMES;
                for (uint32_t f = 0; f < valid; ++f) {
                    for (uint32_t m = 0; m < N_MELS; ++m) {
                        batch_in[w_offset + m * WIN_FRAMES + f] = mel.data[(start_f + f) * N_MELS + m];
                    }
                }
            }

            auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
            Ort::Value tensor = Ort::Value::CreateTensor<float>(mem, batch_in.data(), batch_in.size(), shape.data(), shape.size());
            auto outputs = session.Run(Ort::RunOptions{nullptr}, in_names, &tensor, 1, out_names, 1);
            const float* probs = outputs[0].GetTensorData<float>();

            std::vector<float> full_probs(mel.num_frames * N_LANES, 0.0f);
            for (uint32_t w = 0; w < num_windows; ++w) {
                uint32_t start_f = w * WIN_FRAMES;
                uint32_t valid = std::min(WIN_FRAMES, mel.num_frames - start_f);
                size_t out_offset = static_cast<size_t>(w) * N_LANES * WIN_FRAMES;
                for (uint32_t lane = 0; lane < N_LANES; ++lane) {
                    for (uint32_t f = 0; f < valid; ++f) {
                        full_probs[(start_f + f) * N_LANES + lane] = probs[out_offset + lane * WIN_FRAMES + f];
                    }
                }
            }

            decode_probs_with_live_tester(audio_path, mel, full_probs, out_chart, trainer);
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
            std::println("[ONNX Batch {}ms] {} notes générées", ms, out_chart.notes.size());
            return true;
        } catch (const Ort::Exception& e) {
            std::println(stderr, "Erreur ONNX ({}), repli spectral...", e.what());
        }
    }
#endif

    return generate_spectral_chart(audio_path, out_chart);
}
