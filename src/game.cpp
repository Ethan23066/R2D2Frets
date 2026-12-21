#include "game.hpp"
#include "miniaudio.h"
#include <algorithm>
#include <cmath>
#include <print>

namespace {
constexpr double HIT_WINDOW_PERFECT = 55.0;
constexpr double HIT_WINDOW_GOOD    = 120.0;

struct InputState {
    const std::array<KeyBind, 5>* bindings = nullptr;
    std::array<bool, 5> held = {};
    bool quit_requested = false;
};

int compute_max_score(const Chart& chart) {
    int max_s = 0;
    int sim_combo = 0;
    for (const auto& note : chart.notes) {
        sim_combo++;
        int mult = std::min(4, 1 + sim_combo / 10);
        max_s += 100 * mult;
        if (note.duration_ms > 0) {
            int sustain_frames = static_cast<int>((note.duration_ms / 1000.0) * 60.0);
            max_s += sustain_frames * mult;
        }
    }
    return std::max(1, max_s);
}

void game_key_callback(GLFWwindow* window, int key, int scancode, int action, int /*mods*/) {
    auto* input = static_cast<InputState*>(glfwGetWindowUserPointer(window));
    if (!input) return;

    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        input->quit_requested = true;
    }

    if (input->bindings) {
        for (size_t i = 0; i < 5; ++i) {
            bool match_key  = ((*input->bindings)[i].key != GLFW_KEY_UNKNOWN && (*input->bindings)[i].key == key);
            bool match_scan = ((*input->bindings)[i].scancode != 0 && (*input->bindings)[i].scancode == scancode);
            if (match_key || match_scan) {
                if (action == GLFW_PRESS) input->held[i] = true;
                else if (action == GLFW_RELEASE) input->held[i] = false;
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
    glfwSwapInterval(1);
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) return false;

    return renderer_.init();
}

void Game::run(Chart& chart, const std::array<KeyBind, 5>& key_bindings) {
    ma_engine engine;
    if (ma_engine_init(nullptr, &engine) != MA_SUCCESS) return;

    ma_sound music;
    if (ma_sound_init_from_file(&engine, chart.audio_path.string().c_str(), 0, nullptr, nullptr, &music) != MA_SUCCESS) {
        ma_engine_uninit(&engine);
        return;
    }

    ma_uint32 sample_rate = ma_engine_get_sample_rate(&engine);
    ma_uint64 total_frames = 0;
    ma_sound_get_length_in_pcm_frames(&music, &total_frames);

    GameState state{};
    state.total_ms = (static_cast<double>(total_frames) / sample_rate) * 1000.0;
    state.max_score = compute_max_score(chart);

    InputState input{};
    input.bindings = &key_bindings;
    glfwSetWindowUserPointer(window_, &input);
    glfwSetKeyCallback(window_, game_key_callback);

    std::array<bool, 5> prev_pressed = {};
    ma_sound_start(&music);

    while (!glfwWindowShouldClose(window_) && !input.quit_requested) {
        glfwPollEvents();

        ma_uint64 cursor = 0;
        ma_sound_get_cursor_in_pcm_frames(&music, &cursor);
        state.song_ms = (static_cast<double>(cursor) / sample_rate) * 1000.0 + chart.offset_ms;
        state.multiplier = std::min(4, 1 + state.combo / 10);

        for (size_t lane = 0; lane < 5; ++lane) {
            bool pressed = input.held[lane];
            state.pressed[lane] = pressed;

            if (pressed && !prev_pressed[lane]) {
                for (auto& note : chart.notes) {
                    if (note.hit || note.missed || note.lane != lane) continue;
                    double diff = std::abs(static_cast<double>(note.time_ms) - state.song_ms);
                    if (diff <= HIT_WINDOW_GOOD) {
                        note.hit = true;
                        state.combo++;
                        state.multiplier = std::min(4, 1 + state.combo / 10);
                        state.score += ((diff <= HIT_WINDOW_PERFECT) ? 100 : 50) * state.multiplier;
                        break;
                    }
                }
            }

            if (pressed) {
                for (const auto& note : chart.notes) {
                    if (note.hit && note.duration_ms > 0 && note.lane == lane) {
                        if (state.song_ms >= note.time_ms && state.song_ms <= (note.time_ms + note.duration_ms)) {
                            state.score += state.multiplier;
                        }
                    }
                }
            }
            prev_pressed[lane] = pressed;
        }

        for (auto& note : chart.notes) {
            if (!note.hit && !note.missed && (state.song_ms - note.time_ms) > HIT_WINDOW_GOOD) {
                note.missed = true;
                state.combo = 0;
            }
        }

        int fb_w = 1024, fb_h = 720;
        glfwGetFramebufferSize(window_, &fb_w, &fb_h);
        renderer_.render(fb_w, fb_h, chart, state);

        glfwSwapBuffers(window_);
    }

    glfwSetKeyCallback(window_, nullptr);
    int pct = (state.score * 100) / state.max_score;
    std::println("Fin de partie | Score final : {} / {} ({}%)", state.score, state.max_score, pct);
    ma_sound_uninit(&music);
    ma_engine_uninit(&engine);
}
