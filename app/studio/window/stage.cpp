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
#include "settings/settings.h"
#include "studio/window/strings.h"
#include "vfs/vfs.h"

#include <chrono>
#include <filesystem>
#include <random>
#include <system_error>

namespace starspeed::studio {

namespace fs = std::filesystem;

namespace {

/// The seed `render` draws with (core/preview.cpp).
constexpr std::uint32_t seed = 1;

} // namespace

struct stage::state {
    fs::path own; ///< a folder for the saved games the game may write, taken away at the end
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

    core::result<void> load(const project& pack, std::shared_ptr<render::gpu_surface> gpu);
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

core::result<void> stage::state::load(const project& pack,
                                      std::shared_ptr<render::gpu_surface> gpu) {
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
    // (The set files and scripts as the project has them, over the pack's own: so changes not yet
    // saved are seen. Nothing else is ever changed by the studio.)
    auto held = std::make_unique<vfs::memory_source>();
    for (const auto& path : pack.files()) {
        if (!(path.ends_with(".lua") ||
              (path.ends_with(".json") &&
               (path.starts_with("scenes/3d/") || path.starts_with("rooms/") ||
                path.starts_with("dialog/") || path.starts_with("words/")))))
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
                                                 std::shared_ptr<render::gpu_surface> gpu) {
    auto held = std::make_unique<state>();
    if (auto ok = held->load(pack, std::move(gpu)); !ok)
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
        s.picture = s.session->draw();
        s.drawn = true;
    }
    return s.drawn ? &s.picture : nullptr;
}

std::int64_t stage::at() const {
    return state_->at;
}

bool stage::ended() const {
    return state_->ended;
}

} // namespace starspeed::studio
