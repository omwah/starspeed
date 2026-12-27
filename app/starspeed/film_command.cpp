// Recordings made into videos and filmed (see the header).
#include "film_command.h"

#include "games/common/present/presentation.h"
#include "games/common/session.h"
#include "games/common/ui/screen.h"
#include "platform/child_process.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>
#include <thread>

#ifdef STARSPEED_HAVE_SDL
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "games/wide/screens/free_input.h"
#endif

namespace starspeed::launcher {

namespace fs = std::filesystem;
using core::errc;
using core::fail;
using games::screens::camera_between;
using games::screens::camera_path;
using games::screens::film_shot;
using games::screens::filmable;

namespace {

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

fs::path with_ending(const fs::path& path, const char* ending) {
    fs::path out = path;
    out += ending;
    return out;
}

/// The screen on display, where it can be filmed now.
filmable* film_top(games::session& session) {
    auto* const top = session.screens().top();
    auto* const film = top ? dynamic_cast<filmable*>(top->shown_screen()) : nullptr;
    return film && film->film_possible() ? film : nullptr;
}

/// The largest saved game copied.
constexpr std::uintmax_t most_save_bytes = 64u * 1024 * 1024;

/// The files directly in `from` (not its folders, which hold pictures and other things no game
/// reads), copied into `to`.
core::result<void> copy_saves(const fs::path& from, const fs::path& to) {
    std::error_code error;
    fs::create_directories(to, error);
    if (error)
        return fail(errc::io,
                    "The folder " + utf8(to) + " could not be made: " + error.message() + ".");
    if (!fs::is_directory(from, error))
        return {};
    for (fs::directory_iterator at(from, error), end; !error && at != end; at.increment(error)) {
        std::error_code one;
        if (!at->is_regular_file(one) || at->file_size(one) > most_save_bytes)
            continue;
        fs::copy_file(at->path(), to / at->path().filename(), fs::copy_options::overwrite_existing,
                      one);
        if (one)
            return fail(errc::io, "The saved game " + utf8(at->path()) +
                                      " could not be copied to " + utf8(to) + ": " + one.message() +
                                      ".");
    }
    if (error)
        return fail(errc::io,
                    "The folder " + utf8(from) + " could not be read: " + error.message() + ".");
    return {};
}

} // namespace

fs::path start_folder(const fs::path& recording) {
    return with_ending(recording, ".start");
}

fs::path camera_file(const fs::path& recording) {
    return with_ending(recording, ".camera");
}

core::result<void> keep_start(const fs::path& recording, const fs::path& save_dir,
                              const fs::path& settings_file) {
    const auto start = start_folder(recording);
    std::error_code error;
    // (Only what a start folder holds is taken away.)
    if (fs::exists(start, error)) {
        for (fs::directory_iterator at(start, error), end; !error && at != end; at.increment(error))
            if (const auto name = at->path().filename(); name != "save" && name != "settings.toml")
                return fail(errc::invalid,
                            "The folder " + utf8(start) + " holds " + utf8(name) +
                                ", which no recording put there. Record under another name, or "
                                "move that folder away.");
        fs::remove_all(start / "save", error);
        fs::remove(start / "settings.toml", error);
    }
    if (auto copied = copy_saves(save_dir, start / "save"); !copied)
        return copied;
    if (fs::is_regular_file(settings_file, error)) {
        fs::copy_file(settings_file, start / "settings.toml", fs::copy_options::overwrite_existing,
                      error);
        if (error)
            return fail(errc::io, "The settings " + utf8(settings_file) +
                                      " could not be copied: " + error.message() + ".");
    }
    return {};
}

start_copy::~start_copy() {
    std::error_code ignored;
    if (!made_.empty())
        fs::remove_all(made_, ignored);
}

core::result<fs::path> start_copy::make(const fs::path& start) {
    std::error_code error;
    const auto base = fs::temp_directory_path(error);
    if (error)
        return fail(errc::io, "No folder for working files was found: " + error.message() + ".");
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    made_ = base / ("starspeed-replay-" + std::to_string(platform::process_id()) + "-" +
                    std::to_string(stamp));
    if (auto copied = copy_saves(start / "save", made_); !copied)
        return core::result<fs::path>(fail(errc::io, copied.error().message));
    return made_;
}

core::result<camera_path> read_camera(const fs::path& file) {
    std::error_code error;
    const auto bytes = fs::file_size(file, error);
    if (!error && bytes > camera_path::most_bytes)
        return fail(errc::invalid, utf8(file) + " is larger than a camera file can be (16 MB).");
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return fail(errc::io, "The camera file " + utf8(file) + " cannot be read.");
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return camera_path::parse(text, utf8(file));
}

bool has_checks(const input::recording& recording) {
    return std::ranges::any_of(
        recording.steps, [](const auto& s) { return s.type == input::recorded_step::kind::check; });
}

std::string parted_words(const games::headless_run& run, const input::recording& recording,
                         int tick_rate, const std::string& then) {
    const auto when = [tick_rate](std::uint64_t tick) {
        const auto seconds = tick / static_cast<std::uint64_t>(std::max(1, tick_rate));
        const auto s = seconds % 60;
        return "tick " + std::to_string(tick) + " (" + std::to_string(seconds / 60) + ":" +
               (s < 10 ? "0" : "") + std::to_string(s) + ")";
    };
    const std::string how = run.diverged_at()
                                ? "at " + when(*run.diverged_at()) +
                                      " the game is not as it was when the recording was made"
                                : "the game ended at " + when(run.ticks()) +
                                      ", before the recording's end at " + when(recording.end);
    return "This recording no longer matches the game: " + how + ", " + then +
           ". The game, its mods, its settings or its saved games have changed since; record the "
           "run again with --record.";
}

bool replay_story::tick() {
    if (run_.ticks() >= recording_.end)
        return false;
    if (run_.play_to(recording_, run_.ticks() + 1))
        return true;
    // (A game that was quit at the recording's end has been played to its end.)
    if (run_.diverged_at() || run_.ticks() < recording_.end)
        failure_ = parted_words(run_, recording_, tick_rate_, "so no video was made");
    return false;
}

void replay_story::before_picture(long long ran) {
    const auto tick = static_cast<std::uint64_t>(std::max(0LL, ran));
    const auto now = camera_.at(tick);
    auto* const top = now ? film_top(session_) : nullptr;
    if (!top)
        return;
    auto before = tick > 0 && !camera_.jumps_at(tick) ? camera_.at(tick - 1) : std::nullopt;
    top->film_show(film_shot{before.value_or(*now), *now});
    shown_through_ = top;
}

void replay_story::after_picture() {
    if (auto* const shown = std::exchange(shown_through_, nullptr))
        shown->film_show(std::nullopt);
}

#ifdef STARSPEED_HAVE_SDL

namespace {

/// Writes the take, keeping the one before beside it.
int keep_take(const fs::path& file, const games::screens::camera_take& take) {
    if (!take.used()) {
        std::printf("The free camera was not used, so no camera file was written.\n");
        return 0;
    }
    const auto path = take.path();
    const auto part = with_ending(file, ".part"), old = with_ending(file, ".old");
    std::error_code error;
    {
        std::ofstream out(part, std::ios::binary);
        out << path.text();
        out.close();
        if (out.fail()) {
            std::fprintf(stderr,
                         "The camera file %s could not be written. Check that its folder can be "
                         "written to and has room.\n",
                         utf8(file).c_str());
            return 1;
        }
    }
    const bool had = fs::exists(file, error);
    if (had)
        fs::rename(file, old, error);
    if (!error)
        fs::rename(part, file, error);
    if (error) {
        std::fprintf(stderr, "The camera file %s could not be written: %s. The take is in %s.\n",
                     utf8(file).c_str(), error.message().c_str(), utf8(part).c_str());
        return 1;
    }
    std::printf("wrote %s (%zu keys)\n", utf8(file).c_str(), path.keys.size());
    if (had)
        std::printf("the take before is now %s\n", utf8(old).c_str());
    return 0;
}

} // namespace

int film_recording(const film_stage& stage, const platform::platform_config& window) {
    auto made = platform::sdl_platform::create(window);
    if (!made) {
        std::fprintf(stderr, "%s\n", made.error().message.c_str());
        return 1;
    }
    auto& plat = **made;
    auto gpu = plat.gpu();
    stage.drawing.use_gpu(gpu);
    bool executor = plat.executor_active();
    stage.session.describe_frames(executor);
    plat.set_audio_source(&stage.mixed);
    // (The window goes before what draws on it: the GPU is let go first.)
    struct let_go {
        const film_stage& stage;
        ~let_go() {
            stage.session.describe_frames(false);
            stage.drawing.use_gpu(nullptr);
        }
    };

    input::input_state keys(stage.session.bindings());
    games::screens::free_camera camera;
    games::screens::camera_take take;
    bool on = false;      ///< the free camera is wanted
    bool started = false; ///< and has been put somewhere
    bool paused = false;
    std::optional<games::screens::free_camera::pose> before, now; ///< at the last two ticks
    int step_held = 0;
    bool done = false, failed = false;

    using clock = std::chrono::steady_clock;
    const auto period = std::chrono::nanoseconds(1'000'000'000 / std::max(1, stage.tick_rate));
    auto last = clock::now();
    std::chrono::nanoseconds behind{0};
    const double rate = std::max(1, stage.tick_rate);
    std::printf("filming: F2 the free camera, P pause, . one tick on, Escape done\n");
    std::fflush(stdout);
    std::vector<input::input_event> events;
    int status = 0;
    {
        const let_go at_end{stage};
        while (!done && !failed) {
            events.clear();
            if (!plat.poll(events))
                break;
            {
                const auto space = stage.session.screens().layout();
                keys.set_space({space.width, space.height, stage.drawing.pixels_per_unit(space)});
            }
            for (const auto& e : events)
                keys.handle(e);
            const auto at = clock::now();
            behind += std::min<std::chrono::nanoseconds>(at - last, std::chrono::milliseconds(250));
            last = at;
            bool advancing = false;
            while (behind >= period && !done && !failed) {
                behind -= period;
                if (keys.pressed("camera.leave")) {
                    done = true;
                    break;
                }
                if (keys.pressed("flight.cinematic_next")) {
                    on = !on;
                    started = false;
                }
                if (keys.pressed("camera.save"))
                    paused = !paused;
                const bool pressed = keys.pressed("camera.step");
                step_held = keys.down("camera.step") ? step_held + 1 : 0;
                const bool step = paused && (pressed || (step_held > 24 && step_held % 4 == 0));
                advancing = !paused || step;
                if (advancing) {
                    before = now;
                    if (stage.run.ticks() >= stage.recording.end) {
                        done = true;
                        break;
                    }
                    if (!stage.run.play_to(stage.recording, stage.run.ticks() + 1)) {
                        if (stage.run.diverged_at() || stage.run.ticks() < stage.recording.end) {
                            std::fprintf(stderr, "%s\n",
                                         parted_words(stage.run, stage.recording, stage.tick_rate,
                                                      "so no camera file was written")
                                             .c_str());
                            failed = true;
                        }
                        done = true;
                        break;
                    }
                    stage.sound.tick();
                }
                auto* const top = film_top(stage.session);
                const bool turned_on = on && !started && top;
                if (turned_on) {
                    top->film_start(camera);
                    started = true;
                }
                if (on && started && top)
                    top->film_step(camera, games::screens::read_free_camera(
                                               keys, camera.fov(), stage.tick_rate,
                                               stage.mouse_speed, stage.airplane));
                std::optional<games::screens::free_camera::pose> pose;
                if (on && started)
                    pose = camera.now();
                // (Moved while the replay stands: it is there from this tick on, at once.)
                const bool jumped = turned_on || (!advancing && pose != now);
                if (jumped)
                    before = pose;
                now = pose;
                take.note(stage.run.ticks(), pose, jumped);
                keys.end_tick();
            }
            if (done || failed || stage.session.screens().empty())
                break;
            plat.set_mouse_captured(on);
            plat.set_volume(paused ? 0.0 : stage.volume);

            auto* const top = film_top(stage.session);
            if (top && now)
                top->film_show(film_shot{before.value_or(*now), *now});
            const auto part = paused ? std::int32_t{65536}
                                     : static_cast<std::int32_t>(std::clamp<long long>(
                                           behind.count() * 65536 / period.count(), 0, 65536));
            const auto two = [](double v) {
                char text[32];
                std::snprintf(text, sizeof text, "%.1f", v);
                return std::string(text);
            };
            std::string where = "FILMING " + two(static_cast<double>(stage.run.ticks()) / rate) +
                                " of " + two(static_cast<double>(stage.recording.end) / rate) +
                                " s" + (paused ? "  PAUSED" : "");
            std::string seen = !on    ? "the game's view"
                               : !top ? "this screen is shown as played"
                                      : "free camera";
            plat.set_overlay(
                {std::move(where), std::move(seen), "F2 camera  P pause  . step", "Esc done"});
            const auto shown = executor ? plat.present_frame(stage.session.draw_frame(part))
                                        : plat.present(stage.session.draw(part));
            if (top)
                top->film_show(std::nullopt);
            if (!shown) {
                std::fprintf(stderr, "%s\n", shown.error().message.c_str());
                status = 1;
                break;
            }
            if (executor && !plat.executor_active()) {
                executor = false;
                stage.session.describe_frames(false);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        plat.set_audio_source(nullptr);
    }
    if (failed)
        return 1;
    const int kept = keep_take(stage.camera, take);
    return status ? status : kept;
}

#endif

} // namespace starspeed::launcher
