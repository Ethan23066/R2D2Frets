#include "game.hpp"
#include "menu.hpp"
#include "chart.hpp"
#include "onnx_model_builder.hpp"
#include "onnx_predictor.hpp"

#include <print>
#include <filesystem>

int main(int argc, char** argv) {
    const std::filesystem::path model_path = "assets/model.onnx";
    if (!std::filesystem::exists(model_path)) {
        if (build_starter_onnx_model(model_path)) {
            std::println("Base ONNX 10-Workers générée : '{}'", model_path.string());
        }
    }

    std::filesystem::path audio_path = (argc > 1) ? argv[1] : "assets/Open Sky Menu.mp3";
    std::filesystem::path chart_path = audio_path;
    chart_path.replace_extension(".r2d2chart");

    Chart chart;
    if (!load_chart(chart_path, chart) || chart.notes.empty()) {
        if (!generate_chart_auto(audio_path, model_path, chart) || chart.notes.empty()) {
            if (!generate_procedural_chart(audio_path, chart, 1.18f, 200)) {
                std::println(stderr, "Impossible de charger '{}'", audio_path.string());
                return -1;
            }
        }
        chart.audio_path = audio_path;
        save_chart(chart_path, chart);
    }
    chart.audio_path = audio_path;

    Game game;
    if (!game.init(1024, 720, "R2D2Frets - OpenGL 3.1")) {
        return -1;
    }

    std::array<KeyBind, 5> keys = {{
        {GLFW_KEY_1, 0}, {GLFW_KEY_2, 0}, {GLFW_KEY_3, 0}, {GLFW_KEY_4, 0}, {GLFW_KEY_5, 0}
    }};

    StartMenu menu;
    if (menu.run(game.window(), game.renderer(), keys) == MenuAction::Play) {
        game.run(chart, keys);
    }

    return 0;
}
