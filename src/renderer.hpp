#pragma once
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "chart.hpp"
#include "math3d.hpp"
#include "board_config.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct GameState {
    double song_ms = 0.0;
    double total_ms = 0.0;
    double slowmo_remaining_ms = 0.0;
    int score = 0;
    int max_score = 0;
    int combo = 0;
    int multiplier = 1;
    int last_hit_tier = -1;
    std::array<bool, 5> pressed = {};
};

class Renderer {
public:
    bool init();
    void shutdown();
    void render_menu(int width, int height, const std::array<bool, 5>& pressed, int binding_step,
                     bool any_key_detected, const std::vector<std::string>& song_titles,
                     size_t selected_idx, const BoardConfig& cfg, bool edit_board,
                     int prep_pct = 100, bool prep_ready = true);
    void render_loading(int width, int height, const std::string& song_title,
                        const std::array<bool, 5>& pressed, const BoardConfig& cfg);
    void render(int width, int height, const Chart& chart, const GameState& state, const BoardConfig& cfg);

private:
    GLuint prog_ = 0;
    GLuint vao_  = 0;
    GLuint vbo_  = 0;
    GLint  uMVP_   = -1;
    GLint  uColor_ = -1;

    void draw_box_3d(const Mat4& vp, float x, float y, float z, float sx, float sy, float sz, const std::array<float, 4>& col);
    void draw_rect_2d(const Mat4& ortho, float x, float y, float w, float h, const std::array<float, 4>& col);
    void draw_line_2d(const Mat4& ortho, float x0, float y0, float x1, float y1, float thickness, const std::array<float, 4>& col);
    void draw_digit(const Mat4& ortho, int digit, float x, float y, float w, float h, const std::array<float, 4>& col);
    void draw_number(const Mat4& ortho, int value, float right_x, float y, float dw, float dh, const std::array<float, 4>& col);
    void draw_text_2d(const Mat4& ortho, const std::string& text, float x, float y, float char_w, float char_h, const std::array<float, 4>& col);
};
