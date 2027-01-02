// starspeed: the launcher. Detects the player's copy of the game, loads its pack, and runs it.
//
//   starspeed --data <game-dir> [--save-dir <dir>] [--mods <dir>] [--scale N] [--settings <file>]
//   starspeed --data <game-dir> --keys key:return,key:down --shot out.png     (no window)
//   starspeed --data <game-dir> --record run.txt        (play, and write the input down)
//   starspeed --data <game-dir> --replay run.txt [--hashes out.txt] [--shot out.png]   (no window)
//
// The headless form feeds the listed keys to the game, one per tick, and writes the final
// screen as a PNG: useful for documentation and for checking a build on a machine with no display.
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "audio/mt32_music.h"
#include "audio/mt32_roms.h"
#include "audio/mt32_synth.h"
#include "audio/sound_switch.h"
#include "benchmark_command.h"
#include "content/content.h"
#include "core/fnv.h"
#include "core/frame_stages.h"
#include "core/program_folder.h"
#include "core/script_watch.h"
#include "core/sim_clock.h"
#include "core/words.h"
#include "dos16/audio/opl_synth.h"
#include "dos16/sim/frame_cadence.h"
#include "ext/mod_discovery.h"
#include "film_command.h"
#include "formats/modern/png.h"
#include "games/builtin_modules.h"
#include "games/common/audio/cue_names.h"
#include "games/common/campaign/campaign.h"
#include "games/common/controls/catalog.h"
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/sound_setup.h"
#include "games/common/host/game_host.h"
#include "games/common/host/run_policy.h"
#include "games/common/module/front_end_requests.h"
#include "games/common/old_names.h"
#include "games/common/preferences.h"
#include "games/common/present/graphics_report.h"
#include "games/common/present/presentation.h"
#include "games/common/replay.h"
#include "games/common/screens/controls_test.h"
#include "games/common/screens/form_view.h"
#include "games/common/screens/mod_page.h"
#include "games/common/session.h"
#include "games/common/ui/screen.h"
#include "games/wide/module/screen_walk.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "games/wide/supply/pack_colours.h"
#include "games/wide/supply/pack_palette.h"
#include "input/recording.h"
#include "settings/settings.h"
#include "settings/settings_file.h"
#include "sim/display_clock.h"
#include "sim/frame_pacing.h"
#include "sim/refresh_grid.h"
#include "sim/simulation.h"
#include "vfs/vfs.h"
#include "video_command.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#ifdef STARSPEED_HAVE_SDL
#include "platform/child_process.h"
#include "platform/sdl_platform.h"
#endif

using namespace starspeed;
namespace fs = std::filesystem;

namespace {

#ifdef STARSPEED_HAVE_SDL
/// The window's scaling for a scaling in use (`games::present::scaling_in_use`).
platform::picture_scaling picture_scaling_of(settings::scaling_choice in_use) {
    switch (in_use) {
    case settings::scaling_choice::sharp:
        return platform::picture_scaling::sharp;
    case settings::scaling_choice::linear:
        return platform::picture_scaling::linear;
    case settings::scaling_choice::nearest:
    case settings::scaling_choice::automatic:
        break;
    }
    return platform::picture_scaling::nearest;
}
#endif

struct options {
    fs::path data;
    fs::path save_dir;
    fs::path mods_dir; // --mods DIR: data mods layered over the game's files (default: ./mods if it
                       // exists)
    fs::path settings_file;
    fs::path shot;
    std::vector<std::string> keys;
    int scale = 0;                          // 0: from settings
    std::string flight_controls;            // --flight-controls NAME: empty, from settings
    int fight_species = 0, fight_level = 2; // --fight SPECIES[:LEVEL]: start in a practice fight
    fs::path import_sav;           // --import-sav FILE: start from a saved game of the original
    bool ending = false;           // --ending: show the end of the game
    bool ui_test = false;          // --ui-test: the page that shows the controls
    std::optional<bool> new_menus; // --menus new|old: a pack game's Settings and Pause pages
    bool walk = false; // --walk: make every screen the game can be asked for, say which cannot be
    std::optional<long long> walk_ticks; // --walk-ticks N: the most ticks of a 3D scene's or a
                                         // room's playing in the walk
    fs::path walk_shots;                 // --walk-shots DIR: a picture of each screen made
    bool approach = false;               // --approach: nobody has fired yet
    bool intro = true;                   // the logos before the title (--no-intro: without)
    bool intro_asked = false;            // --intro: also in a headless run
    bool no_sound = false;               // --no-sound: no sound device is opened
    // --renderer=auto|gpu|software (--software: software): the graphics path, over the
    // environment's and the settings' (see games::present::choose_renderer)
    std::optional<settings::renderer_choice> renderer;
    // --gpu-executor: the GPU makes the pictures and shows them (also STARSPEED_GPU_EXECUTOR=1),
    // which a pack game does anyway and the original games only when asked
    bool gpu_executor = false;
    // --no-gpu-executor, which is no longer taken: given, it is said and ignored
    bool no_gpu_executor = false;
    fs::path record;         // --record FILE: write the input of the run down
    fs::path replay;         // --replay FILE: play a recording, with no window
    bool film = false;       // --film: with --replay, in a window, to fly the free camera
    fs::path camera;         // --camera FILE: the camera file, over the one beside it
    bool no_camera = false;  // --no-camera: a video of the recording as it was played
    bool unchecked = false;  // --unchecked: a video of a recording with no checks
    fs::path hashes;         // --hashes FILE: with --replay, where the marks' hashes go
    fs::path picture_hashes; // --picture-hashes FILE: with --replay, the hash of the picture at
                             // each mark
    int mark_every = 0;      // --mark-every N: with --record, a mark every N ticks
    std::optional<std::uint32_t> seed; // --seed N: the random stream's start
    // --script-limit N: the most instructions a call into a script may run, in a run with no window
    // (also STARSPEED_SCRIPT_LIMIT; 0: no limit)
    std::optional<std::uint64_t> script_limit;
    fs::path allow_files;              // --allow-files FILE: the files the run may read
    fs::path trace_files;              // --trace-files FILE: where the files asked for are written
    std::optional<bool> vsync; // --vsync on|low-latency: over the settings (also STARSPEED_VSYNC)
    // --interpolation on|off: pictures drawn between the ticks, over the settings (also
    // STARSPEED_INTERPOLATION)
    std::optional<bool> interpolation;
    // --antialias off|4|8: the edges of a pack's 3D scenes smoothed, over the settings (also
    // STARSPEED_ANTIALIAS)
    std::optional<int> antialias;
    // --lights auto|off|medium|high: the lighting and particles, over the settings
    std::optional<settings::lights_choice> lights;
    // --surface-detail auto|on|off: the patterns and markings on models, over the settings
    std::optional<settings::detail_choice> surface_detail;
    // --glass auto|on|off: the see-through glass of the models, over the settings
    std::optional<settings::detail_choice> glass;
    std::string scene3d;      // --scene3d NAME: play the 3D scene a script registered as NAME
    std::string scene3d_args; // --args JSON: what the scene's script is given
    std::optional<long long> scene3d_ticks; // --ticks N: stop a headless scene after N ticks
    std::optional<long long> shot_tick;     // --shot-tick N: the picture after the scene's tick N
    fs::path video;                         // --video FILE: a video (or a .png) of the 3D scene
    std::string video_size = "1080p";       // --video-size
    int video_fps = 60;                     // --video-fps
    long long video_owner = 0;              // --video-owner PID
    bool log = false;                       // --log: a line for each call of a scene's script
    // --answers N,N,...: a scene's choices answered at once, in order (the default after them),
    // and each key it waits for pressed at once
    std::optional<std::vector<int>> scene3d_answers;
    std::string room;                        // --room NAME: enter the room a script registered
    std::string room_entry;                  // --entry NAME: by this entry of its set file
    fs::path script;                         // --script FILE: run a script of the pack's rules
    std::string encounter;                   // --encounter NAME: try the pack's encounter
    std::string station;                     // --station SYSTEM[.PORT]: try a station's approach
    std::string talk;                        // --talk NAME: try the conversation
    std::vector<std::pair<int, int>> clicks; // --clicks "x,y;...": clicks in the room's units
    // --benchmark and its own options (benchmark_command.h)
    launcher::benchmark_options benchmark;
    std::optional<std::pair<fs::path, fs::path>> compare; // --benchmark-compare A B
};

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    for (std::string item; std::getline(ss, item, sep);) {
        if (!item.empty())
            out.push_back(item);
    }
    return out;
}

/// Where the program keeps its saved games and its `mt32-roms` folder (shared with the tools).
fs::path default_save_dir() {
    return settings::default_data_dir();
}

int usage() {
    std::fputs(core::tr("main.usage_starspeed_data_game_dir").c_str(), stderr);
    return 2;
}

/// The player's sound devices.
struct sound_devices {
    games::hooks::host_view& host;
    games::hooks::sound_setup& setup; ///< the game's own
    std::chrono::nanoseconds tick_period;
    fs::path game_dir;
    const audio::cue_map& cues; ///< a game with no original driver is offered the MT-32 for these

    /// The folders searched for the MT-32's ROMs: the one the settings name, the program's own data
    /// folder's `mt32-roms`, and the game's.
    std::vector<fs::path> rom_folders(const std::string& named) const {
        return audio::mt32_search_folders(named, default_save_dir(), game_dir);
    }

    bool game_has_mt32() const { return setup.has_mt32_driver(host) || cues.has_mt32_music(); }

    /// Why there can be no MT-32 sound, in a few words; empty when there can.
    std::string mt32_missing(const std::string& named) const {
        if (!audio::mt32_available())
            return core::tr("main.mt_32_not_built");
        if (!game_has_mt32())
            return core::tr("main.no_mt_32_driver");
        if (!audio::find_mt32_roms(rom_folders(named)))
            return core::tr("main.no_mt_32_roms");
        return {};
    }

    audio::sound_device adlib(std::string& error) const {
        auto synth = std::make_shared<audio::opl_synth>();
        auto driver = setup.adlib(host, *synth, tick_period, error);
        if (!driver)
            return {};
        return {std::move(synth), std::move(driver)};
    }

    audio::sound_device mt32(const std::string& named, int sample_rate, std::string& error) const {
        const auto roms = audio::find_mt32_roms(rom_folders(named));
        if (!roms) {
            error = audio::mt32_available() ? core::tr("main.no_complete_set_mt_32")
                                            : core::tr("main.build_has_no_mt_32");
            return {};
        }
        std::shared_ptr<audio::mt32_synth> synth =
            audio::mt32_synth::create(*roms, sample_rate, error);
        if (!synth)
            return {};
        std::unique_ptr<audio::sound_driver> driver;
        std::shared_ptr<audio::audio_source> heard = synth;
        if (setup.has_mt32_driver(host)) {
            driver = setup.mt32(host, *synth, tick_period, error);
        } else {
            // (A game with no driver of the original's: its cues' `mt32` sources play on it, in
            // the time of the audio that is rendered.)
            auto source = std::make_shared<audio::mt32_music_source>(synth);
            driver = std::make_unique<audio::mt32_music_driver>(source);
            heard = std::move(source);
        }
        if (!driver)
            return {};
        std::fputs(core::tr("main.mt_32_sound_from",
                            {roms->name, roms->control.front().parent_path().string()})
                       .c_str(),
                   stderr);
        return {std::move(heard), std::move(driver)};
    }

    /// Puts the device the settings ask for into `out`; AdLib stands in for an MT-32 that cannot be
    /// had, and the answer is then false. A game with no MT-32 sound of its own plays as it is, and
    /// nothing is said of it: the player's choice holds for all games. A game whose cues are files
    /// needs neither to be heard: nothing is said to be missing then but an MT-32 sound it has.
    bool choose(const settings::settings& s, int sample_rate, audio::sound_switch& out) const {
        std::string error;
        if (s.audio.device == "mt32" && game_has_mt32()) {
            if (auto device = mt32(s.audio.mt32_roms, sample_rate, error); device.driver) {
                out.use(std::move(device));
                return true;
            }
            std::string missing = std::exchange(error, {});
            auto instead = adlib(error);
            std::fputs(core::tr(!instead.driver && cues.has_files()
                                    ? "main.warning_no_mt_32_sound_files"
                                    : "main.warning_no_mt_32_sound",
                                {missing})
                           .c_str(),
                       stderr);
        }
        auto device = adlib(error);
        if (!device.driver && !cues.has_files())
            std::fputs(core::tr("main.warning_no_sound", {error}).c_str(), stderr);
        out.use(std::move(device));
        return s.audio.device != "mt32";
    }
};

/// The argument `index`, given as `v`, in UTF-8. (On Windows, letters outside the code page are in
/// the wide command line alone.)
std::string argument_text(int index, const char* v) {
#ifdef STARSPEED_HAVE_SDL
    return platform::argument_utf8(index, v);
#else
    static_cast<void>(index);
    return v;
#endif
}

bool parse_args(int argc, char** argv, options& o) {
    // (A comparison takes its two files and nothing else.)
    if (argc > 1 && std::string_view(argv[1]) == "--benchmark-compare") {
        if (argc != 4)
            return false;
        o.compare = {launcher::benchmark_argument_path(2, argv[2]),
                     launcher::benchmark_argument_path(3, argv[3])};
        return true;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        // (An empty name is no name: the ordinary game is not started in its place.)
        if ((a == "--talk" || a == "--encounter" || a == "--station") && i + 1 < argc &&
            *argv[i + 1] == '\0') {
            std::fputs(core::tr("main.starspeed_given_empty_name_give",
                                {a,
                                 a == "--talk"      ? "a conversation"
                                 : a == "--station" ? "a station"
                                                    : "an encounter",
                                 a == "--talk"      ? "--talk wickers"
                                 : a == "--station" ? "--station haven"
                                                    : "--encounter ambush"})
                           .c_str(),
                       stderr);
            return false;
        }
        if (a == "--data" && (v = value()))
            o.data = v;
        else if (a == "--save-dir" && (v = value()))
            o.save_dir = v;
        else if (a == "--language" && (v = value())) {
            // (Taken before anything else: take_words.)
        } else if (a == "--mods" && (v = value()))
            o.mods_dir = v;
        else if (a == "--settings" && (v = value()))
            o.settings_file = v;
        else if (a == "--shot" && (v = value()))
            o.shot = v;
        else if (a == "--keys" && (v = value()))
            o.keys = split(v, ',');
        else if (a == "--fight" && (v = value())) {
            o.fight_species = std::atoi(v);
            if (const char* colon = std::strchr(v, ':'))
                o.fight_level = std::atoi(colon + 1);
        } else if (a == "--import-sav" && (v = value()))
            o.import_sav = v;
        else if (a == "--ui-test")
            o.ui_test = true;
        else if (a == "--menus" && (v = value())) {
            const std::string_view word = v;
            if (word != "new" && word != "old") {
                std::fputs(core::tr("main.menus_takes_new_old_menus").c_str(), stderr);
                return false;
            }
            o.new_menus = word == "new";
        } else if (a == "--ending")
            o.ending = true;
        else if (a == "--walk")
            o.walk = true;
        else if (a == "--approach")
            o.approach = true;
        else if (a == "--no-intro")
            o.intro = false;
        else if (a == "--intro")
            o.intro_asked = true;
        else if (a == "--software")
            o.renderer = settings::renderer_choice::software;
        else if (a.starts_with("--renderer=") || (a == "--renderer" && (v = value()))) {
            o.renderer = settings::renderer_of(a == "--renderer" ? std::string_view(v)
                                                                 : std::string_view(a).substr(11));
            if (!o.renderer)
                return false;
        } else if (a == "--gpu-executor")
            o.gpu_executor = true;
        else if (a == "--no-gpu-executor")
            o.no_gpu_executor = true;
        else if (a == "--no-sound")
            o.no_sound = true;
        else if (a == "--record" && (v = value()))
            o.record = v;
        else if (a == "--replay" && (v = value()))
            o.replay = v;
        else if (a == "--film")
            o.film = true;
        else if (a == "--camera" && (v = value()))
            o.camera = v;
        else if (a == "--no-camera")
            o.no_camera = true;
        else if (a == "--unchecked")
            o.unchecked = true;
        else if (a == "--hashes" && (v = value()))
            o.hashes = v;
        else if (a == "--picture-hashes" && (v = value()))
            o.picture_hashes = v;
        else if (a == "--mark-every" && (v = value())) {
            // Digits only, and no more than a recording's last tick.
            const std::string_view digits(v);
            if (digits.empty() || digits.size() > 9 ||
                !std::ranges::all_of(digits, [](char c) { return c >= '0' && c <= '9'; }))
                return false;
            const long long n = std::atoll(v);
            if (n < 1 || n > static_cast<long long>(input::max_recording_tick))
                return false;
            o.mark_every = static_cast<int>(n);
        } else if (a == "--seed" && (v = value())) {
            char* end = nullptr;
            const long long n = std::strtoll(v, &end, 10);
            if (*v == '\0' || *end != '\0' || n < 0 || n > 0xffffffffll)
                return false;
            o.seed = static_cast<std::uint32_t>(n);
        } else if (a == "--script-limit" && (v = value())) {
            o.script_limit = core::script_limit_of(v);
            if (!o.script_limit) {
                std::fputs(core::tr("run.script_limit", {v}).c_str(), stderr);
                return false;
            }
        } else if (a == "--allow-files" && (v = value()))
            o.allow_files = v;
        else if (a == "--trace-files" && (v = value()))
            o.trace_files = v;
        else if (a == "--flight-controls" && (v = value()))
            o.flight_controls = v;
        else if (a == "--scale" && (v = value()))
            o.scale = std::atoi(v);
        else if (a == "--vsync" && (v = value())) {
            o.vsync = games::present::vsync_choice(v);
            if (!o.vsync)
                return false;
        } else if (a == "--interpolation" && (v = value())) {
            o.interpolation = games::present::interpolation_choice(v);
            if (!o.interpolation)
                return false;
        } else if (a == "--lights" && (v = value())) {
            o.lights = settings::lights_of(v);
            if (!o.lights) {
                std::fputs(core::tr("main.starspeed_lights_not_accepted_give", {v}).c_str(),
                           stderr);
                return false;
            }
        } else if (a == "--surface-detail" && (v = value())) {
            o.surface_detail = settings::surface_detail_of(v);
            if (!o.surface_detail) {
                std::fputs(core::tr("main.starspeed_surface_detail_not_accepted", {v}).c_str(),
                           stderr);
                return false;
            }
        } else if (a == "--glass" && (v = value())) {
            o.glass = settings::surface_detail_of(v);
            if (!o.glass) {
                std::fputs(core::tr("main.starspeed_glass_not_accepted_give", {v}).c_str(), stderr);
                return false;
            }
        } else if (a == "--antialias" && (v = value())) {
            o.antialias = games::present::antialias_choice(v);
            if (!o.antialias)
                return false;
        } else if (a == "--scene3d" && (v = value()))
            o.scene3d = v;
        else if (a == "--room" && (v = value()))
            o.room = v;
        else if (a == "--script" && (v = value()))
            o.script = v;
        else if (a == "--encounter" && (v = value()))
            o.encounter = v;
        else if (a == "--station" && (v = value()))
            o.station = v;
        else if (a == "--talk" && (v = value()))
            o.talk = argument_text(i, v);
        else if (a == "--entry" && (v = value()))
            o.room_entry = v;
        else if (a == "--clicks" && (v = value())) {
            // (Places of the room, "x,y", with ';' between; at most 4096.)
            for (const auto& one : split(v, ';')) {
                const auto comma = one.find(',');
                if (comma == std::string::npos || o.clicks.size() >= 4096)
                    return false;
                char* end = nullptr;
                const long x = std::strtol(one.c_str(), &end, 10);
                if (end != one.c_str() + comma)
                    return false;
                const char* const ys = one.c_str() + comma + 1;
                const long y = std::strtol(ys, &end, 10);
                if (end == ys || *end != '\0' || x < -65536 || x > 65536 || y < -65536 || y > 65536)
                    return false;
                o.clicks.emplace_back(static_cast<int>(x), static_cast<int>(y));
            }
            if (o.clicks.empty())
                return false;
        } else if (a == "--args" && (v = value()))
            o.scene3d_args = argument_text(i, v);
        else if (a == "--log")
            o.log = true;
        else if (a == "--answers" && (v = value())) {
            // (Whole numbers from 1, with commas between.)
            std::vector<int> answers;
            for (const char* at = v;;) {
                char* end = nullptr;
                const long n = std::strtol(at, &end, 10);
                if (end == at || n < 1 || n > 4096)
                    return false;
                answers.push_back(static_cast<int>(n));
                if (*end == '\0')
                    break;
                if (*end != ',')
                    return false;
                at = end + 1;
            }
            o.scene3d_answers = std::move(answers);
        } else if (a == "--walk-ticks" && (v = value())) {
            char* end = nullptr;
            const long long n = std::strtoll(v, &end, 10);
            if (*v == '\0' || *end != '\0' || n < 1 || n > 2147483647ll)
                return false;
            o.walk_ticks = n;
        } else if (a == "--walk-shots" && (v = value())) {
            o.walk_shots = v;
        } else if (a == "--video" && (v = value())) {
#ifdef STARSPEED_HAVE_SDL
            // (On Windows, a name outside the code page is in the wide command line alone.)
            const std::string name = platform::argument_utf8(i, v);
            o.video = fs::path(std::u8string(name.begin(), name.end()));
#else
            o.video = v;
#endif
        } else if (a == "--video-owner" && (v = value())) {
            o.video_owner = std::atoll(v);
        } else if (a == "--video-size" && (v = value())) {
            o.video_size = v;
        } else if (a == "--video-fps" && (v = value())) {
            o.video_fps = std::atoi(v);
        } else if ((a == "--ticks" || a == "--shot-tick") && (v = value())) {
            char* end = nullptr;
            const long long n = std::strtoll(v, &end, 10);
            if (*v == '\0' || *end != '\0' || n < 0 || n > 2147483647ll)
                return false;
            (a == "--ticks" ? o.scene3d_ticks : o.shot_tick) = n;
        } else if (a == "--benchmark")
            o.benchmark.run = true;
        else if (a == "--benchmark-quick")
            o.benchmark.quick = true;
        else if (a == "--benchmark-window")
            o.benchmark.window = true;
        else if (a == "--benchmark-set" && (v = value()))
            o.benchmark.set_dir = v;
        else if (a == "--benchmark-out" && (v = value()))
            o.benchmark.out = v;
        else if (a == "--benchmark-paths" && (v = value()))
            o.benchmark.paths = v;
        else if (a == "--benchmark-profiles" && (v = value()))
            o.benchmark.profiles = v;
        else if (a == "--benchmark-scenes" && (v = value()))
            o.benchmark.scenes = v;
        else if (a == "--benchmark-resolution" && (v = value()))
            o.benchmark.resolution = v;
        else if (a == "--benchmark-child" && (v = value()))
            o.benchmark.child = launcher::benchmark_argument_path(2, v);
        else
            return false;
    }
    // (A benchmark's process is given its job and nothing else; a benchmark takes its own options,
    // --data, --antialias and --interpolation, and no other: what else it does it decides.)
    if (!o.benchmark.child.empty())
        return argc == 3 && std::string_view(argv[1]) == "--benchmark-child";
    if (o.benchmark.run) {
        for (int i = 1; i < argc; ++i) {
            const std::string_view a(argv[i]);
            if (a == "--benchmark" || a == "--benchmark-quick" || a == "--benchmark-window")
                continue;
            if (a != "--data" && a != "--antialias" && a != "--interpolation" &&
                !a.starts_with("--benchmark-"))
                return false;
            ++i; // (its value)
        }
        o.benchmark.data = o.data;
        o.benchmark.antialias = o.antialias;
        o.benchmark.interpolation = o.interpolation;
        return true;
    }
    if (o.benchmark.any())
        return false;
    // (A 3D scene or a room tried alone has no other input than its window's; their own options
    // need one of them.)
    const bool alone = !o.scene3d.empty() || !o.room.empty();
    if (!o.scene3d.empty() && !o.room.empty())
        return false;
    if (alone && (o.walk || !o.replay.empty() || !o.keys.empty() || o.ending ||
                  !o.import_sav.empty() || o.fight_species != 0 || !o.record.empty()))
        return false;
    const bool replay_video = !o.replay.empty() && !o.video.empty();
    if (o.film && (o.replay.empty() || !o.video.empty() || !o.shot.empty() || !o.hashes.empty() ||
                   !o.picture_hashes.empty() || o.no_camera)) {
        std::fputs(core::tr("main.film_plays_recording_window_fly").c_str(), stderr);
        return false;
    }
    if (((!o.camera.empty() || o.no_camera) && !replay_video && !o.film) ||
        (o.unchecked && !replay_video) || (o.no_camera && !o.camera.empty())) {
        std::fputs(core::tr("main.camera_no_camera_unchecked_go").c_str(), stderr);
        return false;
    }
    // (How many of the pack's things are to be tried in a new game: one at the most.)
    const int tried =
        (o.encounter.empty() ? 0 : 1) + (o.talk.empty() ? 0 : 1) + (o.station.empty() ? 0 : 1);
    if (!alone &&
        ((!o.scene3d_args.empty() && o.talk.empty()) || (o.scene3d_ticks && !replay_video) ||
         (o.shot_tick && !tried && !replay_video) || o.log || o.scene3d_answers))
        return false;
    if (tried > 1)
        return false;
    if (tried && (alone || o.walk || !o.replay.empty() || !o.record.empty() || o.ending ||
                  !o.import_sav.empty() || o.fight_species != 0))
        return false;
    // (A script has no screen, no window and no input.)
    if (!o.script.empty() && (alone || tried || o.walk || !o.replay.empty() || !o.record.empty() ||
                              !o.keys.empty() || !o.shot.empty() || !o.video.empty() || o.ending ||
                              o.ui_test || !o.import_sav.empty() || o.fight_species != 0))
        return false;
    if (o.room.empty() && (!o.room_entry.empty() || !o.clicks.empty()))
        return false;
    if (!o.room.empty() && o.log)
        return false;
    if (o.shot_tick && o.shot.empty() && o.video.empty())
        return false;
    // (A video is of a 3D scene and makes its own picture file.)
    if (!o.video.empty() && !o.shot.empty())
        return false;
    // (Each way of running has its own options: a replay has no window and takes its input from
    // the file; a recording is made of a game played in a window.)
    if (!o.replay.empty() && (!o.record.empty() || !o.keys.empty()))
        return false;
    if (!o.record.empty() && (!o.shot.empty() || !o.keys.empty()))
        return false;
    if ((!o.hashes.empty() || !o.picture_hashes.empty()) && o.replay.empty())
        return false;
    if (o.mark_every > 0 && o.record.empty())
        return false;
    if ((o.walk_ticks || !o.walk_shots.empty()) && !o.walk)
        return false;
    // (A walk has no window and no input of its own, and asks for no screen but its own.)
    if (o.walk && (!o.replay.empty() || !o.record.empty() || !o.keys.empty() || !o.shot.empty() ||
                   o.ending || !o.import_sav.empty() || o.fight_species != 0))
        return false;
    return !o.data.empty();
}

/// The files a run is allowed to read, from a text file with one entry to a line (a file's path,
/// or a folder's with a slash at its end; blank lines and lines that start with # are left out).
std::optional<std::vector<std::string>> read_allowed_files(const fs::path& file) {
    std::ifstream in(file);
    if (!in)
        return std::nullopt;
    std::vector<std::string> out;
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();
        const auto first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#')
            continue;
        out.push_back(line.substr(first));
    }
    return out;
}

/// Prints what the scripts asked to have opened, which a run with no player does not open; `run` is
/// what the lines begin with.
void print_requests(const char* run, games::host::game_host& host) {
    for (const auto& asked : host.requests()->openings())
        std::printf("%s: request: %s %s (mod %s): reported, not followed\n", run,
                    games::hooks::request_kind_name(asked.what),
                    asked.what == games::hooks::script_request::kind::talk
                        ? std::to_string(asked.species).c_str()
                        : asked.name.c_str(),
                    asked.mod.c_str());
}

/// Runs the script `file` in the state of the game's own script, in a new game (thrown away), with
/// no screen: what a pack's rules do is tried without playing to where they are used.
int run_script(games::host::game_host& host, const vfs::vfs& files, const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::error_code error;
    if (!in || fs::is_directory(file, error)) {
        std::fputs(core::tr("main.cannot_read", {file.string()}).c_str(), stderr);
        return 1;
    }
    auto* const engine = host.campaign();
    if (!engine) {
        std::fputs(core::tr("main.script_copy_game_cannot_run", {host.why_no_campaign()}).c_str(),
                   stderr);
        return 1;
    }
    static_cast<void>(engine->start_new_game(games::common::walk_cluster_of(files)));
    host.requests()->drop_openings();
    if (const auto ran = host.run_script(text, file.string()); !ran) {
        std::fputs(core::tr("main.script_failed", {ran.error().message}).c_str(), stderr);
        return 1;
    }
    print_requests("script", host);
    std::printf("script %s: done\n", file.string().c_str());
    return 0;
}

/// Writes down the files a run asked for, one to a line: where each came from (`-` if nothing
/// has it, `refused` if the allowed list did not name it), a tab, and its path.
void write_file_trace(const fs::path& file, const std::vector<vfs::file_read>& trace) {
    std::ofstream out(file);
    for (const auto& r : trace)
        out << (r.denied           ? "refused"
                : r.origin.empty() ? "-"
                                   : r.origin.c_str())
            << '\t' << r.path << '\n';
    if (!out)
        std::fputs(core::tr("main.cannot_write", {file.string()}).c_str(), stderr);
}

/// Whether the run has asked for a file that its allowed list does not name (and says which, the
/// first time).
bool asked_for_refused_file(const vfs::vfs& files) {
    static bool told = false;
    if (files.refused().empty())
        return false;
    if (!told) {
        told = true;
        std::fputs(
            core::tr("main.refused_run_asked_which_allow", {files.refused().front()}).c_str(),
            stderr);
    }
    return true;
}

/// Whether a call of a recording's scripts was ended by this run's own limit (and says so, the
/// first time): from there on it is not the game that was recorded.
bool script_limit_told() {
    static bool told = false;
    if (!core::tool_script_limit_reached())
        return false;
    if (!std::exchange(told, true))
        std::fputs(core::tr("main.replay_script_limit").c_str(), stderr);
    return true;
}

/// Whether the picture `frame` is all one colour, and if it is, the words that say so.
std::string one_colour_in(const content::image& frame) {
    if (frame.width <= 0 || frame.height <= 0 || !frame.valid())
        return {};
    const auto step = static_cast<std::ptrdiff_t>(frame.bytes_per_pixel());
    const auto first = frame.pixels.begin();
    for (auto at = first + step; at + step <= frame.pixels.end(); at += step)
        if (!std::equal(first, first + step, at))
            return {};
    return core::tr(
        "main.picture_single_colour_over_whole",
        {std::to_string(frame.width), std::to_string(frame.height),
         (frame.format == content::pixel_format::rgba8
              ? core::tr("main.one_colour")
              : core::tr("main.palette_entry", {std::to_string(frame.pixels.front())}))});
}

/// The pictures of the screens a walk makes (`--walk-shots`): what is drawn of a screen is kept
/// until the walk has judged it, and then written under the name its line has.
class walk_pictures {
public:
    explicit walk_pictures(fs::path folder) : folder_(std::move(folder)) {}

    bool wanted() const { return !folder_.empty(); }
    /// Another screen is put up, or the same again (a 3D scene or a room is played many times: its
    /// picture is of the first playing that showed something).
    void begin() { taken_ = kept_.has_value(); }
    /// A picture of the screen that is up; a later one of the same playing takes its place.
    void keep(const content::image& picture) {
        if (wanted() && !taken_)
            kept_ = picture;
    }
    /// The screen the walk calls `label` has been judged: its picture is written if it was made.
    void judged(const std::string& label, bool made) {
        const auto picture = std::exchange(kept_, std::nullopt);
        if (!picture || !made)
            return;
        const auto file = folder_ / (file_name(label) + ".png");
        const auto png = formats::encode_png(*picture);
        std::ofstream out(file, std::ios::binary);
        if (!png || !out.write(reinterpret_cast<const char*>(png->data()),
                               static_cast<std::streamsize>(png->size()))) {
            std::fputs(core::tr("main.cannot_write", {file.string()}).c_str(), stderr);
            failed_ = true;
            return;
        }
        ++written_;
    }
    int written() const { return written_; }
    bool failed() const { return failed_; }

private:
    /// `system_view (Alpha Reach)` as `system_view-alpha-reach`: small letters, digits and `_`, all
    /// else a dash; a name used already has a number after it.
    std::string file_name(const std::string& label) {
        std::string name;
        for (const char c : label) {
            const auto u = static_cast<unsigned char>(c);
            if (std::isalnum(u) || c == '_')
                name += static_cast<char>(std::tolower(u));
            else if (!name.empty() && name.back() != '-')
                name += '-';
        }
        while (name.ends_with('-'))
            name.pop_back();
        if (name.empty())
            name = "screen";
        name.resize(std::min<std::size_t>(name.size(), 100));
        auto one = name;
        for (int n = 2; !names_.insert(one).second; ++n)
            one = name + "-" + std::to_string(n);
        return one;
    }

    fs::path folder_;
    std::optional<content::image> kept_;
    bool taken_ = false; ///< an earlier playing of the same screen gave the picture
    std::set<std::string> names_;
    int written_ = 0;
    bool failed_ = false;
};

/// Puts `made` alone on the session's screens, lets it run a few ticks, draws it and takes it off
/// again; the picture is kept for `pictures`. Empty if the picture has more than one colour in it
/// (or the screen closes itself first), else what says it has not.
std::string one_colour_of(games::session& session, std::unique_ptr<games::ui::screen> made,
                          walk_pictures& pictures) {
    auto& stack = session.screens();
    while (!stack.empty())
        stack.pop();
    const bool mods = made->name().starts_with("mod.");
    const auto* const page_made = dynamic_cast<const games::screens::mod_page_screen*>(made.get());
    const auto by_choice = page_made ? page_made->closed_by_choice() : nullptr;
    stack.push(std::move(made));
    std::string wrong;
    bool open = true;
    for (int tick = 0; tick < 3 && open; ++tick)
        open = session.tick() && !stack.empty();
    pictures.begin();
    if (open) {
        const auto& frame = session.draw();
        wrong = one_colour_in(frame);
        pictures.keep(frame);
    } else if (mods && !(by_choice && *by_choice))
        wrong = core::tr("main.page_closed_opened_error_stream");
    // (A form is also looked at for what does not fit on it.)
    if (const auto* const page =
            open ? dynamic_cast<const games::screens::mod_page_screen*>(stack.top()) : nullptr;
        page && !page->not_shown().empty())
        wrong = page->not_shown();
    else if (wrong.empty() && page && page->form())
        for (const auto& beyond : page->form()->beyond(session.renderer(), session.font()))
            wrong += (wrong.empty() ? "" : " ") + beyond;
    while (!stack.empty())
        stack.pop();
    return wrong;
}

int run_headless(games::session& session, const options& o) {
    // (An encounter or a station is drawn once its cockpit has come out of the drive, a talk once
    // it is up.)
    if (!o.encounter.empty() || !o.station.empty() || !o.talk.empty())
        for (long long tick = 0; tick < o.shot_tick.value_or(o.talk.empty() ? 140 : 40); ++tick)
            if (!session.tick() || session.screens().empty())
                break;
    for (const auto& key : o.keys)
        session.tap(key);
    const auto& frame = session.draw();
    auto png = formats::encode_png(frame);
    if (!png) {
        std::fprintf(stderr, "%s\n", png.error().message.c_str());
        return 1;
    }
    std::ofstream out(o.shot, std::ios::binary);
    out.write(reinterpret_cast<const char*>(png->data()),
              static_cast<std::streamsize>(png->size()));
    if (!out) {
        std::fputs(core::tr("main.cannot_write", {o.shot.string()}).c_str(), stderr);
        return 1;
    }
    std::printf("wrote %s\n", o.shot.string().c_str());
    return 0;
}

/// Plays a 3D scene alone with no window, a tick at a time until it ends (or `--ticks` have
/// run), and writes its picture after its tick `--shot-tick` (0 by default) to `--shot`.
int run_scene3d(games::session& session, const options& o) {
    // (With no `--ticks`, a scene still playing after this many ticks, 86 minutes of the game's
    // clock, is said to be one that does not end.)
    constexpr long long most_by_default = 360000;
    const long long most = o.scene3d_ticks.value_or(most_by_default);
    const long long shot_at = o.shot_tick.value_or(0);
    bool shot = o.shot.empty();
    long long tick = 0;
    bool ended = false;
    for (; tick < most; ++tick) {
        if (!session.tick() || session.screens().empty()) {
            ended = true;
            break;
        }
        if (!shot && tick == shot_at) {
            auto png = formats::encode_png(session.draw());
            std::ofstream out(o.shot, std::ios::binary);
            if (!png || !out.write(reinterpret_cast<const char*>(png->data()),
                                   static_cast<std::streamsize>(png->size()))) {
                std::fputs(core::tr("main.cannot_write", {o.shot.string()}).c_str(), stderr);
                return 1;
            }
            std::printf("wrote %s (tick %lld)\n", o.shot.string().c_str(), tick);
            shot = true;
        }
    }
    if (ended)
        std::printf("scene3d %s: ended at tick %lld\n", o.scene3d.c_str(), tick);
    else
        std::printf("scene3d %s: still playing after %lld ticks\n", o.scene3d.c_str(), tick);
    if (!shot) {
        std::fputs(core::tr("main.scene3d_ended_before_tick_no", {o.scene3d, shot_at}).c_str(),
                   stderr);
        return 1;
    }
    return ended || o.scene3d_ticks ? 0 : 1;
}

/// Plays a room alone with no window, a tick at a time until it is left (or `--ticks` have run;
/// with neither `--ticks` nor clicks waiting, once its picture after the tick `--shot-tick` is
/// written), and writes that picture to `--shot`. With `--answers`, a page opened over it (the
/// trade page) is closed at once.
int run_room(games::session& session, const options& o) {
    constexpr long long most_by_default = 360000;
    const long long most = o.scene3d_ticks.value_or(most_by_default);
    const long long shot_at = o.shot_tick.value_or(0);
    bool shot = o.shot.empty();
    long long tick = 0;
    long long ran = 0; // (the ticks the room has been played: the count told as the run ends)
    bool left = false;
    auto& stack = session.screens();
    for (; tick < most; ++tick) {
        if (!session.tick() || stack.empty()) {
            left = true;
            break;
        }
        ++ran;
        // (With no player, a page over the room is closed at once; the picture of this tick, if it
        // is the one asked for, is then the room's.)
        if (o.scene3d_answers && stack.size() > 1 &&
            !dynamic_cast<const games::room::screen*>(stack.top()))
            stack.pop();
        if (!shot && tick == shot_at) {
            auto png = formats::encode_png(session.draw());
            std::ofstream out(o.shot, std::ios::binary);
            if (!png || !out.write(reinterpret_cast<const char*>(png->data()),
                                   static_cast<std::streamsize>(png->size()))) {
                std::fputs(core::tr("main.cannot_write", {o.shot.string()}).c_str(), stderr);
                return 1;
            }
            std::printf("wrote %s (tick %lld)\n", o.shot.string().c_str(), tick);
            shot = true;
            if (!o.scene3d_ticks) {
                const auto* const top = dynamic_cast<const games::room::screen*>(stack.top());
                if (!top || top->waits_for_player())
                    break;
            }
        }
    }
    if (left)
        std::printf("room %s: left at tick %lld\n", o.room.c_str(), tick);
    else
        std::printf("room %s: in the room after %lld ticks\n", o.room.c_str(), ran);
    if (!shot) {
        if (left)
            std::fputs(core::tr("main.room_left_before_tick_no", {o.room, shot_at}).c_str(),
                       stderr);
        else
            std::fputs(core::tr("main.room_tick_did_not_come", {o.room, shot_at, ran}).c_str(),
                       stderr);
        return 1;
    }
    return 0;
}

/// Plays a recording with no window: its input at its ticks, until its end. Writes the hashes taken
/// at its marks to `--hashes`, the hashes of the picture at its marks to `--picture-hashes`, and
/// the last picture to `--shot` when they are given.
int run_replay(games::session& session, const games::headless_run::probe& state,
               const input::recording& recording, const options& o, const vfs::vfs& files,
               int tick_rate) {
    games::headless_run run(session, state);
    run.stop_when([&files] { return asked_for_refused_file(files) || script_limit_told(); });
    run.hash_pictures(!o.picture_hashes.empty());
    const bool finished = run.play(recording);
    if (run.stopped())
        return files.refused().empty() ? 1 : 3;
    if (run.diverged_at()) {
        std::fprintf(
            stderr, "%s\n",
            launcher::parted_words(run, recording, tick_rate, core::tr("main.replay_stopped"))
                .c_str());
        return 1;
    }
    if (!finished)
        std::fputs(core::tr("main.game_ended_tick_before_end",
                            {static_cast<unsigned long long>(run.ticks())})
                       .c_str(),
                   stderr);
    std::printf("replayed %llu ticks, %zu marks, screen %s, state %s\n",
                static_cast<unsigned long long>(run.ticks()), run.marks().size(),
                run.screen_name().c_str(), core::hash_text(run.state_hash()).c_str());
    if (!o.hashes.empty()) {
        std::ofstream out(o.hashes);
        out << games::marks_text(run.marks());
        if (!out) {
            std::fputs(core::tr("main.cannot_write", {o.hashes.string()}).c_str(), stderr);
            return 1;
        }
    }
    if (!o.picture_hashes.empty()) {
        std::ofstream out(o.picture_hashes);
        out << games::marks_text(run.picture_marks());
        if (!out) {
            std::fputs(core::tr("main.cannot_write", {o.picture_hashes.string()}).c_str(), stderr);
            return 1;
        }
    }
    if (!o.shot.empty()) {
        auto png = formats::encode_png(run.picture());
        std::ofstream out(o.shot, std::ios::binary);
        if (!png || !out.write(reinterpret_cast<const char*>(png->data()),
                               static_cast<std::streamsize>(png->size()))) {
            std::fputs(core::tr("main.cannot_write", {o.shot.string()}).c_str(), stderr);
            return 1;
        }
    }
    return finished ? 0 : 1;
}

/// Set when a run asked for a file its allowed list does not name (the exit status is then 3).
bool files_refused = false;

/// Writes the trace of files asked for when the run ends, however it ends, and notes whether any
/// was refused.
struct file_audit {
    const options& o;
    const vfs::vfs& files;
    const std::vector<vfs::file_read>& trace;
    ~file_audit() {
        if (!o.trace_files.empty())
            write_file_trace(o.trace_files, trace);
        if (!files.refused().empty())
            files_refused = true;
    }
};

/// The program: what `main` runs.
int launch(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--controls") {
        std::fputs(games::ui::controls_markdown().c_str(), stdout);
        return 0;
    }
    options o;
    if (!parse_args(argc, argv, o))
        return usage();
    if (o.compare)
        return launcher::compare_benchmarks(o.compare->first, o.compare->second);
    if (o.benchmark.run) {
        const int status = launcher::run_benchmark(o.benchmark);
        return status == 2 ? usage() : status;
    }
    // A benchmark's process: the job says which game, on which path and with which settings. It
    // takes nothing from the player: no settings, no mods, no saved games, and no window.
    std::optional<games::benchmark::job> job;
    if (!o.benchmark.child.empty()) {
        job = launcher::read_benchmark_job(o.benchmark.child);
        if (!job)
            return 1;
        o.data = job->data;
        o.save_dir = launcher::save_dir_of(job->out);
        o.mods_dir = job->out.parent_path() / "no-mods";
        o.intro = false;
    }
    // A recording to replay is read before anything starts, so that a bad one stops the run early.
    std::optional<input::recording> replaying;
    if (!o.replay.empty()) {
        std::error_code size_error;
        if (fs::is_directory(o.replay, size_error)) {
            std::fputs(core::tr("main.folder_not_recording_name_file", {o.replay.string()}).c_str(),
                       stderr);
            return 1;
        }
        const auto bytes = fs::file_size(o.replay, size_error);
        if (!size_error && bytes > input::max_recording_bytes) {
            std::fputs(core::tr("main.larger_than_bytes_recording",
                                {o.replay.string(), input::max_recording_bytes})
                           .c_str(),
                       stderr);
            return 1;
        }
        std::ifstream in(o.replay, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        if (!in && text.empty()) {
            std::fputs(core::tr("main.cannot_read", {o.replay.string()}).c_str(), stderr);
            return 1;
        }
        auto parsed = input::parse_recording(text, o.replay.string());
        if (!parsed) {
            std::fprintf(stderr, "%s\n", parsed.error().message.c_str());
            return 1;
        }
        replaying = std::move(*parsed);
    }
    // (A run with no window changes no one's settings.)
    // (A video is made with no window, as a shot is.)
    const bool headless = job || !o.shot.empty() || !o.video.empty() || replaying || o.walk ||
                          !o.script.empty() ||
                          ((!o.scene3d.empty() || !o.room.empty()) && o.scene3d_ticks);
    // (With no player to close a window on a script that never ends, the run ends it itself and
    // says so. A game played has no limit but its own.)
    if (o.script_limit && !headless) {
        std::fputs(core::tr("main.script_limit_window").c_str(), stderr);
        return 2;
    }
    if (headless)
        core::set_tool_script_limit(core::tool_script_limit_for(o.script_limit));
    const bool save_dir_given = !o.save_dir.empty();
    if (o.save_dir.empty())
        o.save_dir = default_save_dir();
    // What a replay started from, where its recording kept it: the settings there were, and (below)
    // a copy of the saved games, so that the player's own are neither read nor written.
    std::error_code start_error;
    const bool kept_start =
        replaying && fs::is_directory(launcher::start_folder(o.replay), start_error);
    const bool settings_kept = kept_start && o.settings_file.empty();
    if (settings_kept)
        o.settings_file = launcher::start_folder(o.replay) / "settings.toml";
    const bool no_settings_kept =
        settings_kept && !fs::is_regular_file(o.settings_file, start_error);

    // The settings: the file named, else the user's own if there is one. A named file that does not
    // parse ends the program; the user's own is passed over (and left alone), so that a slip in it
    // does not lock the game up. So is the one a recording kept: the game it records passed over
    // it.
    settings::settings prefs;
    const fs::path settings_path =
        o.settings_file.empty() ? settings::default_settings_file() : o.settings_file;
    if (std::error_code ec;
        !job && !no_settings_kept && (!o.settings_file.empty() || fs::exists(settings_path, ec))) {
        std::ifstream in(settings_path);
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        auto parsed = settings::parse_settings(text);
        if (parsed)
            prefs = std::move(*parsed);
        else {
            std::fprintf(stderr, "%s: %s\n", settings_path.string().c_str(),
                         parsed.error().message.c_str());
            if (!o.settings_file.empty() && !settings_kept)
                return 1;
            std::fputs(core::tr("main.warning_settings_file_not_used").c_str(), stderr);
        }
    }
    if (o.scale > 0)
        prefs.video.scale = o.scale;
    if (!o.flight_controls.empty())
        prefs.controls.flight = o.flight_controls;
    // (The command line's vsync, else the environment's, over the file's.)
    if (const auto asked =
            o.vsync ? o.vsync : games::present::vsync_choice(std::getenv("STARSPEED_VSYNC")))
        prefs.video.vsync = *asked;
    // (And the drawing between the ticks.)
    if (const auto asked = o.interpolation ? o.interpolation
                                           : games::present::interpolation_choice(
                                                 std::getenv("STARSPEED_INTERPOLATION")))
        prefs.video.interpolation = *asked;
    // (And the smoothing of the 3D scenes, in a run with a window and without.)
    if (const auto asked =
            o.antialias ? o.antialias
                        : games::present::antialias_choice(std::getenv("STARSPEED_ANTIALIAS")))
        prefs.video.antialias = *asked;
    if (o.lights)
        prefs.video.lights = *o.lights;
    // (A picture made without a window shows what the pack gives its models, whatever the player's
    // settings and whatever draws it, unless the run asks otherwise.)
    if (o.surface_detail || headless)
        prefs.video.surface_detail = o.surface_detail.value_or(settings::detail_choice::on);
    if (o.glass || headless)
        prefs.video.glass = o.glass.value_or(settings::detail_choice::on);
    // (And the original games' models drawn by the GPU: the environment's word.)
    const auto models_asked =
        games::present::original_models_asked(std::getenv("STARSPEED_GPU_MODELS"));
    if (!models_asked.warning.empty())
        std::fprintf(stderr, "graphics: %s\n", models_asked.warning.c_str());
    if (models_asked.given)
        prefs.video.gpu_models = models_asked.per_unit > 0;
    // (Likewise the graphics path: the command line's, else the environment's, else the file's,
    // else auto. Only a run with a window takes it, and says so.)
    const auto renderer =
        games::present::choose_renderer(o.renderer, std::getenv("STARSPEED_RENDERER"),
                                        std::getenv("STARSPEED_SOFTWARE"), prefs.video.renderer);
    prefs.video.renderer = renderer.choice;
    // (A replay plays with the menus' pages it was recorded with, whatever the player's file says;
    // the command line's word is over both.)
    if (replaying)
        prefs.menus.new_pages = replaying->new_menus;
    // (And with the star map turning by itself or not, as it did.)
    if (replaying)
        prefs.video.star_map_turns = replaying->map_turns;
    if (o.new_menus)
        prefs.menus.new_pages = *o.new_menus;
    // (A benchmark measures the program's defaults with its own settings, whatever the player's.)
    if (job) {
        prefs = settings::settings{};
        prefs.video.renderer = settings::renderer_choice::software;
        prefs.video.antialias = job->antialias;
        prefs.video.interpolation = job->interpolation;
        prefs.video.lights = settings::lights_choice::off;
    }
    // (A video has its sound whatever the player's switches say, and the edges of its bodies
    // smoothed. Which sound device plays it is the player's own.)
    launcher::video_request video;
    // (Why a video's scene ended in an error of its script's.)
    const auto video_failure = std::make_shared<std::string>();
    if (!o.video.empty()) {
        // (FFmpeg takes a name such as -x.mp4 or a:b.mp4 for something else, so it is given
        // the whole path.)
        std::error_code absent;
        video.out = fs::absolute(o.video, absent);
        if (absent)
            video.out = o.video;
        video.owner = o.video_owner;
        video.size = o.video_size;
        video.fps = o.video_fps;
        video.most_ticks = o.scene3d_ticks;
        video.still_tick = o.shot_tick.value_or(0);
        video.answers = o.scene3d_answers.value_or(std::vector<int>{});
        // (The player's settings choose neither: a video is drawn by the card where there is one
        // unless this run asks otherwise, and at the game's own 70 ticks a second.)
        const auto asked = games::present::choose_renderer(
            o.renderer, std::getenv("STARSPEED_RENDERER"), std::getenv("STARSPEED_SOFTWARE"),
            settings::settings{}.video.renderer);
        video.software = asked.choice == settings::renderer_choice::software;
        video.card_asked = asked.choice == settings::renderer_choice::gpu;
        // (A recording is played at the rate it was made at; a scene at the game's own.)
        if (!replaying)
            prefs.simulation.tick_rate = settings::settings{}.simulation.tick_rate;
        if (const auto why = launcher::video_refusal(video); !why.empty()) {
            std::fprintf(stderr, "%s\n", why.c_str());
            return 2;
        }
        if (o.scene3d.empty() && !replaying) {
            std::fputs(core::tr("main.video_makes_videos_3d_scenes").c_str(), stderr);
            return 2;
        }
        if (replaying && !o.unchecked && !launcher::has_checks(*replaying)) {
            std::fputs(core::tr("main.holds_no_checks_made_older", {o.replay.string()}).c_str(),
                       stderr);
            return 1;
        }
        prefs.audio.sound = prefs.audio.music = prefs.audio.effects = true;
        prefs.video.antialias = 4;
        // (And its lighting as a player who never chose has it, unless the run asks.)
        prefs.video.lights = o.lights.value_or(settings::lights_choice::automatic);
    }
    // The camera a video of a recording is seen through.
    games::screens::camera_path camera;
    if (replaying && !o.video.empty() && !o.no_camera) {
        const auto file = o.camera.empty() ? launcher::camera_file(o.replay) : o.camera;
        std::error_code absent;
        if (fs::exists(file, absent)) {
            auto read = launcher::read_camera(file);
            if (!read) {
                std::fprintf(stderr, "%s\n", read.error().message.c_str());
                return 1;
            }
            camera = std::move(*read);
            std::printf("video: the free camera is taken from %s\n", file.string().c_str());
        } else if (!o.camera.empty()) {
            std::fputs(
                core::tr("main.there_no_camera_file_make", {file.string(), o.replay.string()})
                    .c_str(),
                stderr);
            return 1;
        }
    }
    // (A run that only draws a picture changes no one's settings.)
    const auto preferences =
        std::make_shared<games::preferences>(prefs, headless ? fs::path() : settings_path);

    auto source = vfs::directory_source::open(o.data);
    if (!source) {
        std::fprintf(stderr, "%s\n", source.error().message.c_str());
        return 1;
    }
    vfs::vfs files;
    files.mount("game", std::move(*source));
    // What the run is asked to write down or limit about the files it reads. (The audit writes the
    // trace as the run ends, however it ends.)
    std::vector<vfs::file_read> file_trace;
    const file_audit audit{o, files, file_trace};
    if (!o.trace_files.empty())
        files.log_reads(&file_trace);
    if (!o.allow_files.empty()) {
        const auto allowed = read_allowed_files(o.allow_files);
        if (!allowed) {
            std::fputs(core::tr("main.cannot_read", {o.allow_files.string()}).c_str(), stderr);
            return 1;
        }
        files.allow_only(*allowed);
    }
    // How the run goes for the kind of game it is (games/common/host/run_policy.h): a pack's (a
    // directory with a game.toml, a game of its own) or an original game's (anything else). It is
    // asked of the game's own files first, before the player's mods are over them.
    auto picked = games::run_policy_for(files);
    if (!picked) {
        std::fprintf(stderr, "%s\n", picked.error().message.c_str());
        return 1;
    }
    const auto policy = std::move(*picked);
    // (A benchmark's picture is the size asked for, whatever the game's own.)
    const auto own_size = job ? policy->picture() : std::nullopt;
    if (job && !policy->set_picture_size(job->width, job->height)) {
        std::fputs(core::tr("main.benchmark_game_not_drawn_true").c_str(), stderr);
        return 1;
    }
    // (How many times as wide the picture is drawn as the recording's pointer is told in.)
    int pointer_times = 1;
    if (o.film && policy->pack_id().empty()) {
        std::fputs(core::tr("main.film_pack_games_which_flown").c_str(), stderr);
        return 1;
    }
    if (std::error_code folder_error; o.film) {
        const auto file = o.camera.empty() ? launcher::camera_file(o.replay) : o.camera;
        if (fs::is_directory(file, folder_error)) {
            std::fprintf(stderr, "%s\n", launcher::camera_folder_words(file).c_str());
            return 1;
        }
    }
    if (!o.video.empty()) {
        // (Drawn large enough for the video's size.)
        if (const auto own = policy->picture()) {
            const auto at = launcher::video_drawing_size(video, {own->width, own->height});
            const int own_width = own->width;
            if (policy->set_picture_size(at.width, at.height) && own_width > 0)
                pointer_times = at.width / own_width;
        }
    }
    const games::host::tell_line tell = [](const std::string& line) {
        std::fprintf(stderr, "%s\n", line.c_str());
    };
    if (!save_dir_given)
        o.save_dir = policy->save_dir_of(o.save_dir);
    // (A replay never writes into the player's saved games: it has a copy of those the recording
    // started from, or of those there are now.)
    launcher::start_copy start;
    if (replaying && !save_dir_given) {
        auto copied =
            start.make(kept_start ? launcher::start_folder(o.replay) / "save" : o.save_dir);
        if (!copied) {
            std::fprintf(stderr, "%s\n", copied.error().message.c_str());
            return 1;
        }
        o.save_dir = *copied;
    }
    // (A recording keeps where it started, before anything of it is changed.)
    launcher::new_recording record_files;
    if (!o.record.empty()) {
        if (const auto kept = record_files.prepare(o.record, o.save_dir, settings_path); !kept) {
            std::fprintf(stderr, "%s\n", kept.error().message.c_str());
            return 1;
        }
    }
    // The player's mods: their files shadow the game's (see docs/modding). Which game it is decides
    // which of them load (files that hold no game are reported below).
    ext::builtin_names builtins;
    for (const auto& module : games::builtin_modules())
        builtins.known.emplace_back(module.id);
    builtins.running = policy->running_modules(files, builtins.known);
    auto bundled = policy->bundled_mods(o.data);
    if (!bundled) {
        std::fprintf(stderr, "%s\n", bundled.error().message.c_str());
        return 1;
    }
    auto mods =
        ext::find_player_mods(o.mods_dir.empty() ? fs::path("mods") : o.mods_dir,
                              prefs.enabled_mods, games::old_names::files, builtins, *bundled);
    if (!mods) {
        std::fprintf(stderr, "mods: %s\n", mods.error().message.c_str());
        return 1;
    }
    if (auto found = policy->mods_found(*mods); !found) {
        std::fprintf(stderr, "%s\n", found.error().message.c_str());
        return 1;
    }
    if (const auto mounted = ext::mount_player_mods(files, *mods); !mounted) {
        std::fprintf(stderr, "mods: %s\n", mounted.error().message.c_str());
        return 1;
    }
    if (const auto taken = policy->mods_mounted(files); !taken) {
        std::fprintf(stderr, "%s\n", taken.error().message.c_str());
        return 1;
    }
    for (const auto& mod : mods->left_out)
        std::fputs(core::tr("main.mod_left_out", {mod.id, mod.reason}).c_str(), stderr);
    for (const auto& mod : mods->mods)
        std::fprintf(stderr, "mod: %s%s\n", mod.manifest.id.c_str(),
                     mod.own_script ? " (the game's script)"
                     : mod.by_game  ? " (the game's)"
                                    : "");
    // Which game it is.
    auto opened = policy->open_host(files);
    if (!opened) {
        std::fprintf(stderr, "%s\n", opened.error().message.c_str());
        return 1;
    }
    std::unique_ptr<games::host::game_host> game = std::move(*opened);
    const auto host = &game;
    if (auto given = policy->before_modules(**host, files, tell); !given) {
        std::fprintf(stderr, "%s\n", given.error().message.c_str());
        return 1;
    }
    // (No window is open yet to be closed: a script that holds the start up is told of, for whoever
    // started the game to stop it.)
    std::optional<core::script_stop> starting;
    if (!headless)
        starting.emplace([told = false](std::chrono::nanoseconds ran) mutable {
            if (ran >= std::chrono::seconds(5) && !std::exchange(told, true))
                std::fputs(core::tr("main.script_holds_start_up").c_str(), stderr);
            return false;
        });
    if (auto loaded = (*host)->load_modules(games::builtin_modules(), *mods); !loaded) {
        std::fprintf(stderr, "%s\n", loaded.error().message.c_str());
        return 1;
    }
    policy->after_modules(**host, files);
    for (const auto& line : (*host)->notices())
        std::fprintf(stderr, "%s\n", line.c_str());
    for (const auto& id : (*host)->skipped())
        std::fputs(core::tr("main.mod_build_cannot_run_code", {id}).c_str(), stderr);
    policy->load_campaign(**host, files, o.save_dir);

    // Where the random stream starts: as asked, else as a recording to replay says, else by the
    // clock.
    const std::uint32_t random_seed =
        o.seed ? *o.seed
        : replaying && replaying->has_seed
            ? replaying->seed
            : static_cast<std::uint32_t>(
                  std::chrono::steady_clock::now().time_since_epoch().count());
    // The campaign either game runs on (null: this copy of Hyperspeed lacks what it needs).
    auto* engine = (*host)->campaign();
    const ext::service_ref<games::hooks::front_end> front((*host)->services());
    if (std::string why; !front->ready(**host, why)) {
        std::fprintf(stderr, "%s\n", why.c_str());
        return 1;
    }
    // (A game may start without it, showing what it can: whatever is lacking leaves its choices
    // dimmed.)
    if (!engine && std::getenv("STARSPEED_DEBUG"))
        std::fprintf(stderr, "engine: %s\n", (*host)->why_no_campaign().c_str());
    if (engine)
        engine->use_services((*host)->services());
    if (engine)
        engine->use_events((*host)->events());
    if (engine)
        engine->use_game_data((*host)->data());
    if (engine)
        engine->set_player_mods((*host)->player_mod_records());
    if (engine)
        engine->set_mod_states((*host)->mod_states());
    if (engine)
        engine->set_actions((*host)->actions());
    if (engine)
        engine->set_flight_layers((*host)->flight_layers());
    if (engine)
        engine->set_preferences(preferences);
    if (engine)
        (*host)->random().seed(random_seed);

    if (!(*host)->flight_layers().find(prefs.controls.flight))
        std::fputs(
            core::tr("main.warning_there_no_flight_control", {prefs.controls.flight}).c_str(),
            stderr);

    const auto actions = (*host)->actions();
    auto bindings = actions->defaults();
    bindings.apply_overrides(prefs.binding_overrides);
    for (const auto& [action, codes] : prefs.binding_overrides.all()) {
        const auto& known = actions->table();
        if (std::none_of(known.begin(), known.end(),
                         [&](const auto& e) { return e.action == action; }))
            std::fputs(core::tr("main.warning_settings_bind_which_not", {action}).c_str(), stderr);
    }
    for (const auto& clash :
         games::ui::binding_conflicts(bindings, actions->table(), actions->shared()))
        std::fprintf(stderr, "warning: %s\n", clash.c_str());
    const ext::service_ref<games::present::presentation> drawing((*host)->services());
    // The patterns and markings of the models and their glass, as the settings have them.
    const auto show_surface_detail = [&drawing](const settings::settings& s) {
        const auto asked = [](settings::detail_choice choice) {
            return choice == settings::detail_choice::automatic
                       ? std::nullopt
                       : std::optional(choice == settings::detail_choice::on);
        };
        drawing->show_surface_detail(asked(s.video.surface_detail));
        drawing->show_glass(asked(s.video.glass));
    };
    show_surface_detail(prefs);
    // (With the executor the window is the GPU's, and the GPU makes the frames: a pack game's way
    // on any path but software. A game that does not draw on the GPU, as the original games, opens
    // it only when the executor is asked for.)
    const char* const executor_variable = std::getenv("STARSPEED_GPU_EXECUTOR");
    const bool executor_asked = games::present::software_forced(o.gpu_executor, executor_variable);
    for (const auto& said :
         games::present::removed_executor_words(o.no_gpu_executor, executor_variable))
        std::fprintf(stderr, "graphics: %s\n", said.c_str());
    // Whether the original games' models may be drawn by the GPU (Settings, Display;
    // STARSPEED_GPU_MODELS): only in an original game, in a window, on a path that is not software.
    // The session begins with the game's own renderer, and turns to them once the executor is in
    // use (below). (Not while recording: a recording keeps the pointer in the picture's pixels, and
    // its replay draws a pixel a unit.)
    const bool models_offered = policy->offers_gpu_models(
        {models_asked, prefs.video.gpu_models,
         renderer.choice == settings::renderer_choice::software, headless, !o.record.empty()},
        tell);
    // What every session of the run is given (a benchmark makes one for each of its passes).
    const auto set_up = [&](games::session& on, const std::shared_ptr<games::preferences>& kept) {
        on.set_actions(actions);
        on.set_preferences(kept);
        on.set_quit_prompt(
            [&](bool holds_mouse) { return front->quit_prompt(**host, holds_mouse); });
        if (engine)
            on.set_page_keys(
                [engine](const input::input_state& in) { return engine->page_for_keys(in); });
        // The screens' coming and going is told to the scripts, and what they ask for is done (a
        // walk only reports it).
        on.set_events(&(*host)->events());
        if (o.walk || !engine)
            on.set_requests((*host)->requests(), nullptr);
        else
            on.set_requests(
                (*host)->requests(),
                [engine](const games::hooks::script_request& request, std::string& why) {
                    return engine->make_requested(request, why);
                });
    };
    if (job) {
        const launcher::benchmark_stage stage{
            **host,
            engine,
            *front,
            *drawing,
            files,
            prefs.simulation.tick_rate,
            own_size ? own_size->width : 0,
            own_size ? own_size->height : 0,
            o.save_dir,
            [&] {
                // (Settings of its own, so that nothing of the last pass's session is told.)
                auto kept = std::make_shared<games::preferences>(prefs, fs::path());
                if (engine)
                    engine->set_preferences(kept);
                auto made = std::make_unique<games::session>(
                    front->font(**host), bindings, front->cockpit_font(**host), &*drawing);
                set_up(*made, kept);
                return made;
            }};
        return launcher::run_benchmark_job(*job, stage);
    }
    games::session session(front->font(**host), std::move(bindings), front->cockpit_font(**host),
                           &*drawing);
    set_up(session, preferences);
    games::hooks::launch_request request;
    request.intro = o.intro && (!headless || o.intro_asked);
    if (replaying && replaying->has_intro && !o.intro_asked)
        request.intro = replaying->intro && o.intro;
    request.import_file = o.import_sav;
    request.ending = o.ending;
    request.species = o.fight_species;
    request.level = o.fight_level;
    request.approach = o.approach;
    auto screens = front->start(**host, request);
    if (!screens) {
        std::fprintf(stderr, "%s\n", screens.error().message.c_str());
        return 1;
    }
    if (!o.script.empty()) {
        const int ran = run_script(**host, files, o.script);
        return asked_for_refused_file(files) ? 3 : ran;
    }
    if (!o.scene3d.empty()) {
        // A 3D scene alone, with no game being played: the program ends as it does.
        if (!engine) {
            std::fputs(
                core::tr("main.scene3d_copy_game_cannot_run", {(*host)->why_no_campaign()}).c_str(),
                stderr);
            return 1;
        }
        if (o.log)
            engine->set_scene3d_log(
                [](const std::string& line) { std::printf("%s\n", line.c_str()); });
        // (A video takes its answers itself, after time to read the choices; one picture takes
        // them as `--shot` does, so that a tick shows the same moment.)
        std::string ending = o.video.extension().string();
        for (auto& c : ending)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const bool moving = !o.video.empty() && ending != ".png";
        if (o.scene3d_answers && !moving)
            engine->set_scene3d_answers(*o.scene3d_answers);
        if (!o.video.empty())
            engine->set_scene3d_done(
                [failure = video_failure](const games::scene3d::screen& ended) {
                    *failure = ended.failure();
                });
        std::string why;
        auto scene = engine->make_scene3d(o.scene3d, o.scene3d_args, why);
        if (!scene) {
            std::fprintf(stderr, "scene3d %s: %s\n", o.scene3d.c_str(), why.c_str());
            return 1;
        }
        screens->clear();
        screens->push_back(std::move(scene));
    }
    if (!o.room.empty()) {
        // A room alone, in a new game (thrown away) in the walk's cluster: the program ends as it
        // is left.
        if (!engine) {
            std::fputs(
                core::tr("main.room_copy_game_cannot_run", {(*host)->why_no_campaign()}).c_str(),
                stderr);
            return 1;
        }
        static_cast<void>(engine->start_new_game(games::common::walk_cluster_of(files)));
        // (What the scripts asked to have opened as the game began, its opening scene, is not for a
        // room tried alone: it would be played over it.)
        (*host)->requests()->drop_openings();
        if (o.scene3d_answers)
            engine->set_room_answers(*o.scene3d_answers);
        std::string why;
        auto room = engine->make_room(o.room, o.scene3d_args, why, {o.room_entry, 0, nullptr});
        auto* const made = dynamic_cast<games::room::screen*>(room.get());
        if (!made) {
            std::fprintf(stderr, "room %s: %s\n", o.room.c_str(), why.c_str());
            return 1;
        }
        for (const auto& [x, y] : o.clicks)
            made->queue_click(x, y);
        screens->clear();
        screens->push_back(std::move(room));
    }
    if (!o.encounter.empty()) {
        // An encounter of the pack, in a new game that is thrown away: nothing is saved.
        if (!engine) {
            std::fputs(core::tr("main.encounter_copy_game_cannot_run", {(*host)->why_no_campaign()})
                           .c_str(),
                       stderr);
            return 1;
        }
        std::string why;
        auto met = engine->try_encounter(o.encounter, why);
        (*host)->requests()->drop_openings();
        if (!met) {
            std::fprintf(stderr, "%s\n", why.c_str());
            return 1;
        }
        screens->clear();
        screens->push_back(std::move(met));
    }
    if (!o.station.empty()) {
        // The approach to a station of the pack, in a new game that is thrown away.
        if (!engine) {
            std::fputs(
                core::tr("main.station_copy_game_cannot_run", {(*host)->why_no_campaign()}).c_str(),
                stderr);
            return 1;
        }
        std::string why, told;
        auto approach = engine->try_station(o.station, told, why);
        (*host)->requests()->drop_openings();
        if (!approach) {
            std::fprintf(stderr, "%s\n", why.c_str());
            return 1;
        }
        std::printf("%s\n", told.c_str());
        std::fflush(stdout); // (before the flight, not after it)
        screens->clear();
        screens->push_back(std::move(approach));
    }
    if (!o.talk.empty()) {
        // A conversation of the pack, in a new game that is thrown away: the program ends as the
        // talk does.
        if (!engine) {
            std::fputs(
                core::tr("main.talk_copy_game_cannot_run", {(*host)->why_no_campaign()}).c_str(),
                stderr);
            return 1;
        }
        std::string why;
        auto talk = engine->try_talk(o.talk, o.scene3d_args, why);
        (*host)->requests()->drop_openings();
        if (!talk) {
            std::fprintf(stderr, "%s\n", why.c_str());
            return 1;
        }
        screens->clear();
        screens->push_back(std::move(talk));
    }
    if (o.ui_test) {
        // The page that shows the controls, alone: the program ends as it is left.
        const auto read =
            [&files](const std::string& path) -> std::optional<std::vector<std::uint8_t>> {
            auto bytes = files.read(path);
            if (!bytes)
                return std::nullopt;
            return std::vector<std::uint8_t>(bytes->begin(), bytes->end());
        };
        const auto pictures =
            [&read](std::string_view name) -> std::shared_ptr<const content::image> {
            const auto bytes = read("pictures/" + std::string(name) + ".png");
            if (!bytes)
                return nullptr;
            auto image = formats::decode_png(*bytes);
            if (!image)
                return nullptr;
            return std::make_shared<const content::image>(std::move(*image));
        };
        // (A file of colours that cannot be read is told of as the game is.)
        const auto names = games::supply::colour_names_in(files);
        const auto own = games::supply::game_palette_in(files);
        auto setup = games::screens::read_controls_test(
            read, pictures, names ? &*names : nullptr,
            own && *own ? (*own)->colours : games::supply::built_in_palette(),
            drawing->draws_own_colours());
        if (!setup) {
            std::fputs(core::tr("main.ui_test", {setup.error().message}).c_str(), stderr);
            return 1;
        }
        screens->clear();
        screens->push_back(
            std::make_unique<games::screens::controls_test_screen>(std::move(*setup)));
    }
    for (auto& screen : *screens)
        session.screens().push(std::move(screen));

    if (asked_for_refused_file(files))
        return 3;
    if (o.walk) {
        if (!engine) {
            std::fputs(
                core::tr("main.walk_this_copy_game_cannot", {(*host)->why_no_campaign()}).c_str(),
                stderr);
            return 1;
        }
        walk_pictures pictures(o.walk_shots);
        if (std::error_code error; pictures.wanted()) {
            fs::create_directories(o.walk_shots, error);
            if (!fs::is_directory(o.walk_shots, error)) {
                std::fputs(core::tr("main.cannot_write", {o.walk_shots.string()}).c_str(), stderr);
                return 1;
            }
        }
        // (Each screen made is drawn alone, a few ticks in, and fails if it is all one colour.)
        const games::common::screen_probe probe =
            [&session, &pictures](std::unique_ptr<games::ui::screen> made) {
                return one_colour_of(session, std::move(made), pictures);
            };
        // (Each 3D scene is played alone, a tick at a time, its picture drawn now and then.)
        auto& stack = session.screens();
        const auto clear = [&stack] {
            while (!stack.empty())
                stack.pop();
        };
        games::common::scene_runner scenes;
        scenes.start = [&](std::unique_ptr<games::ui::screen> made) {
            clear();
            pictures.begin();
            stack.push(std::move(made));
        };
        scenes.tick = [&] { return session.tick() && !stack.empty(); };
        scenes.one_colour = [&] {
            const auto& frame = session.draw();
            const bool plain = !one_colour_in(frame).empty();
            if (!plain)
                pictures.keep(frame);
            return plain;
        };
        scenes.stop = clear;
        scenes.most_ticks = o.walk_ticks.value_or(games::common::walk_scene_ticks);
        // (Each room is entered alone too, its pages closed as they open.)
        games::common::room_runner rooms;
        rooms.start = scenes.start;
        rooms.tick = scenes.tick;
        rooms.top = [&stack]() -> const games::ui::screen* {
            return stack.empty() ? nullptr : stack.top();
        };
        rooms.close_top = [&stack] {
            if (!stack.empty())
                stack.pop();
        };
        rooms.one_colour = scenes.one_colour;
        rooms.stop = clear;
        rooms.most_ticks = o.walk_ticks.value_or(games::common::walk_room_ticks);
        const auto walked = games::common::walk_screens(
            *engine, games::common::walk_cluster_of(files), probe, &scenes, &rooms,
            [&pictures](const std::string& label, bool made) { pictures.judged(label, made); });
        for (const auto& line : walked.lines)
            std::printf("%s\n", line.c_str());
        // (What the scripts asked to be opened as the screens were made is reported, not followed.)
        print_requests("walk", **host);
        if (pictures.wanted())
            std::printf("walk: wrote %d pictures in %s\n", pictures.written(),
                        o.walk_shots.string().c_str());
        return walked.not_made == 0 && !pictures.failed() ? 0 : 1;
    }
    if (replaying && o.video.empty() && !o.film)
        return run_replay(
            session, [engine] { return engine ? engine->state_hash() : 0; }, *replaying, o, files,
            prefs.simulation.tick_rate);
    // A recording played for a video or to be filmed.
    std::optional<games::headless_run> replay;
    if (replaying) {
        replay.emplace(session, [engine] { return engine ? engine->state_hash() : 0; });
        replay->stop_when(
            [&files] { return asked_for_refused_file(files) || script_limit_told(); });
        replay->scale_pointer(pointer_times);
    }
    if (!o.scene3d.empty() && headless && o.video.empty())
        return run_scene3d(session, o);
    if (!o.room.empty() && headless)
        return run_room(session, o);
    if (!o.shot.empty())
        return run_headless(session, o);

#ifdef STARSPEED_HAVE_SDL
    // The sound: the original's AdLib driver on an OPL2 synthesiser, or its MT-32 driver on an
    // MT-32 one, stepped by the simulation. (These outlive the platform, which pulls its audio from
    // the switch.)
    platform::platform_config pc;
    const ext::service_ref<games::hooks::sound_setup> game_sound((*host)->services());
    const sound_devices devices{
        **host, *game_sound,
        std::chrono::nanoseconds(1'000'000'000 / std::max(1, prefs.simulation.tick_rate)), o.data,
        (*host)->data().cues};
    audio::sound_switch sound;
    sound.set_enabled(prefs.audio.music, prefs.audio.effects);
    preferences->set_mt32_missing(devices.mt32_missing(prefs.audio.mt32_roms));
    pc.sound = !o.no_sound;
    if (!o.video.empty())
        pc.sample_rate = launcher::video_sound_rate; // (the sound goes to a file at this rate)
    const auto choose_device = [&](const settings::settings& s) {
        if (o.no_sound)
            return; // (the switch stays empty: nothing is synthesised)
        // (One that has everything it needs and still does not start is not offered again.)
        if (!devices.choose(s, pc.sample_rate, sound) && preferences->mt32_missing().empty())
            preferences->set_mt32_missing(core::tr("main.mt_32_failed"));
    };
    choose_device(prefs);
    // Recordings and MIDI files are mixed over the device's sound (with none playing, it is heard
    // as it is).
    audio::mixer mixed(&sound);
    audio::cue_player player((*host)->data().cues, sound);
    player.play_recordings(mixed, [&files](std::string_view path) { return files.read(path); });
    player.play_mt32([&files](std::string_view path) { return files.read(path); });
    player.set_music_off(std::string(games::cues::silence));
    player.set_stop(std::string(games::cues::stop));
    player.set_enabled(prefs.audio.music, prefs.audio.effects);
    player.on_unknown([](std::string_view name) {
        std::fputs(core::tr("main.sound_game_has_none_called", {name}).c_str(), stderr);
    });
    player.on_trouble([](std::string_view what) {
        std::fprintf(stderr, "sound: %.*s\n", static_cast<int>(what.size()), what.data());
    });
    session.set_sound(&player);
    // (The screens go before the sound's player does: a screen that goes stops what it started.)
    struct screens_first {
        games::session& session;
        ~screens_first() {
            while (!session.screens().empty())
                session.screens().pop();
        }
    } const screens_go_first{session};
    if (!o.video.empty()) {
        // A video of the scene, with the sound mixed here as the window's would be. The title's
        // tune is not of the scene, so none is started before it.
        std::optional<launcher::replay_story> story;
        if (replaying) {
            story.emplace(session, *replay, *replaying, camera, prefs.simulation.tick_rate);
            // (The recording has the game's start-up tune, as it was heard.)
            if (const auto cue = game_sound->startup_cue(**host); cue && !o.no_sound)
                player.play(*cue);
        }
        // (A recording goes through screens of more than one size: the game's own is the video's.)
        launcher::video_size picture;
        if (const auto own = policy->picture(); own && story)
            picture = {own->width, own->height};
        return launcher::make_video({session, *drawing, o.no_sound ? nullptr : &player,
                                     o.no_sound ? nullptr : &mixed, prefs.simulation.tick_rate,
                                     video_failure.get(), picture, story ? &*story : nullptr},
                                    video);
    }
    // (A game's own start-up tune is playing from the first moment.)
    if (const auto cue = game_sound->startup_cue(**host); cue && prefs.audio.sound)
        player.play(*cue);

    pc.title = policy->window_title();
    pc.scale = prefs.video.scale;
    // A game that names its own picture size is shown whole in a window that is a percent of it
    // (half, until the player chooses); the original games' window is a multiple of 320 x 200.
    const auto own_picture = policy->picture();
    const bool sized_by_game = own_picture.has_value();
    const bool game_smooth = sized_by_game && own_picture->smooth;
    if (sized_by_game) {
        pc.logical_width = own_picture->width;
        pc.logical_height = own_picture->height;
        pc.percent = prefs.video.window_percent > 0 ? prefs.video.window_percent : 50;
    }
    // (How the picture is scaled to the window: the game's own way unless the player chose one;
    // and a 320x200 picture shown 4:3 where asked for.)
    const auto scaling_of = [game_smooth](const settings::settings& s) {
        return picture_scaling_of(games::present::scaling_in_use(s.video.scaling, game_smooth));
    };
    pc.scaling = scaling_of(prefs);
    pc.four_by_three = prefs.video.correct_aspect;
    pc.fullscreen = prefs.video.fullscreen;
    // The graphics path (`renderer`, chosen above) is taken before the window is made. (A run with
    // no window never comes here: it opens no GPU.)
    if (!renderer.warning.empty())
        std::fprintf(stderr, "graphics: %s\n", renderer.warning.c_str());
    const bool software_forced = renderer.choice == settings::renderer_choice::software;
    // (The original games' models drawn by the GPU need the executor too, whatever was said of it;
    // they are offered on no software path.)
    const bool models_drawn = models_offered && prefs.video.gpu_models;
    pc.gpu = games::present::gpu_opened(drawing->wants_gpu(), renderer.choice,
                                        executor_asked || models_drawn);
    pc.executor_switchable = models_offered;
    pc.vsync = prefs.video.vsync;
    if (o.film) {
        return launcher::film_recording(
            {session, *replay, *drawing, player, mixed, *replaying, prefs.simulation.tick_rate,
             prefs.audio.volume, o.camera.empty() ? launcher::camera_file(o.replay) : o.camera,
             prefs.controls.mouse_speed, prefs.controls.airplane},
            pc);
    }
    auto plat = platform::sdl_platform::create(pc);
    if (!plat) {
        std::fprintf(stderr, "%s\n", plat.error().message.c_str());
        return 1;
    }
    auto gpu = (*plat)->gpu(); // (another, or none, once the models are drawn so or no longer)
    drawing->use_gpu(gpu);
    // Which path draws, said once, and again if the GPU is lost.
    // (The fallback: a GPU device, its features, its pipelines, and where any of them cannot be
    // had, software; the first step that failed is the reason.)
    // (The GPU is not had where its device cannot be, or where the window or the executor on it
    // cannot: then nothing is drawn on it.)
    const std::string gpu_not_had =
        !(*plat)->gpu_trouble().empty() ? (*plat)->gpu_trouble() : (*plat)->executor_trouble();
    std::string software_why = !drawing->wants_gpu() && !pc.gpu ? core::tr("main.not_used_game")
                               : software_forced ? games::present::chosen_software_reason(renderer)
                                                 : games::present::software_reason(gpu_not_had);
    std::fprintf(stderr, "%s\n", games::present::graphics_line(gpu.get(), software_why).c_str());
    if (drawing->wants_gpu())
        std::fprintf(stderr, "graphics: %s\n", games::present::renderer_words(renderer).c_str());
    if (!gpu && !gpu_not_had.empty())
        std::fprintf(stderr, "graphics: %s\n", gpu_not_had.c_str());
    if (!gpu && renderer.choice == settings::renderer_choice::gpu && drawing->wants_gpu())
        std::fprintf(
            stderr, "graphics: the gpu was asked for and cannot be had (%s); drawing in software\n",
            software_why.c_str());
    // Which executor makes the pictures: the GPU's keeps the frame's layers apart for it.
    bool on_gpu_executor = (*plat)->executor_active();
    session.describe_frames(on_gpu_executor);
    // (Without a GPU the line above has said software and why: more is said of the executor only
    // where it was asked for.)
    if (pc.gpu && (gpu || executor_asked)) {
        std::fprintf(stderr, "graphics: %s\n",
                     games::present::executor_words(on_gpu_executor).c_str());
        if (!on_gpu_executor)
            std::fprintf(stderr, "graphics: the gpu executor was asked for: %s\n",
                         (*plat)->executor_trouble().c_str());
    }
    preferences->set_graphics(
        [&gpu, &software_why] { return games::present::graphics_path(gpu.get(), software_why); });
    bool gpu_loss_told = false;
    // The frame-time readout (F3), with the stages of each picture (core/frame_stages.h); measured
    // too, for the log alone, with STARSPEED_TICK_STATS=1. Off, it costs no clock reads.
    games::present::frame_meter meter;
    bool metering = false;
    // How many ticks were run and never drawn (the readout's last lines; with
    // STARSPEED_TICK_STATS=1 also written once a second to the standard error stream). It only
    // counts.
    games::present::tick_meter ticks_meter;
    const bool tick_stats = games::present::tick_stats_wanted(std::getenv("STARSPEED_TICK_STATS"));
    const auto now_ns = [] {
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                              std::chrono::steady_clock::now().time_since_epoch())
                                              .count());
    };
    std::uint64_t tick_stats_told = 0;

    (*plat)->set_audio_source(&mixed);
    // (A pack's tunes are decoded beside the game, which they would hold up for a moment. An
    // original game keeps to what it does.)
    player.decode_in_background(!policy->pack_id().empty());
    // What changes in the settings while the game runs. (The window is left as it is until its
    // settings change: the player may have sized it by hand.)
    preferences->set_largest_scale((*plat)->largest_scale());
    preferences->set_vsync_offered(true);
    // (The graphics path is offered where the game draws on the GPU; what is chosen holds from the
    // next start.)
    if (drawing->wants_gpu())
        preferences->set_renderer_started(renderer.choice);
    preferences->set_card(gpu != nullptr);
    if (sized_by_game)
        preferences->set_largest_percent((*plat)->largest_percent());
    // (The scaling is offered in every run with a window; the aspect where the game's picture is
    // 320x200, the only one it changes. Both are taken at once.)
    preferences->set_picture_offered(true, !sized_by_game);
    // (The original games' models drawn by the GPU are offered where one can be had, which is found
    // out as the page is opened. Taken at once.)
    if (models_offered)
        preferences->set_gpu_models_offered(
            [&gpu] { return gpu != nullptr || platform::sdl_platform::gpu_likely(); });
    const auto window_of = [sized_by_game](const settings::settings& s) {
        return std::tuple{s.video.scale, s.video.fullscreen,
                          sized_by_game ? (s.video.window_percent > 0 ? s.video.window_percent : 50)
                                        : 0,
                          s.video.correct_aspect};
    };
    preferences->listen([&, window = window_of(prefs), window_of, scaling_of,
                         vsync = prefs.video.vsync,
                         device = std::pair{prefs.audio.device, prefs.audio.mt32_roms}](
                            const settings::settings& s) mutable {
        if (const auto wanted = window_of(s); wanted != window) {
            window = wanted;
            // (The aspect first: the window is sized to the shape the picture is shown in.)
            (*plat)->set_aspect(std::get<3>(wanted));
            if (!sized_by_game)
                preferences->set_largest_scale((*plat)->largest_scale());
            (*plat)->set_window(std::get<0>(wanted), std::get<1>(wanted), std::get<2>(wanted));
        }
        (*plat)->set_scaling(scaling_of(s));
        show_surface_detail(s);
        if (const std::pair wanted{s.audio.device, s.audio.mt32_roms}; wanted != device) {
            device = wanted;
            choose_device(s);
        }
        sound.set_enabled(s.audio.music, s.audio.effects);
        player.set_enabled(s.audio.music, s.audio.effects);
        (*plat)->set_volume(s.audio.volume);
        if (s.video.vsync != vsync) {
            vsync = s.video.vsync;
            (*plat)->set_vsync(vsync);
        }
    });

    // The simulation runs at a fixed rate; the screens advance once per tick.
    sim::world world{core::sim_clock{prefs.simulation.tick_rate}};
    sim::schedule schedule;
    bool running = true;
    // With --record, what the window gives the game is written down at the tick that sees it.
    input::recorder recorder;
    recorder.set_seed(random_seed);
    recorder.set_intro(request.intro);
    // (Only a pack game has the menus of controls: an original game's recording does not name
    // them.)
    recorder.set_new_menus(!policy->pack_id().empty() && preferences->values().menus.new_pages);
    recorder.set_map_turns(policy->pack_id().empty() || preferences->values().video.star_map_turns);
    std::uint64_t ticks_done = 0;
    std::uint64_t checked_at = 0;
    const auto check_recorded = [&] {
        checked_at = ticks_done;
        recorder.check(ticks_done, games::check_hash(session, [engine] {
                           return engine ? engine->state_hash() : 0;
                       }));
    };
    // (A script that holds the game up, for however long, is stopped as the player closes the
    // window. Until then nothing of the game is changed by the asking.)
    starting.reset();
    const core::script_stop stop([&plat](std::chrono::nanoseconds ran) {
        return (*plat)->quit_asked(ran >= platform::sdl_platform::keys_quit_after);
    });
    schedule.add("screens", [&](sim::world&) {
        // (A pass runs more ticks than one: none follows the one the game ended at.)
        if (!running)
            return;
        running = session.tick();
        // (A tick a script was stopped in is not one of the game's: nothing is recorded of it.)
        if (core::script_stop::stopped()) {
            running = false;
            return;
        }
        player.tick(); // (the device's driver steps here)
        ++ticks_done;
        if (!o.record.empty() && o.mark_every > 0 &&
            ticks_done % static_cast<std::uint64_t>(o.mark_every) == 0)
            recorder.mark(ticks_done, "tick" + std::to_string(ticks_done));
        // (Once a second, what a replay must come to.)
        if (!o.record.empty() && running &&
            ticks_done % static_cast<std::uint64_t>(std::max(1, prefs.simulation.tick_rate)) == 0)
            check_recorded();
        if (asked_for_refused_file(files))
            running = false;
    });
    sim::simulation simulation(world, schedule, (*host)->events());
    // The ticks are run by the clock, and a picture is drawn the part of the next tick gone by
    // when the pass read it (see `sim/display_clock.h`), or at the last tick with the drawing
    // between the ticks off.
    sim::display_clock clock(simulation, prefs.video.interpolation);

    std::vector<input::input_event> pending;
    const auto last = std::chrono::steady_clock::now();
    const auto ns_of = [](std::chrono::steady_clock::time_point t) {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count());
    };
    clock.start(ns_of(last));
    // The pacing of the pictures (see `sim/frame_pacing.h`): a pass draws only when something on
    // display may have changed, and waits for the display's refresh (vsync) or the clock.
    auto last_drawn = last;          // when the last pass that drew began to draw
    std::uint64_t last_drawn_ns = 0; // the same on the pacing's clock (0: none yet)
    bool first_pass = true;
    bool was_visible = true;
    sim::display_pacing pacing{(*plat)->vsync_working(), (*plat)->refresh_interval_ns()};
    // The display's refreshes, as the presents that waited for them tell (see
    // `sim/refresh_grid.h`): with smooth motion on and vsync working, a pass runs the simulation to
    // the refresh its picture is expected at, not to the time it woke.
    sim::refresh_grid refreshes;
    refreshes.set_period(sim::refresh_or_usual(pacing));
    // (The time the passes run the simulation to: towards the refresh, or the wake, without
    // standing still or running two refreshes at once where the grid locks or lets go.)
    sim::pass_clock run_to;
    const auto wait_for = [&now_ns](std::uint64_t until) {
        // (Slept to a millisecond before the time, and the rest yielded away: a sleep may overrun.)
        constexpr std::uint64_t yielded = 1'000'000;
        for (std::uint64_t at = now_ns(); at < until; at = now_ns()) {
            if (until - at > yielded)
                std::this_thread::sleep_for(std::chrono::nanoseconds(until - at - yielded));
            else
                std::this_thread::yield();
        }
    };
    // (How far into the next tick a picture is drawn: what moves between the ticks is drawn that
    // far between the last two. Taken from the clock's reading in this pass, just before the
    // picture.)
    const auto sub_tick = [&clock] { return clock.sub_tick(); };
    // (A present, timed: one that waited for a refresh with vsync working tells the grid when it
    // came back.)
    const auto presented = [&](auto&& present) {
        const auto began = now_ns();
        auto r = present();
        const auto ended = now_ns();
        if (pacing.vsync && sim::present_waited(began, ended, refreshes.period()))
            refreshes.presented(ended);
        return r;
    };
    // Each frame of a screen is held for the same number of refreshes on a 60 Hz display with vsync
    // where the game's policy counts its frames (an original game's cockpit), once its refreshes
    // are known (see `dos16/sim/frame_cadence.h`): a pass then presents at every refresh, the last
    // picture drawn again while a new frame waits for its refresh. (A pack game's fights are not
    // held: they are drawn at the display's rate.)
    sim::frame_cadence cadence;
    bool cadenced = false;
    content::image held; // the last picture drawn while the cadence is kept
    bool held_ready = false;
    // (The last picture is the GPU executor's, told in layers, not whole, as with the original
    // games' models drawn by the GPU: it is kept there, `held_width` pixels across.)
    bool held_by_executor = false;
    int held_width = 0;
    // (Whether the original games' models are to be drawn by the GPU, as last taken from the
    // settings, and the pixels a unit they are drawn at: 0 while they are not.)
    bool models_wanted = false;
    int models_per_unit = 0;
    // (Draws the picture and presents it, or presents the one kept again; keeps the picture drawn
    // while the cadence is kept. When the drawing ended and the picture's width are told for the
    // readout.)
    const auto draw_and_present = [&](bool fresh,
                                      std::chrono::steady_clock::time_point& after_drawing,
                                      int& width) -> core::result<void> {
        if (!fresh) {
            after_drawing = std::chrono::steady_clock::now();
            width = held_width;
            if (held_by_executor)
                return presented([&] { return (*plat)->present_again(); });
            return presented([&] { return (*plat)->present(held); });
        }
        if (on_gpu_executor) {
            // (The layer's passes are drawn by the executor: on the GPU in its own stage, or on the
            // processor in the mesh stages, both within the present's time.)
            const auto frame = session.draw_frame(sub_tick());
            after_drawing = std::chrono::steady_clock::now();
            width = frame.picture ? frame.picture->width : frame.width;
            held_ready = cadenced;
            held_by_executor = !frame.picture;
            held_width = width;
            if (held_ready && frame.picture)
                held = *frame.picture;
            return presented([&] { return (*plat)->present_frame(frame); });
        }
        const auto& frame = session.draw(sub_tick());
        after_drawing = std::chrono::steady_clock::now();
        width = frame.width;
        held_ready = cadenced;
        held_by_executor = false;
        held_width = width;
        if (held_ready)
            held = frame;
        return presented([&] { return (*plat)->present(frame); });
    };
    // The original games' models drawn by the GPU, or as the original draws them, as the settings
    // say now, and at the pixels a unit the window's size asks for. Taken between a pass's ticks
    // and its picture: the present after it tells the pointer in the new picture's pixels.
    const auto turn_models = [&] {
        const auto& video = preferences->values().video;
        if (video.gpu_models != models_wanted) {
            models_wanted = video.gpu_models;
            models_per_unit = 0;
            policy->use_gpu_models(*drawing, 0);
            preferences->set_gpu_models_failed(false);
            // (The executor stays where it was asked for by itself.)
            (*plat)->use_executor(models_wanted || (executor_asked && on_gpu_executor));
            on_gpu_executor = (*plat)->executor_active();
            gpu = (*plat)->gpu();
            gpu_loss_told = false;
            drawing->use_gpu(gpu);
            session.renew_renderer();
            session.describe_frames(on_gpu_executor);
            held_ready = false;
            refreshes.reset();
            if (models_wanted && !on_gpu_executor) {
                preferences->set_gpu_models_failed(true);
                tell("graphics: the original games' models cannot be drawn by the gpu (" +
                     (*plat)->executor_trouble() + "); they are drawn as the original draws them");
            } else if (!models_wanted) {
                tell("graphics: the original games' models drawn as the original draws them");
            }
        }
        if (!models_wanted || !on_gpu_executor)
            return;
        const auto shown = (*plat)->shown_size();
        const int per_unit = policy->gpu_models_per_unit(models_asked, shown.width, shown.height,
                                                         scaling_of(preferences->values()) ==
                                                             platform::picture_scaling::sharp);
        if (per_unit == models_per_unit)
            return;
        if (models_per_unit == 0)
            tell("graphics: the original games' models drawn by the gpu, " +
                 std::to_string(per_unit) + " pixels a unit");
        models_per_unit = per_unit;
        policy->use_gpu_models(*drawing, per_unit);
        session.renew_renderer();
        session.describe_frames(true);
        held_ready = false;
    };
    while (running) {
        pending.clear();
        if (!(*plat)->poll(pending))
            break;
        sim::loop_pass pass;
        for (const auto& e : pending) {
            pass.input = true;
            if (e.type == input::input_event::kind::button && e.code == "key:f3") {
                // (The key is the program's own: the game does not see it.)
                if (e.pressed && !e.repeat) {
                    metering = !metering;
                    meter.clear();
                    ticks_meter.clear();
                    if (!metering)
                        (*plat)->set_overlay({});
                }
                continue;
            }
            if (!o.record.empty())
                recorder.note(ticks_done, e);
            session.feed(e);
        }
        if (const auto place = session.take_pointer_place())
            (*plat)->place_pointer(place->first, place->second);
        (*plat)->set_mouse_captured(session.captures_mouse());

        const auto now = std::chrono::steady_clock::now();
        // (The setting is taken at once, as it is changed on the Display page.)
        clock.set_between_ticks(preferences->values().video.interpolation);
        // (The time the simulation was advanced to, on the pacing's clock: the refresh the picture
        // is expected at, where it is known and smooth motion is on, else the time the pass woke;
        // never back, and moved over a few passes where that jumps.)
        const auto woke = ns_of(now);
        const auto advanced_to = run_to.next(
            woke, sim::drawn_time(refreshes, clock.between_ticks() && pacing.vsync, woke),
            refreshes.period());
        const int ticks_run = clock.pass(advanced_to);
        // (An executor given up with its device still sound, as over a picture too large for it:
        // the GPU is let go, and the painters draw on the processor from here on.)
        if (on_gpu_executor && !(*plat)->executor_active() && !(*plat)->gpu_lost()) {
            software_why = core::tr("main.picture_too_large");
            gpu.reset();
            drawing->use_gpu(nullptr);
            preferences->set_card(false);
        }
        if (gpu && !gpu_loss_told && gpu->lost()) {
            gpu_loss_told = true;
            preferences->set_card(false);
            std::fprintf(stderr, "graphics: the GPU was lost; drawing with the software painter\n");
            if (on_gpu_executor)
                std::fprintf(stderr, "graphics: %s; %s\n", (*plat)->executor_trouble().c_str(),
                             games::present::executor_words(false).c_str());
        }
        if (on_gpu_executor && !(*plat)->executor_active()) {
            // (The executor failed: the frames are made in software, as without it. Where the
            // device was not lost, the executor was given up: said here, once.)
            // The original games' models are drawn as the original draws them from here on.
            on_gpu_executor = false;
            session.describe_frames(false);
            if (models_per_unit > 0) {
                models_per_unit = 0;
                policy->use_gpu_models(*drawing, 0);
                session.renew_renderer();
                preferences->set_gpu_models_failed(true);
                held_ready = false;
                tell("graphics: the original games' models are drawn as the original draws them");
            }
            if (!gpu_loss_told)
                std::fprintf(stderr, "graphics: %s; %s\n", (*plat)->executor_trouble().c_str(),
                             games::present::executor_words(false).c_str());
        }
        if (models_offered)
            turn_models();
        pass.ticks_run = ticks_run;
        pass.window_changed = (*plat)->take_window_changed();
        pass.visible = (*plat)->window_visible();
        // (A window that can be seen again is drawn at once.)
        if (pass.visible && !was_visible)
            pass.window_changed = true;
        was_visible = pass.visible;
        // (Only where pictures are drawn between the ticks: otherwise they would be the same.)
        pass.moves_between_ticks = clock.between_ticks() && session.moves_between_ticks();
        pass.first = std::exchange(first_pass, false);
        // (Vsync may be switched in the settings, and the window moved to another display.)
        pacing.vsync = (*plat)->vsync_working();
        if (pass.window_changed)
            pacing.refresh_ns = (*plat)->refresh_interval_ns();
        // (The refreshes are found again after vsync is turned off or on another display; a window
        // hidden or covered for long lets the grid go stale, and the first present after that
        // starts it again.)
        if (!pacing.vsync)
            refreshes.reset();
        refreshes.set_period(sim::refresh_or_usual(pacing));
        // (The cadence only where the display's rate is known to be 60 Hz: an unknown one, taken
        // as 60 Hz for the pacing, is not held.)
        const auto made = policy->cadence_frames(session);
        cadenced = made && pass.visible && pacing.vsync && refreshes.locked(woke) &&
                   sim::held_refreshes(pacing.refresh_ns) > 0;
        if (!cadenced) {
            cadence.reset();
            held_ready = false;
        } else {
            pass.moves_between_ticks = true; // (a picture at every refresh)
        }
        const bool draws = sim::pass_draws(pass);
        // (Whether the pass draws a new picture, or presents the one kept again.)
        const bool fresh =
            !draws || !cadenced ||
            cadence.draws_new(refreshes.refresh_number(woke), *made, session.on_display()) ||
            !held_ready;

        if (draws && (metering || tick_stats)) {
            // (Measured for the readout, or for the log alone: the stages of the picture too.)
            const auto since_drawn =
                std::chrono::duration_cast<std::chrono::nanoseconds>(now - last_drawn);
            last_drawn = now;
            last_drawn_ns = now_ns();
            const auto after_simulation = std::chrono::steady_clock::now();
            core::stages_begin();
            int picture_width = 0;
            std::chrono::steady_clock::time_point after_drawing;
            const auto r = draw_and_present(fresh, after_drawing, picture_width);
            if (!r) {
                core::stages_end();
                std::fprintf(stderr, "%s\n", r.error().message.c_str());
                return 1;
            }
            const auto stages = core::stages_end();
            const auto after_present = std::chrono::steady_clock::now();
            const auto ns = [](auto from, auto to) {
                return static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(to - from).count());
            };
            meter.add(static_cast<std::uint64_t>(now.time_since_epoch().count()),
                      static_cast<std::uint64_t>(since_drawn.count()), ns(now, after_simulation),
                      ns(after_simulation, after_drawing), ns(after_drawing, after_present),
                      stages);
            // (For the log alone, without the readout, the ticks are counted below.)
            if (metering) {
                ticks_meter.add(
                    static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                                   after_present.time_since_epoch())
                                                   .count()),
                    ticks_run);
                std::vector<std::string> lines;
                auto text =
                    meter.text_lines(games::present::graphics_path(gpu.get(), software_why) + "\n" +
                                     games::present::executor_words(on_gpu_executor));
                if (const auto more = ticks_meter.text_lines(); !more.empty())
                    text += "\n" + more;
                text += "\n" + games::present::pacing_words(preferences->values().video.vsync,
                                                            pacing.vsync);
                // (A line is cut to the picture's width: the readout's letters are 8 pixels wide.)
                const std::size_t across =
                    picture_width > 16 ? static_cast<std::size_t>(picture_width - 8) / 8 : 1;
                for (std::size_t from = 0; from < text.size();) {
                    const auto to = text.find('\n', from);
                    lines.push_back(games::present::ellipsize(
                        std::string_view(text).substr(
                            from, to == std::string::npos ? std::string::npos : to - from),
                        across));
                    from = to == std::string::npos ? text.size() : to + 1;
                }
                (*plat)->set_overlay(std::move(lines));
            }
        } else if (draws) {
            last_drawn = now;
            last_drawn_ns = now_ns();
            std::chrono::steady_clock::time_point after_drawing;
            int picture_width = 0;
            const auto r = draw_and_present(fresh, after_drawing, picture_width);
            if (!r) {
                std::fprintf(stderr, "%s\n", r.error().message.c_str());
                return 1;
            }
        }
        if (tick_stats) {
            const auto at = now_ns();
            if (!metering && draws)
                ticks_meter.add(at, ticks_run);
            if (at - tick_stats_told >= 1'000'000'000) {
                tick_stats_told = at;
                if (!ticks_meter.empty())
                    std::fprintf(stderr, "%s, %s\n", ticks_meter.log_line().c_str(),
                                 games::present::pacing_words(preferences->values().video.vsync,
                                                              pacing.vsync)
                                     .c_str());
                if (const auto stages = meter.stages_log_line(); !stages.empty())
                    std::fprintf(stderr, "%s\n", stages.c_str());
            }
        }
        wait_for(sim::wait_until(
            pacing, draws, pass.moves_between_ticks, now_ns(),
            sim::next_tick_wall(refreshes, clock.between_ticks() && pacing.vsync, woke, advanced_to,
                                static_cast<std::uint64_t>(simulation.until_next_tick().count())),
            last_drawn_ns));
    }
    if (!o.record.empty()) {
        if ((checked_at != ticks_done || ticks_done == 0) && !core::script_stop::stopped())
            check_recorded();
        const auto written =
            record_files.finish(input::recording_text(recorder.finish(ticks_done)));
        if (!written) {
            std::fprintf(stderr, "%s\n", written.error().message.c_str());
            return 1;
        }
        if (*written)
            std::fputs(
                core::tr("main.camera_file_recording_before_one", {(*written)->string()}).c_str(),
                stdout);
    }
    return 0;
#else
    if (o.film) {
        std::fputs(core::tr("main.copy_program_built_without_sdl3").c_str(), stderr);
        return 1;
    }
    if (!o.video.empty())
        return launcher::make_video({session, *drawing}, video);
    std::fputs(core::tr("main.build_has_no_window_support").c_str(), stderr);
    return 1;
#endif
}

} // namespace

/// Takes the program's words from the files beside it, in the language asked for. A run that is
/// recorded, replayed or measured keeps the English built in: it is to come out the same on every
/// machine.
void take_words(int argc, char** argv) {
    std::string language;
    for (int i = 1; i < argc; ++i) {
        const std::string_view given = argv[i];
        if (given == "--record" || given == "--replay" || given.starts_with("--benchmark"))
            return;
        if (given == "--language" && i + 1 < argc)
            language = argv[i + 1];
    }
    for (const auto& wrong :
         core::load_words({core::program_folder() / "lang"}, core::language_asked(language)))
        std::fprintf(stderr, "%s\n", wrong.c_str());
}

int main(int argc, char** argv) {
    take_words(argc, argv);
    const int status = launch(argc, argv);
    // (A run with no window whose own limit ended a script did not do all it was asked.)
    return files_refused ? 3 : status == 0 && core::tool_script_limit_reached() ? 1 : status;
}
