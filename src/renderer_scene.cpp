#include "renderer.hpp"
#include <algorithm>
#include <cmath>

void Renderer::render_menu(int width, int height, const std::array<bool, 5>& pressed, int binding_step,
                           bool any_key_detected, int song_idx, int song_total) {
    glViewport(0, 0, width, height);
    glClearColor(0.04f, 0.04f, 0.07f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    glUseProgram(prog_);
    glBindVertexArray(vao_);

    double now = glfwGetTime();

    // --- 1. Arrière-plan 3D animé : le manche défile en direct ---
    float aspect = static_cast<float>(width) / std::max(1, height);
    Mat4 proj = mat4_perspective(0.85f, aspect, 0.1f, 100.0f);
    Mat4 view = mat4_mul(mat4_translate(0.0f, -2.6f, -6.2f), mat4_rotate_x(0.52f));
    Mat4 vp = mat4_mul(proj, view);

    draw_box_3d(vp, 0.0f, -0.05f, -14.0f, 5.4f, 0.1f, 34.0f, {0.09f, 0.08f, 0.12f, 1.0f});
    draw_box_3d(vp, -2.75f, 0.02f, -14.0f, 0.12f, 0.16f, 34.0f, {0.30f, 0.32f, 0.42f, 1.0f});
    draw_box_3d(vp,  2.75f, 0.02f, -14.0f, 0.12f, 0.16f, 34.0f, {0.30f, 0.32f, 0.42f, 1.0f});

    for (int i = 0; i < 5; ++i) {
        float lx = (i - 2) * 1.0f;
        draw_box_3d(vp, lx, 0.01f, -14.0f, 0.04f, 0.02f, 34.0f, {0.22f, 0.24f, 0.30f, 1.0f});
        float boost = pressed[i] ? 1.4f : 0.45f;
        draw_box_3d(vp, lx, 0.04f, 0.0f, 0.78f, 0.12f, 0.45f, {
            std::min(1.0f, LANE_COLORS[i][0] * boost),
            std::min(1.0f, LANE_COLORS[i][1] * boost),
            std::min(1.0f, LANE_COLORS[i][2] * boost),
            1.0f
        });
    }

    float scroll = static_cast<float>(std::fmod(now * 8.5, 32.0));
    for (int k = 0; k < 12; ++k) {
        int lane = (k * 7 + 2) % 5;
        float z = -30.0f + std::fmod(scroll + k * 2.7f, 32.0f);
        float lx = (lane - 2) * 1.0f;
        const auto& c = LANE_COLORS[lane];
        draw_box_3d(vp, lx, 0.14f, z, 0.72f, 0.22f, 0.36f, {c[0], c[1], c[2], 0.85f});
    }

    // --- 2. Panneau central HUD 2D style borne d'arcade ---
    glDisable(GL_DEPTH_TEST);
    float W = static_cast<float>(width);
    float H = static_cast<float>(height);
    Mat4 ortho = mat4_ortho(0.0f, W, 0.0f, H);

    float box_w = 660.0f, box_h = 370.0f;
    float bx = (W - box_w) * 0.5f;
    float by = (H - box_h) * 0.5f;

    draw_rect_2d(ortho, bx - 3.0f, by - 3.0f, box_w + 6.0f, box_h + 6.0f, {0.25f, 0.78f, 0.98f, 0.65f});
    draw_rect_2d(ortho, bx, by, box_w, box_h, {0.07f, 0.08f, 0.12f, 0.88f});

    float seg_w = box_w / 5.0f;
    for (int i = 0; i < 5; ++i) {
        draw_rect_2d(ortho, bx + i * seg_w, by + box_h - 8.0f, seg_w, 8.0f, {
            LANE_COLORS[i][0], LANE_COLORS[i][1], LANE_COLORS[i][2], 1.0f
        });
    }

    std::array<float, 4> led_col = any_key_detected
        ? std::array<float, 4>{0.15f, 0.98f, 0.40f, 1.0f}
        : std::array<float, 4>{0.35f, 0.38f, 0.45f, 0.8f};
    draw_rect_2d(ortho, bx + 24.0f, by + box_h - 42.0f, 14.0f, 14.0f, led_col);

    // Sélecteur de musique [song_idx / song_total] avec flèches ◄ ►
    float sel_y = by + box_h - 68.0f;
    float cx_top = bx + box_w * 0.5f;
    draw_line_2d(ortho, cx_top - 115.0f, sel_y + 14.0f, cx_top - 98.0f, sel_y + 26.0f, 3.5f, {0.25f, 0.85f, 0.98f, 0.95f});
    draw_line_2d(ortho, cx_top - 115.0f, sel_y + 14.0f, cx_top - 98.0f, sel_y + 2.0f,  3.5f, {0.25f, 0.85f, 0.98f, 0.95f});
    draw_line_2d(ortho, cx_top + 115.0f, sel_y + 14.0f, cx_top + 98.0f, sel_y + 26.0f, 3.5f, {0.25f, 0.85f, 0.98f, 0.95f});
    draw_line_2d(ortho, cx_top + 115.0f, sel_y + 14.0f, cx_top + 98.0f, sel_y + 2.0f,  3.5f, {0.25f, 0.85f, 0.98f, 0.95f});
    draw_number(ortho, song_idx,   cx_top - 14.0f, sel_y, 15.0f, 28.0f, {0.95f, 0.96f, 1.0f, 1.0f});
    draw_line_2d(ortho, cx_top - 5.0f, sel_y + 2.0f, cx_top + 7.0f, sel_y + 26.0f, 3.0f, {0.50f, 0.58f, 0.70f, 0.9f});
    draw_number(ortho, song_total, cx_top + 68.0f, sel_y, 15.0f, 28.0f, {0.55f, 0.75f, 0.95f, 0.95f});

    // 5 pads interactifs en relief
    float pad_w = 94.0f, pad_h = 74.0f, gap = 22.0f;
    float start_x = bx + (box_w - (5 * pad_w + 4 * gap)) * 0.5f;
    float pad_y = by + 155.0f;

    for (int i = 0; i < 5; ++i) {
        float px = start_x + i * (pad_w + gap);
        bool is_target = (binding_step == i);
        bool active = pressed[i] || is_target;
        float press_offset = pressed[i] ? -4.0f : 0.0f;
        float boost = active ? 1.35f : 0.48f;

        draw_rect_2d(ortho, px, pad_y - 6.0f, pad_w, pad_h, {0.03f, 0.04f, 0.06f, 0.95f});

        if (is_target) {
            draw_rect_2d(ortho, px - 5.0f, pad_y - 5.0f, pad_w + 10.0f, pad_h + 10.0f, {1.0f, 0.90f, 0.25f, 0.95f});
        }

        draw_rect_2d(ortho, px, pad_y + press_offset, pad_w, pad_h, {
            std::min(1.0f, LANE_COLORS[i][0] * boost),
            std::min(1.0f, LANE_COLORS[i][1] * boost),
            std::min(1.0f, LANE_COLORS[i][2] * boost),
            1.0f
        });

        draw_rect_2d(ortho, px + 6.0f, pad_y + pad_h - 10.0f + press_offset, pad_w - 12.0f, 4.0f, {1.0f, 1.0f, 1.0f, active ? 0.7f : 0.25f});
        draw_digit(ortho, i + 1, px + pad_w * 0.5f - 11.0f, pad_y + 18.0f + press_offset, 22.0f, 36.0f, {1.0f, 1.0f, 1.0f, 0.95f});
    }

    // --- 3. Bouton central PLAY pulsant ---
    if (binding_step < 0) {
        float pulse = 0.85f + 0.15f * static_cast<float>(std::sin(now * 4.5));
        float btn_w = 260.0f, btn_h = 62.0f;
        float btn_x = bx + (box_w - btn_w) * 0.5f;
        float btn_y = by + 42.0f;

        draw_rect_2d(ortho, btn_x - 4.0f, btn_y - 4.0f, btn_w + 8.0f, btn_h + 8.0f, {0.20f, 0.95f, 0.50f, 0.35f * pulse});
        draw_rect_2d(ortho, btn_x, btn_y, btn_w, btn_h, {0.14f * pulse, 0.82f * pulse, 0.38f * pulse, 1.0f});

        float cx = btn_x + btn_w * 0.5f;
        float cy = btn_y + btn_h * 0.5f;
        draw_line_2d(ortho, cx - 14.0f, cy + 16.0f, cx + 18.0f, cy, 5.0f, {1.0f, 1.0f, 1.0f, 0.95f});
        draw_line_2d(ortho, cx - 14.0f, cy - 16.0f, cx + 18.0f, cy, 5.0f, {1.0f, 1.0f, 1.0f, 0.95f});
        draw_line_2d(ortho, cx - 14.0f, cy - 16.0f, cx - 14.0f, cy + 16.0f, 5.0f, {1.0f, 1.0f, 1.0f, 0.95f});
    } else {
        draw_digit(ortho, binding_step + 1, bx + box_w * 0.5f - 16.0f, by + 44.0f, 32.0f, 52.0f, {1.0f, 0.85f, 0.20f, 1.0f});
    }
}
void Renderer::render(int width, int height, const Chart& chart, const GameState& state) {
    glViewport(0, 0, width, height);
    glClearColor(0.05f, 0.05f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    glUseProgram(prog_);
    glBindVertexArray(vao_);

    // --- Scène 3D ---
    float aspect = static_cast<float>(width) / std::max(1, height);
    Mat4 proj = mat4_perspective(0.85f, aspect, 0.1f, 100.0f);
    Mat4 view = mat4_mul(mat4_translate(0.0f, -2.6f, -6.2f), mat4_rotate_x(0.52f));
    Mat4 vp = mat4_mul(proj, view);

    draw_box_3d(vp, 0.0f, -0.05f, -14.0f, 5.4f, 0.1f, 34.0f, {0.11f, 0.10f, 0.13f, 1.0f});
    draw_box_3d(vp, -2.75f, 0.02f, -14.0f, 0.12f, 0.16f, 34.0f, {0.35f, 0.35f, 0.42f, 1.0f});
    draw_box_3d(vp,  2.75f, 0.02f, -14.0f, 0.12f, 0.16f, 34.0f, {0.35f, 0.35f, 0.42f, 1.0f});

    for (int i = 0; i < 5; ++i) {
        float lx = (i - 2) * 1.0f;
        draw_box_3d(vp, lx, 0.01f, -14.0f, 0.04f, 0.02f, 34.0f, {0.28f, 0.28f, 0.32f, 1.0f});
        float boost = state.pressed[i] ? 1.35f : 0.45f;
        float lift  = state.pressed[i] ? 0.08f : 0.03f;
        draw_box_3d(vp, lx, lift, 0.0f, 0.78f, 0.12f, 0.45f, {
            std::min(1.0f, LANE_COLORS[i][0] * boost),
            std::min(1.0f, LANE_COLORS[i][1] * boost),
            std::min(1.0f, LANE_COLORS[i][2] * boost),
            1.0f
        });
    }

    draw_box_3d(vp, 0.0f, 0.005f, 0.0f, 5.3f, 0.02f, 0.08f, {0.8f, 0.8f, 0.85f, 0.6f});

    constexpr float units_per_ms = 0.012f;
    for (const auto& note : chart.notes) {
        double delta_ms = static_cast<double>(note.time_ms) - state.song_ms;
        float z = -static_cast<float>(delta_ms) * units_per_ms;
        float tail_len = static_cast<float>(note.duration_ms) * units_per_ms;
        if (z - tail_len > 2.5f || z < -30.0f) continue;

        float lx = (note.lane - 2) * 1.0f;
        const auto& c = LANE_COLORS[note.lane];

        if (note.duration_ms > 0 && !note.missed) {
            float z_front = note.hit ? std::min(0.0f, z) : z;
            float z_back  = z - tail_len;
            float len = z_front - z_back;
            if (len > 0.01f) {
                float alpha = (note.hit && state.pressed[note.lane]) ? 0.95f : 0.55f;
                draw_box_3d(vp, lx, 0.06f, (z_front + z_back) * 0.5f, 0.24f, 0.08f, len, {c[0], c[1], c[2], alpha});
            }
        }

        if (!note.hit) {
            draw_box_3d(vp, lx, 0.14f, z, 0.72f, 0.22f, 0.36f, {c[0], c[1], c[2], 1.0f});
            draw_box_3d(vp, lx, 0.26f, z, 0.42f, 0.04f, 0.20f, {1.0f, 1.0f, 1.0f, 0.85f});
        }
    }

    // --- HUD 2D ---
    glDisable(GL_DEPTH_TEST);
    float W = static_cast<float>(width);
    float H = static_cast<float>(height);
    Mat4 ortho = mat4_ortho(0.0f, W, 0.0f, H);

    // 1. Panneau Score, Score Max & Pourcentage (en haut à droite)
    float hud_x = W - 290.0f;
    float hud_y = H - 185.0f;
    draw_rect_2d(ortho, hud_x, hud_y, 270.0f, 165.0f, {0.08f, 0.09f, 0.13f, 0.85f});

    draw_number(ortho, state.score,     hud_x + 250.0f, hud_y + 112.0f, 19.0f, 36.0f, {0.95f, 0.96f, 1.0f, 1.0f});
    draw_number(ortho, state.max_score, hud_x + 250.0f, hud_y + 72.0f,  12.0f, 22.0f, {0.55f, 0.65f, 0.80f, 0.9f});

    int score_pct = state.max_score > 0 ? std::min(100, (state.score * 100) / state.max_score) : 0;
    draw_number(ortho, score_pct,   hud_x + 110.0f, hud_y + 26.0f, 15.0f, 28.0f, {0.25f, 0.90f, 0.65f, 1.0f});
    draw_number(ortho, state.combo, hud_x + 250.0f, hud_y + 26.0f, 15.0f, 28.0f, {1.0f, 0.82f, 0.20f, 1.0f});

    float score_ratio = state.max_score > 0 ? std::clamp(static_cast<float>(state.score) / static_cast<float>(state.max_score), 0.0f, 1.0f) : 0.0f;
    draw_rect_2d(ortho, hud_x + 15.0f, hud_y + 10.0f, 240.0f, 6.0f, {0.18f, 0.20f, 0.26f, 1.0f});
    draw_rect_2d(ortho, hud_x + 15.0f, hud_y + 10.0f, 240.0f * score_ratio, 6.0f, {0.25f, 0.90f, 0.65f, 1.0f});

    // 2. Badge Multiplicateur grand format (en haut à gauche)
    std::array<float, 3> mc = {0.30f, 0.85f, 0.40f};
    if (state.multiplier == 2) mc = {0.25f, 0.75f, 0.98f};
    else if (state.multiplier == 3) mc = {0.98f, 0.65f, 0.15f};
    else if (state.multiplier == 4) mc = {0.95f, 0.25f, 0.85f};

    float badge_x = 24.0f;
    float badge_y = H - 155.0f;
    draw_rect_2d(ortho, badge_x, badge_y, 145.0f, 135.0f, {0.08f, 0.09f, 0.13f, 0.85f});
    draw_rect_2d(ortho, badge_x, badge_y + 129.0f, 145.0f, 6.0f, {mc[0], mc[1], mc[2], 1.0f});

    draw_digit(ortho, state.multiplier, badge_x + 25.0f, badge_y + 42.0f, 34.0f, 64.0f, {mc[0], mc[1], mc[2], 1.0f});
    draw_line_2d(ortho, badge_x + 76.0f, badge_y + 46.0f, badge_x + 114.0f, badge_y + 96.0f, 6.0f, {mc[0], mc[1], mc[2], 1.0f});
    draw_line_2d(ortho, badge_x + 114.0f, badge_y + 46.0f, badge_x + 76.0f, badge_y + 96.0f, 6.0f, {mc[0], mc[1], mc[2], 1.0f});

    int filled_steps = (state.multiplier == 4) ? 10 : (state.combo % 10);
    for (int s = 0; s < 10; ++s) {
        std::array<float, 4> seg_c = (s < filled_steps)
            ? std::array<float, 4>{mc[0], mc[1], mc[2], 1.0f}
            : std::array<float, 4>{0.20f, 0.22f, 0.28f, 0.85f};
        draw_rect_2d(ortho, badge_x + 14.0f + s * 12.0f, badge_y + 14.0f, 9.0f, 14.0f, seg_c);
    }

    // 3. Barre de progression du morceau tout en haut
    float song_prog = state.total_ms > 0.0 ? std::clamp(static_cast<float>(state.song_ms / state.total_ms), 0.0f, 1.0f) : 0.0f;
    draw_rect_2d(ortho, 0.0f, H - 5.0f, W, 5.0f, {0.15f, 0.16f, 0.22f, 0.9f});
    draw_rect_2d(ortho, 0.0f, H - 5.0f, W * song_prog, 5.0f, {0.25f, 0.78f, 0.98f, 1.0f});
}
