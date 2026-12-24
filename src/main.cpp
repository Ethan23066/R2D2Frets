#include "game.hpp"
#include "menu.hpp"
#include "chart.hpp"
#include "onnx_model_builder.hpp"
#include "onnx_predictor.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <print>
#include <string>
#include <vector>

namespace {
bool is_audio_ext(const std::filesystem::path& p) {
    auto ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return ext == ".mp3" || ext == ".wav" || ext == ".ogg" || ext == ".flac" || ext == ".m4a";
}

void scan_folder(const std::filesystem::path& dir, std::vector<std::filesystem::path>& out) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) return;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file(ec) && is_audio_ext(entry.path())) {
            out.push_back(entry.path());
        }
    }
}

bool decode_via_ffmpeg(const std::filesystem::path& src, const std::filesystem::path& dst_wav) {
    std::string cmd = "ffmpeg -y -v error -i \"" + src.string() + "\" -vn -ar 44100 -ac 2 \"" + dst_wav.string() + "\"";
    return std::system(cmd.c_str()) == 0 && std::filesystem::exists(dst_wav);
}
} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path model_path = "assets/model.onnx";
    if (!std::filesystem::exists(model_path)) {
        if (build_starter_onnx_model(model_path)) {
            std::println("Base ONNX 10-Workers générée : '{}'", model_path.string());
        }
    }

    std::vector<std::filesystem::path> songs;
    if (argc > 1 && std::filesystem::exists(argv[1])) {
        songs.push_back(argv[1]);
    }
    scan_folder("assets", songs);
    if (const char* home = std::getenv("HOME")) {
        scan_folder(std::filesystem::path(home) / "Musique", songs);
        scan_folder(std::filesystem::path(home) / "Music", songs);
    }
    std::error_code ec;
    if (std::filesystem::exists("/run/user/1000/gvfs", ec)) {
        for (const auto& dev : std::filesystem::directory_iterator("/run/user/1000/gvfs", ec)) {
            scan_folder(dev.path() / "Espace de stockage interne partagé/Download", songs);
        }
    }

    if (songs.empty()) {
        std::println(stderr, "Aucune musique trouvée dans assets/, ~/Musique ou MTP !");
        return -1;
    }

    Game game;
    if (!game.init(1024, 720, "R2D2Frets - OpenGL 3.1")) return -1;

    std::array<KeyBind, 5> keys = {{
        {GLFW_KEY_1, 0}, {GLFW_KEY_2, 0}, {GLFW_KEY_3, 0}, {GLFW_KEY_4, 0}, {GLFW_KEY_5, 0}
    }};

    size_t selected_idx = 0;
    StartMenu menu;

    while (menu.run(game.window(), game.renderer(), keys, songs, selected_idx) == MenuAction::Play) {
        std::filesystem::path raw_audio = songs[selected_idx];
        std::filesystem::path audio_path = raw_audio;

        std::filesystem::create_directories("charts_cache");
        std::filesystem::path chart_path = std::filesystem::path("charts_cache") / (raw_audio.stem().string() + ".r2d2chart");

        Chart chart;
        if (!load_chart(chart_path, chart) || chart.notes.empty()) {
            std::println("Analyse IA (ONNX / Hailo) pour '{}'...", raw_audio.filename().string());
            if (!generate_chart_auto(audio_path, model_path, chart) || chart.notes.empty()) {
                std::filesystem::path decoded_wav = "/tmp/r2d2_decoded.wav";
                if (decode_via_ffmpeg(raw_audio, decoded_wav)) {
                    audio_path = decoded_wav;
                    generate_chart_auto(audio_path, model_path, chart);
                }
            }
            if (!chart.notes.empty()) {
                chart.audio_path = audio_path;
                save_chart(chart_path, chart);
            }
        } else {
            auto ext = raw_audio.extension().string();
            if (ext != ".wav" && ext != ".flac" && ext != ".ogg") {
                std::filesystem::path decoded_wav = "/tmp/r2d2_decoded.wav";
                if (decode_via_ffmpeg(raw_audio, decoded_wav)) audio_path = decoded_wav;
            }
        }

        if (!chart.notes.empty()) {
            chart.audio_path = audio_path;
            game.run(chart, keys);
        }
    }

    return 0;
}
