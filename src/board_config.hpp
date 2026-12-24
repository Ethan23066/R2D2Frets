#pragma once
#include <array>
#include <filesystem>
#include <fstream>
#include <string>

struct KeyBindCfg {
    int key = 0;
    int scancode = 0;
    int joy_id = -1;   // -1 = clavier uniquement, 0..15 = manette / guitare USB
    int joy_btn = -1;  // index du bouton HID ou 100+hat_bit
};

inline void save_keybinds(const std::array<KeyBindCfg, 5>& binds, const std::filesystem::path& p = "keybinds.cfg") {
    std::ofstream f(p);
    if (!f) return;
    for (const auto& b : binds) f << b.key << " " << b.scancode << " " << b.joy_id << " " << b.joy_btn << "\n";
}

inline bool load_keybinds(std::array<KeyBindCfg, 5>& binds, const std::filesystem::path& p = "keybinds.cfg") {
    std::ifstream f(p);
    if (!f) return false;
    for (auto& b : binds) {
        if (!(f >> b.key >> b.scancode >> b.joy_id >> b.joy_btn)) return false;
    }
    return true;
}

struct BoardConfig {
    int palette_idx = 0;
    int deck_idx = 0;
    float scroll_speed = 0.012f;
    int audio_offset_ms = 0;
    int skill_tier = 0;
    int last_reaction_ms = 0;
    bool strum_mode = false;

    std::array<std::array<float, 3>, 5> lane_colors() const {
        switch (palette_idx % 4) {
            case 1:
                return {{{0.05f, 0.98f, 0.72f}, {0.98f, 0.12f, 0.58f}, {0.98f, 0.92f, 0.15f}, {0.15f, 0.65f, 1.00f}, {0.75f, 0.20f, 0.98f}}};
            case 2:
                return {{{0.10f, 0.45f, 0.98f}, {0.92f, 0.95f, 1.00f}, {0.15f, 0.88f, 0.98f}, {0.55f, 0.65f, 0.80f}, {0.98f, 0.72f, 0.15f}}};
            case 3:
                return {{{0.12f, 0.85f, 0.98f}, {0.25f, 0.50f, 1.00f}, {0.95f, 0.95f, 1.00f}, {0.98f, 0.52f, 0.10f}, {0.95f, 0.15f, 0.15f}}};
            default:
                return {{{0.15f, 0.85f, 0.25f}, {0.90f, 0.18f, 0.18f}, {0.95f, 0.82f, 0.12f}, {0.18f, 0.45f, 0.95f}, {0.95f, 0.45f, 0.10f}}};
        }
    }

    std::array<float, 4> deck_color() const {
        switch (deck_idx % 4) {
            case 1: return {0.32f, 0.21f, 0.12f, 1.0f};
            case 2: return {0.14f, 0.07f, 0.22f, 1.0f};
            case 3: return {0.20f, 0.23f, 0.28f, 1.0f};
            default: return {0.10f, 0.09f, 0.13f, 1.0f};
        }
    }

    void save(const std::filesystem::path& path = "board_theme.cfg") const {
        std::ofstream f(path);
        if (f) {
            f << palette_idx << " " << deck_idx << " " << scroll_speed << " "
              << audio_offset_ms << " " << skill_tier << " " << last_reaction_ms << " "
              << (strum_mode ? 1 : 0) << "\n";
        }
    }

    void load(const std::filesystem::path& path = "board_theme.cfg") {
        std::ifstream f(path);
        int strum_flag = 0;
        if (f >> palette_idx >> deck_idx >> scroll_speed >> audio_offset_ms >> skill_tier >> last_reaction_ms) {
            if (f >> strum_flag) strum_mode = (strum_flag != 0);
        }
    }
};
