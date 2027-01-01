#include "studio/window/app.h"

#include "games/wide/scene3d/scene3d_set.h"
#include "studio/core/strings.h"
#include "studio/core/timeline_script.h"
#include "studio/core/trial.h"
#include "studio/window/encounter_view.h"
#include "studio/window/item_view.h"
#include "studio/window/part_view.h"
#include "studio/window/particle_view.h"
#include "studio/window/resource_panel.h"
#include "studio/window/ship_view.h"
#include "studio/window/sound_view.h"
#include "studio/window/system_view.h"
#include "studio/window/talk_view.h"
#include "studio/window/word_view.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <system_error>

namespace starspeed::studio {

namespace fs = std::filesystem;
using clock_type = std::chrono::steady_clock;

namespace {

fs::path path_of(const std::string& text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

/// An answer no choice has, so that the choice takes its default: the game, played with answers,
/// waits for no key and no click either, which is what a preview needs.
constexpr int the_default = 4096;

/// The answers of `typed` (`1,2`), or the one that stands for the defaults.
std::vector<int> answers_of(const std::string& typed) {
    std::vector<int> out;
    int number = 0;
    for (const char c : typed + ",") {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            number = std::min(number * 10 + (c - '0'), the_default);
        } else if (number > 0) {
            out.push_back(number);
            number = 0;
        }
    }
    if (out.empty())
        out.push_back(the_default);
    return out;
}

/// A command as it would be typed on the command line.
std::string typed(const std::string& command, const json& args) {
    std::string out = command;
    for (const auto& [key, value] : args.items())
        out += " " + key + "=" + (value.is_string() ? value.get<std::string>() : value.dump());
    return out;
}

} // namespace

std::string panel(const char* which) {
    // (The id is the English name, which a saved layout knows the panel by.)
    std::string id = which;
    id[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(id[0])));
    return tr(std::string("panel.") + which) + "###" + id;
}

std::string seconds(std::int64_t tick, int places) {
    char out[32];
    std::snprintf(out, sizeof out, "%.*f", places, static_cast<double>(tick) / ticks_a_second);
    return out;
}

std::string track_name(const timeline_track& track) {
    switch (track.kind) {
    case track_kind::camera:
        return tr("track.camera");
    case track_kind::sound:
        return tr("track.sound");
    case track_kind::screen:
        return tr("track.screen");
    case track_kind::words:
        return tr("track.words");
    case track_kind::effect:
        return tr("track.effects");
    case track_kind::body:
        break;
    }
    return track.name;
}

app::app(studio_session& on, SDL_Window* window, SDL_Renderer* renderer,
         std::shared_ptr<render::gpu_surface> gpu)
    : on_(on), window_(window), renderer_(renderer), gpu_(std::move(gpu)) {
    talk_ = std::make_unique<talk_view>(*this);
    particles_ = std::make_unique<particle_view>(*this, on_, renderer_);
    resources_ = std::make_unique<resource_panel>(*this, on_, renderer_, gpu_, window_ != nullptr);
    read_pack();
    open_stage();
}

app::~app() {
    if (device_)
        SDL_DestroyAudioStream(device_);
    SDL_DestroyTexture(picture_.held);
}

std::optional<json> app::run(const std::string& command, const json& args, bool shown) {
    if (shown)
        last_command_ = typed(command, args);
    core::result<json> done;
    // (What a command throws, as the standard library does, is told: the changes held are kept.)
    try {
        done = run_command(on_, command, args);
    } catch (const std::exception& thrown) {
        done = core::fail(core::errc::io, tr("error.command_failed", {command, thrown.what()}));
    }
    if (!done) {
        tell(done.error().message);
        return std::nullopt;
    }
    if (shown) {
        hint_.clear();
        hint_bad_ = false;
    }
    return std::move(*done);
}

void app::tell(std::string trouble) {
    hint_ = std::move(trouble);
    hint_bad_ = true;
}

void app::say(std::string words) {
    hint_ = std::move(words);
    hint_bad_ = false;
}

void app::open_room(const std::string& name, const std::string& select) {
    leave_scene();
    space_ = workspace::room;
    if (!room_)
        room_ = std::make_unique<room_view>(*this, on_, renderer_);
    room_->open(name);
    if (!select.empty())
        room_->select(select);
}

void app::open_encounter(const std::string& name, const std::string& select) {
    leave_scene();
    space_ = workspace::encounter;
    if (!encounters_)
        encounters_ = std::make_unique<encounter_view>(*this, on_, renderer_);
    encounters_->open(name);
    if (!select.empty())
        encounters_->select(select);
}

void app::open_system(const std::string& name) {
    leave_scene();
    space_ = workspace::system;
    if (!systems_)
        systems_ = std::make_unique<system_view>(*this, on_, renderer_);
    systems_->open(name);
}

void app::open_ships(const std::string& name) {
    leave_scene();
    space_ = workspace::ship;
    if (!ships_)
        ships_ = std::make_unique<ship_view>(*this, on_, renderer_);
    ships_->open(name);
}

void app::open_parts(const std::string& name) {
    leave_scene();
    space_ = workspace::part;
    if (!parts_)
        parts_ = std::make_unique<part_view>(*this, on_);
    parts_->open(name);
}

void app::open_words(const std::string& name) {
    leave_scene();
    space_ = workspace::words;
    if (!words_)
        words_ = std::make_unique<word_view>(*this, on_);
    words_->open(name);
}

void app::open_sounds(const std::string& name) {
    leave_scene();
    space_ = workspace::sound;
    if (!sound_view_)
        sound_view_ = std::make_unique<sound_view>(*this, on_);
    sound_view_->open(name);
}

void app::open_items(const std::string& name) {
    leave_scene();
    space_ = workspace::item;
    if (!items_)
        items_ = std::make_unique<item_view>(*this, on_);
    items_->open(name);
}

void app::room_changed() {
    can_undo_ = true;
    scene_stale_ = true;
    say(tr("hint.changed"));
}

void app::particles_changed() {
    const auto typed = last_command_;
    changed();
    last_command_ = typed;
    can_undo_ = true;
    say(tr("hint.changed"));
}

void app::read_pack() {
    if (const auto info = run("pack.info", json::object(), false))
        pack_name_ = info->value("name", std::string());
    scenes_.clear();
    if (const auto list = run("pack.list", json::object(), false)) {
        for (const auto& one : list->value("scenes", json::array()))
            scenes_.push_back({one.value("name", std::string()), one.value("script", std::string()),
                               one.value("script_is", std::string())});
    }
    if (const auto check = run("check", json::object(), false)) {
        problems_.clear();
        for (const auto& one : check->value("problems", json::array()))
            problems_.push_back(one.get<std::string>());
    }
    resources_->read();
    particles_->read();
    const auto history = run("history", json::object(), false);
    can_undo_ = on_.pack.unsaved() || (history && !history->value("steps", json::array()).empty());
}

void app::open_stage() {
    stage_.reset();
    stage_trouble_.clear();
    auto made = stage::open(on_.pack, lights_.way == "no-card" ? nullptr : gpu_,
                            lights_.way == "no-card" ? std::string() : lights_.way);
    if (made)
        stage_ = std::move(*made);
    else
        stage_trouble_ = made.error().message;
    shown_ = -1;
}

void app::open_scene(const std::string& name) {
    resources_->drop_pick();
    find_here_.clear();
    scene_ = name;
    pattern_.clear();
    drag_ = {};
    lights_.let_go();
    given_.clear();
    answers_.clear();
    tick_ = 0;
    playing_ = false;
    zoom_ = 0;
    chosen_ = {};
    SDL_DestroyTexture(picture_.held);
    picture_ = {};
    read_scene();
}

/// The set, the timeline and the preview of the scene chosen, read afresh.
void app::read_scene() {
    set_ = json();
    set_trouble_.clear();
    timeline_ = {};
    timeline_trouble_.clear();
    lights_.read = false;
    model_clips_.clear();
    ship_path_ = {}; // (flown again: the pack, or what the scene is given, may be another)
    shown_ = -1;
    set_time_.reset();
    if (scene_.empty())
        return;
    // (Only a set the game reads is taken in: the panels rely on its values being of their kinds.)
    if (const auto shown = run("scene.show", {{"scene", scene_}}, false)) {
        const std::string file = "scenes/3d/" + scene_ + ".json";
        const auto text = on_.pack.read(file);
        std::string why;
        if (!text)
            why = text.error().message;
        else if (*text)
            if (const auto read = games::scene3d::read_set(**text, file); !read)
                why = read.error().message;
        if (why.empty())
            set_ = shown->value("set", json());
        else
            set_trouble_ = tr("error.set_unreadable", {scene_, why});
    }
    if (!set_trouble_.empty())
        tell(set_trouble_);
    // (A scene set where its trigger was cannot be played with nothing given: the first system is
    // given, and the field above the picture says so.)
    if (given_.empty() && set_.is_object() && set_.contains("system") &&
        set_["system"].is_object() && set_["system"].value("at", json()) == json("trigger"))
        given_ = R"({"system": 0})";
    std::error_code error;
    const auto at =
        fs::last_write_time(on_.pack.dir() / path_of("scenes/3d/" + scene_ + ".json"), error);
    if (!error)
        set_time_ = at;

    if (!set_trouble_.empty()) {
        timeline_trouble_ = stage_trouble_ = set_trouble_;
        return;
    }

    read_model();
    const auto answers = answers_of(answers_);
    json args{{"scene", scene_}, {"answers", answers}};
    if (!given_.empty()) {
        const json given = json::parse(given_, nullptr, false);
        if (!given.is_object()) {
            timeline_trouble_ = stage_trouble_ = tr("error.given_not_object");
            return;
        }
        args["args"] = given;
    }
    // (A timeline scene says how long it is itself, and the playlist shows its clips.)
    const auto log = model_.is_null() ? run_command(on_, "scene.log", args)
                                      : core::result<json>(json{{"lines", json::array()}});
    if (log) {
        std::vector<std::string> lines;
        for (const auto& line : log->value("lines", json::array()))
            lines.push_back(line.get<std::string>());
        timeline_ = read_timeline(lines);
        if (!model_.is_null()) {
            const auto tempo = model_["tempo"].get<std::int64_t>();
            timeline_.length =
                tick_of_beat(model_["beats"].get<double>(), static_cast<double>(tempo)) + 1;
            timeline_.ends = true;
            beats_a_minute_ = static_cast<float>(tempo);
        }
    } else {
        timeline_trouble_ = log.error().message;
    }
    if (stage_) {
        stage_trouble_.clear();
        if (const auto ok = stage_->play(scene_, given_, answers); !ok)
            stage_trouble_ = ok.error().message;
    }
    tick_ = std::clamp<std::int64_t>(tick_, 0, std::max<std::int64_t>(timeline_.length - 1, 0));
}

void app::changed() {
    // (In the other workspaces the scene is read again only when it is next shown.)
    if (space_ != workspace::scene) {
        scene_stale_ = true;
        read_pack();
        if (space_ == workspace::talk)
            talk_->reload();
        else if (space_ == workspace::encounter)
            encounters_->open({});
        else if (space_ == workspace::system)
            systems_->open({});
        else if (space_ == workspace::ship)
            ships_->open({});
        else if (space_ == workspace::part)
            parts_->open({});
        else if (space_ == workspace::words)
            words_->open({});
        else if (space_ == workspace::sound)
            sound_view_->open({});
        else if (space_ == workspace::item)
            items_->open({});
        else
            room_->open({});
        return;
    }
    // (The set is read by the game as the scene starts, but the changes not yet saved are only
    // over the pack's files of a stage opened with them.)
    open_stage();
    const auto kept = chosen_;
    read_pack();
    read_scene();
    chosen_ = kept;
    scene_stale_ = false;
}

void app::put_waiting() {
    if (systems_)
        systems_->put_waiting();
    if (encounters_)
        encounters_->put_waiting();
    if (ships_)
        ships_->put_waiting();
    if (room_)
        room_->put_waiting();
}

void app::show_scene() {
    put_waiting();
    resources_->drop_pick();
    resources_->forget();
    space_ = workspace::scene;
}

void app::leave_scene() {
    put_waiting();
    resources_->drop_pick();
    resources_->forget();
    playing_ = false;
    // (The scene's preview is not heard elsewhere, and what of it still waits to be is dropped.)
    if (stage_)
        stage_->listen({});
    if (device_)
        SDL_ClearAudioStream(device_);
}

void app::show_talk(const std::string& name, const std::string& state) {
    leave_scene();
    space_ = workspace::talk;
    if (!name.empty())
        talk_->open(name, state);
    else
        talk_->reload();
}

void app::reload() {
    put_waiting();
    on_.encounters.reset(); // (the species' scripts may have changed)
    if (encounters_)
        encounters_->forget_layout();
    if (systems_)
        systems_->forget_layout();
    if (ships_)
        ships_->forget_layout();
    changed();
}

void app::save() {
    put_waiting();
    if (!on_.pack.unsaved())
        return;
    if (run("save", json::object())) {
        const auto keep_command = last_command_;
        changed();
        last_command_ = keep_command;
        hint_ = tr("hint.saved");
    }
}

void app::undo() {
    put_waiting(); // (that is the last change then, and the one that is undone)
    if (run("undo", json::object())) {
        can_redo_ = true;
        const auto command = last_command_;
        changed();
        last_command_ = command;
    }
}

void app::redo() {
    put_waiting();
    if (run("redo", json::object())) {
        const auto command = last_command_;
        changed();
        last_command_ = command;
    } else {
        can_redo_ = false;
    }
}

void app::seek(std::int64_t tick) {
    tick_ = std::clamp<std::int64_t>(tick, 0, std::max<std::int64_t>(timeline_.length - 1, 0));
}

void app::select_member(const std::string& what) {
    const auto colon = what.find(':');
    if (colon == std::string::npos)
        return;
    chosen_ = {};
    resources_->forget();
    const std::string of = what.substr(0, colon);
    if (of == "clip") {
        chosen_.what = selection::kind::clip;
        chosen_.clip = std::strtoll(what.c_str() + colon + 1, nullptr, 10);
        return;
    }
    chosen_.what = of == "camera" ? selection::kind::camera : selection::kind::body;
    chosen_.name = what.substr(colon + 1);
}

void app::play_or_pause() {
    playing_ = !playing_;
    if (!playing_)
        return;
    if (tick_ >= timeline_.length - 1)
        tick_ = 0;
    play_from_ = clock_type::now();
    play_tick_ = tick_;
}

void app::advance() {
    if (!playing_)
        return;
    const double seconds = std::chrono::duration<double>(clock_type::now() - play_from_).count();
    tick_ = play_tick_ + static_cast<std::int64_t>(seconds * ticks_a_second);
    if (tick_ >= timeline_.length - 1) {
        if (loop_) {
            tick_ = 0;
            play_tick_ = 0;
            play_from_ = clock_type::now();
        } else {
            tick_ = std::max<std::int64_t>(timeline_.length - 1, 0);
            playing_ = false;
        }
    }
}

/// A change made by something else (an agent, an editor) is noticed and shown.
void app::watch_files() {
    const auto now = clock_type::now();
    // (A talk watches its own files; the scene's is looked at again when it is next shown.)
    if (space_ != workspace::scene || scene_.empty() || !set_time_ ||
        now - watched_ < std::chrono::milliseconds(700))
        return;
    watched_ = now;
    std::error_code error;
    const auto at =
        fs::last_write_time(on_.pack.dir() / path_of("scenes/3d/" + scene_ + ".json"), error);
    if (error || at == *set_time_)
        return;
    changed();
    hint_ = tr("hint.changed_outside");
}

void app::upload(texture& into, const content::image& from) {
    if (from.format != content::pixel_format::rgba8 || from.width <= 0 || from.height <= 0)
        return;
    if (!into.held || into.width != from.width || into.height != from.height) {
        SDL_DestroyTexture(into.held);
        into = {SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                  from.width, from.height),
                from.width, from.height};
        if (!into.held)
            return;
        SDL_SetTextureBlendMode(into.held, SDL_BLENDMODE_BLEND);
    }
    SDL_UpdateTexture(into.held, nullptr, from.pixels.data(), from.width * 4);
}

void app::refresh_picture() {
    if (!stage_ || scene_.empty() || !stage_trouble_.empty()) {
        hear();
        return;
    }
    hear();
    // (The viewpoint follows the body as the scene runs: the scene is run first.)
    const bool moved = tick_ != shown_;
    if (moved) {
        if (const auto ok = stage_->seek(tick_); !ok) {
            stage_trouble_ = ok.error().message;
            return;
        }
    }
    const auto before = stage_->looking_from();
    aim_preview();
    if (!moved && before == stage_->looking_from())
        return;
    if (const auto ok = stage_->seek(tick_); !ok) {
        stage_trouble_ = ok.error().message;
        return;
    }
    if (const auto* const picture = stage_->picture())
        upload(picture_, *picture);
    shown_ = tick_;
}

void app::play_in_game() {
    const auto data = utf8(on_.pack.dir());
    const auto game = utf8(on_.game);
    std::vector<const char*> args{game.c_str(), "--data", data.c_str(), "--scene3d",
                                  scene_.c_str()};
    if (!given_.empty())
        args.insert(args.end(), {"--args", given_.c_str()});
    args.push_back(nullptr);
    if (SDL_Process* const run_it = SDL_CreateProcess(args.data(), false)) {
        SDL_DestroyProcess(run_it); // (it goes on by itself)
        hint_ = tr("hint.game_started", {scene_});
        hint_bad_ = false;
    } else {
        hint_ = tr("hint.game_not_started", {SDL_GetError()});
        hint_bad_ = true;
    }
}

void app::make_video() {
    preview_of what;
    what.name = scene_;
    what.args = given_;
    // (The answers as the field has them, as `1,2`.)
    for (std::size_t from = 0; from < answers_.size();) {
        auto to = answers_.find(',', from);
        if (to == std::string::npos)
            to = answers_.size();
        if (const int number = std::atoi(answers_.substr(from, to - from).c_str()); number > 0)
            what.answers.push_back(number);
        from = to + 1;
    }
    hint_.clear();
    hint_bad_ = false;
    video_.ask(what);
}

void app::close_asked() {
    put_waiting();
    if (on_.pack.unsaved() || video_.making())
        asking_ = true;
    else
        open_ = false;
}

void app::start_size(int percent, int display, std::filesystem::path keep) {
    size_ = wanted_size_ = percent;
    display_size_ = display;
    size_kept_in_ = std::move(keep);
}

void app::choose_size(std::optional<int> percent) {
    wanted_size_ = percent.value_or(display_size_);
    say(tr("hint.size", {std::to_string(wanted_size_)}));
    if (size_kept_in_.empty())
        return;
    if (const auto kept = write_interface_size(size_kept_in_, percent); !kept)
        tell(kept.error().message);
}

/// Takes the size chosen, between two frames: nothing drawn is left with half of each.
void app::apply_size() {
    if (wanted_size_ == size_)
        return;
    const float width = ImGui::GetMainViewport()->Size.x;
    const float was = static_cast<float>(size_) / 100, now = static_cast<float>(wanted_size_) / 100;
    set_style(wanted_size_);
    widen_panels(panel_factor(now, width) / panel_factor(was, width));
    zoom_ *= now / was;
    top_height_ = hint_height_ = 0;
    size_ = wanted_size_;
}

void app::keys() {
    const ImGuiIO& io = ImGui::GetIO();
    const auto pressed = [](ImGuiKeyChord chord) {
        return ImGui::Shortcut(chord, ImGuiInputFlags_RouteGlobal);
    };
    // (The size is changed while something is typed too.)
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_Equal) ||
        pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Equal) ||
        pressed(ImGuiMod_Ctrl | ImGuiKey_KeypadAdd))
        choose_size(next_interface_size(wanted_size_, 1));
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_Minus) || pressed(ImGuiMod_Ctrl | ImGuiKey_KeypadSubtract))
        choose_size(next_interface_size(wanted_size_, -1));
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_0) || pressed(ImGuiMod_Ctrl | ImGuiKey_Keypad0))
        choose_size(std::nullopt);
    if (io.WantTextInput)
        return;
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_S))
        save();
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_Z))
        undo();
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_Y) || pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z))
        redo();
    if (pressed(ImGuiKey_F5))
        reload();
    // (The rest is the scene's: a talk and a room have no clip to take out and no time line.)
    if (space_ != workspace::scene)
        return;
    if (chosen_.what == selection::kind::clip && !model_.is_null() && pressed(ImGuiKey_Delete)) {
        const auto id = chosen_.clip;
        chosen_ = {};
        edit("clip.remove", {{"id", id}});
    }
    if (pressed(ImGuiKey_Space))
        play_or_pause();
    if (pressed(ImGuiKey_Home)) {
        playing_ = false;
        seek(0);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
        playing_ = false;
        seek(tick_ - (io.KeyShift ? 70 : 1));
    }
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
        playing_ = false;
        seek(tick_ + (io.KeyShift ? 70 : 1));
    }
}

void app::frame() {
    watch_files();
    resources_->act();
    keys();
    // (A press of any button may choose something else, or start the game: a move by the arrow keys
    // that is held is of what is chosen now.)
    for (int button = 0; button < ImGuiMouseButton_COUNT; ++button)
        if (ImGui::IsMouseClicked(button)) {
            put_waiting();
            break;
        }
    advance();
    menu_and_transport();
    hint_bar();
    dock();
    if (sound_view_ && space_ != workspace::sound)
        sound_view_->hush();
    resources_->browser();
    if (space_ == workspace::talk) {
        talk_->frame();
    } else if (space_ == workspace::room) {
        room_->frame();
    } else if (space_ == workspace::encounter) {
        encounters_->frame();
    } else if (space_ == workspace::system) {
        systems_->frame();
    } else if (space_ == workspace::ship) {
        ships_->frame();
    } else if (space_ == workspace::part) {
        parts_->frame();
    } else if (space_ == workspace::words) {
        words_->frame();
    } else if (space_ == workspace::sound) {
        sound_view_->frame();
    } else if (space_ == workspace::item) {
        items_->frame();
    } else {
        if (scene_stale_)
            changed();
        scene_contents();
        inspector();
        playlist();
        preview(); // (after the time line, which may move the moment shown)
        new_scene_question();
    }
    resources_->end_frame(ImGui::GetMainViewport()->WorkPos.y + top_height_);
    close_question();
    if (on_.trials)
        if (auto trouble = on_.trials->take_trouble())
            tell(std::move(*trouble));
    video_.draw(on_.pack, on_.game, hint_, hint_bad_);
    first_frame_ = false;
    apply_size();
}

} // namespace starspeed::studio
