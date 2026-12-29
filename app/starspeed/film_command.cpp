// Recordings made into videos and filmed (see the header).
#include "film_command.h"

#include "core/script_watch.h"
#include "core/words.h"
#include "games/common/present/presentation.h"
#include "games/common/session.h"
#include "games/common/ui/screen.h"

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

} // namespace

std::string camera_folder_words(const fs::path& file) {
    return core::tr("film_command.folder_not_camera_file_name", {utf8(file)});
}

core::result<camera_path> read_camera(const fs::path& file) {
    std::error_code error;
    if (fs::is_directory(file, error))
        return fail(errc::invalid, camera_folder_words(file));
    const auto bytes = fs::file_size(file, error);
    if (!error && bytes > camera_path::most_bytes)
        return fail(errc::invalid,
                    core::tr("film_command.larger_than_camera_file_can", {utf8(file)}));
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return fail(errc::io, core::tr("film_command.camera_file_cannot_read", {utf8(file)}));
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
    const std::string how =
        run.diverged_at()
            ? core::tr("film_command.game_not_when_recording_made", {when(*run.diverged_at())})
            : core::tr("film_command.game_ended_before_recordings_end",
                       {when(run.ticks()), when(recording.end)});
    return core::tr("film_command.recording_no_longer_matches_game", {how, then});
}

bool replay_story::tick() {
    if (run_.ticks() >= recording_.end)
        return false;
    if (run_.play_to(recording_, run_.ticks() + 1))
        return true;
    // (A game that was quit at the recording's end has been played to its end.)
    if (run_.diverged_at() || run_.ticks() < recording_.end)
        failure_ =
            parted_words(run_, recording_, tick_rate_, core::tr("film_command.no_video_made"));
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
        std::fputs(core::tr("film_command.free_camera_not_used_no").c_str(), stdout);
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
            std::fputs(core::tr("film_command.camera_file_could_not_written", {utf8(file)}).c_str(),
                       stderr);
            return 1;
        }
    }
    const bool had = fs::exists(file, error);
    if (had)
        fs::rename(file, old, error);
    if (!error)
        fs::rename(part, file, error);
    if (error) {
        std::fputs(core::tr("film_command.camera_file_could_not_written_take",
                            {utf8(file), error.message(), utf8(part)})
                       .c_str(),
                   stderr);
        return 1;
    }
    std::printf("wrote %s (%zu keys)\n", utf8(file).c_str(), path.keys.size());
    if (had)
        std::fputs(core::tr("film_command.take_before_now", {utf8(old)}).c_str(), stdout);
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
    std::fputs(core::tr("film_command.filming_f2_free_camera_p").c_str(), stdout);
    std::fflush(stdout);
    std::vector<input::input_event> events;
    int status = 0;
    {
        const let_go at_end{stage};
        const core::script_stop stop([&plat](std::chrono::nanoseconds ran) {
            return plat.quit_asked(ran >= platform::sdl_platform::keys_quit_after);
        });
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
                    const bool played = stage.run.play_to(stage.recording, stage.run.ticks() + 1);
                    // (The window was closed while a script ran.)
                    if (core::script_stop::stopped()) {
                        done = true;
                        break;
                    }
                    if (!played) {
                        if (stage.run.diverged_at() || stage.run.ticks() < stage.recording.end) {
                            std::fprintf(
                                stderr, "%s\n",
                                parted_words(stage.run, stage.recording, stage.tick_rate,
                                             core::tr("film_command.no_camera_file_written"))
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
            std::string where = core::tr("film_command.filming_s",
                                         {two(static_cast<double>(stage.run.ticks()) / rate),
                                          two(static_cast<double>(stage.recording.end) / rate),
                                          (paused ? core::tr("film_command.paused") : "")});
            std::string seen = !on    ? core::tr("film_command.games_view")
                               : !top ? core::tr("film_command.screen_shown_played")
                                      : core::tr("film_command.free_camera");
            plat.set_overlay({std::move(where), std::move(seen),
                              core::tr("film_command.f2_camera_p_pause_step"),
                              core::tr("film_command.esc_done")});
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
