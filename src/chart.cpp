#include "chart.hpp"
#include "miniaudio.h"

#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace {
    std::string trim(const std::string& s) {
        const auto start = s.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) return "";
        const auto end = s.find_last_not_of(" \t\r\n");
        return s.substr(start, end - start + 1);
    }
}

bool load_chart(const std::filesystem::path& path, Chart& out_chart) {
    std::ifstream file(path);
    if (!file.is_open()) return false;

    out_chart = Chart{};
    std::string line;

    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;

        // Métadonnées : CLE=VALEUR
        if (const auto eq_pos = line.find('='); eq_pos != std::string::npos) {
            const std::string key = trim(line.substr(0, eq_pos));
            const std::string val = trim(line.substr(eq_pos + 1));

            if (key == "TITLE") out_chart.title = val;
            else if (key == "AUDIO") out_chart.audio_path = val;
            else if (key == "BPM") out_chart.bpm = std::stof(val);
            else if (key == "OFFSET_MS") out_chart.offset_ms = std::stoi(val);
            continue;
        }

        // Notes : time_ms, lane, duration_ms
        std::stringstream ss(line);
        std::string part;
        Note note{};

        if (std::getline(ss, part, ',')) note.time_ms = static_cast<uint32_t>(std::stoul(trim(part)));
        if (std::getline(ss, part, ',')) note.lane = static_cast<uint8_t>(std::stoul(trim(part)));
        if (std::getline(ss, part, ',')) note.duration_ms = static_cast<uint32_t>(std::stoul(trim(part)));

        if (note.lane < 5) {
            out_chart.notes.push_back(note);
        }
    }

    std::ranges::sort(out_chart.notes, {}, &Note::time_ms);
    return true;
}

bool save_chart(const std::filesystem::path& path, const Chart& chart) {
    std::ofstream file(path);
    if (!file.is_open()) return false;

    file << "# R2D2Frets Chart\n";
    file << "TITLE=" << chart.title << "\n";
    file << "AUDIO=" << chart.audio_path.string() << "\n";
    file << "BPM=" << chart.bpm << "\n";
    file << "OFFSET_MS=" << chart.offset_ms << "\n\n";
    file << "# time_ms, lane (0..4), duration_ms\n";

    for (const auto& note : chart.notes) {
        file << note.time_ms << ", "
             << static_cast<int>(note.lane) << ", "
             << note.duration_ms << "\n";
    }
    return true;
}

// Remplace generate_procedural_chart dans src/chart.cpp par cette version musicale :
bool generate_procedural_chart(
    const std::filesystem::path& audio_path,
    Chart& out_chart,
    float sensitivity,
    uint32_t min_interval_ms
) {
    constexpr ma_uint32 sample_rate = 44100;
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 1, sample_rate);

    ma_decoder decoder;
    if (ma_decoder_init_file(audio_path.string().c_str(), &config, &decoder) != MA_SUCCESS) {
        return false;
    }

    ma_uint64 total_frames = 0;
    ma_decoder_get_length_in_pcm_frames(&decoder, &total_frames);

    std::vector<float> pcm(total_frames);
    ma_uint64 frames_read = 0;
    ma_decoder_read_pcm_frames(&decoder, pcm.data(), total_frames, &frames_read);
    ma_decoder_uninit(&decoder);

    if (frames_read == 0) return false;
    pcm.resize(frames_read);

    // Fenêtre de 20 ms (882 samples)
    constexpr size_t window_size = sample_rate / 50;
    const size_t num_windows = pcm.size() / window_size;
    std::vector<float> energies(num_windows, 0.0f);
    std::vector<float> pitches(num_windows, 0.0f); // Estimation de hauteur (0.0 = grave, 1.0 = aigu)

    for (size_t w = 0; w < num_windows; ++w) {
        float sum_sq = 0.0f;
        int zero_crossings = 0;
        const size_t offset = w * window_size;

        for (size_t i = 0; i < window_size; ++i) {
            const float s = pcm[offset + i];
            sum_sq += s * s;
            if (i > 0 && ((pcm[offset + i - 1] >= 0.0f) != (s >= 0.0f))) {
                zero_crossings++;
            }
        }
        energies[w] = std::sqrt(sum_sq / static_cast<float>(window_size));
        // Fréquence approximative normalisée (entre ~80 Hz et ~1200 Hz pour le piano/nappes)
        float est_freq = (static_cast<float>(zero_crossings) * sample_rate) / (2.0f * window_size);
        pitches[w] = std::clamp((std::log2(std::max(est_freq, 80.0f)) - std::log2(80.0f)) / 4.0f, 0.0f, 1.0f);
    }

    out_chart = Chart{};
    out_chart.title = audio_path.stem().string();
    out_chart.audio_path = audio_path;
    out_chart.bpm = 80.0f;

    constexpr size_t history = 25; // ~0.5 s
    uint32_t last_note_time = 0;
    float last_pitch = 0.5f;
    uint8_t current_lane = 2;

    for (size_t w = history; w + 2 < num_windows; ++w) {
        const float current = energies[w];
        if (current < 0.015f) continue;

        const float avg = std::accumulate(
            energies.begin() + static_cast<ptrdiff_t>(w - history),
            energies.begin() + static_cast<ptrdiff_t>(w),
            0.0f
        ) / static_cast<float>(history);

        // Détection d'attaque musicale (onset)
        if (current > avg * sensitivity && current >= energies[w - 1] && current > energies[w + 1]) {
            const uint32_t time_ms = static_cast<uint32_t>(w * 20);
            if (time_ms - last_note_time < min_interval_ms) continue;

            // 1. Choix de la frette selon le contour mélodique (grave -> gauche, aigu -> droite)
            float pitch = pitches[w];
            float delta_pitch = pitch - last_pitch;

            if (delta_pitch > 0.06f && current_lane < 4) current_lane++;
            else if (delta_pitch < -0.06f && current_lane > 0) current_lane--;
            else current_lane = static_cast<uint8_t>(std::lround(pitch * 4.0f));

            // 2. Calcul de la durée tenue (sustain) tant que l'énergie reste au-dessus de 65% du pic
            size_t sustain_w = w + 1;
            while (sustain_w < num_windows && energies[sustain_w] > current * 0.65f && (sustain_w - w) < 100) {
                sustain_w++;
            }
            uint32_t duration_ms = static_cast<uint32_t>((sustain_w - w) * 20);
            if (duration_ms < 220) duration_ms = 0; // Note courte = tap simple

            out_chart.notes.push_back(Note{
                .time_ms = time_ms,
                .lane = current_lane,
                .duration_ms = duration_ms
            });

            // 3. Accord (2 notes) sur les grosses montées d'intensité (ex: percussions/chœurs)
            if (current > avg * (sensitivity * 1.35f) && current > 0.12f) {
                uint8_t chord_lane = (current_lane <= 2) ? current_lane + 2 : current_lane - 2;
                out_chart.notes.push_back(Note{
                    .time_ms = time_ms,
                    .lane = chord_lane,
                    .duration_ms = duration_ms
                });
            }

            last_note_time = time_ms;
            last_pitch = pitch;
        }
    }

    return true;
}
