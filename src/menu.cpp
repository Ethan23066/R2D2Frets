#include "menu.hpp"
#include <algorithm>
#include <print>

namespace {
struct MenuState {
    std::array<KeyBind, 5>* bindings = nullptr;
    std::array<bool, 5> held = {};
    int binding_step = -1;
    bool edit_board = false;
    bool any_key_detected = false;
    MenuAction action = MenuAction::Quit;
    bool done = false;
    size_t song_count = 0;
    size_t* selected_idx = nullptr;
    BoardConfig* cfg = nullptr;
};

bool is_joy_bind_pressed(const KeyBind& b) {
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

void poll_joysticks_menu(MenuState& st, std::array<std::array<unsigned char, 32>, 16>& prev_btns) {
    for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid) {
        if (!glfwJoystickPresent(jid)) continue;
        int count = 0;
        const unsigned char* btns = glfwGetJoystickButtons(jid, &count);
        int max_b = std::min(count, 32);

        if (st.binding_step >= 0 && st.bindings) {
            for (int b = 0; b < max_b; ++b) {
                if (btns[b] == GLFW_PRESS && prev_btns[jid][b] == GLFW_RELEASE) {
                    (*st.bindings)[st.binding_step].joy_id = jid;
                    (*st.bindings)[st.binding_step].joy_btn = b;
                    std::println("  -> Frette {} : Périphérique #{} Bouton {}", st.binding_step + 1, jid, b);
                    st.binding_step++;
                    if (st.binding_step >= 5) {
                        st.binding_step = -1;
                        save_keybinds(*st.bindings);
                        std::println("Commandes sauvegardées dans keybinds.cfg !");
                    }
                    break;
                }
            }
        }
        for (int b = 0; b < max_b; ++b) prev_btns[jid][b] = btns[b];
    }

    if (st.bindings) {
        for (size_t i = 0; i < 5; ++i) {
            if (is_joy_bind_pressed((*st.bindings)[i])) st.held[i] = true;
        }
    }
}

void menu_key_callback(GLFWwindow* window, int key, int scancode, int action, int /*mods*/) {
    auto* st = static_cast<MenuState*>(glfwGetWindowUserPointer(window));
    if (!st) return;

    if (action == GLFW_PRESS) st->any_key_detected = true;
    else if (action == GLFW_RELEASE) st->any_key_detected = false;

    if (st->binding_step >= 0 && action == GLFW_PRESS) {
        if (key == GLFW_KEY_ESCAPE) {
            st->binding_step = -1;
            return;
        }
        (*st->bindings)[st->binding_step] = KeyBind{.key = key, .scancode = scancode, .joy_id = -1, .joy_btn = -1};
        st->binding_step++;
        if (st->binding_step >= 5) {
            st->binding_step = -1;
            save_keybinds(*st->bindings);
            std::println("Touches clavier sauvegardées dans keybinds.cfg !");
        }
        return;
    }

    if (st->edit_board && (action == GLFW_PRESS || action == GLFW_REPEAT) && st->cfg) {
        if (key == GLFW_KEY_ESCAPE || key == GLFW_KEY_E || key == GLFW_KEY_ENTER) {
            st->edit_board = false;
            st->cfg->save();
        } else if (key == GLFW_KEY_LEFT) {
            st->cfg->palette_idx = (st->cfg->palette_idx + 3) % 4;
        } else if (key == GLFW_KEY_RIGHT) {
            st->cfg->palette_idx = (st->cfg->palette_idx + 1) % 4;
        } else if (key == GLFW_KEY_UP) {
            st->cfg->deck_idx = (st->cfg->deck_idx + 1) % 4;
        } else if (key == GLFW_KEY_DOWN) {
            st->cfg->deck_idx = (st->cfg->deck_idx + 3) % 4;
        }
        return;
    }

    if (action == GLFW_PRESS || action == GLFW_REPEAT) {
        if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
            st->action = MenuAction::Quit;
            st->done = true;
        } else if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_SPACE) && action == GLFW_PRESS) {
            st->action = MenuAction::Play;
            st->done = true;
        } else if (key == GLFW_KEY_R && action == GLFW_PRESS) {
            st->action = MenuAction::ReflexTest;
            st->done = true;
        } else if (key == GLFW_KEY_S && action == GLFW_PRESS && st->cfg) {
            st->cfg->strum_mode = !st->cfg->strum_mode;
            st->cfg->save();
        } else if (key == GLFW_KEY_T && action == GLFW_PRESS) {
            st->action = MenuAction::TestSync;
            st->done = true;
        } else if (key == GLFW_KEY_E && action == GLFW_PRESS) {
            st->edit_board = true;
        } else if (key == GLFW_KEY_C && action == GLFW_PRESS) {
            st->binding_step = 0;
            std::println("Appuie sur la touche ou le bouton de manette/guitare pour la Frette 1...");
        } else if (st->song_count > 1 && st->selected_idx) {
            if (key == GLFW_KEY_DOWN || key == GLFW_KEY_RIGHT || key == GLFW_KEY_TAB) {
                *st->selected_idx = (*st->selected_idx + 1) % st->song_count;
            } else if (key == GLFW_KEY_UP || key == GLFW_KEY_LEFT) {
                *st->selected_idx = (*st->selected_idx + st->song_count - 1) % st->song_count;
            }
        }
    }

    if (st->bindings) {
        for (size_t i = 0; i < 5; ++i) {
            bool match_key  = ((*st->bindings)[i].key != GLFW_KEY_UNKNOWN && (*st->bindings)[i].key == key);
            bool match_scan = ((*st->bindings)[i].scancode != 0 && (*st->bindings)[i].scancode == scancode);
            if (match_key || match_scan) {
                if (action == GLFW_PRESS) st->held[i] = true;
                else if (action == GLFW_RELEASE) st->held[i] = false;
            }
        }
    }
}
} // namespace

MenuAction StartMenu::run(
    GLFWwindow* window,
    Renderer& renderer,
    std::array<KeyBind, 5>& key_bindings,
    const std::vector<std::string>& song_titles,
    size_t& selected_song_idx,
    BoardConfig& board_cfg,
    PrepStatus& prep_status
) {
    MenuState st{};
    st.bindings = &key_bindings;
    st.song_count = song_titles.size();
    st.selected_idx = &selected_song_idx;
    st.cfg = &board_cfg;

    glfwSetWindowUserPointer(window, &st);
    glfwSetKeyCallback(window, menu_key_callback);

    std::array<std::array<unsigned char, 32>, 16> prev_btns{};

    while (!glfwWindowShouldClose(window) && !st.done) {
        for (size_t i = 0; i < 5; ++i) {
            if (key_bindings[i].joy_id >= 0) st.held[i] = false;
        }
        glfwPollEvents();
        poll_joysticks_menu(st, prev_btns);

        int fb_w = 1024, fb_h = 720;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);
        bool is_ready = prep_status.ready.load() && (prep_status.prepared_idx.load() == selected_song_idx);
        int pct = (prep_status.prepared_idx.load() == selected_song_idx) ? prep_status.progress_pct.load() : 0;

        renderer.render_menu(fb_w, fb_h, st.held, st.binding_step, st.any_key_detected,
                             song_titles, selected_song_idx, board_cfg, st.edit_board, pct, is_ready);
        glfwSwapBuffers(window);
    }

    glfwSetKeyCallback(window, nullptr);
    return st.action;
}
