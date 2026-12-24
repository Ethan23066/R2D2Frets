#include "renderer.hpp"
#include <algorithm>
#include <cmath>

void Renderer::render_menu(int width, int height, const std::array<bool, 5>& pressed, int binding_step,
                           bool /*any_key_detected*/, const std::vector<std::string>& song_titles,
                           size_t selected_idx, const BoardConfig& cfg, bool edit_board,
                           int prep_pct, bool prep_ready) {
    glViewport(0, 0, width, height);
    glClearColor(0.025f, 0.025f, 0.048f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    glUseProgram(prog_);
    glBindVertexArray(vao_);

    double now = glfwGetTime();
    auto cols = cfg.lane_colors();

    // --- 1. Scène 3D : Manche Guitar Hero personnalisé ---
    float aspect = static_cast<float>(width) / std::max(1, height);
    Mat4 proj = mat4_perspective(0.85f, aspect, 0.1f, 100.0f);
    Mat4 view = mat4_mul(mat4_translate(-2.35f, -2.55f, -6.3f), mat4_rotate_x(0.50f));
    Mat4 vp = mat4_mul(proj, view);

    draw_box_3d(vp, 0.0f, -0.05f, -14.0f, 5.4f, 0.1f, 34.0f, cfg.deck_color());
    draw_box_3d(vp, -2.78f, 0.03f, -14.0f, 0.14f, 0.18f, 34.0f, {0.55f, 0.58f, 0.68f, 1.0f});
    draw_box_3d(vp,  2.78f, 0.03f, -14.0f, 0.14f, 0.18f, 34.0f, {0.55f, 0.58f, 0.68f, 1.0f});

    for (int fz = -28; fz <= 0; fz += 4) {
        draw_box_3d(vp, 0.0f, 0.004f, static_cast<float>(fz), 5.3f, 0.015f, 0.06f, {0.32f, 0.34f, 0.42f, 0.85f});
    }

    for (int i = 0; i < 5; ++i) {
        float lx = (i - 2) * 1.0f;
        draw_box_3d(vp, lx, 0.01f, -14.0f, 0.045f, 0.02f, 34.0f, {0.38f, 0.40f, 0.48f, 1.0f});
        float boost = pressed[i] ? 1.45f : 0.60f;
        float lift  = pressed[i] ? 0.09f : 0.04f;
        draw_box_3d(vp, lx, lift, 0.0f, 0.80f, 0.13f, 0.48f, {
            std::min(1.0f, cols[i][0] * boost),
            std::min(1.0f, cols[i][1] * boost),
            std::min(1.0f, cols[i][2] * boost),
            1.0f
        });
    }

    float scroll = static_cast<float>(std::fmod(now * (cfg.scroll_speed * 720.0f), 32.0));
    for (int k = 0; k < 14; ++k) {
        int lane = (k * 7 + 2) % 5;
        float z = -30.0f + std::fmod(scroll + k * 2.4f, 32.0f);
        float lx = (lane - 2) * 1.0f;
        draw_box_3d(vp, lx, 0.14f, z, 0.72f, 0.22f, 0.36f, {cols[lane][0], cols[lane][1], cols[lane][2], 0.92f});
        draw_box_3d(vp, lx, 0.26f, z, 0.40f, 0.04f, 0.18f, {1.0f, 1.0f, 1.0f, 0.85f});
    }

    // --- 2. Interface Scène Guitar Hero 2D ---
    glDisable(GL_DEPTH_TEST);
    float W = static_cast<float>(width);
    float H = static_cast<float>(height);
    Mat4 ortho = mat4_ortho(0.0f, W, 0.0f, H);

    // Égaliseur de concert animé
    int bars = 26;
    float bar_w = W / static_cast<float>(bars);
    for (int b = 0; b < bars; ++b) {
        float wave = 0.25f + 0.75f * std::abs(static_cast<float>(std::sin(now * 3.2 + b * 0.55) * std::cos(now * 1.9 - b * 0.3)));
        float bh = 55.0f + wave * 140.0f;
        const auto& c = cols[b % 5];
        draw_rect_2d(ortho, b * bar_w + 2.0f, 68.0f, bar_w - 4.0f, bh, {c[0] * 0.22f, c[1] * 0.22f, c[2] * 0.22f, 0.55f});
    }

    // Logo R2D2 FRETS
    draw_rect_2d(ortho, 24.0f, H - 106.0f, 444.0f, 82.0f, {0.95f, 0.76f, 0.16f, 0.92f});
    draw_rect_2d(ortho, 28.0f, H - 102.0f, 436.0f, 74.0f, {0.06f, 0.07f, 0.11f, 0.96f});
    for (int i = 0; i < 5; ++i) {
        draw_rect_2d(ortho, 28.0f + i * 87.2f, H - 34.0f, 87.2f, 6.0f, {cols[i][0], cols[i][1], cols[i][2], 1.0f});
    }
    draw_text_2d(ortho, "R2D2 FRETS", 48.0f, H - 82.0f, 23.0f, 34.0f, {0.98f, 0.99f, 1.0f, 1.0f});

    // Panneau Éditeur de Planche & Statut
    const char* pal_names[]  = {"ARCADE", "CYBERPUNK", "R2D2 DROID", "FEU GLACE"};
    const char* deck_names[] = {"CARBONE", "ERABLE", "SYNTHWAVE", "TITANE"};
    float card_x = 28.0f, card_y = 236.0f, card_w = 436.0f, card_h = 128.0f;
    draw_rect_2d(ortho, card_x - 2.0f, card_y - 2.0f, card_w + 4.0f, card_h + 4.0f,
                 edit_board ? std::array<float, 4>{0.25f, 0.98f, 0.60f, 0.95f} : std::array<float, 4>{0.28f, 0.34f, 0.46f, 0.75f});
    draw_rect_2d(ortho, card_x, card_y, card_w, card_h, {0.06f, 0.07f, 0.11f, 0.90f});

    draw_text_2d(ortho, std::string("FRETTES: ") + pal_names[cfg.palette_idx % 4], card_x + 18.0f, card_y + 92.0f, 11.0f, 17.0f, {0.92f, 0.95f, 1.0f, 1.0f});
    draw_text_2d(ortho, std::string("MANCHE : ") + deck_names[cfg.deck_idx % 4],  card_x + 18.0f, card_y + 60.0f, 11.0f, 17.0f, {0.75f, 0.82f, 0.95f, 1.0f});
    int bpm_int = static_cast<int>(std::round(120.0f * (cfg.scroll_speed / 0.0115f)));
    const char* tier_names[] = {"DEBUTANT 3F", "NORMAL 4F", "EXPERT 5F"};
    draw_text_2d(ortho, std::string("NIVEAU : ") + tier_names[cfg.skill_tier % 3], card_x + 18.0f, card_y + 24.0f, 11.0f, 17.0f, {1.0f, 0.82f, 0.22f, 1.0f});

    // Bandeau d'avancée de préparation de la musique
    float st_x = 28.0f, st_y = 176.0f, st_w = 436.0f, st_h = 46.0f;
    draw_rect_2d(ortho, st_x, st_y, st_w, st_h, {0.07f, 0.09f, 0.14f, 0.94f});
    if (prep_ready) {
        float pulse = 0.86f + 0.14f * static_cast<float>(std::sin(now * 5.0));
        draw_rect_2d(ortho, st_x, st_y, st_w, st_h, {0.14f * pulse, 0.82f * pulse, 0.38f * pulse, 0.96f});
        draw_text_2d(ortho, "MUSIQUE PRETE - ENTER", st_x + 22.0f, st_y + 14.0f, 11.5f, 18.0f, {0.04f, 0.06f, 0.08f, 1.0f});
    } else {
        float fill = std::clamp(static_cast<float>(prep_pct) / 100.0f, 0.06f, 1.0f);
        draw_rect_2d(ortho, st_x, st_y, st_w * fill, st_h, {0.18f, 0.65f, 0.95f, 0.88f});
        draw_text_2d(ortho, "ONNX + TESTEUR: " + std::to_string(prep_pct) + "%", st_x + 22.0f, st_y + 14.0f, 11.5f, 18.0f, {0.96f, 0.98f, 1.0f, 1.0f});
    }

    // 5 Boutons de guitare Guitar Hero
    float pad_w = 74.0f, pad_h = 56.0f, gap = 16.0f;
    float base_x = 28.0f, base_y = 98.0f;
    for (int i = 0; i < 5; ++i) {
        float px = base_x + i * (pad_w + gap);
        float py = base_y + (pressed[i] ? -4.0f : 0.0f);
        bool active = pressed[i] || (binding_step == i);
        float boost = active ? 1.40f : 0.60f;
        draw_rect_2d(ortho, px - 2.0f, py - 2.0f, pad_w + 4.0f, pad_h + 4.0f, {0.85f, 0.88f, 0.95f, 0.85f});
        draw_rect_2d(ortho, px, py, pad_w, pad_h, {
            std::min(1.0f, cols[i][0] * boost),
            std::min(1.0f, cols[i][1] * boost),
            std::min(1.0f, cols[i][2] * boost),
            1.0f
        });
        draw_digit(ortho, i + 1, px + 26.0f, py + 13.0f, 19.0f, 28.0f, {1.0f, 1.0f, 1.0f, 0.96f});
    }

    // --- 3. Grande Setlist Guitar Hero à droite ---
    float list_w = std::min(500.0f, W * 0.48f);
    float list_h = H - 124.0f;
    float lx = W - list_w - 24.0f;
    float ly = 96.0f;

    draw_rect_2d(ortho, lx - 3.0f, ly - 3.0f, list_w + 6.0f, list_h + 6.0f, {0.95f, 0.75f, 0.15f, 0.85f});
    draw_rect_2d(ortho, lx, ly, list_w, list_h, {0.05f, 0.06f, 0.10f, 0.94f});
    draw_rect_2d(ortho, lx, ly + list_h - 50.0f, list_w, 50.0f, {0.14f, 0.16f, 0.25f, 1.0f});
    draw_text_2d(ortho, "SETLIST (" + std::to_string(song_titles.size()) + ")", lx + 20.0f, ly + list_h - 36.0f, 14.0f, 22.0f, {1.0f, 0.84f, 0.20f, 1.0f});

    size_t max_visible = static_cast<size_t>(std::max(4.0f, (list_h - 74.0f) / 50.0f));
    size_t start_idx = (selected_idx >= max_visible / 2) ? (selected_idx - max_visible / 2) : 0;
    if (song_titles.size() > max_visible && start_idx + max_visible > song_titles.size()) {
        start_idx = song_titles.size() - max_visible;
    }

    for (size_t row = 0; row < max_visible && (start_idx + row) < song_titles.size(); ++row) {
        size_t idx = start_idx + row;
        bool is_sel = (idx == selected_idx);
        float item_y = ly + list_h - 102.0f - row * 50.0f;

        if (is_sel) {
            float pulse = 0.88f + 0.12f * static_cast<float>(std::sin(now * 5.0));
            draw_rect_2d(ortho, lx + 10.0f, item_y - 6.0f, list_w - 20.0f, 42.0f, {0.96f * pulse, 0.74f * pulse, 0.14f, 0.95f});
            draw_rect_2d(ortho, lx + 10.0f, item_y - 6.0f, 9.0f, 42.0f, {0.15f, 0.98f, 0.45f, 1.0f});
        } else {
            draw_rect_2d(ortho, lx + 10.0f, item_y - 6.0f, list_w - 20.0f, 42.0f, {0.10f, 0.12f, 0.18f, 0.78f});
        }

        std::string num_prefix = (idx + 1 < 10 ? "0" : "") + std::to_string(idx + 1) + ". ";
        std::string label = num_prefix + song_titles[idx];
        if (label.size() > 22) label = label.substr(0, 22);

        std::array<float, 4> txt_col = is_sel
            ? std::array<float, 4>{0.05f, 0.06f, 0.09f, 1.0f}
            : std::array<float, 4>{0.86f, 0.89f, 0.96f, 0.92f};
        draw_text_2d(ortho, label, lx + 28.0f, item_y + 6.0f, 11.5f, 19.0f, txt_col);
    }

    // Barre de commandes en bas
    draw_rect_2d(ortho, 0.0f, 0.0f, W, 64.0f, {0.06f, 0.07f, 0.10f, 0.97f});
    draw_rect_2d(ortho, 0.0f, 64.0f, W, 3.0f, {0.25f, 0.78f, 0.98f, 0.85f});

    if (edit_board) {
        draw_text_2d(ortho, "EDITEUR PLANCHE: GAUCHE/DROITE FRETTES - HAUT/BAS MANCHE - ENTER OK", 28.0f, 22.0f, 10.5f, 18.0f, {0.25f, 0.98f, 0.60f, 1.0f});
    } else if (binding_step >= 0) {
        draw_text_2d(ortho, "APPUIE SUR LA TOUCHE POUR LA FRETTE " + std::to_string(binding_step + 1), 28.0f, 22.0f, 12.0f, 20.0f, {1.0f, 0.85f, 0.20f, 1.0f});
    } else {
        draw_text_2d(ortho, "ENTER: PLAY  R: TEST 9 NOTES  E: PLANCHE  C: TOUCHES", 28.0f, 22.0f, 10.5f, 18.0f, {0.92f, 0.95f, 1.0f, 1.0f});
}
}
void Renderer::render_loading(int width, int height, const std::string& song_title,
                              const std::array<bool, 5>& pressed, const BoardConfig& cfg) {
    glViewport(0, 0, width, height);
    glClearColor(0.03f, 0.04f, 0.07f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    glUseProgram(prog_);
    glBindVertexArray(vao_);

    double now = glfwGetTime();
    float W = static_cast<float>(width);
    float H = static_cast<float>(height);
    Mat4 ortho = mat4_ortho(0.0f, W, 0.0f, H);
    auto cols = cfg.lane_colors();

    float box_w = 680.0f, box_h = 320.0f;
    float bx = (W - box_w) * 0.5f;
    float by = (H - box_h) * 0.5f;

    draw_rect_2d(ortho, bx - 3.0f, by - 3.0f, box_w + 6.0f, box_h + 6.0f, {0.25f, 0.85f, 0.98f, 0.8f});
    draw_rect_2d(ortho, bx, by, box_w, box_h, {0.06f, 0.07f, 0.12f, 0.95f});

    draw_text_2d(ortho, "ANALYSE IA ONNX + TESTEUR...", bx + 32.0f, by + box_h - 54.0f, 14.0f, 22.0f, {0.25f, 0.92f, 0.98f, 1.0f});
    std::string title = song_title.size() > 26 ? song_title.substr(0, 26) : song_title;
    draw_text_2d(ortho, title, bx + 32.0f, by + box_h - 94.0f, 13.0f, 20.0f, {1.0f, 0.85f, 0.20f, 1.0f});

    float bar_x = bx + 32.0f, bar_y = by + 150.0f, bar_w = box_w - 64.0f, bar_h = 18.0f;
    draw_rect_2d(ortho, bar_x, bar_y, bar_w, bar_h, {0.14f, 0.16f, 0.24f, 1.0f});
    float scan = 0.5f + 0.5f * static_cast<float>(std::sin(now * 3.8));
    float slug_w = bar_w * 0.32f;
    draw_rect_2d(ortho, bar_x + scan * (bar_w - slug_w), bar_y, slug_w, bar_h, {0.18f, 0.95f, 0.55f, 1.0f});

    draw_text_2d(ortho, "ECHAUFFE TES DOIGTS EN ATTENDANT :", bx + 32.0f, by + 106.0f, 10.0f, 16.0f, {0.75f, 0.80f, 0.90f, 0.9f});
    float pad_w = 104.0f, pad_h = 56.0f, gap = 22.0f;
    float start_x = bx + (box_w - (5 * pad_w + 4 * gap)) * 0.5f;
    for (int i = 0; i < 5; ++i) {
        float px = start_x + i * (pad_w + gap);
        float boost = pressed[i] ? 1.45f : 0.45f;
        draw_rect_2d(ortho, px, by + 30.0f + (pressed[i] ? -4.0f : 0.0f), pad_w, pad_h, {
            std::min(1.0f, cols[i][0] * boost),
            std::min(1.0f, cols[i][1] * boost),
            std::min(1.0f, cols[i][2] * boost),
            1.0f
        });
        draw_digit(ortho, i + 1, px + 42.0f, by + 42.0f, 18.0f, 28.0f, {1.0f, 1.0f, 1.0f, 0.95f});
    }
}

void Renderer::render(int width, int height, const Chart& chart, const GameState& state, const BoardConfig& cfg) {
    glViewport(0, 0, width, height);
    glClearColor(0.05f, 0.05f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    glUseProgram(prog_);
    glBindVertexArray(vao_);

    auto cols = cfg.lane_colors();
    bool slowmo_active = state.slowmo_remaining_ms > 0.0;

    float aspect = static_cast<float>(width) / std::max(1, height);
    Mat4 proj = mat4_perspective(0.85f, aspect, 0.1f, 100.0f);
    Mat4 view = mat4_mul(mat4_translate(0.0f, -2.6f, -6.2f), mat4_rotate_x(0.52f));
    Mat4 vp = mat4_mul(proj, view);

    draw_box_3d(vp, 0.0f, -0.05f, -14.0f, 5.4f, 0.1f, 34.0f, cfg.deck_color());
    std::array<float, 4> rail_col = slowmo_active
        ? std::array<float, 4>{0.15f, 0.92f, 1.0f, 1.0f}
        : std::array<float, 4>{0.35f, 0.35f, 0.42f, 1.0f};
    draw_box_3d(vp, -2.75f, 0.02f, -14.0f, 0.12f, 0.16f, 34.0f, rail_col);
    draw_box_3d(vp,  2.75f, 0.02f, -14.0f, 0.12f, 0.16f, 34.0f, rail_col);

    for (int i = 0; i < 5; ++i) {
        float lx = (i - 2) * 1.0f;
        draw_box_3d(vp, lx, 0.01f, -14.0f, 0.04f, 0.02f, 34.0f, {0.28f, 0.28f, 0.32f, 1.0f});
        float boost = state.pressed[i] ? 1.35f : 0.45f;
        float lift  = state.pressed[i] ? 0.08f : 0.03f;
        draw_box_3d(vp, lx, lift, 0.0f, 0.78f, 0.12f, 0.45f, {
            std::min(1.0f, cols[i][0] * boost),
            std::min(1.0f, cols[i][1] * boost),
            std::min(1.0f, cols[i][2] * boost),
            1.0f
        });
    }

    draw_box_3d(vp, 0.0f, 0.005f, 0.0f, 5.3f, 0.02f, 0.08f, {0.8f, 0.8f, 0.85f, 0.6f});

    float units_per_ms = cfg.scroll_speed;
    for (const auto& note : chart.notes) {
        double delta_ms = static_cast<double>(note.time_ms) - state.song_ms;
        float z = -static_cast<float>(delta_ms) * units_per_ms;
        float tail_len = static_cast<float>(note.duration_ms) * units_per_ms;
        if (z - tail_len > 2.5f || z < -30.0f) continue;

        float lx = (note.lane - 2) * 1.0f;
        const auto& c = cols[note.lane];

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
            if (note.is_slowmo) {
                draw_box_3d(vp, lx, 0.15f, z, 0.84f, 0.26f, 0.44f, {0.15f, 0.92f, 1.0f, 0.95f});
                draw_box_3d(vp, lx, 0.29f, z, 0.50f, 0.05f, 0.26f, {1.0f, 1.0f, 1.0f, 1.0f});
            } else {
                draw_box_3d(vp, lx, 0.14f, z, 0.72f, 0.22f, 0.36f, {c[0], c[1], c[2], 1.0f});
                draw_box_3d(vp, lx, 0.26f, z, 0.42f, 0.04f, 0.20f, {1.0f, 1.0f, 1.0f, 0.85f});
            }
        }
    }

    glDisable(GL_DEPTH_TEST);
    float W = static_cast<float>(width);
    float H = static_cast<float>(height);
    Mat4 ortho = mat4_ortho(0.0f, W, 0.0f, H);

    float hud_x = W - 290.0f;
    float hud_y = H - 195.0f;
    draw_rect_2d(ortho, hud_x, hud_y, 270.0f, 175.0f, {0.08f, 0.09f, 0.13f, 0.85f});

    draw_number(ortho, state.score,     hud_x + 250.0f, hud_y + 122.0f, 19.0f, 36.0f, {0.95f, 0.96f, 1.0f, 1.0f});
    draw_number(ortho, state.max_score, hud_x + 250.0f, hud_y + 84.0f,  12.0f, 22.0f, {0.55f, 0.65f, 0.80f, 0.9f});

    int score_pct = state.max_score > 0 ? std::min(100, (state.score * 100) / state.max_score) : 0;
    draw_number(ortho, score_pct,   hud_x + 110.0f, hud_y + 40.0f, 15.0f, 26.0f, {0.25f, 0.90f, 0.65f, 1.0f});
    draw_number(ortho, state.combo, hud_x + 250.0f, hud_y + 40.0f, 15.0f, 26.0f, {1.0f, 0.82f, 0.20f, 1.0f});

    if (state.last_hit_tier >= 0) {
        const char* labels[] = {"OK", "GOOD", "GREAT", "PERFECT"};
        std::array<float, 4> tier_cols[] = {
            {0.65f, 0.70f, 0.78f, 1.0f},
            {0.25f, 0.75f, 1.00f, 1.0f},
            {0.20f, 0.95f, 0.45f, 1.0f},
            {1.00f, 0.85f, 0.15f, 1.0f}
        };
        draw_text_2d(ortho, labels[state.last_hit_tier], hud_x + 16.0f, hud_y + 16.0f, 9.5f, 14.0f, tier_cols[state.last_hit_tier]);
    }

    float score_ratio = state.max_score > 0 ? std::clamp(static_cast<float>(state.score) / static_cast<float>(state.max_score), 0.0f, 1.0f) : 0.0f;
    draw_rect_2d(ortho, hud_x + 15.0f, hud_y + 6.0f, 240.0f, 5.0f, {0.18f, 0.20f, 0.26f, 1.0f});
    draw_rect_2d(ortho, hud_x + 15.0f, hud_y + 6.0f, 240.0f * score_ratio, 5.0f, {0.25f, 0.90f, 0.65f, 1.0f});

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

    if (slowmo_active) {
        float ratio = std::clamp(static_cast<float>(state.slowmo_remaining_ms / 4500.0), 0.0f, 1.0f);
        draw_rect_2d(ortho, W * 0.5f - 140.0f, H - 36.0f, 280.0f, 14.0f, {0.08f, 0.12f, 0.18f, 0.9f});
        draw_rect_2d(ortho, W * 0.5f - 140.0f, H - 36.0f, 280.0f * ratio, 14.0f, {0.15f, 0.92f, 1.0f, 1.0f});
    }

    float song_prog = state.total_ms > 0.0 ? std::clamp(static_cast<float>(state.song_ms / state.total_ms), 0.0f, 1.0f) : 0.0f;
    draw_rect_2d(ortho, 0.0f, H - 5.0f, W, 5.0f, {0.15f, 0.16f, 0.22f, 0.9f});
    draw_rect_2d(ortho, 0.0f, H - 5.0f, W * song_prog, 5.0f, {0.25f, 0.78f, 0.98f, 1.0f});
}
