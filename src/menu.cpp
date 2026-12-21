#include "menu.hpp"
#include <print>

namespace {
struct MenuContext {
    int last_key = GLFW_KEY_UNKNOWN;
    int last_scancode = 0;
    bool key_triggered = false;
    std::array<KeyBind, 5>* bindings = nullptr;
    std::array<bool, 5> pressed = {};
};

void menu_key_callback(GLFWwindow* window, int key, int scancode, int action, int /*mods*/) {
    auto* ctx = static_cast<MenuContext*>(glfwGetWindowUserPointer(window));
    if (!ctx) return;

    if (action == GLFW_PRESS) {
        ctx->last_key = key;
        ctx->last_scancode = scancode;
        ctx->key_triggered = true;
    }

    if (ctx->bindings) {
        for (size_t i = 0; i < 5; ++i) {
            bool match_key  = ((*ctx->bindings)[i].key != GLFW_KEY_UNKNOWN && (*ctx->bindings)[i].key == key);
            bool match_scan = ((*ctx->bindings)[i].scancode != 0 && (*ctx->bindings)[i].scancode == scancode);
            if (match_key || match_scan) {
                if (action == GLFW_PRESS) ctx->pressed[i] = true;
                else if (action == GLFW_RELEASE) ctx->pressed[i] = false;
            }
        }
    }
}
} // namespace

MenuAction StartMenu::run(GLFWwindow* window, Renderer& renderer, std::array<KeyBind, 5>& key_bindings) {
    MenuContext ctx{};
    ctx.bindings = &key_bindings;
    glfwSetWindowUserPointer(window, &ctx);
    glfwSetKeyCallback(window, menu_key_callback);

    int binding_step = -1;
    int activity_timer = 0;

    std::println("\n=== MENU R2D2FRETS ===");
    std::println("  [ENTREE / ESPACE] : Lancer la partie");
    std::println("  [C]               : Configurer les 5 touches de ton clavier USB");
    std::println("  [ECHAP]           : Quitter\n");

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        if (ctx.key_triggered) {
            ctx.key_triggered = false;
            activity_timer = 15;

            if (ctx.last_key == GLFW_KEY_ESCAPE) {
                glfwSetKeyCallback(window, nullptr);
                return MenuAction::Quit;
            }

            if (binding_step >= 0) {
                // Accepte TOUTE touche physique (même si key == -1 / GLFW_KEY_UNKNOWN)
                if (ctx.last_scancode != 0 || ctx.last_key != GLFW_KEY_UNKNOWN) {
                    key_bindings[binding_step] = KeyBind{ctx.last_key, ctx.last_scancode};
                    std::println("  -> Frette {} enregistrée (key={}, scancode={})", binding_step + 1, ctx.last_key, ctx.last_scancode);
                    binding_step++;
                    if (binding_step >= 5) {
                        binding_step = -1;
                        ctx.pressed.fill(false);
                        std::println("Configuration terminée ! Teste tes touches puis appuie sur ENTREE.\n");
                    }
                }
            } else {
                if (ctx.last_key == GLFW_KEY_C) {
                    binding_step = 0;
                    ctx.pressed.fill(false);
                    std::println("Calibration : appuie sur la touche pour la Frette 1 (Vert)...");
                } else if (ctx.last_key == GLFW_KEY_ENTER || ctx.last_key == GLFW_KEY_KP_ENTER || ctx.last_key == GLFW_KEY_SPACE) {
                    glfwSetKeyCallback(window, nullptr);
                    return MenuAction::Play;
                }
            }
        }

        if (activity_timer > 0) activity_timer--;

        int fb_w = 1024, fb_h = 720;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);
        renderer.render_menu(fb_w, fb_h, ctx.pressed, binding_step, activity_timer > 0);
        glfwSwapBuffers(window);
    }

    glfwSetKeyCallback(window, nullptr);
    return MenuAction::Quit;
}
