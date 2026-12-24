#pragma once
#include "game.hpp"
#include "board_config.hpp"
#include <array>
#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

enum class MenuAction {
    Quit,
    Play,
    TestSync,
    ReflexTest
};

struct PrepStatus {
    std::atomic<int> progress_pct{0};
    std::atomic<bool> ready{false};
    std::atomic<size_t> prepared_idx{static_cast<size_t>(-1)};
};

class StartMenu {
public:
    MenuAction run(
        GLFWwindow* window,
        Renderer& renderer,
        std::array<KeyBind, 5>& key_bindings,
        const std::vector<std::string>& song_titles,
        size_t& selected_song_idx,
        BoardConfig& board_cfg,
        PrepStatus& prep_status
    );
};
