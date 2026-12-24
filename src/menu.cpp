#include "menu.hpp"
#include <print>

namespace {
struct MenuState {
    std::array<KeyBind, 5>* bindings = nullptr;
    std::array<bool, 5> held = {};
    int binding_step = -1;
    bool any_key_detected = false;
    bool start_requested = false;
    bool quit_requested = false;
    size_t song_count = 0;
    size_t* selected_idx = nullptr;
    bool song_changed = false;
};

void menu_key_callback(GLFWwindow* window, int key, int scancode, int action, int /*mods*/) {
    auto* st = static_cast<MenuState*>(glfwGetWindowUserPointer(window));
    if (!st) return;

    if (action == GLFW_PRESS) st->any_key_detected = true;
    else if (action == GLFW_RELEASE) st->any_key_detected = false;

    if (st->binding_step >= 0 && action == GLFW_PRESS) {
        if (key == GLFW_KEY_ESCAPE) {
            st->binding_step = -1;
            std::println("Configuration des touches annulée.");
            return;
        }
        (*st->bindings)[st->binding_step] = KeyBind{.key = key, .scancode = scancode};
        const char* name = glfwGetKeyName(key, scancode);
        std::println("  -> Frette {} assignée à : {} (scancode {})", st->binding_step + 1, name ? name : "Touche USB", scancode);
        st->binding_step++;
        if (st->binding_step >= 5) {
            st->binding_step = -1;
            std::println("Configuration terminée ! Appuie sur ENTREE pour jouer.");
        }
        return;
    }

    if (action == GLFW_PRESS) {
        if (key == GLFW_KEY_ESCAPE) st->quit_requested = true;
        else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_SPACE) st->start_requested = true;
        else if (key == GLFW_KEY_C) {
            st->binding_step = 0;
            std::println("Appuie sur la touche pour la Frette 1 (Vert)...");
        } else if (st->song_count > 1 && st->selected_idx) {
            if (key == GLFW_KEY_RIGHT || key == GLFW_KEY_TAB) {
                *st->selected_idx = (*st->selected_idx + 1) % st->song_count;
                st->song_changed = true;
            } else if (key == GLFW_KEY_LEFT) {
                *st->selected_idx = (*st->selected_idx + st->song_count - 1) % st->song_count;
                st->song_changed = true;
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
    const std::vector<std::filesystem::path>& songs,
    size_t& selected_song_idx
) {
    MenuState st{};
    st.bindings = &key_bindings;
    st.song_count = songs.size();
    st.selected_idx = &selected_song_idx;

    glfwSetWindowUserPointer(window, &st);
    glfwSetKeyCallback(window, menu_key_callback);

    std::println("\n=== MENU R2D2FRETS ===");
    std::println("  [GAUCHE / DROITE] : Choisir la musique ({} disponibles)", songs.size());
    std::println("  [ENTREE / ESPACE] : Lancer la partie");
    std::println("  [C]               : Configurer les 5 touches de ton clavier USB");
    std::println("  [ECHAP]           : Quitter");
    if (!songs.empty()) {
        std::println("  -> Piste [1/{}] : {}", songs.size(), songs[selected_song_idx].filename().string());
    }

    while (!glfwWindowShouldClose(window) && !st.start_requested && !st.quit_requested) {
        glfwPollEvents();
        if (st.song_changed) {
            st.song_changed = false;
            std::println("  -> Piste [{}/{}] : {}", selected_song_idx + 1, songs.size(), songs[selected_song_idx].filename().string());
        }

        int fb_w = 1024, fb_h = 720;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);
        renderer.render_menu(fb_w, fb_h, st.held, st.binding_step, st.any_key_detected,
                             static_cast<int>(selected_song_idx + 1), static_cast<int>(songs.size()));
        glfwSwapBuffers(window);
    }

    glfwSetKeyCallback(window, nullptr);
    return st.start_requested ? MenuAction::Play : MenuAction::Quit;
}
