#include "onnx_model_builder.hpp"
#include "mel_spectrogram.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <numeric>
#include <print>
#include <random>
#include <utility>

namespace {
constexpr int NUM_WORKERS = 10;
constexpr int NUM_LANES   = 5;
constexpr int TOTAL_CH    = 50;
constexpr int W1_SIZE     = TOTAL_CH * 64 * 3;
constexpr int W2_SIZE     = NUM_LANES * TOTAL_CH;

constexpr std::array<std::pair<int, int>, NUM_WORKERS> WORKER_BANDS = {{
    {0, 7}, {6, 15}, {12, 26}, {16, 30}, {24, 40},
    {28, 45}, {36, 52}, {42, 58}, {50, 64}, {0, 64}
}};

struct AdamState {
    std::vector<float> m, v;
    int t = 0;
    explicit AdamState(size_t n) : m(n, 0.0f), v(n, 0.0f) {}

    void step(std::vector<float>& params, const std::vector<float>& grads, float lr) {
        t++;
        constexpr float b1 = 0.9f, b2 = 0.999f, eps = 1e-8f;
        float corr1 = 1.0f - std::pow(b1, static_cast<float>(t));
        float corr2 = 1.0f - std::pow(b2, static_cast<float>(t));
        for (size_t i = 0; i < params.size(); ++i) {
            m[i] = b1 * m[i] + (1.0f - b1) * grads[i];
            v[i] = b2 * v[i] + (1.0f - b2) * grads[i] * grads[i];
            float m_hat = m[i] / corr1;
            float v_hat = v[i] / corr2;
            params[i] -= lr * m_hat / (std::sqrt(v_hat) + eps);
        }
    }
};

void init_workers(std::vector<float>& w1, std::vector<float>& b1) {
    w1.assign(W1_SIZE, 0.0f);
    b1.assign(TOTAL_CH, -0.35f);
    for (int w = 0; w < NUM_WORKERS; ++w) {
        auto [b_start, b_end] = WORKER_BANDS[w];
        int span = std::max(1, b_end - b_start);
        for (int lane = 0; lane < NUM_LANES; ++lane) {
            int ch = w * NUM_LANES + lane;
            int sub_start = b_start + (lane * span) / NUM_LANES;
            int sub_end   = std::max(sub_start + 1, b_start + ((lane + 1) * span) / NUM_LANES);
            for (int m = sub_start; m < sub_end && m < 64; ++m) {
                size_t idx = (ch * 64 + m) * 3;
                w1[idx + 0] = -1.5f;
                w1[idx + 1] =  2.0f;
                w1[idx + 2] =  0.3f;
            }
        }
    }
}

struct Sample {
    std::array<float, 64 * 3> patch;
    std::array<float, NUM_LANES> target;
};
} // namespace

bool build_starter_onnx_model(const std::filesystem::path& output_path) {
    std::vector<float> w1, b1;
    init_workers(w1, b1);

    constexpr std::array<float, NUM_WORKERS> IMPORTANCE = {
        0.35f, 0.25f, 0.40f, 0.35f, 0.55f, 0.45f, 0.60f, 0.45f, 0.20f, 0.30f
    };
    std::vector<float> w2(W2_SIZE, 0.0f);
    std::vector<float> b2 = {-1.15f, -1.10f, -1.05f, -1.05f, -1.10f};

    for (int out_l = 0; out_l < NUM_LANES; ++out_l) {
        for (int w = 0; w < NUM_WORKERS; ++w) {
            for (int in_l = 0; in_l < NUM_LANES; ++in_l) {
                int ch = w * NUM_LANES + in_l;
                w2[out_l * TOTAL_CH + ch] = (in_l == out_l) ? IMPORTANCE[w] : (-0.08f * IMPORTANCE[w]);
            }
        }
    }
    return export_moe10_onnx(output_path, w1, b1, w2, b2);
}

bool train_and_build_onnx_model(
    const std::vector<std::filesystem::path>& audio_files,
    const std::filesystem::path& output_path,
    int target_seconds,
    float learning_rate
) {
    std::vector<Sample> dataset;

    for (const auto& file : audio_files) {
        MelSpectrogram mel;
        Chart ref_chart;
        if (!compute_log_mel_spectrogram(file, mel) || !generate_spectral_chart(file, ref_chart)) continue;

        std::vector<std::array<float, NUM_LANES>> labels(mel.num_frames, {0, 0, 0, 0, 0});
        for (const auto& note : ref_chart.notes) {
            uint32_t f = note.time_ms / 10;
            if (f < mel.num_frames && note.lane < NUM_LANES) labels[f][note.lane] = 1.0f;
        }

        for (uint32_t f = 1; f + 1 < mel.num_frames; ++f) {
            bool has_note = (labels[f][0] + labels[f][1] + labels[f][2] + labels[f][3] + labels[f][4]) > 0.0f;
            if (!has_note && (f % 3 != 0)) continue;

            Sample s{};
            for (int m = 0; m < 64; ++m) {
                s.patch[m * 3 + 0] = mel.data[(f - 1) * 64 + m];
                s.patch[m * 3 + 1] = mel.data[f * 64 + m];
                s.patch[m * 3 + 2] = mel.data[(f + 1) * 64 + m];
            }
            s.target = labels[f];
            dataset.push_back(s);
        }
    }

    if (dataset.empty()) return build_starter_onnx_model(output_path);

    std::vector<float> w1, b1;
    init_workers(w1, b1);
    std::vector<float> w2(W2_SIZE, 0.05f);
    std::vector<float> b2(NUM_LANES, -1.2f);

    AdamState opt_w1(W1_SIZE), opt_b1(TOTAL_CH), opt_w2(W2_SIZE), opt_b2(NUM_LANES);
    std::vector<size_t> indices(dataset.size());
    std::iota(indices.begin(), indices.end(), 0);
    std::mt19937 rng(42);

    constexpr size_t BATCH_SIZE = 64;
    auto start_time = std::chrono::steady_clock::now();
    auto last_log   = start_time;
    int epoch = 0;

    std::println("Entraînement profond des 10 Workers ({} exemples, durée cible : {}s)...", dataset.size(), target_seconds);

    while (true) {
        auto now = std::chrono::steady_clock::now();
        double elapsed = std::chrono::duration<double>(now - start_time).count();
        if (elapsed >= static_cast<double>(target_seconds)) break;

        std::shuffle(indices.begin(), indices.end(), rng);
        double epoch_loss = 0.0;

        for (size_t start = 0; start < indices.size(); start += BATCH_SIZE) {
            size_t end = std::min(start + BATCH_SIZE, indices.size());
            float inv_b = 1.0f / static_cast<float>(end - start);

            std::vector<float> gw1(W1_SIZE, 0.0f), gb1(TOTAL_CH, 0.0f);
            std::vector<float> gw2(W2_SIZE, 0.0f), gb2(NUM_LANES, 0.0f);

            for (size_t idx = start; idx < end; ++idx) {
                const auto& s = dataset[indices[idx]];
                std::array<float, TOTAL_CH> h{};

                // Passe avant Couche 1 (10 Workers + ReLU)
                for (int ch = 0; ch < TOTAL_CH; ++ch) {
                    float sum = b1[ch];
                    const float* w_ptr = &w1[ch * 192];
                    for (int k = 0; k < 192; ++k) sum += w_ptr[k] * s.patch[k];
                    h[ch] = std::max(0.0f, sum);
                }

                // Passe avant Couche 2 (Fusion) + Rétropropagation
                std::array<float, TOTAL_CH> dh{};
                for (int lane = 0; lane < NUM_LANES; ++lane) {
                    float z = b2[lane];
                    for (int ch = 0; ch < TOTAL_CH; ++ch) z += w2[lane * TOTAL_CH + ch] * h[ch];
                    float pred = 1.0f / (1.0f + std::exp(-std::clamp(z, -15.0f, 15.0f)));
                    float tgt = s.target[lane];
                    float weight = (tgt > 0.5f) ? 3.5f : 1.0f;
                    float err = (pred - tgt) * weight * inv_b;

                    epoch_loss += -weight * (tgt * std::log(std::max(pred, 1e-6f)) + (1.0f - tgt) * std::log(std::max(1.0f - pred, 1e-6f)));
                    gb2[lane] += err;
                    for (int ch = 0; ch < TOTAL_CH; ++ch) {
                        gw2[lane * TOTAL_CH + ch] += err * h[ch];
                        dh[ch] += err * w2[lane * TOTAL_CH + ch];
                    }
                }

                // Rétropropagation Couche 1 (affine les filtres fréquentiels de chaque Worker)
                for (int ch = 0; ch < TOTAL_CH; ++ch) {
                    if (h[ch] <= 0.0f) continue;
                    gb1[ch] += dh[ch];
                    float* gw_ptr = &gw1[ch * 192];
                    for (int k = 0; k < 192; ++k) gw_ptr[k] += dh[ch] * s.patch[k];
                }
            }

            opt_w1.step(w1, gw1, learning_rate);
            opt_b1.step(b1, gb1, learning_rate);
            opt_w2.step(w2, gw2, learning_rate);
            opt_b2.step(b2, gb2, learning_rate);
        }

        epoch++;
        if (std::chrono::duration<double>(now - last_log).count() >= 10.0) {
            last_log = now;
            std::println("  [{:3.0f}s / {}s] Epoque {} | Loss: {:.4f}",
                elapsed, target_seconds, epoch, epoch_loss / static_cast<double>(dataset.size()));
        }
    }

    std::println("Entraînement terminé ({} époques en {}s) -> export '{}'", epoch, target_seconds, output_path.string());
    return export_moe10_onnx(output_path, w1, b1, w2, b2);
}
