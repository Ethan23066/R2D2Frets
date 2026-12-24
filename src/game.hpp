#pragma once
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "chart.hpp"
#include "renderer.hpp"
#include "board_config.hpp"
#include <array>
#include <string>

using KeyBind = KeyBindCfg;

class Game {
public:
    Game() = default;
    ~Game();

    bool init(int width, int height, const std::string& title);
    void run(Chart& chart, const std::array<KeyBind, 5>& key_bindings, BoardConfig& cfg, bool is_reflex_test = false);

    GLFWwindow* window() const { return window_; }
    Renderer& renderer() { return renderer_; }

private:
    GLFWwindow* window_ = nullptr;
    Renderer renderer_{};
};
