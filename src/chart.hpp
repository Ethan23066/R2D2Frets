#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <filesystem>

struct Note {
    uint32_t time_ms = 0;      // Timestamp exact de la note
    uint8_t  lane = 0;         // Piste / frette (0 à 4)
    uint32_t duration_ms = 0;  // 0 = note simple, > 0 = maintien (sustain)
    bool     hit = false;      // État en cours de partie
    bool     missed = false;
};

struct Chart {
    std::string title;
    std::filesystem::path audio_path;
    float bpm = 120.0f;
    int32_t offset_ms = 0;
    std::vector<Note> notes;   // Toujours triées par time_ms croissant
};

// Charge une chart depuis un fichier .r2d2chart
bool load_chart(const std::filesystem::path& path, Chart& out_chart);

// Sauvegarde une chart au format .r2d2chart
bool save_chart(const std::filesystem::path& path, const Chart& chart);

// Génère automatiquement une chart jouable à partir des pics d'énergie d'un fichier audio
bool generate_procedural_chart(
    const std::filesystem::path& audio_path,
    Chart& out_chart,
    float sensitivity = 1.45f,    // Plus bas = plus de notes (1.2 à 1.8 recommandé)
    uint32_t min_interval_ms = 140 // Écart minimum entre deux notes consécutives
);
