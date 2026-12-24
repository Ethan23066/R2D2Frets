#include "game.hpp"
#include "menu.hpp"
#include "chart.hpp"
#include "board_config.hpp"
#include "reflex_test.hpp"
#include "onnx_model_builder.hpp"
#include "onnx_predictor.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <mutex>
#include <print>
#include <string>
#include <thread>
#include <vector>

namespace {
struct LoadingInput {
    const std::array<KeyBind, 5>* bindings = nullptr;
    std::array<bool, 5> held = {};
};

void loading_key_cb(GLFWwindow* window, int key, int scancode, int action, int /*mods*/) {
    auto* st = static_cast<LoadingInput*>(glfwGetWindowUserPointer(window));
    if (!st || !st->bindings) return;
    for (size_t i = 0; i < 5; ++i) {
        bool mk = ((*st->bindings)[i].key != GLFW_KEY_UNKNOWN && (*st->bindings)[i].key == key);
        bool ms = ((*st->bindings)[i].scancode != 0 && (*st->bindings)[i].scancode == scancode);
        if (mk || ms) {
            if (action == GLFW_PRESS) st->held[i] = true;
            else if (action == GLFW_RELEASE) st->held[i] = false;
        }
    }
}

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
            if (entry.path().stem().string().ends_with("_pcm")) continue;
            if (entry.path().filename() == "reflex_clair_de_lune.wav") continue;
            out.push_back(entry.path());
        }
    }
}

bool decode_via_ffmpeg(const std::filesystem::path& src, const std::filesystem::path& dst_wav) {
    std::string cmd = "ffmpeg -nostdin -y -v error -i \"" + src.string() + "\" -vn -ar 44100 -ac 2 \"" + dst_wav.string() + "\" < /dev/null";
    return std::system(cmd.c_str()) == 0 && std::filesystem::exists(dst_wav);
}

bool prepare_song_chart(
    const std::filesystem::path& raw_audio,
    const std::filesystem::path& model_path,
    TrainerState& trainer,
    Chart& out_chart,
    bool force_retrain,
    PrepStatus* status = nullptr
) {
    if (status) status->progress_pct.store(10);

    bool is_builtin = (raw_audio.parent_path() == "assets");
    std::string slug = raw_audio.stem().string();
    std::filesystem::path storage_dir = is_builtin
        ? std::filesystem::path("charts_cache")
        : (std::filesystem::path("custom_songs") / slug);
    std::filesystem::create_directories(storage_dir);

    std::filesystem::path local_audio = raw_audio;
    if (!is_builtin && raw_audio.parent_path() != storage_dir) {
        std::filesystem::path copied = storage_dir / raw_audio.filename();
        std::error_code ec;
        if (!std::filesystem::exists(copied, ec) && std::filesystem::exists(raw_audio, ec)) {
            std::filesystem::copy_file(raw_audio, copied, std::filesystem::copy_options::skip_existing, ec);
        }
        if (std::filesystem::exists(copied, ec)) local_audio = copied;
    }

    if (status) status->progress_pct.store(25);

    std::filesystem::path chart_path  = storage_dir / (slug + ".r2d2chart");
    std::filesystem::path decoded_wav = storage_dir / (slug + "_pcm.wav");

    std::filesystem::path playable_audio = local_audio;
    auto ext = local_audio.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    if (ext != ".wav" && ext != ".flac" && ext != ".ogg") {
        if (!std::filesystem::exists(decoded_wav)) decode_via_ffmpeg(local_audio, decoded_wav);
        if (std::filesystem::exists(decoded_wav)) playable_audio = decoded_wav;
    }

    if (status) status->progress_pct.store(50);

    if (!force_retrain && load_chart(chart_path, out_chart) && !out_chart.notes.empty()) {
        out_chart.audio_path = playable_audio;
        if (status) { status->progress_pct.store(100); status->ready.store(true); }
        return true;
    }

    if (status) status->progress_pct.store(70);
    if (generate_chart_auto(playable_audio, model_path, out_chart, trainer) && !out_chart.notes.empty()) {
        out_chart.audio_path = playable_audio;
        save_chart(chart_path, out_chart);
        if (status) { status->progress_pct.store(100); status->ready.store(true); }
        return true;
    }
    return false;
}
} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path model_path = "assets/model.onnx";
    if (!std::filesystem::exists(model_path)) build_starter_onnx_model(model_path);

    BoardConfig board_cfg;
    board_cfg.load();

    TrainerState trainer;
    trainer.load();

    std::vector<std::filesystem::path> songs;
    if (argc > 1 && std::filesystem::exists(argv[1])) songs.push_back(argv[1]);
    scan_folder("assets", songs);

    std::error_code ec;
    if (std::filesystem::exists("custom_songs", ec)) {
        for (const auto& folder : std::filesystem::directory_iterator("custom_songs", ec)) {
            if (folder.is_directory(ec)) scan_folder(folder.path(), songs);
        }
    }
    if (const char* home = std::getenv("HOME")) {
        scan_folder(std::filesystem::path(home) / "Musique", songs);
        scan_folder(std::filesystem::path(home) / "Music", songs);
    }
    if (std::filesystem::exists("/run/user/1000/gvfs", ec)) {
        for (const auto& dev : std::filesystem::directory_iterator("/run/user/1000/gvfs", ec)) {
            scan_folder(dev.path() / "Espace de stockage interne partagé/Download", songs);
        }
    }

    if (songs.empty()) {
        std::println(stderr, "Aucune musique trouvée dans assets/, custom_songs/, ~/Musique ou MTP !");
        return -1;
    }

    std::vector<std::string> titles;
    for (const auto& s : songs) titles.push_back(s.stem().string());

    Game game;
    if (!game.init(1024, 720, "R2D2Frets - Guitar Hero Arcade")) return -1;

    std::array<KeyBind, 5> keys = {{
        {GLFW_KEY_1, 0, -1, -1},
        {GLFW_KEY_2, 0, -1, -1},
        {GLFW_KEY_3, 0, -1, -1},
        {GLFW_KEY_4, 0, -1, -1},
        {GLFW_KEY_5, 0, -1, -1}
    }};
    load_keybinds(keys);

    size_t selected_idx = 0;
    StartMenu menu;

    PrepStatus prep_status;
    std::mutex chart_mtx;
    Chart preloaded_chart;
    std::atomic<bool> stop_bg{false};

    std::thread bg_worker([&]() {
        size_t last_seen = static_cast<size_t>(-1);
        while (!stop_bg.load()) {
            size_t target = selected_idx;
            if (target != last_seen && target < songs.size()) {
                last_seen = target;
                prep_status.ready.store(false);
                prep_status.progress_pct.store(5);
                prep_status.prepared_idx.store(target);

                Chart tmp;
                if (prepare_song_chart(songs[target], model_path, trainer, tmp, false, &prep_status)) {
                    if (selected_idx == target) {
                        std::lock_guard<std::mutex> lk(chart_mtx);
                        preloaded_chart = std::move(tmp);
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
        }
    });

    while (true) {
        MenuAction act = menu.run(game.window(), game.renderer(), keys, titles, selected_idx, board_cfg, prep_status);
        if (act == MenuAction::Quit) break;

        if (act == MenuAction::ReflexTest) {
            Chart test_chart;
            if (build_clair_de_la_lune_test("charts_cache/reflex_clair_de_lune.wav", test_chart)) {
                game.run(test_chart, keys, board_cfg, true);
            }
            continue;
        }

        if (act == MenuAction::TestSync) {
            for (size_t i = 0; i < songs.size() && !glfwWindowShouldClose(game.window()); ++i) {
                Chart c;
                LoadingInput li{.bindings = &keys};
                glfwSetWindowUserPointer(game.window(), &li);
                glfwSetKeyCallback(game.window(), loading_key_cb);

                auto fut = std::async(std::launch::async, [&]() {
                    return prepare_song_chart(songs[i], model_path, trainer, c, true);
                });

                while (fut.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready && !glfwWindowShouldClose(game.window())) {
                    glfwPollEvents();
                    int w = 1024, h = 720;
                    glfwGetFramebufferSize(game.window(), &w, &h);
                    game.renderer().render_loading(w, h, titles[i], li.held, board_cfg);
                    glfwSwapBuffers(game.window());
                }
                if (fut.get()) board_cfg.scroll_speed = trainer.learned_scroll_speed;
            }
            board_cfg.save();
            continue;
        }

        if (act == MenuAction::Play) {
            Chart raw_chart;
            if (prep_status.ready.load() && prep_status.prepared_idx.load() == selected_idx) {
                std::lock_guard<std::mutex> lk(chart_mtx);
                raw_chart = preloaded_chart;
            } else {
                LoadingInput li{.bindings = &keys};
                glfwSetWindowUserPointer(game.window(), &li);
                glfwSetKeyCallback(game.window(), loading_key_cb);

                auto fut = std::async(std::launch::async, [&]() {
                    return prepare_song_chart(songs[selected_idx], model_path, trainer, raw_chart, false);
                });

                while (fut.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready && !glfwWindowShouldClose(game.window())) {
                    glfwPollEvents();
                    int w = 1024, h = 720;
                    glfwGetFramebufferSize(game.window(), &w, &h);
                    game.renderer().render_loading(w, h, titles[selected_idx], li.held, board_cfg);
                    glfwSwapBuffers(game.window());
                }
                fut.get();
            }
            if (!raw_chart.notes.empty()) {
                board_cfg.scroll_speed = trainer.learned_scroll_speed;
                Chart playable = adapt_chart_to_skill(raw_chart, board_cfg.skill_tier);
                game.run(playable, keys, board_cfg, false);
            }
        }
    }
    stop_bg.store(true);
    if (bg_worker.joinable()) bg_worker.join();
    return 0;
}
