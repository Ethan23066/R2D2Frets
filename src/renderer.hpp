#pragma once
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "chart.hpp"
#include "math3d.hpp"
#include <array>
#include <cstdint>

struct GameState {
    double song_ms = 0.0;
    double total_ms = 0.0;
    int score = 0;
    int max_score = 0;
    int combo = 0;
    int multiplier = 1;
    std::array<bool, 5> pressed = {};
};

class Renderer {
public:
    bool init();
    void shutdown();
    void render_menu(int width, int height, const std::array<bool, 5>& pressed, int binding_step,
                     bool any_key_detected, int song_idx = 1, int song_total = 1);
    void render(int width, int height, const Chart& chart, const GameState& state);

private:
    GLuint prog_ = 0;
    GLuint vao_  = 0;
    GLuint vbo_  = 0;
    GLint  uMVP_   = -1;
    GLint  uColor_ = -1;

    static constexpr std::array<std::array<float, 3>, 5> LANE_COLORS = {{
        {0.15f, 0.85f, 0.25f}, // 1: Vert
        {0.90f, 0.18f, 0.18f}, // 2: Rouge
        {0.95f, 0.82f, 0.12f}, // 3: Jaune
        {0.18f, 0.45f, 0.95f}, // 4: Bleu
        {0.95f, 0.45f, 0.10f}  // 5: Orange
    }};

    void draw_box_3d(const Mat4& vp, float x, float y, float z, float sx, float sy, float sz, const std::array<float, 4>& col);
    void draw_rect_2d(const Mat4& ortho, float x, float y, float w, float h, const std::array<float, 4>& col);
    void draw_line_2d(const Mat4& ortho, float x0, float y0, float x1, float y1, float thickness, const std::array<float, 4>& col);
    void draw_digit(const Mat4& ortho, int digit, float x, float y, float w, float h, const std::array<float, 4>& col);
    void draw_number(const Mat4& ortho, int value, float right_x, float y, float dw, float dh, const std::array<float, 4>& col);
};
