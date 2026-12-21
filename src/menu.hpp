#pragma once
#include "renderer.hpp"
#include <GLFW/glfw3.h>
#include <array>

struct KeyBind {
    int key = GLFW_KEY_UNKNOWN;
    int scancode = 0;
};

enum class MenuAction {
    Play,
    Quit
};

class StartMenu {
public:
    MenuAction run(GLFWwindow* window, Renderer& renderer, std::array<KeyBind, 5>& key_bindings);
};
