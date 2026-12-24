#pragma once
#include "game.hpp"
#include <array>
#include <filesystem>
#include <vector>

enum class MenuAction {
    Quit,
    Play
};

class StartMenu {
public:
    MenuAction run(
        GLFWwindow* window,
        Renderer& renderer,
        std::array<KeyBind, 5>& key_bindings,
        const std::vector<std::filesystem::path>& songs,
        size_t& selected_song_idx
    );
};
