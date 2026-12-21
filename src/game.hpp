#pragma once
#include "chart.hpp"
#include "renderer.hpp"
#include "menu.hpp"
#include <GLFW/glfw3.h>
#include <array>
#include <string>

class Game {
public:
    ~Game();
    bool init(int width, int height, const std::string& title);
    void run(Chart& chart, const std::array<KeyBind, 5>& key_bindings);

    GLFWwindow* window() const { return window_; }
    Renderer& renderer() { return renderer_; }

private:
    GLFWwindow* window_ = nullptr;
    Renderer renderer_;
};
