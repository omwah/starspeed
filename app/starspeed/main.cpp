// starspeed: the launcher. Detects the player's copy of the game, loads its pack, and runs it.
//
//   starspeed --data <game-dir> [--save-dir <dir>] [--mods <dir>] [--scale N] [--settings <file>]
//   starspeed --data <game-dir> --keys key:return,key:down --shot out.png     (no window)
//
// The headless form feeds the listed keys to the game, one per tick, and writes the final
// screen as a PNG: useful for documentation and for checking a build on a machine with no display.
#include "core/sim_clock.h"
#include "formats/modern/png.h"
#include "games/common/controls/catalog.h"
#include "games/common/session.h"
#include "audio/mt32_roms.h"
#include "audio/mt32_synth.h"
#include "audio/opl_synth.h"
#include "audio/sound_switch.h"
#include "games/hyperspeed/hyperspeed_game.h"
#include "games/hyperspeed/hyperspeed_sound.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "import/detect.h"
#include "games/lightspeed/lightspeed_sound.h"
#include "settings/settings.h"
#include "settings/settings_file.h"
#include "games/common/preferences.h"
#include "sim/simulation.h"
#include "ext/mod_discovery.h"
#include "games/common/old_names.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef STARSPEED_HAVE_SDL
#include "platform/sdl_platform.h"
#endif

using namespace starspeed;
namespace fs = std::filesystem;

namespace {

constexpr int startup_tune = 2; ///< Hyperspeed's first sound effect: the tune under its opening

struct options {
    fs::path data;
    fs::path save_dir;
    fs::path mods_dir;                   // --mods DIR: data mods layered over the game's files (default: ./mods if it exists)
    fs::path settings_file;
    fs::path shot;
    std::vector<std::string> keys;
    int scale = 0;                       // 0: from settings
    std::string flight_controls;         // --flight-controls NAME: empty, from settings
    int fight_species = 0, fight_level = 2; // --fight SPECIES[:LEVEL]: start in a practice fight
    fs::path import_sav;                 // --import-sav FILE: start from a saved game of the original
    bool ending = false;                 // --ending: show the end of the game
    bool approach = false;               // --approach: nobody has fired yet
    bool intro = true;                   // the logos before the title (--no-intro: without)
    bool intro_asked = false;            // --intro: also in a headless run
    bool no_sound = false;               // --no-sound: no sound device is opened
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

fs::path default_save_dir() {
    if (const char* xdg = std::getenv("XDG_DATA_HOME"))
        return fs::path(xdg) / "starspeed";
    if (const char* home = std::getenv("HOME"))
        return fs::path(home) / ".local" / "share" / "starspeed";
    if (const char* appdata = std::getenv("APPDATA"))
        return fs::path(appdata) / "starspeed";
    return fs::path("saves");
}

int usage() {
    std::fprintf(
        stderr,
        "usage: starspeed --data <game-dir> [--save-dir <dir>] [--mods <dir>] [--scale N] [--settings <file>]\n"
        "                 [--fight SPECIES[:LEVEL]]   (a practice fight against species 2..18, or 2..30 in Hyperspeed)\n"
        "                 [--approach]             (with --fight: start before anyone has fired)\n"
        "                 [--flight-controls NAME] (the control layer of the fights)\n"
        "                 [--import-sav FILE]      (start from a saved game of the original)\n"
        "                 [--ending]               (show the end of the game)\n"
        "                 [--no-intro | --intro]   (the logos at the start; not shown in a headless run unless asked)\n"
        "                 [--no-sound]             (open no sound device)\n"
        "       starspeed --controls   (list the actions and their default keys, as Markdown)\n"
        "       starspeed --data <game-dir> --keys <code,code,...> --shot <file.png>   "
        "(headless)\n");
    return 2;
}

/// The player's sound devices.
struct sound_setup {
    const vfs::vfs& files;
    bool hyperspeed;
    std::chrono::nanoseconds tick_period;
    fs::path game_dir;

    /// The folders searched for the MT-32's ROMs: the one the settings name, the program's own data folder's
    /// `mt32-roms`, and the game's.
    std::vector<fs::path> rom_folders(const std::string& named) const {
        fs::path first = named;
        if (const char* home = std::getenv("HOME"); home && named.starts_with("~/"))
            first = fs::path(home) / named.substr(2);
        return {first, default_save_dir() / "mt32-roms", game_dir};
    }

    /// Why there can be no MT-32 sound, in a few words; empty when there can.
    std::string mt32_missing(const std::string& named) const {
        if (!audio::mt32_available())
            return "MT-32 not built";
        if (!files.exists("rsound.lt"))
            return "no MT-32 driver";
        if (!audio::find_mt32_roms(rom_folders(named)))
            return "no MT-32 ROMs";
        return {};
    }

    audio::sound_device adlib(std::string& error) const {
        auto synth = std::make_shared<audio::opl_synth>();
        auto driver = hyperspeed ? games::hyperspeed::make_sound_driver(files, *synth, tick_period, error)
                                 : games::lightspeed::make_sound_driver(files, *synth, tick_period, error);
        if (!driver)
            return {};
        return {std::move(synth), std::move(driver)};
    }

    audio::sound_device mt32(const std::string& named, int sample_rate, std::string& error) const {
        const auto roms = audio::find_mt32_roms(rom_folders(named));
        if (!roms) {
            error = audio::mt32_available() ? "no complete set of MT-32 ROMs found" : "this build has no MT-32 synthesiser";
            return {};
        }
        std::shared_ptr<audio::mt32_synth> synth = audio::mt32_synth::create(*roms, sample_rate, error);
        if (!synth)
            return {};
        auto driver = hyperspeed ? games::hyperspeed::make_mt32_driver(files, *synth, tick_period, error)
                                 : games::lightspeed::make_mt32_driver(files, *synth, tick_period, error);
        if (!driver)
            return {};
        std::fprintf(stderr, "MT-32 sound (%s from %s)\n", roms->name.c_str(),
                     roms->control.front().parent_path().string().c_str());
        return {std::move(synth), std::move(driver)};
    }

    /// Puts the device the settings ask for into `out`; AdLib stands in for an MT-32 that cannot be had, and the
    /// answer is then false.
    bool choose(const settings::settings& s, int sample_rate, audio::sound_switch& out) const {
        std::string error;
        if (s.audio.device == "mt32") {
            if (auto device = mt32(s.audio.mt32_roms, sample_rate, error); device.driver) {
                out.use(std::move(device));
                return true;
            }
            std::fprintf(stderr, "warning: no MT-32 sound (%s); using AdLib\n", error.c_str());
        }
        auto device = adlib(error);
        if (!device.driver)
            std::fprintf(stderr, "warning: no sound (%s)\n", error.c_str());
        out.use(std::move(device));
        return s.audio.device != "mt32";
    }
};

bool parse_args(int argc, char** argv, options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "--data" && (v = value()))
            o.data = v;
        else if (a == "--save-dir" && (v = value()))
            o.save_dir = v;
        else if (a == "--mods" && (v = value()))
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
        else if (a == "--ending")
            o.ending = true;
        else if (a == "--approach")
            o.approach = true;
        else if (a == "--no-intro")
            o.intro = false;
        else if (a == "--intro")
            o.intro_asked = true;
        else if (a == "--no-sound")
            o.no_sound = true;
        else if (a == "--flight-controls" && (v = value()))
            o.flight_controls = v;
        else if (a == "--scale" && (v = value()))
            o.scale = std::atoi(v);
        else
            return false;
    }
    return !o.data.empty();
}

int run_headless(games::session& session, const options& o) {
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
        std::fprintf(stderr, "cannot write %s\n", o.shot.string().c_str());
        return 1;
    }
    std::printf("wrote %s\n", o.shot.string().c_str());
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--controls") {
        std::fputs(games::ui::controls_markdown().c_str(), stdout);
        return 0;
    }
    options o;
    if (!parse_args(argc, argv, o))
        return usage();
    if (o.save_dir.empty())
        o.save_dir = default_save_dir();

    // The settings: the file named, else the user's own if there is one. A named file that does not parse ends the
    // program; the user's own is passed over (and left alone), so that a slip in it does not lock the game up.
    settings::settings prefs;
    const fs::path settings_path = o.settings_file.empty() ? settings::default_settings_file() : o.settings_file;
    if (std::error_code ec; !o.settings_file.empty() || fs::exists(settings_path, ec)) {
        std::ifstream in(settings_path);
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        auto parsed = settings::parse_settings(text);
        if (parsed)
            prefs = std::move(*parsed);
        else {
            std::fprintf(stderr, "%s: %s\n", settings_path.string().c_str(), parsed.error().message.c_str());
            if (!o.settings_file.empty())
                return 1;
            std::fprintf(stderr, "warning: the settings file is not used\n");
        }
    }
    if (o.scale > 0)
        prefs.video.scale = o.scale;
    if (!o.flight_controls.empty())
        prefs.controls.flight = o.flight_controls;
    // (A run that only draws a picture changes no one's settings.)
    const auto preferences = std::make_shared<games::preferences>(prefs, o.shot.empty() ? settings_path : fs::path());

    auto source = vfs::directory_source::open(o.data);
    if (!source) {
        std::fprintf(stderr, "%s\n", source.error().message.c_str());
        return 1;
    }
    vfs::vfs files;
    files.mount("game", std::move(*source));
    // The player's mods: their files shadow the game's (see docs/modding). Which game it is decides which of them
    // load, so it is asked of the game's own files first (files that hold no game are reported below).
    ext::builtin_names builtins;
    for (const auto& module : games::builtin_modules())
        builtins.known.emplace_back(module.id);
    if (const auto game = import::detect_game(files))
        builtins.running = {std::string(games::common_module_id), game->build->module_id};
    else
        builtins.running = builtins.known;
    const auto mods = ext::find_player_mods(o.mods_dir.empty() ? fs::path("mods") : o.mods_dir, prefs.enabled_mods,
                                            games::old_names::files, builtins);
    if (!mods) {
        std::fprintf(stderr, "mods: %s\n", mods.error().message.c_str());
        return 1;
    }
    if (const auto mounted = ext::mount_player_mods(files, *mods); !mounted) {
        std::fprintf(stderr, "mods: %s\n", mounted.error().message.c_str());
        return 1;
    }
    for (const auto& mod : mods->left_out)
        std::fprintf(stderr, "mod left out: %s %s\n", mod.id.c_str(), mod.reason.c_str());
    for (const auto& mod : mods->mods) {
        std::fprintf(stderr, "mod: %s\n", mod.manifest.id.c_str());
        if (mod.manifest.api != 1)
            std::fprintf(stderr, "warning: mod %s: its mod.toml should say 'api = 1', which will be required\n",
                         mod.manifest.id.c_str());
    }
    // Which game it is.
    auto host = games::host::game_host::open(files);
    if (!host) {
        std::fprintf(stderr, "%s\n", host.error().message.c_str());
        return 1;
    }
    if (auto loaded = (*host)->load_modules(games::builtin_modules(), *mods); !loaded) {
        std::fprintf(stderr, "%s\n", loaded.error().message.c_str());
        return 1;
    }
    for (const auto& id : (*host)->skipped())
        std::fprintf(stderr, "mod %s: only data mods can be loaded so far; its code is skipped\n", id.c_str());
    games::common::campaign* game = nullptr;
    games::hyperspeed::hyperspeed_game* hyper = nullptr;
    if ((*host)->detected().build->game == import::game_id::hyperspeed) {
        auto loaded = games::hyperspeed::hyperspeed_game::load(files, o.save_dir, (*host)->random());
        if (!loaded) {
            std::fprintf(stderr, "%s\n", loaded.error().message.c_str());
            return 1;
        }
        auto* const campaign = (*loaded)->engine();
        hyper = (*host)->keep(std::move(*loaded), campaign);
    } else {
        auto loaded = games::common::campaign::load(files, o.save_dir, (*host)->random());
        if (!loaded) {
            std::fprintf(stderr, "%s\n", loaded.error().message.c_str());
            return 1;
        }
        auto* const campaign = loaded->get();
        game = (*host)->keep(std::move(*loaded), campaign);
    }

    // The campaign either game runs on (null: this copy of Hyperspeed lacks what it needs).
    auto* engine = (*host)->campaign();
    if (engine && !engine->has_cockpit()) {
        std::fprintf(stderr, "this copy of the game lacks the files the cockpit is drawn from\n");
        return 1;
    }
    if (engine)
        engine->use_services((*host)->services());
    if (engine)
        engine->use_events((*host)->events());
    if (engine)
        engine->use_game_data((*host)->data());
    if (engine)
        engine->set_player_mods((*host)->player_mod_records());
    if (engine)
        engine->set_flight_layers((*host)->flight_layers());
    if (engine)
        engine->set_preferences(preferences);
    if (engine)
        (*host)->random().seed(static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()));

    if (!(*host)->flight_layers().find(prefs.controls.flight))
        std::fprintf(stderr, "warning: there is no flight control layer '%s'; the original's is used\n",
                     prefs.controls.flight.c_str());

    auto bindings = games::ui::default_bindings();
    bindings.apply_overrides(prefs.binding_overrides);
    for (const auto& [action, codes] : prefs.binding_overrides.all()) {
        const auto& known = games::ui::binding_table();
        if (std::none_of(known.begin(), known.end(),
                         [&](const auto& e) { return e.action == action; }))
            std::fprintf(stderr, "warning: the settings bind '%s', which is not an action (see docs/controls.md)\n",
                         action.c_str());
    }
    for (const auto& clash : games::ui::binding_conflicts(bindings))
        std::fprintf(stderr, "warning: %s\n", clash.c_str());
    games::session session(hyper ? hyper->font() : game->font(), std::move(bindings),
                           hyper ? hyper->engine()->cockpit_font() : game->cockpit_font());
    session.set_preferences(preferences);
    session.screens().push(hyper ? hyper->make_title_screen() : game->make_title_screen());
    if (hyper && o.fight_species == 0 && o.import_sav.empty() && !o.ending)
        if (auto menu = hyper->make_options_menu()) // (the menu the credits lead to, also with no intro)
            session.screens().push(std::move(menu));
    if (o.intro && o.fight_species == 0 && o.import_sav.empty() && !o.ending && (o.shot.empty() || o.intro_asked)) {
        // (The screens stack: the logos play first, then the movie, then the title.)
        if (hyper) {
            if (auto opening = hyper->make_opening())
                session.screens().push(std::move(opening));
        } else {
            if (auto opening = game->make_opening())
                session.screens().push(std::move(opening));
            if (auto intro = game->make_intro())
                session.screens().push(std::move(intro));
        }
    }
    if ((!o.import_sav.empty() || o.ending || o.fight_species != 0) && !engine) {
        std::fprintf(stderr, "this copy of the game lacks what that needs\n");
        return 1;
    }
    if (!o.import_sav.empty()) {
        auto chart = engine->import_original_save(o.import_sav);
        if (!chart) {
            std::fprintf(stderr, "cannot read %s: %s\n", o.import_sav.string().c_str(),
                         chart.error().message.c_str());
            return 1;
        }
        session.screens().push(std::move(*chart));
    }
    if (o.ending) {
        (void)engine->start_new_game(1);
        auto ending = engine->make_ending();
        if (!ending) {
            std::fprintf(stderr, "this copy of the game lacks what the ending needs\n");
            return 1;
        }
        session.screens().push(std::move(ending));
    }
    if (o.fight_species != 0) {
        auto fight = engine->make_combat(o.fight_species, o.fight_level, o.approach);
        if (!fight) {
            std::fprintf(stderr, "no practice fight against species %d here\n", o.fight_species);
            return 1;
        }
        session.screens().push(std::move(fight));
    }

    if (!o.shot.empty())
        return run_headless(session, o);

#ifdef STARSPEED_HAVE_SDL
    // The sound: the original's AdLib driver on an OPL2 synthesiser, or its MT-32 driver on an MT-32 one, stepped by
    // the simulation. (These outlive the platform, which pulls its audio from the switch.)
    platform::platform_config pc;
    const sound_setup devices{files, hyper != nullptr,
                              std::chrono::nanoseconds(1'000'000'000 / std::max(1, prefs.simulation.tick_rate)),
                              o.data};
    audio::sound_switch sound;
    sound.set_enabled(prefs.audio.music, prefs.audio.effects);
    preferences->set_mt32_missing(devices.mt32_missing(prefs.audio.mt32_roms));
    pc.sound = !o.no_sound;
    const auto choose_device = [&](const settings::settings& s) {
        if (o.no_sound)
            return; // (the switch stays empty: nothing is synthesised)
        // (One that has everything it needs and still does not start is not offered again.)
        if (!devices.choose(s, pc.sample_rate, sound) && preferences->mt32_missing().empty())
            preferences->set_mt32_missing("MT-32 failed");
    };
    choose_device(prefs);
    session.set_sound(&sound);
    // Hyperspeed's own start-up tune is playing from the first moment (under the logos).
    if (hyper && prefs.audio.sound)
        sound.play(startup_tune);

    pc.title = "starspeed";
    pc.scale = prefs.video.scale;
    pc.fullscreen = prefs.video.fullscreen;
    auto plat = platform::sdl_platform::create(pc);
    if (!plat) {
        std::fprintf(stderr, "%s\n", plat.error().message.c_str());
        return 1;
    }

    (*plat)->set_audio_source(&sound);
    // What changes in the settings while the game runs. (The window is left as it is until its settings change: the
    // player may have sized it by hand.)
    preferences->set_largest_scale((*plat)->largest_scale());
    preferences->listen([&, window = std::pair{prefs.video.scale, prefs.video.fullscreen},
                         device = std::pair{prefs.audio.device, prefs.audio.mt32_roms}](
                            const settings::settings& s) mutable {
        if (const std::pair wanted{s.video.scale, s.video.fullscreen}; wanted != window) {
            window = wanted;
            (*plat)->set_window(wanted.first, wanted.second);
        }
        if (const std::pair wanted{s.audio.device, s.audio.mt32_roms}; wanted != device) {
            device = wanted;
            choose_device(s);
        }
        sound.set_enabled(s.audio.music, s.audio.effects);
        (*plat)->set_volume(s.audio.volume);
    });

    // The simulation runs at a fixed rate; the screens advance once per tick.
    sim::world world{core::sim_clock{prefs.simulation.tick_rate}};
    sim::schedule schedule;
    bool running = true;
    schedule.add("screens", [&](sim::world&) {
        running = session.tick();
        sound.tick();
    });
    sim::simulation simulation(world, schedule, (*host)->events());

    std::vector<input::input_event> pending;
    auto last = std::chrono::steady_clock::now();
    while (running) {
        pending.clear();
        if (!(*plat)->poll(pending))
            break;
        for (const auto& e : pending)
            session.feed(e);
        if (const auto place = session.take_pointer_place())
            (*plat)->place_pointer(place->first, place->second);
        (*plat)->set_mouse_captured(session.captures_mouse());

        const auto now = std::chrono::steady_clock::now();
        simulation.advance(std::chrono::duration_cast<std::chrono::nanoseconds>(now - last));
        last = now;

        if (auto r = (*plat)->present(session.draw()); !r) {
            std::fprintf(stderr, "%s\n", r.error().message.c_str());
            return 1;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return 0;
#else
    std::fprintf(stderr,
                 "this build has no window support (SDL3 was not found); use --keys and --shot\n");
    return 1;
#endif
}
