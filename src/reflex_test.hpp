#pragma once
#include "chart.hpp"
#include "board_config.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

inline bool build_clair_de_la_lune_test(const std::filesystem::path& wav_out, Chart& out_chart) {
    struct Step { double freq; uint32_t time_ms; uint8_t lane; };
    constexpr std::array<Step, 9> steps = {{
        {261.63,  800, 0},
        {261.63, 1320, 0},
        {261.63, 1800, 1},
        {293.66, 2240, 2},
        {329.63, 2640, 3},
        {293.66, 3140, 2},
        {261.63, 3520, 1},
        {329.63, 3860, 4},
        {293.66, 4160, 2}
    }};

    out_chart = Chart{};
    out_chart.title = "TEST REFLEXES - AU CLAIR DE LA LUNE";
    out_chart.audio_path = wav_out;
    out_chart.bpm = 145.0f;

    for (const auto& s : steps) {
        out_chart.notes.push_back(Note{.time_ms = s.time_ms, .lane = s.lane, .duration_ms = 0});
    }

    constexpr uint32_t sr = 44100;
    constexpr uint32_t total_samples = sr * 5;
    std::vector<int16_t> pcm(total_samples, 0);

    for (const auto& s : steps) {
        uint32_t start = (s.time_ms * sr) / 1000;
        uint32_t len   = (240 * sr) / 1000;
        for (uint32_t i = 0; i < len && (start + i) < total_samples; ++i) {
            double t = static_cast<double>(i) / sr;
            double env = std::sin(3.1415926535 * std::min(1.0, static_cast<double>(i) / len));
            double sig = 0.65 * std::sin(2.0 * 3.1415926535 * s.freq * t)
                       + 0.25 * std::sin(4.0 * 3.1415926535 * s.freq * t);
            pcm[start + i] = static_cast<int16_t>(std::clamp(sig * env * 22000.0, -32000.0, 32000.0));
        }
    }

    std::filesystem::create_directories(wav_out.parent_path());
    std::ofstream f(wav_out, std::ios::binary);
    if (!f) return false;

    uint32_t data_bytes = total_samples * sizeof(int16_t);
    uint32_t riff_size  = 36 + data_bytes;
    uint16_t fmt_pcm = 1, channels = 1, block_align = 2, bits = 16;
    uint32_t fmt_size = 16, byte_rate = sr * 2;

    f.write("RIFF", 4); f.write(reinterpret_cast<const char*>(&riff_size), 4);
    f.write("WAVEfmt ", 8); f.write(reinterpret_cast<const char*>(&fmt_size), 4);
    f.write(reinterpret_cast<const char*>(&fmt_pcm), 2);
    f.write(reinterpret_cast<const char*>(&channels), 2);
    f.write(reinterpret_cast<const char*>(&sr), 4);
    f.write(reinterpret_cast<const char*>(&byte_rate), 4);
    f.write(reinterpret_cast<const char*>(&block_align), 2);
    f.write(reinterpret_cast<const char*>(&bits), 2);
    f.write("data", 4); f.write(reinterpret_cast<const char*>(&data_bytes), 4);
    f.write(reinterpret_cast<const char*>(pcm.data()), data_bytes);
    return true;
}

inline Chart adapt_chart_to_skill(const Chart& src, int skill_tier) {
    if (skill_tier >= 3) return src; // EXPERT (palier 3) : zéro filtre, musique pure coûte que coûte

    Chart adapted = src;
    adapted.notes.clear();

    uint8_t max_lanes = (skill_tier == 0) ? 3 : (skill_tier == 1 ? 4 : 5);
    uint32_t min_gap  = (skill_tier == 0) ? 460 : (skill_tier == 1 ? 290 : 235);
    uint32_t last_ms  = 0;

    for (const auto& n : src.notes) {
        if (!adapted.notes.empty() && n.time_ms < last_ms + min_gap) continue;
        Note copy = n;
        copy.lane = static_cast<uint8_t>(n.lane % max_lanes);
        adapted.notes.push_back(copy);
        last_ms = copy.time_ms + copy.duration_ms;
    }
    return adapted;
}
