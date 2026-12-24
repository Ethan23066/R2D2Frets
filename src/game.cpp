#include "game.hpp"
#include "audio.hpp"
#include <algorithm>
#include <cmath>
#include <print>
#include <vector>

namespace {
struct InputState {
    const std::array<KeyBind, 5>* bindings = nullptr;
    std::array<bool, 5> key_held = {};
    std::array<bool, 5> held = {};
    std::array<bool, 5> just_pressed = {};
    bool strummed = false;
    bool quit_requested = false;
};

bool is_joy_pressed(const KeyBind& b) {
    if (b.joy_id < 0 || b.joy_btn < 0 || !glfwJoystickPresent(b.joy_id)) return false;
    if (b.joy_btn >= 100) {
        int hat_count = 0;
        const unsigned char* hats = glfwGetJoystickHats(b.joy_id, &hat_count);
        int bit = b.joy_btn - 100;
        return hat_count > 0 && (hats[0] & bit) != 0;
    }
    int count = 0;
    const unsigned char* btns = glfwGetJoystickButtons(b.joy_id, &count);
    return b.joy_btn < count && btns[b.joy_btn] == GLFW_PRESS;
}

void game_key_callback(GLFWwindow* window, int key, int scancode, int action, int /*mods*/) {
    auto* input = static_cast<InputState*>(glfwGetWindowUserPointer(window));
    if (!input) return;

    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        input->quit_requested = true;
        return;
    }

    if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_UP || key == GLFW_KEY_DOWN) && action == GLFW_PRESS) {
        input->strummed = true;
    }

    if (input->bindings) {
        for (size_t i = 0; i < 5; ++i) {
            bool match_key  = ((*input->bindings)[i].key != GLFW_KEY_UNKNOWN && (*input->bindings)[i].key == key);
            bool match_scan = ((*input->bindings)[i].scancode != 0 && (*input->bindings)[i].scancode == scancode);
            if (match_key || match_scan) {
                if (action == GLFW_PRESS) input->key_held[i] = true;
                else if (action == GLFW_RELEASE) input->key_held[i] = false;
            }
        }
    }
}
} // namespace

Game::~Game() {
    renderer_.shutdown();
    if (window_) glfwDestroyWindow(window_);
    glfwTerminate();
}

bool Game::init(int width, int height, const std::string& title) {
    if (!glfwInit()) return false;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    window_ = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
    if (!window_) return false;
    glfwMakeContextCurrent(window_);
    glfwFocusWindow(window_);
    glfwSwapInterval(1);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) return false;
    return renderer_.init();
}

void Game::run(Chart& chart, const std::array<KeyBind, 5>& key_bindings, BoardConfig& cfg, bool is_reflex_test) {
    AudioEngine audio;
    if (!audio.init_and_load(chart.audio_path)) {
        std::println(stderr, "Impossible de charger l'audio : {}", chart.audio_path.string());
        return;
    }

    for (auto& n : chart.notes) {
        n.hit = false;
        n.missed = false;
    }

    int max_possible = 0;
    for (size_t i = 0; i < chart.notes.size(); ++i) {
        int mult = std::min(4, 1 + static_cast<int>(i) / 10);
        max_possible += (250 + static_cast<int>(chart.notes[i].duration_ms / 15)) * mult;
    }

    InputState input{};
    input.bindings = &key_bindings;
    glfwSetWindowUserPointer(window_, &input);
    glfwSetKeyCallback(window_, game_key_callback);
    glfwFocusWindow(window_);

    GameState state{};
    state.max_score = std::max(1, max_possible);
    state.total_ms = chart.notes.empty() ? 1.0 : static_cast<double>(chart.notes.back().time_ms + chart.notes.back().duration_ms + 900);

    const double hit_window_ms = is_reflex_test ? 260.0
        : (cfg.skill_tier == 0 ? 195.0 : (cfg.skill_tier == 1 ? 165.0 : (cfg.skill_tier == 2 ? 150.0 : 145.0)));

    double last_frame_time = glfwGetTime();
    double sustain_accum = 0.0;
    std::vector<double> reaction_samples;
    std::array<unsigned char, 16> prev_hat{};

    audio.play();

    while (!glfwWindowShouldClose(window_) && !input.quit_requested) {
        double now = glfwGetTime();
        double dt_ms = (now - last_frame_time) * 1000.0;
        last_frame_time = now;

        input.just_pressed.fill(false);
        input.strummed = false;
        glfwPollEvents();

        // Fusion Clavier + Manette / Guitare USB
        for (size_t i = 0; i < 5; ++i) {
            bool now_held = input.key_held[i] || is_joy_pressed(key_bindings[i]);
            if (now_held && !input.held[i]) input.just_pressed[i] = true;
            input.held[i] = now_held;
        }

        // Croix directionnelle (D-Pad / Strum Bar de guitare USB) pour gratter
        for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid) {
            if (!glfwJoystickPresent(jid)) continue;
            int hat_count = 0;
            const unsigned char* hats = glfwGetJoystickHats(jid, &hat_count);
            if (hat_count > 0) {
                unsigned char h = hats[0];
                bool up_down = ((h & GLFW_HAT_UP) && !(prev_hat[jid] & GLFW_HAT_UP))
                            || ((h & GLFW_HAT_DOWN) && !(prev_hat[jid] & GLFW_HAT_DOWN));
                if (up_down) input.strummed = true;
                prev_hat[jid] = h;
            }
        }

        if (state.slowmo_remaining_ms > 0.0) {
            state.slowmo_remaining_ms -= dt_ms;
            if (state.slowmo_remaining_ms <= 0.0) {
                state.slowmo_remaining_ms = 0.0;
                audio.set_speed(1.0f);
            }
        }

        double song_ms = audio.position_ms() - (is_reflex_test ? 0.0 : static_cast<double>(cfg.audio_offset_ms));
        state.song_ms = song_ms;
        state.pressed = input.held;

        if (cfg.strum_mode && !is_reflex_test) {
            if (input.strummed) {
                bool hit_any = false;
                for (int lane = 0; lane < 5; ++lane) {
                    if (!input.held[lane]) continue;
                    for (auto& note : chart.notes) {
                        if (note.hit || note.missed || note.lane != lane) continue;
                        double err = std::abs(static_cast<double>(note.time_ms) - song_ms);
                        if (err <= hit_window_ms) {
                            note.hit = true;
                            hit_any = true;
                            state.combo++;
                            state.multiplier = std::min(4, 1 + state.combo / 10);

                            int base_pts = (err <= 22.0) ? 250 : (err <= 55.0 ? 150 : (err <= 100.0 ? 80 : 40));
                            state.last_hit_tier = (err <= 22.0) ? 3 : (err <= 55.0 ? 2 : (err <= 100.0 ? 1 : 0));
                            state.score += base_pts * state.multiplier;

                            if (note.is_slowmo) {
                                state.slowmo_remaining_ms = 4500.0;
                                audio.set_speed(0.78f);
                            }
                            break;
                        }
                    }
                }
                if (!hit_any) {
                    state.combo = 0;
                    state.multiplier = 1;
                }
            }
        } else {
            for (int lane = 0; lane < 5; ++lane) {
                if (!input.just_pressed[lane]) continue;
                for (auto& note : chart.notes) {
                    if (note.hit || note.missed || note.lane != lane) continue;
                    double err = std::abs(static_cast<double>(note.time_ms) - song_ms);
                    if (err <= hit_window_ms) {
                        note.hit = true;
                        state.combo++;
                        state.multiplier = std::min(4, 1 + state.combo / 10);
                        reaction_samples.push_back(err);

                        int base_pts = (err <= 22.0) ? 250 : (err <= 55.0 ? 150 : (err <= 100.0 ? 80 : 40));
                        state.last_hit_tier = (err <= 22.0) ? 3 : (err <= 55.0 ? 2 : (err <= 100.0 ? 1 : 0));
                        state.score += base_pts * state.multiplier;

                        if (!is_reflex_test && note.is_slowmo) {
                            state.slowmo_remaining_ms = 4500.0;
                            audio.set_speed(0.78f);
                        }
                        break;
                    }
                }
            }
        }

        bool holding_sustain = false;
        for (auto& note : chart.notes) {
            if (!note.hit && !note.missed && song_ms > static_cast<double>(note.time_ms) + hit_window_ms) {
                note.missed = true;
                state.combo = 0;
                state.multiplier = 1;
                if (is_reflex_test) reaction_samples.push_back(320.0);
            }
            if (note.hit && note.duration_ms > 0 && state.pressed[note.lane]) {
                double end_ms = static_cast<double>(note.time_ms + note.duration_ms);
                if (song_ms >= static_cast<double>(note.time_ms) && song_ms <= end_ms) {
                    holding_sustain = true;
                }
            }
        }
        if (holding_sustain) {
            sustain_accum += dt_ms * 0.08 * state.multiplier;
            if (sustain_accum >= 1.0) {
                int add = static_cast<int>(sustain_accum);
                state.score += add;
                sustain_accum -= add;
            }
        }

        if (audio.is_finished() && song_ms > state.total_ms) break;

        int fb_w = 1024, fb_h = 720;
        glfwGetFramebufferSize(window_, &fb_w, &fb_h);
        renderer_.render(fb_w, fb_h, chart, state, cfg);
        glfwSwapBuffers(window_);
    }

    audio.set_speed(1.0f);
    audio.shutdown();
    glfwSetKeyCallback(window_, nullptr);

    if (is_reflex_test) {
        int hits = 0;
        for (const auto& n : chart.notes) if (n.hit) hits++;

        double sum = 0.0;
        for (double v : reaction_samples) sum += v;
        int avg_ms = reaction_samples.empty() ? 350 : int(std::round(sum / reaction_samples.size()));
        cfg.last_reaction_ms = avg_ms;
        if (hits == 9 && avg_ms <= 45) cfg.skill_tier = 3;
        else if (hits >= 8 && avg_ms <= 85) cfg.skill_tier = 2;
        else if (hits >= 6 && avg_ms <= 135) cfg.skill_tier = 1;
        else cfg.skill_tier = 0;
        cfg.save();
        const char* names[] = {"DEBUTANT (3F)", "NORMAL (4F)", "DIFFICILE (5F)", "EXPERT (5F PUR)"};
        std::println("\n=== DIAGNOSTIC TEST 9 NOTES : {}/9 | Ecart moyen = {} ms -> {} ===\n",
        hits, avg_ms, names[cfg.skill_tier]);
    } else {
        std::println("Fin de partie ! Score : {} / {} ({}%)",
        state.score, state.max_score, std::min(100, (state.score * 100) / state.max_score));
    }
}