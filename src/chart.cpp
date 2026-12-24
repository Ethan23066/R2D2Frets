#include "chart.hpp"
#include "mel_spectrogram.hpp"
#include <algorithm>
#include <fstream>

bool save_chart(const std::filesystem::path& path, const Chart& chart) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    const char magic[8] = {'R','2','D','2','C','H','0','2'};
    out.write(magic, 8);
    uint32_t count = static_cast<uint32_t>(chart.notes.size());
    out.write(reinterpret_cast<const char*>(&chart.bpm), sizeof(float));
    out.write(reinterpret_cast<const char*>(&count), sizeof(uint32_t));
    for (const auto& n : chart.notes) {
        uint8_t flags = n.is_slowmo ? 1 : 0;
        out.write(reinterpret_cast<const char*>(&n.time_ms), sizeof(uint32_t));
        out.write(reinterpret_cast<const char*>(&n.lane), sizeof(uint8_t));
        out.write(reinterpret_cast<const char*>(&flags), sizeof(uint8_t));
        out.write(reinterpret_cast<const char*>(&n.duration_ms), sizeof(uint32_t));
    }
    return true;
}

bool load_chart(const std::filesystem::path& path, Chart& out_chart) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char magic[8] = {};
    in.read(magic, 8);
    if (std::string_view(magic, 8) != "R2D2CH02") return false;
    uint32_t count = 0;
    in.read(reinterpret_cast<char*>(&out_chart.bpm), sizeof(float));
    in.read(reinterpret_cast<char*>(&count), sizeof(uint32_t));
    out_chart.notes.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t flags = 0;
        in.read(reinterpret_cast<char*>(&out_chart.notes[i].time_ms), sizeof(uint32_t));
        in.read(reinterpret_cast<char*>(&out_chart.notes[i].lane), sizeof(uint8_t));
        in.read(reinterpret_cast<char*>(&flags), sizeof(uint8_t));
        in.read(reinterpret_cast<char*>(&out_chart.notes[i].duration_ms), sizeof(uint32_t));
        out_chart.notes[i].is_slowmo = (flags & 1) != 0;
    }
    return true;
}

bool generate_spectral_chart(const std::filesystem::path& audio_path, Chart& out_chart) {
    MelSpectrogram mel;
    if (!compute_log_mel_spectrogram(audio_path, mel) || mel.num_frames < 50) return false;
    out_chart = Chart{};
    out_chart.title = audio_path.stem().string();
    out_chart.audio_path = audio_path;
    uint32_t last_ms = 0;
    for (uint32_t f = 10; f + 10 < mel.num_frames; ++f) {
        uint32_t t = f * 10;
        if (t < last_ms + 280) continue;
        float e = 0.0f, prev = 0.0f;
        for (uint32_t m = 0; m < 64; ++m) {
            e += mel.data[f * 64 + m];
            prev += mel.data[(f - 2) * 64 + m];
        }
        if (e > prev * 1.18f) {
            out_chart.notes.push_back(Note{.time_ms = t, .lane = static_cast<uint8_t>((f / 7) % 5)});
            last_ms = t;
        }
    }
    return !out_chart.notes.empty();
}
