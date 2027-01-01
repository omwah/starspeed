#include "studio/window/stage.h"

#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "audio/sound_driver.h"
#include "ext/mod_discovery.h"
#include "games/builtin_modules.h"
#include "games/common/audio/cue_names.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/front_end.h"
#include "games/common/host/game_host.h"
#include "games/common/host/run_policy.h"
#include "games/common/old_names.h"
#include "games/common/preferences.h"
#include "games/common/present/presentation.h"
#include "games/common/session.h"
#include "games/common/ui/screen.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/scene3d/scene3d_track.h"
#include "settings/settings.h"
#include "studio/core/held_game.h"
#include "studio/core/sprite_make.h"
#include "studio/core/star_map.h"
#include "studio/core/strings.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <random>
#include <system_error>

namespace starspeed::studio {

namespace fs = std::filesystem;

namespace {

/// The seed `render` draws with (core/preview.cpp).
constexpr std::uint32_t seed = 1;

/// The scripts under the folder `real` of a pack at `root`, into `out`: where each is (from `at`)
/// and the pack's own file it is. A link is followed where it stays inside the pack, as the game
/// follows it; `above` are the folders gone through, so that none is gone round for ever.
void find_scripts(const fs::path& root, const fs::path& real, const fs::path& at,
                  std::vector<fs::path>& above, const std::string& entry,
                  std::map<fs::path, std::string>& out) {
    const auto name_of = [](const fs::path& path) {
        const auto text = path.generic_u8string();
        return std::string(text.begin(), text.end());
    };
    above.push_back(real);
    std::error_code error;
    for (fs::directory_iterator it(real, error), end; !error && it != end; it.increment(error)) {
        std::error_code unread;
        const auto to = fs::canonical(it->path(), unread);
        const auto inside = to.lexically_relative(root);
        if (unread || inside.empty() || *inside.begin() == "..")
            continue;
        const auto here = at / it->path().filename();
        if (fs::is_directory(to, unread)) {
            if (!name_of(it->path().filename()).starts_with(".") &&
                std::ranges::find(above, to) == above.end())
                find_scripts(root, to, here, above, entry, out);
        } else if (fs::is_regular_file(to, unread) &&
                   (name_of(here).ends_with(".lua") || name_of(here) == entry)) {
            out[here] = name_of(inside);
        }
    }
    above.pop_back();
}

/// Where a script is changed and not yet saved, puts the pack's scripts as the project has them in
/// the folder `into`, and has the game run them from there: it reads its own scripts from a folder,
/// not through the mounted files, so a timeline not yet saved would not be seen.
core::result<void> run_held_scripts(const project& pack, const vfs::vfs& files,
                                    const fs::path& into, ext::player_mods& mods) {
    bool changed = false;
    std::map<fs::path, std::string> scripts;
    for (const auto& path : pack.unsaved() ? pack.files() : std::vector<std::string>{}) {
        if (!path.ends_with(".lua"))
            continue;
        const fs::path at(std::u8string(path.begin(), path.end()));
        const auto held = pack.read(path), saved = read_text(pack.dir() / at);
        if (!held || !saved)
            return std::unexpected(!held ? held.error() : saved.error());
        changed = changed || *held != *saved;
        scripts[at] = path;
    }
    if (!changed)
        return {};
    std::vector<std::string_view> modules;
    for (const auto& module : games::builtin_modules())
        if (module.for_packs)
            modules.push_back(module.id);
    const auto manifest = games::pack::read_manifest(files, modules);
    if (!manifest)
        return std::unexpected(manifest.error());
    std::error_code error;
    std::vector<fs::path> above;
    if (const auto root = fs::canonical(pack.dir(), error); !error)
        find_scripts(root, root, {}, above, manifest->script, scripts);
    fs::create_directories(into, error);
    for (const auto& [at, path] : scripts) {
        const auto text = pack.read(path);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            continue;
        const fs::path file = into / at;
        fs::create_directories(file.parent_path(), error);
        std::ofstream out(file, std::ios::binary);
        out << **text;
        if (!out.flush())
            return core::fail(core::errc::io, tr("error.no_temporary_folder"));
    }
    auto script = games::pack::own_script_mod(into, *manifest);
    if (!script)
        return std::unexpected(script.error());
    std::erase_if(mods.mods, [](const ext::found_mod& mod) { return mod.own_script; });
    return games::pack::add_own_script(mods, std::move(*script));
}

} // namespace

struct stage::state {
    fs::path own; ///< a folder for the saved games the game may write and for the scripts as the
                  ///< project has them, taken away at the end
    vfs::vfs files;
    std::shared_ptr<games::preferences> preferences;
    std::unique_ptr<games::host::game_host> host;
    games::present::presentation* drawing = nullptr;
    games::common::campaign* engine = nullptr;
    input::bindings bindings;
    // The game's sounds, mixed here as the launcher mixes them (with no device of an original
    // game's beneath, so a tune made for the MT-32 alone plays from its other sources). Declared
    // before the session: its screens stop what they started as they go.
    audio::silent_driver silent;
    audio::mixer mixed{nullptr};
    std::unique_ptr<audio::cue_player> player;
    audio_sink sink;
    std::vector<std::int16_t> samples;
    int frames_over = 0; ///< seventieths of a frame not yet rendered
    std::unique_ptr<games::session> session;
    std::string name, args;
    std::vector<int> answers;
    stage::screen_maker maker; ///< what is on the stage, where it is not a scene
    std::int64_t at = -1;
    bool ended = false;
    bool drawn = false;
    content::image picture;
    std::optional<stage_viewpoint> outside; ///< (see `look_from`)

    /// The 3D scene on the stage (null: none).
    games::scene3d::screen* shown_scene() {
        return session ? dynamic_cast<games::scene3d::screen*>(session->screens().top()) : nullptr;
    }
    /// Gives the scene the viewpoint asked for, before a picture is drawn.
    void apply_viewpoint();

    ~state() {
        if (session)
            while (!session->screens().empty())
                session->screens().pop();
        session.reset();
        if (drawing)
            drawing->use_gpu(nullptr);
        host.reset();
        std::error_code ignored;
        if (!own.empty())
            fs::remove_all(own, ignored);
    }

    core::result<void> load(const project& pack, std::shared_ptr<render::gpu_surface> gpu,
                            const std::string& lights);
    core::result<void> start();
    void sound_a_tick();
};

/// A tick of the sound: rendered always (so that tunes and fades move on), handed on where heard.
void stage::state::sound_a_tick() {
    player->tick();
    constexpr int ticks = 70;
    const int frames = (preview_rate + frames_over) / ticks;
    frames_over = (preview_rate + frames_over) % ticks;
    samples.resize(static_cast<std::size_t>(frames) * 2);
    mixed.render(samples, preview_rate);
    if (sink)
        sink(samples);
}

namespace {

std::array<std::int64_t, 3> whole_units(const stage_point& at) {
    return {std::llround(at[0]), std::llround(at[1]), std::llround(at[2])};
}

games::scene3d::vec64 fine_units(const stage_point& at) {
    const auto whole = whole_units(at);
    return {whole[0] * 256, whole[1] * 256, whole[2] * 256};
}

stage_point units_of(std::int64_t x, std::int64_t y, std::int64_t z) {
    return {static_cast<double>(x) / 256, static_cast<double>(y) / 256,
            static_cast<double>(z) / 256};
}

/// The eye of a viewpoint outside the scene's cameras.
games::combat::wide::free_eye eye_of(const stage_viewpoint& from_point) {
    namespace wide = games::combat::wide;
    const auto from = fine_units(from_point.eye), to = fine_units(from_point.aim);
    const auto way = games::scene3d::facing_toward(from, to);
    wide::free_eye eye;
    eye.viewer = 0;
    eye.at = {static_cast<std::int32_t>(from.x), static_cast<std::int32_t>(from.y),
              static_cast<std::int32_t>(from.z)};
    if (way)
        eye.facing = wide::from_angles((*way)[0], (*way)[1], 0);
    return eye;
}

/// What stands at `at` and faces `facing`, in whole units.
stage_frame frame_of(const games::scene3d::vec64& at, const games::combat::wide::mat& facing) {
    stage_frame out;
    out.origin = units_of(at.x, at.y, at.z);
    constexpr std::int64_t reach = 4096 * 256;
    const auto axis = [&](games::scene3d::vec64 offset) {
        const auto to = games::scene3d::in_axes_of(at, facing, offset);
        const stage_point p = units_of(to.x - at.x, to.y - at.y, to.z - at.z);
        return stage_point{p[0] / 4096, p[1] / 4096, p[2] / 4096};
    };
    out.right = axis({reach, 0, 0});
    out.ahead = axis({0, reach, 0});
    out.up = axis({0, 0, reach});
    return out;
}

} // namespace

void stage::state::apply_viewpoint() {
    auto* const scene = shown_scene();
    if (!scene)
        return;
    if (!outside) {
        scene->scene().look_from(std::nullopt, 0);
        return;
    }
    scene->scene().look_from(eye_of(*outside), outside->fov);
}

core::result<void> stage::state::load(const project& pack, std::shared_ptr<render::gpu_surface> gpu,
                                      const std::string& lights) {
    std::random_device random;
    std::error_code error;
    for (int tries = 0; tries < 64 && own.empty(); ++tries) {
        const fs::path at_path =
            fs::temp_directory_path(error) / ("starspeed-studio-stage-" + std::to_string(random()));
        if (fs::create_directory(at_path, error))
            own = at_path;
    }
    if (own.empty())
        return core::fail(core::errc::io, tr("error.no_temporary_folder"));

    auto source = vfs::directory_source::open(pack.dir());
    if (!source)
        return std::unexpected(source.error());
    files.mount("game", std::move(*source));
    // (The set files, scripts, data files and pictures of suns as the project has them, over the
    // pack's own: so changes not yet saved are seen. Nothing else is ever changed by the studio.)
    auto held = std::make_unique<vfs::memory_source>();
    for (const auto& path : pack.files()) {
        if (!(path.ends_with(".lua") || is_data_file(path) ||
              (path.ends_with(".json") &&
               (path.starts_with("scenes/3d/") || path.starts_with("rooms/") ||
                path.starts_with("dialog/") || path.starts_with("words/") ||
                path.starts_with("encounters/") || path.starts_with("bodies/"))) ||
              is_sun_picture(path) || is_sprite_file(path)))
            continue;
        const auto text = pack.read(path);
        if (!text)
            return std::unexpected(text.error());
        if (*text)
            held->add(path, std::string_view(**text));
    }
    files.mount("studio", std::move(held));

    auto picked = games::run_policy_for(files);
    if (!picked)
        return std::unexpected(picked.error());
    const auto policy = std::move(*picked);
    const games::host::tell_line tell = [](const std::string&) {};
    ext::builtin_names builtins;
    for (const auto& module : games::builtin_modules())
        builtins.known.emplace_back(module.id);
    builtins.running = policy->running_modules(files, builtins.known);
    auto bundled = policy->bundled_mods(pack.dir());
    if (!bundled)
        return std::unexpected(bundled.error());
    auto mods =
        ext::find_player_mods(own / "mods", {}, games::old_names::files, builtins, *bundled);
    if (!mods)
        return std::unexpected(mods.error());
    if (auto ok = policy->mods_found(*mods); !ok)
        return std::unexpected(ok.error());
    if (auto ok = run_held_scripts(pack, files, own / "scripts", *mods); !ok)
        return ok;
    if (const auto mounted = ext::mount_player_mods(files, *mods); !mounted)
        return std::unexpected(mounted.error());
    if (const auto ok = policy->mods_mounted(files); !ok)
        return std::unexpected(ok.error());
    auto opened = policy->open_host(files);
    if (!opened)
        return std::unexpected(opened.error());
    host = std::move(*opened);
    if (auto ok = policy->before_modules(*host, files, tell); !ok)
        return std::unexpected(ok.error());
    if (auto ok = host->load_modules(games::builtin_modules(), *mods); !ok)
        return std::unexpected(ok.error());
    policy->after_modules(*host, files);
    policy->load_campaign(*host, files, policy->save_dir_of(own / "saves"));

    engine = host->campaign();
    if (!engine)
        return core::fail(core::errc::unsupported,
                          tr("error.cannot_play_pack", {host->why_no_campaign()}));
    const ext::service_ref<games::hooks::front_end> front(host->services());
    if (std::string why; !front->ready(*host, why))
        return core::fail(core::errc::invalid, why);

    settings::settings prefs;
    prefs.video.renderer =
        gpu ? settings::renderer_choice::gpu : settings::renderer_choice::software;
    prefs.video.lights = lights == "off"      ? settings::lights_choice::off
                         : lights == "medium" ? settings::lights_choice::medium
                         : lights == "high"   ? settings::lights_choice::high
                                              : settings::lights_choice::automatic;
    preferences = std::make_shared<games::preferences>(prefs, fs::path());
    engine->use_services(host->services());
    engine->use_events(host->events());
    engine->use_game_data(host->data());
    engine->set_player_mods(host->player_mod_records());
    engine->set_mod_states(host->mod_states());
    engine->set_actions(host->actions());
    engine->set_flight_layers(host->flight_layers());
    engine->set_preferences(preferences);
    host->random().seed(seed);
    bindings = host->actions()->defaults();

    const ext::service_ref<games::present::presentation> presentation(host->services());
    drawing = &*presentation;
    drawing->use_gpu(std::move(gpu));
    // (As the pictures and videos the game makes with no window have them, whatever draws here.)
    drawing->show_surface_detail(true);
    drawing->show_glass(true);

    player = std::make_unique<audio::cue_player>(host->data().cues, silent);
    player->play_recordings(mixed, [this](std::string_view path) { return files.read(path); });
    player->set_music_off(std::string(games::cues::silence));
    player->set_stop(std::string(games::cues::stop));
    return {};
}

core::result<void> stage::state::start() {
    const ext::service_ref<games::hooks::front_end> front(host->services());
    host->random().seed(seed);
    if (!session) {
        session = std::make_unique<games::session>(front->font(*host), bindings,
                                                   front->cockpit_font(*host), drawing);
        session->set_actions(host->actions());
        session->set_preferences(preferences);
        session->set_events(&host->events());
        session->set_sound(player.get());
        // (What a script asks to be opened, as a scene at a new game, would lie over a talk shown
        // alone, so it is not listened to there.)
        if (!maker)
            session->set_requests(
                host->requests(),
                [this](const games::hooks::script_request& request, std::string& why) {
                    return engine->make_requested(request, why);
                });
    }
    while (!session->screens().empty())
        session->screens().pop();
    games::hooks::launch_request request;
    request.intro = false;
    auto screens = front->start(*host, request);
    if (!screens)
        return std::unexpected(screens.error());
    if (maker) {
        auto made = maker(*engine);
        if (!made)
            return std::unexpected(made.error());
        player->stop(); // (nothing of a playing before, or of the game's title, goes on)
        session->screens().push(std::move(*made));
    } else {
        engine->set_scene3d_answers(answers);
        std::string why;
        auto scene = engine->make_scene3d(name, args, why);
        if (!scene)
            return core::fail(core::errc::invalid, tr("error.cannot_play_scene", {name, why}));
        player->stop(); // (nothing of a playing before, or of the game's title, goes on)
        session->screens().push(std::move(scene));
    }
    at = -1;
    ended = false;
    return {};
}

stage::stage(std::unique_ptr<state> held) : state_(std::move(held)) {}
stage::~stage() = default;

core::result<std::unique_ptr<stage>> stage::open(const project& pack,
                                                 std::shared_ptr<render::gpu_surface> gpu,
                                                 const std::string& lights) {
    auto held = std::make_unique<state>();
    if (auto ok = held->load(pack, std::move(gpu), lights); !ok)
        return std::unexpected(ok.error());
    return std::unique_ptr<stage>(new stage(std::move(held)));
}

games::host::game_host& stage::host() {
    return *state_->host;
}

core::result<void> stage::play(const std::string& name, const std::string& args,
                               const std::vector<int>& answers) {
    state_->maker = {};
    state_->name = name;
    state_->args = args;
    state_->answers = answers;
    state_->drawn = false;
    return state_->start();
}

core::result<void> stage::show(screen_maker make) {
    state_->maker = std::move(make);
    state_->name.clear();
    state_->drawn = false;
    return state_->start();
}

games::ui::screen* stage::screen() {
    return state_->session ? state_->session->screens().top() : nullptr;
}

void stage::tap(const std::string& key) {
    if (state_->session)
        state_->session->tap(key);
}

core::result<void> stage::seek(std::int64_t tick) {
    state& s = *state_;
    if ((s.name.empty() && !s.maker) || !s.session)
        return core::fail(core::errc::invalid, tr("error.no_scene_played"));
    if (tick < s.at)
        if (auto ok = s.start(); !ok)
            return ok;
    while (s.at < tick && !s.ended) {
        // (The scene is alone on the stack: with it gone, it is over.)
        if (!s.session->tick() || s.session->screens().empty()) {
            s.ended = true;
            break;
        }
        ++s.at;
        s.sound_a_tick();
    }
    return {};
}

void stage::listen(audio_sink sink) {
    state_->sink = std::move(sink);
}

const content::image* stage::picture() {
    state& s = *state_;
    if (s.session && !s.ended && s.at >= 0) {
        s.apply_viewpoint();
        s.picture = s.session->draw();
        s.drawn = true;
    }
    return s.drawn ? &s.picture : nullptr;
}

void stage::look_from(const std::optional<stage_viewpoint>& from) {
    state& s = *state_;
    const bool left = s.outside && !from;
    s.outside = from;
    s.apply_viewpoint();
    // (A cockpit's window is set again only as the scene runs: it is run to the tick anew.)
    if (left && s.session && s.at >= 0) {
        const std::int64_t reached = s.at;
        if (s.start())
            static_cast<void>(seek(reached));
    }
}

const std::optional<stage_viewpoint>& stage::looking_from() const {
    return state_->outside;
}

std::optional<stage_frame> stage::body(const std::string& id) {
    auto* const scene = state_->shown_scene();
    if (!scene)
        return std::nullopt;
    const auto& bodies = scene->scene().bodies();
    const int slot = bodies.slot_of(id);
    if (slot < 0)
        return std::nullopt;
    return frame_of(bodies.at(slot), bodies.facing(slot));
}

std::optional<stage_point> stage::where(const std::string& place) {
    auto* const scene = state_->shown_scene();
    if (!scene)
        return std::nullopt;
    const auto value = nlohmann::json::parse(place, nullptr, false);
    const auto read = games::scene3d::read_place(value, "starspeed-studio", "place");
    if (!read)
        return std::nullopt;
    const auto spot = scene->scene().where(*read);
    if (!spot || !*spot)
        return std::nullopt;
    return units_of((*spot)->at.x, (*spot)->at.y, (*spot)->at.z);
}

std::optional<std::array<double, 2>> stage::on_picture(const stage_point& at) {
    auto* const scene = state_->shown_scene();
    if (!scene || state_->ended)
        return std::nullopt;
    return scene->on_picture(whole_units(at));
}

std::optional<stage::window> stage::seen_through() {
    auto* const scene = state_->shown_scene();
    if (!scene || !scene->drawn_in())
        return std::nullopt;
    const auto& w = *scene->drawn_in();
    // (The game's focal length is twice the picture's.)
    return window{static_cast<double>(w.left),
                  static_cast<double>(w.top),
                  static_cast<double>(w.wide),
                  static_cast<double>(w.high),
                  static_cast<double>(w.middle_x),
                  static_cast<double>(w.middle_y),
                  w.focal / 2.0,
                  static_cast<double>(w.across),
                  static_cast<double>(w.down)};
}
std::optional<stage_frame> stage::eye() {
    auto* const scene = state_->shown_scene();
    if (!scene || state_->ended)
        return std::nullopt;
    const auto from = state_->outside ? eye_of(*state_->outside) : scene->scene().own_eye();
    return frame_of({from.at.x, from.at.y, from.at.z}, from.facing);
}

std::optional<stage_point> stage::own_eye() {
    auto* const scene = state_->shown_scene();
    if (!scene)
        return std::nullopt;
    const auto& eye = scene->scene().own_eye();
    return units_of(eye.at.x, eye.at.y, eye.at.z);
}

std::int64_t stage::at() const {
    return state_->at;
}

bool stage::ended() const {
    return state_->ended;
}

} // namespace starspeed::studio
