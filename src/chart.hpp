#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct Note {
    uint32_t time_ms = 0;
    uint8_t  lane = 0;          // 0..4
    uint32_t duration_ms = 0;   // 0 = courte, >0 = note maintenue
    bool     is_slowmo = false; // Tuile spéciale : ralentit la musique à 0.78x
    bool     hit = false;
    bool     missed = false;
};

struct Chart {
    std::string title;
    std::filesystem::path audio_path;
    float bpm = 120.0f;
    std::vector<Note> notes;
};

bool save_chart(const std::filesystem::path& path, const Chart& chart);
bool load_chart(const std::filesystem::path& path, Chart& out_chart);
