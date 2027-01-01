#include "games/wide/pack/pack_game.h"

#include "content/convert.h"
#include "core/words.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/module/builtin_module.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/default_pages.h"
#include "games/common/screens/trade_page_record.h"
#include "games/wide/pack/json_kinds.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_module.h"
#include "games/wide/pack/palette_pictures.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/present/surface_looks.h"
#include "games/wide/supply/cinematic_layout_json.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/mesh_content.h"
#include "games/wide/supply/pack_colours.h"
#include "games/wide/supply/ports_json.h"
#include "games/wide/supply/sprite_json.h"
#include "games/wide/supply/stand_ins_json.h"
#include "games/wide/supply/textures_json.h"
#include "render/two_plane_renderer.h"
#include "wide/formats/gltf_read.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <utility>

namespace starspeed::games::pack {

bool holds_pack(const vfs::vfs& files) {
    return files.exists(manifest_file);
}

core::result<pack_manifest> read_manifest(const vfs::vfs& files,
                                          std::span<const std::string_view> game_modules) {
    const auto text = files.read(manifest_file);
    if (!text)
        return std::unexpected(text.error());
    return read_pack_manifest(std::string(text->begin(), text->end()), game_modules);
}

namespace {

/// Whether `inside` is `root` or a place under it, once links are followed.
bool is_under(const std::filesystem::path& root, const std::filesystem::path& inside) {
    const auto [at, ignored] =
        std::mismatch(root.begin(), root.end(), inside.begin(), inside.end());
    return at == root.end();
}

/// Why a game made of files cannot fly the narrow world.
constexpr const char* narrow_world_refused = "pack_game.narrow_world_refused";

} // namespace

core::result<std::vector<std::filesystem::path>>
bundled_mod_dirs(const std::filesystem::path& pack_dir, const pack_manifest& manifest) {
    namespace fs = std::filesystem;
    std::error_code error;
    const auto root = fs::canonical(pack_dir, error);
    if (error)
        return core::fail(core::errc::io, core::tr("pack_game.game_toml_packs_directory_cannot"));
    std::vector<fs::path> out;
    for (const auto& name : manifest.bundled_mods) {
        const auto dir = pack_dir / fs::path(name);
        const auto real = fs::canonical(dir, error);
        if (error || !fs::is_directory(real, error) || !is_under(root, real))
            return core::fail(core::errc::not_found,
                              core::tr("pack_game.game_toml_mods_names_which", {name}));
        // (A mod.toml that is a link out of the pack is no file of the pack.)
        const auto toml = fs::canonical(real / "mod.toml", error);
        if (error || !fs::is_regular_file(toml, error) || !is_under(root, toml))
            return core::fail(core::errc::not_found,
                              core::tr("pack_game.game_toml_mod_has_no", {name}));
        out.push_back(real);
    }
    return out;
}

namespace {

/// The modules of `scripts/<kind>/` of the pack at `pack_dir`, in the order of their names' bytes
/// (none where there is no such folder).
core::result<std::vector<std::string>> folder_modules(const std::filesystem::path& pack_dir,
                                                      const std::string& kind) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    std::error_code error;
    const auto root = fs::canonical(pack_dir, error);
    const fs::path folder = pack_dir / "scripts" / kind;
    if (error || !fs::is_directory(folder, error))
        return out;
    for (fs::directory_iterator at(folder, error), end; !error && at != end; at.increment(error)) {
        const auto name = at->path().filename().generic_u8string();
        const std::string file(name.begin(), name.end());
        if (file.starts_with(".") || !file.ends_with(".lua"))
            continue;
        std::error_code unread;
        const auto real = fs::canonical(at->path(), unread);
        const std::string stem = file.substr(0, file.size() - 4);
        if (unread || !fs::is_regular_file(real, unread) || !is_under(root, real) ||
            stem.find_first_not_of("abcdefghijklmnopqrstuvwxyz"
                                   "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
            return core::fail(core::errc::invalid,
                              core::tr("pack_game.game_cannot_use_scripts_because", {kind, file}));
        out.push_back("scripts." + kind + "." + stem);
    }
    if (error)
        return core::fail(core::errc::io,
                          core::tr("pack_game.game_cannot_read_folder_scripts", {kind}));
    std::ranges::sort(out);
    return out;
}

} // namespace

core::result<std::optional<ext::found_mod>> own_script_mod(const std::filesystem::path& pack_dir,
                                                           const pack_manifest& manifest) {
    namespace fs = std::filesystem;
    auto studio = folder_modules(pack_dir, "studio");
    if (!studio)
        return std::unexpected(studio.error());
    // (The movements first, with the module that takes them: the studio's scenes are made of them.)
    auto movements = folder_modules(pack_dir, "movements");
    if (!movements)
        return std::unexpected(movements.error());
    if (!movements->empty()) {
        movements->insert(movements->begin(), "starspeed.movements");
        studio->insert(studio->begin(), movements->begin(), movements->end());
    }
    if (manifest.script.empty() && studio->empty())
        return std::optional<ext::found_mod>{};
    if (!manifest.script.empty()) {
        // (Each call has its own error code, so that the first failure is not cleared by the next.)
        std::error_code file_error, root_error, kind_error;
        const auto file = fs::canonical(pack_dir / fs::path(manifest.script), file_error);
        const auto root = fs::canonical(pack_dir, root_error);
        if (file_error || root_error || !fs::is_regular_file(file, kind_error) || kind_error ||
            !is_under(root, file))
            return core::fail(core::errc::not_found,
                              core::tr("pack_game.game_toml_script_names_but", {manifest.script}));
    }
    ext::found_mod mod;
    mod.manifest.id = manifest.id;
    mod.manifest.name = manifest.name;
    mod.manifest.ver = {1, 0, 0};
    mod.manifest.kind = ext::mod_kind::lua;
    mod.manifest.entry = manifest.script;
    mod.manifest.then_required = std::move(*studio);
    mod.manifest.api = ext::api_version;
    mod.manifest.experimental = true; // (the game's own script uses what packs offer, which is)
    mod.dir = pack_dir;
    mod.by_game = true;
    mod.own_script = true;
    return std::optional<ext::found_mod>(std::move(mod));
}

core::result<void> add_own_script(ext::player_mods& mods, std::optional<ext::found_mod> script) {
    if (!script)
        return {};
    for (const auto& mod : mods.mods)
        if (mod.manifest.id == script->manifest.id)
            return core::fail(core::errc::invalid,
                              core::tr("pack_game.game_toml_mod_called_has", {mod.manifest.id}));
    mods.mods.insert(mods.mods.begin(), std::move(*script));
    return {};
}

std::string module_of(const pack_manifest& manifest) {
    return manifest.runs_on == common_module_id ? std::string(pack_module_id) : manifest.runs_on;
}

core::result<void> apply_pack_options(hooks::game_data& data, const pack_manifest& manifest) {
    data.program.conversations.clear();
    data.program.save_layout = 0;
    data.program.own_rules = manifest.own_rules;
    data.program.script_instructions = manifest.script_instructions;
    // (A pack on the common module meets fleets on its journeys by the engine's flow unless its
    // game.json says not.)
    data.rules.journey_meetings = manifest.runs_on == common_module_id;
    // (And names the views of a ship with windows or a turret unless its game.json says not.)
    data.rules.view_label = manifest.runs_on == common_module_id;
    if (!manifest.options.empty() && manifest.options != "{}")
        if (auto added = common::add_game_data(data, "game.json", manifest.options); !added)
            return core::fail(added.error().code,
                              core::tr("pack_game.game_toml", {added.error().message}));
    return {};
}

std::vector<std::string> apply_pack_bindings(ui::action_registry& actions,
                                             const pack_manifest& manifest) {
    std::vector<std::string> faults;
    actions.set_shared(manifest.shared_keys);
    const auto before = actions.defaults();
    for (const auto& [action, given] : manifest.bindings.all()) {
        auto codes = given;
        // (What no player can take from the menus, no game can: they could not be left else.)
        for (const auto& code : before.codes(action))
            if (ui::always_bound(action, code) && std::ranges::find(codes, code) == codes.end())
                codes.push_back(code);
        if (const auto set = actions.set_defaults(manifest.id, action, std::move(codes)); !set)
            faults.push_back(set.error().message);
    }
    return faults;
}

void leave_out_weapon_actions(ui::action_registry& actions,
                              const combat::weapons_left_out& without) {
    if (without.kamikaze)
        actions.leave_out("flight.kamikaze");
    if (without.fighter)
        actions.leave_out("flight.fighter");
    if (without.guided_missile)
        actions.set_label("flight.guided_missile", core::tr("ui.alt_save"));
    if (!without.flown_craft())
        return;
    actions.leave_out("flight.missile_return");
    actions.leave_out("flight.match_speed");
    if (without.turret)
        actions.leave_out("flight.view_next");
    if (without.turret && without.gun)
        actions.leave_out("flight.fire");
}

namespace {

/// The textures of a pack (`textures/textures.json`), each read the first time a model wears it.
/// One that cannot be had is told of once, and the models are drawn in their colours without it.
class pack_textures {
public:
    explicit pack_textures(const vfs::vfs* files) : files_(files) {}

    present::found_texture find(const std::string& name) {
        const auto at = found_.find(name);
        return at != found_.end() ? at->second : found_.emplace(name, load(name)).first->second;
    }

private:
    present::found_texture load(const std::string& name) {
        const std::string path = supply::texture_picture(name);
        const auto refused = [&](const std::string& why) {
            std::fputs(
                core::tr("pack_game.warning_texture_cannot_used_models", {path, why}).c_str(),
                stderr);
            return present::found_texture{};
        };
        const auto& all = list();
        const auto entry = all.find(name);
        if (entry == all.end())
            return refused(core::tr("pack_game.not", {std::string(supply::textures_path)}));
        const auto bytes = files_->read(path);
        if (!bytes)
            return refused(bytes.error().message);
        const auto picture = formats::decode_png(*bytes);
        if (!picture)
            return refused(picture.error().message);
        const auto rgba = supply::texture_pixels(*picture);
        if (!rgba)
            return refused(rgba.error().message);
        auto made = render::make_pattern(*rgba, entry->second.kind);
        if (!made)
            return refused(made.error().message);
        for (const auto& level : made->levels)
            bytes_ += level.pixels.size();
        if (bytes_ > supply::most_texture_bytes)
            return refused(core::tr("pack_game.packs_textures_take_more_than"));
        return {std::make_shared<const render::pattern>(std::move(*made)), entry->second.size};
    }
    /// (A bad list is refused as the pack is opened.)
    const supply::texture_list& list() {
        if (!list_) {
            list_.emplace();
            const std::string path(supply::textures_path);
            if (files_->exists(path))
                if (const auto text = files_->read(path))
                    if (auto read = supply::read_textures_json(
                            std::string(text->begin(), text->end()), path))
                        list_ = std::move(*read);
        }
        return *list_;
    }

    const vfs::vfs* files_;
    std::optional<supply::texture_list> list_;
    std::map<std::string, present::found_texture> found_;
    std::size_t bytes_ = 0;
};

/// What the model `<set>:<mesh>` wears of `looks`.
present::model_dress dress_of(const supply::model_looks& looks, const std::string& model) {
    present::model_dress out;
    if (const auto* const parts = supply::look_of(looks.parts, model))
        for (const auto& [part, look] : *parts)
            if (look.texture)
                out.parts.emplace(part, *look.texture);
    if (const auto* const areas = supply::look_of(looks.areas, model))
        out.areas = *areas;
    if (const auto* const marks = supply::look_of(looks.marks, model))
        out.marks = *marks;
    return out;
}

/// The meshes of a pack's model sets, each read the first time a screen draws it: a set is
/// `models/<set>.json` and the glTF files it lists. (One at a time, as a set may hold every world
/// and station of a game, of which only those near are seen.) A set that is missing or bad draws
/// nothing, and so does a mesh of it that cannot be read; what is bad is told of, once.
class pack_meshes {
public:
    explicit pack_meshes(const vfs::vfs* files) : files_(files), textures_(files) {}

    /// The mesh a model reference names, or null.
    const present::mesh_model* find(const present::model_ref& ref) {
        auto at = sets_.find(ref.catalog);
        if (at == sets_.end())
            at = sets_.emplace(std::string(ref.catalog), open(ref.catalog)).first;
        auto& set = at->second;
        if (ref.object < 0 || static_cast<std::size_t>(ref.object) >= set.models.size())
            return nullptr;
        const auto object = static_cast<std::size_t>(ref.object);
        auto& model = set.models[object];
        if (!model.tried) {
            model.tried = true;
            model.mesh = load(at->first, *set.list, set.list->entries[object]);
        }
        return model.mesh ? &*model.mesh : nullptr;
    }

private:
    struct one_mesh {
        bool tried = false;
        std::optional<present::mesh_model> mesh;
    };
    /// A set: its list, and its meshes in the list's order.
    struct mesh_set {
        std::optional<supply::mesh_list> list;
        std::vector<one_mesh> models;
    };

    /// The set `name` with none of its meshes read (none in it when its list cannot be read).
    mesh_set open(std::string_view name) const {
        mesh_set set;
        const bool plain = !name.empty() && name.size() <= 64 && name.front() != '.' &&
                           std::ranges::all_of(name, [](char c) {
                               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' ||
                                      c == '-' || c == '_';
                           });
        if (!files_ || !plain)
            return set;
        const std::string path = list_path(name);
        if (!files_->exists(path))
            return set;
        const auto text = files_->read(path);
        auto list = text
                        ? supply::read_mesh_list_json(std::string(text->begin(), text->end()), path)
                        : core::fail(text.error().code, path + ": " + text.error().message);
        if (!list) {
            std::fputs(core::tr("pack_game.warning_model_list", {list.error().message}).c_str(),
                       stderr);
            return set;
        }
        set.list = std::move(*list);
        set.models.resize(set.list->entries.size());
        return set;
    }

    static std::string list_path(std::string_view name) {
        return "models/" + std::string(name) + ".json";
    }

    /// The mesh `entry` of the set `name`, whose list is `list`, or none when it cannot be read.
    std::optional<present::mesh_model> load(const std::string& name, const supply::mesh_list& list,
                                            const supply::mesh_entry& entry) const {
        const std::string path = list_path(name);
        const auto file = files_->read("models/" + entry.file);
        auto model =
            file ? supply::read_mesh_file(*file, entry.scale) : std::unexpected(file.error());
        if (!model) {
            std::fputs(core::tr("pack_game.warning_model_unread",
                                {entry.file, model.error().message, entry.name, path})
                           .c_str(),
                       stderr);
            return std::nullopt;
        }
        supply::model_moves shared;
        model->motion = supply::with_shared_clips(
            model->motion, list, entry,
            [this](const std::string& clips) { return files_->read("models/" + clips); }, shared);
        for (const auto& why : shared.left_out)
            std::fputs(core::tr("pack_game.warning_shared_clips", {path, why}).c_str(), stderr);
        const auto whole = name + ":" + entry.name;
        const auto* const parts = supply::look_of(looks().parts, whole);
        auto made = finished(*model, entry, entry.file, list.lamp_glow, parts);
        if (!entry.ball.empty())
            make_ball(made, entry, path);
        for (const auto& level : entry.levels) {
            const auto coarse = files_->read("models/" + level.file);
            auto read = coarse ? supply::read_mesh_file(*coarse, entry.scale)
                               : std::unexpected(coarse.error());
            if (!read) {
                std::fputs(core::tr("pack_game.warning_coarser_form_models_cannot",
                                    {path, level.file, read.error().message})
                               .c_str(),
                           stderr);
                break;
            }
            made.levels.push_back({finished(*read, entry, level.file, list.lamp_glow, parts),
                                   static_cast<float>(level.under)});
        }
        if (parts) {
            shine(made, *parts);
            for (auto& level : made.levels)
                shine(level.model, *parts);
        }
        if (const auto dress = dress_of(looks(), whole); !dress.empty()) {
            const auto find = [this](const std::string& texture) {
                return textures_.find(texture);
            };
            present::dress_model(made, dress, entry.scale, find);
            for (auto& level : made.levels)
                present::dress_model(level.model, dress, entry.scale, find);
        }
        if (const auto* const lamps = supply::look_of(looks().lamps, whole)) {
            const auto places = lamps_with_glass(*lamps);
            present::find_glass(made, places);
            for (auto& level : made.levels)
                present::find_glass(level.model, places);
        }
        return made;
    }

    /// Where those of a model's `lamps` are that may have a glass of the model's own: one with a
    /// `halo` is drawn as a bead of its own.
    static std::vector<present::lamp_place>
    lamps_with_glass(const std::vector<supply::model_light>& lamps) {
        std::vector<present::lamp_place> out;
        for (std::size_t k = 0; k < lamps.size(); ++k)
            // (In the mesh's space: x right, y up, z astern.)
            if (const auto& l = lamps[k]; !(l.halo > 0))
                out.push_back({{l.at[0], l.at[2], -l.at[1]}, static_cast<int>(k)});
        return out;
    }

    /// Gives the parts of `made` the shine `parts` has for their materials. (Only lighting draws
    /// by it.)
    static void shine(present::mesh_model& made,
                      const std::map<std::string, supply::part_look>& parts) {
        for (auto& part : made.parts)
            if (const auto at = parts.find(part.material); at != parts.end() && !part.lamp)
                part.shine = static_cast<float>(at->second.shine) / 100.0f;
    }

    /// The looks of the models' parts (`content/model_looks.json`), read the first time they are
    /// asked for: none where the pack gives none. (A bad file is refused as the pack is opened.)
    const supply::model_looks& looks() const {
        if (!looks_) {
            looks_.emplace();
            const std::string path(supply::looks_path);
            if (files_->exists(path))
                if (const auto text = files_->read(path))
                    if (auto read = supply::read_model_looks_json(
                            std::string(text->begin(), text->end()), path))
                        looks_ = std::move(*read);
        }
        return *looks_;
    }

    /// The mesh decoded as `model` from `file` of models/ made ready as the list's entry and its
    /// lamps' glows say, its parts that `parts` (null: none) has as glass made that.
    static present::mesh_model finished(const formats::gltf_model& model,
                                        const supply::mesh_entry& entry, const std::string& file,
                                        const supply::mesh_lamp_glow& glow,
                                        const std::map<std::string, supply::part_look>* parts) {
        std::vector<std::string> refused;
        auto made = present::make_mesh_model(model, entry.scale, &refused);
        for (const auto& why : refused)
            std::fputs(core::tr("pack_game.warning_model", {file, why}).c_str(), stderr);
        if (parts)
            for (const auto& [part, look] : *parts)
                if (look.glass > 0)
                    present::glaze(made, part, static_cast<float>(look.glass) / 100.0f,
                                   static_cast<float>(look.shine) / 100.0f);
        // (A list's settings of depth and glow, each of which changes nothing where it is not
        // given. The lamps are found first, so that a lamp is raised whole.)
        made.glows = glow.look;
        if (glow.each_lamp)
            present::glow_each_lamp(made);
        present::raise_decals(made, entry.decal_gap * entry.scale);
        made.closed = entry.closed;
        if (entry.smooth)
            present::light_evenly(made);
        return made;
    }

    /// Puts the ball painted from the picture of `entry` in the place of `made`, which the list
    /// `list` names it for; where the picture cannot be had, says why and leaves the mesh as it is.
    void make_ball(present::mesh_model& made, const supply::mesh_entry& entry,
                   const std::string& list) const {
        const std::string& file = entry.ball;
        const float radius = present::reach_of(made);
        const auto refused = [&](const std::string& why) {
            std::fputs(core::tr("pack_game.warning_balls_picture_models_cannot", {list, file, why})
                           .c_str(),
                       stderr);
        };
        const auto bytes = files_->read("models/" + file);
        if (!bytes)
            return refused(bytes.error().message);
        const auto picture = formats::decode_png(*bytes);
        if (!picture)
            return refused(picture.error().message);
        auto ball = present::make_ball_model(
            *picture, radius,
            entry.ball_night ? static_cast<float>(*entry.ball_night) / 100 : render::ambient_light);
        if (!ball)
            return refused(ball.error().message);
        ball->glows = made.glows;
        made = std::move(*ball);
    }

    const vfs::vfs* files_;
    std::map<std::string, mesh_set, std::less<>> sets_;
    mutable std::optional<supply::model_looks> looks_;
    mutable pack_textures textures_;
};

/// The presentation of a game of 256 colours that has a room or a sprite in full colour: what is
/// drawn with holds the room's own colours beside the palette's entries, a pixel to a unit.
/// Everything else is the presentation's below, and what a screen draws by entries comes out as it
/// does without.
class full_colour_rooms final : public present::presentation {
public:
    explicit full_colour_rooms(std::unique_ptr<present::presentation> below)
        : below_(std::move(below)) {}
    std::unique_ptr<render::renderer> make_renderer() override {
        auto drawn = std::make_unique<render::two_plane_renderer>(1);
        // (Soft fonts are drawn in whole pixels, as in every game of 256 colours.)
        drawn->set_soft_text(false);
        drawn->set_draws_own_colours(false);
        return drawn;
    }
    int pixels_per_unit(const core::layout_space& /*space*/) const override { return 1; }
    std::unique_ptr<present::model_painter> make_painter(const space3d::trig& trig) override {
        return below_->make_painter(trig);
    }
    bool wants_gpu() const override { return below_->wants_gpu(); }
    bool draws_full_colour() const override { return true; }
    bool draws_own_colours() const override { return false; }
    bool draws_meshes() const override { return below_->draws_meshes(); }
    bool meshes_on_gpu() const override { return below_->meshes_on_gpu(); }
    void show_surface_detail(std::optional<bool> shown) override {
        below_->show_surface_detail(shown);
    }
    void show_glass(std::optional<bool> shown) override { below_->show_glass(shown); }
    void use_gpu(std::shared_ptr<render::gpu_surface> gpu) override {
        below_->use_gpu(std::move(gpu));
    }

private:
    std::unique_ptr<present::presentation> below_;
};

} // namespace

bool has_full_colour_room(const vfs::vfs& files) {
    const auto object_in = [&](const std::string& path) {
        const auto bytes = files.read(path);
        // (One that cannot be read is told of where the game reads it.)
        return bytes ? nlohmann::json::parse(bytes->begin(), bytes->end(), nullptr, false)
                     : nlohmann::json();
    };
    std::set<std::string> pictures;
    for (const auto& path : files.list()) {
        if (!path.starts_with("rooms/") || !path.ends_with(".json"))
            continue;
        const auto set = object_in(path);
        if (set.is_object() && set.contains("backdrop") && set["backdrop"].is_string())
            pictures.insert(set["backdrop"].get<std::string>());
    }
    if (pictures.empty())
        return false;
    if (const auto bytes = files.read("content/stand_ins.json"))
        if (const auto lists = supply::read_stand_ins_json(
                std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()),
                "content/stand_ins.json"))
            for (const auto& [name, list] : lists->pictures)
                if (pictures.contains(name))
                    pictures.insert(list.of.begin(), list.of.end());
    return std::ranges::any_of(pictures, [&](const std::string& name) {
        const auto bytes = files.read("pictures/" + name + ".png");
        const auto picture =
            bytes ? formats::describe_png(*bytes)
                  : core::result<content::image>(core::fail(core::errc::not_found, name));
        return picture && picture->format == content::pixel_format::rgba8;
    });
}

bool has_full_colour_sprite(const vfs::vfs& files) {
    // (Told by the first bytes of each file, as sheets are large: a PNG's kind of colour, 2, 4 and
    // 6 being those with no palette that are not a plain grey, and an Aseprite file's bits to a
    // pixel. One that is spoilt is told of where the game reads it.)
    for (const auto& path : files.list()) {
        if (!path.starts_with(supply::sprites_folder))
            continue;
        if (path.ends_with(".ase")) {
            const auto bytes = files.read(path);
            if (bytes && bytes->size() > 13 && (*bytes)[12] == 32 && (*bytes)[13] == 0)
                return true;
        } else if (path.ends_with(".json")) {
            const auto text = files.read(path);
            const auto sprite =
                text ? nlohmann::json::parse(text->begin(), text->end(), nullptr, false)
                     : nlohmann::json();
            if (!sprite.is_object() || !sprite.contains("sheet") || !sprite["sheet"].is_string())
                continue;
            const auto sheet = files.read(std::string(supply::sprites_folder) +
                                          sprite["sheet"].get<std::string>());
            if (sheet && sheet->size() > 25 &&
                ((*sheet)[25] == 2 || (*sheet)[25] == 4 || (*sheet)[25] == 6))
                return true;
        }
    }
    return false;
}

void apply_display(ext::registry& services, const pack_manifest& manifest, const vfs::vfs* files) {
    if (!manifest.display || !manifest.display->truecolour) {
        if (files && (has_full_colour_sprite(*files) || has_full_colour_room(*files)))
            services.decorate<present::presentation>(
                "starspeed.display", [](std::unique_ptr<present::presentation> below) {
                    return std::unique_ptr<present::presentation>(
                        std::make_unique<full_colour_rooms>(std::move(below)));
                });
        return;
    }
    const auto shown = *manifest.display;
    auto meshes = std::make_shared<pack_meshes>(files);
    services.decorate<present::presentation>(
        "starspeed.display",
        [shown, meshes](std::unique_ptr<present::presentation> /*below*/)
            -> std::unique_ptr<present::presentation> {
            // (It replaces the presentation below, which draws nothing of the pack's: a model the
            // pack has no mesh for is not drawn, as its stand-in's shape drew nothing.)
            return present::make_framed_presentation(
                shown.width, shown.height,
                [meshes](const present::model_ref& ref) { return meshes->find(ref); }, nullptr,
                shown.soft_text);
        });
}

core::result<void> read_pack_cues(const vfs::vfs& files, hooks::game_data& data,
                                  std::vector<std::string>& warnings) {
    // (The pack is the lowest mount that has a game.toml; what mods mount over it is theirs.)
    const auto manifests = files.read_layers(manifest_file);
    if (!manifests || manifests->empty())
        return core::fail(core::errc::not_found, core::tr("pack_game.there_no_pack_here"));
    const auto& pack = manifests->front().origin;
    audio::cue_map cues;
    if (const auto layers = files.read_layers(cues_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                auto read = audio::cue_map::parse(text, &warnings);
                if (!read)
                    return core::fail(read.error().code,
                                      std::string(cues_file) + ": " + read.error().message);
                cues = std::move(*read);
            }
    cues.allow_layers();
    data.cues = std::move(cues);
    return {};
}

core::result<void> read_pack_numbers(const vfs::vfs& files, hooks::game_data& data) {
    // (The pack is the lowest mount that has a game.toml; what mods mount over it is theirs, and
    // cannot change a number.)
    const auto manifests = files.read_layers(manifest_file);
    if (!manifests || manifests->empty())
        return core::fail(core::errc::not_found, core::tr("pack_game.there_no_pack_here"));
    const auto& pack = manifests->front().origin;
    if (const auto layers = files.read_layers(common::numbers_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::numbers_file, text); !added)
                    return added;
            }
    if (const auto layers = files.read_layers(common::fight_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::fight_file, text); !added)
                    return added;
            }
    if (const auto layers = files.read_layers(common::fight_shape_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::fight_shape_file, text);
                    !added)
                    return added;
            }
    // (Which world the fights are flown in: the pack's own file only.)
    if (const auto layers = files.read_layers(common::fight_world_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::fight_world_file, text);
                    !added)
                    return added;
                if (data.fight_world.world != combat::fight_world::kind::wide)
                    return core::fail(core::errc::invalid, std::string(common::fight_world_file) +
                                                               ": " +
                                                               core::tr(narrow_world_refused));
            }
    // (What a blow shows: the pack's own file only, and only where the fight keeps blows.)
    const auto names = supply::colour_names_in(files); // (wrong ones are told of with the content)
    if (const auto layers = files.read_layers(common::fight_effects_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::fight_effects_file, text,
                                                       names ? &*names : nullptr);
                    !added)
                    return added;
            }
    if (data.fight_effects.given && data.fight_world.hit_effects == 0)
        return core::fail(core::errc::invalid,
                          core::tr("pack_game.nothing_shown_without_hit_effects",
                                   {std::string(common::fight_effects_file),
                                    std::string(common::fight_world_file)}));
    // (The ships of the peoples it fights, which its script reads: the pack's own file only.)
    if (const auto layers = files.read_layers(common::fleet_ships_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::fleet_ships_file, text);
                    !added)
                    return added;
            }
    if (!data.fleet_ships.behaviours.empty() &&
        data.fight_world.world != combat::fight_world::kind::wide)
        return core::fail(core::errc::invalid,
                          core::tr("pack_game.behaviours_flown_wide_world_only",
                                   {std::string(common::fleet_ships_file),
                                    std::string(common::fight_world_file)}));
    // (The wide world's Lua proxies see 64 objects at most; the shape's own limit is that, and a
    // wide pack holds to it whatever the limit becomes.)
    if (data.fight_world.world == combat::fight_world::kind::wide && data.fight_shape.objects > 64)
        return core::fail(
            core::errc::invalid,
            core::tr("pack_game.wide_fight_has_most_64",
                     {std::string(common::fight_world_file), std::string(common::fight_shape_file),
                      std::to_string(data.fight_shape.objects)}));
    if (data.program.own_rules && data.fight_shape.given != 0 && !data.fight_shape.complete())
        return core::fail(core::errc::invalid, core::tr("pack_game.game_own_rules_must_give",
                                                        {std::string(common::fight_shape_file)}));
    // (A game with its own rules that gives a fight file gives all of it: the numbers it leaves out
    // would be the originals', and it is listed as still inheriting them only while it has no
    // file.)
    if (data.program.own_rules && data.fight_numbers.given.any() && !data.fight_numbers.complete())
        return core::fail(core::errc::invalid, core::tr("pack_game.game_own_rules_must_give_every",
                                                        {std::string(common::fight_file)}));
    if (data.program.own_rules && !data.numbers.complete())
        return core::fail(
            core::errc::invalid,
            core::tr(
                "pack_game.game_own_rules_must_give_every_number",
                {std::string(common::numbers_file),
                 (data.numbers.given == 0 ? core::tr("pack_game.pack_has_no_such_file") : "")}));
    // (The items come before any prices, which a pack gives only through a mod's file.)
    if (const auto layers = files.read_layers(common::items_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::items_file, text); !added)
                    return added;
            }
    if (data.program.own_rules && !data.gave_items)
        return core::fail(core::errc::invalid, core::tr("pack_game.game_own_rules_must_give_list",
                                                        {std::string(common::items_file)}));
    // (The ship names items, so it is read after the list of them.)
    if (const auto layers = files.read_layers(common::ship_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::ship_file, text); !added)
                    return added;
            }
    // (The craft the fight launches, and the probe, name items of the ship's spares: the game must
    // give a list of items and a ship, or the names would count nothing.)
    const bool names_items =
        std::ranges::any_of(data.fight_shape.launch_types,
                            [](const auto& kind) { return !kind.item.empty(); }) ||
        !data.fight_shape.probe_item.empty();
    if (names_items && !data.gave_items)
        return core::fail(core::errc::invalid, core::tr("pack_game.craft_probe_names_item_needs",
                                                        {std::string(common::fight_shape_file),
                                                         std::string(common::items_file)}));
    if (names_items && !data.ship.declared)
        return core::fail(
            core::errc::invalid,
            core::tr("pack_game.craft_probe_names_item_needs_games",
                     {std::string(common::fight_shape_file), std::string(common::ship_file)}));
    if (data.items) {
        const auto named = [&](const std::string& id) -> core::result<void> {
            if (id.empty())
                return {};
            const int number = data.items->find(id);
            if (number < 0 || data.items->at(number).kind != trade::item_kind::fitted)
                return core::fail(core::errc::invalid,
                                  core::tr("pack_game.not_item_ship_fits",
                                           {std::string(common::fight_shape_file), id}));
            return {};
        };
        for (const auto& kind : data.fight_shape.launch_types)
            if (auto ok = named(kind.item); !ok)
                return ok;
        if (auto ok = named(data.fight_shape.probe_item); !ok)
            return ok;
    }
    // (A craft that names its model names one of the meshes of the pack's own list, where it has
    // one.)
    if (std::ranges::any_of(data.fight_shape.launch_types,
                            [](const auto& kind) { return kind.model >= 0; })) {
        if (const auto meshes = files.read("models/ships.json"); meshes)
            if (const auto list = supply::read_mesh_list_json(
                    std::string(meshes->begin(), meshes->end()), "models/ships.json");
                list)
                for (const auto& kind : data.fight_shape.launch_types)
                    if (kind.model >= static_cast<int>(list->entries.size()))
                        return core::fail(core::errc::invalid,
                                          core::tr("pack_game.crafts_model_not_one_meshes",
                                                   {std::string(common::fight_shape_file),
                                                    std::to_string(kind.model),
                                                    std::to_string(list->entries.size())}));
    }
    // (Where the game may be saved and where a new one starts: the pack's own files only.)
    for (const auto file : {common::saving_file, common::new_game_file})
        if (const auto layers = files.read_layers(std::string(file)); layers)
            for (const auto& layer : *layers)
                if (layer.origin == pack) {
                    const std::string text(layer.data.begin(), layer.data.end());
                    if (auto added = common::add_game_data(data, file, text); !added)
                        return added;
                }
    // (A game with its own rules that gives no ship is listed by `inherited_rules` as having the
    // originals'.)
    return {};
}

core::result<void> read_pack_species_fields(const vfs::vfs& files, hooks::game_data& data) {
    // (The pack's own file only: a mod cannot change how the species are laid out.)
    const auto manifests = files.read_layers(manifest_file);
    if (!manifests || manifests->empty())
        return core::fail(core::errc::not_found, core::tr("pack_game.there_no_pack_here"));
    const auto& pack = manifests->front().origin;
    bool given = false;
    if (const auto layers = files.read_layers(common::species_fields_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::species_fields_file, text);
                    !added)
                    return added;
                given = true;
            }
    if (data.program.own_rules && !given)
        return core::fail(core::errc::invalid,
                          core::tr("pack_game.game_own_rules_must_describe",
                                   {std::string(common::species_fields_file)}));
    return {};
}

core::result<void> read_pack_systems(const vfs::vfs& files, hooks::game_data& data) {
    // (The pack's own file only: a mod cannot change what a system holds.)
    const auto manifests = files.read_layers(manifest_file);
    if (!manifests || manifests->empty())
        return core::fail(core::errc::not_found, core::tr("pack_game.there_no_pack_here"));
    const auto& pack = manifests->front().origin;
    bool given = false;
    if (const auto layers = files.read_layers(common::systems_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, common::systems_file, text); !added)
                    return added;
                given = true;
            }
    if (data.program.own_rules && !given)
        return core::fail(core::errc::invalid,
                          core::tr("pack_game.game_own_rules_must_describe_systems",
                                   {std::string(common::systems_file)}));
    return {};
}

core::result<void> read_pack_game_data(const vfs::vfs& files, hooks::game_data& data) {
    // (The pack is the lowest mount that has a game.toml; what mods mount over it is theirs, and
    // goes over what is read here, as it loads.)
    const auto manifests = files.read_layers(manifest_file);
    if (!manifests || manifests->empty())
        return core::fail(core::errc::not_found, core::tr("pack_game.there_no_pack_here"));
    const auto& pack = manifests->front().origin;
    // (In the order a module that hands these files over reads them: the species by their fields
    // and numbers, then who is met, then the prices, which name the items, and the rules last.)
    for (const std::string_view file :
         {std::string_view("species.json"), std::string_view("clusters.json"),
          std::string_view("encounters.json"), common::prices_file, common::talk_prices_file,
          std::string_view("game.json")}) {
        const auto layers = files.read_layers(std::string(file));
        // (A file that is there and cannot be read stops the game: nothing stands in for it.)
        if (!layers)
            return core::fail(layers.error().code,
                              std::string(file) + ": " + layers.error().message);
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                const std::string text(layer.data.begin(), layer.data.end());
                if (auto added = common::add_game_data(data, file, text); !added)
                    return added;
                data.pack_files.emplace(file);
            }
    }
    return {};
}

core::result<void> read_pack_descriptions(const vfs::vfs& files, const hooks::game_data& data) {
    if (!data.program.own_rules)
        return {};
    const auto manifests = files.read_layers(manifest_file);
    if (!manifests || manifests->empty())
        return core::fail(core::errc::not_found, core::tr("pack_game.there_no_pack_here"));
    const auto& pack = manifests->front().origin;
    // (What the pack's own copy of a record says; a mod's copy over it is its own business.)
    const auto own_copy = [&](const char* path) -> std::optional<nlohmann::json> {
        const auto layers = files.read_layers(path);
        if (!layers)
            return std::nullopt;
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                auto in =
                    nlohmann::json::parse(layer.data.begin(), layer.data.end(), nullptr, false);
                if (!in.is_discarded())
                    return in;
            }
        return std::nullopt;
    };
    // The translator's number of places is the pack's own, not the original panel's.
    if (const auto talk = own_copy("layouts/talk.json"); talk && talk->is_object())
        for (const char* key : {"choices", "buttons"})
            if (!talk->contains(key))
                return core::fail(core::errc::invalid,
                                  core::tr("pack_game.layouts_talk_json_game_own", {key}));
    // Its endings are declared by name, not the original's three by number.
    if (const auto ending = own_copy("layouts/ending.json"); ending && ending->is_object())
        if (const auto at = ending->find("outcomes"); at != ending->end() && at->is_array())
            for (std::size_t i = 0; i < at->size(); ++i)
                if (!(*at)[i].is_object() || !(*at)[i].contains("name"))
                    return core::fail(core::errc::invalid,
                                      core::tr("pack_game.layouts_ending_json_outcome_game",
                                               {std::to_string(i)}));
    return {};
}

core::result<void> refuse_old_scenes(const vfs::vfs& files) {
    std::string lines;
    for (const auto& path : files.list()) {
        if (!in_old_scenes_folder(path))
            continue;
        // (The picture it names, if it can be read: it goes along.)
        std::string picture;
        if (const auto bytes = files.read(path))
            picture = scene_picture(std::string(bytes->begin(), bytes->end()));
        const std::string from = files.origin(path);
        if (!lines.empty())
            lines += "\n";
        if (from.starts_with("mod:"))
            lines += "mod " + from.substr(4) + ": ";
        lines += old_scene_words(path, picture);
    }
    if (lines.empty())
        return {};
    return core::fail(core::errc::invalid, lines);
}

void leave_out_old_scene_mods(ext::player_mods& mods) {
    namespace fs = std::filesystem;
    std::vector<std::string> gone;
    for (auto it = mods.mods.begin(); it != mods.mods.end();) {
        std::vector<std::string> lines;
        if (!it->by_game && !it->own_script && !it->dir.empty()) {
            std::error_code error;
            std::vector<fs::path> found;
            for (fs::directory_iterator at(it->dir / "scenes", error), end; !error && at != end;
                 at.increment(error))
                if (at->path().extension() == ".json" && at->is_regular_file(error))
                    found.push_back(at->path());
            std::ranges::sort(found);
            for (const auto& file : found) {
                std::ifstream in(file, std::ios::binary);
                const std::string text((std::istreambuf_iterator<char>(in)),
                                       std::istreambuf_iterator<char>());
                lines.push_back(old_scene_words(
                    (fs::path("scenes") / file.filename()).generic_string(), scene_picture(text)));
            }
        }
        if (lines.empty()) {
            ++it;
            continue;
        }
        std::string words = core::tr("pack_game.has_2d_scenes_directly_scenes");
        for (std::size_t i = 0; i < lines.size(); ++i)
            words += (i ? "; " : "") + lines[i];
        gone.push_back(it->manifest.id);
        mods.left_out.push_back({it->manifest.id, std::move(words)});
        it = mods.mods.erase(it);
    }
    // (A mod that needs one left out cannot run either.)
    for (bool more = !gone.empty(); more;) {
        more = false;
        for (auto it = mods.mods.begin(); it != mods.mods.end();) {
            const auto needs = std::ranges::find_if(it->manifest.depends, [&](const auto& d) {
                return std::ranges::find(gone, d.id) != gone.end();
            });
            if (needs == it->manifest.depends.end()) {
                ++it;
                continue;
            }
            mods.left_out.push_back(
                {it->manifest.id, core::tr("pack_game.needs_which_left_out", {needs->id})});
            gone.push_back(it->manifest.id);
            it = mods.mods.erase(it);
            more = true;
        }
    }
}

core::result<loaded_pack> load_pack(const vfs::vfs& files, const std::filesystem::path& save_dir,
                                    core::shared_rng chance) {
    auto manifest = read_manifest(files);
    if (!manifest)
        return std::unexpected(manifest.error());
    return load_pack(files, std::move(*manifest), save_dir, std::move(chance));
}

core::result<loaded_pack> load_pack(const vfs::vfs& files, pack_manifest manifest,
                                    const std::filesystem::path& save_dir,
                                    core::shared_rng chance) {
    if (auto moved = refuse_old_scenes(files); !moved)
        return std::unexpected(moved.error());
    common::campaign::start from;
    from.build_id = manifest.build_id();
    from.pack = true;
    from.subsystems = manifest.subsystems;
    // A game on the common module is shown default pages for the screens it gives no layout for,
    // laid out for the frame it is drawn in (a game with a module of its own has its own pages).
    if (manifest.runs_on == common_module_id) {
        screens::default_page_frame frame;
        if (manifest.display && manifest.display->truecolour && manifest.display->own_size)
            frame = {manifest.display->width, manifest.display->height, true};
        from.default_pages = frame;
    }
    if (auto applied = apply_pack_options(from.data, manifest); !applied)
        return std::unexpected(applied.error());
    std::vector<std::string>
        warnings; // (the launcher reads the cues for itself, and tells of these)
    if (auto cues = read_pack_cues(files, from.data, warnings); !cues)
        return std::unexpected(cues.error());
    if (auto numbers = read_pack_numbers(files, from.data); !numbers)
        return std::unexpected(numbers.error());
    if (auto fields = read_pack_species_fields(files, from.data); !fields)
        return std::unexpected(fields.error());
    if (auto systems = read_pack_systems(files, from.data); !systems)
        return std::unexpected(systems.error());
    if (auto descriptions = read_pack_descriptions(files, from.data); !descriptions)
        return std::unexpected(descriptions.error());
    auto content = read_pack_content(files, from.data.items, from.data.ship_layout,
                                     from.data.fight_shape.launch_types.size());
    if (!content)
        return std::unexpected(content.error());
    if (const auto& page = (*content)->trading().page)
        if (const auto problem =
                screens::trade_page_items_problem(page->page.layout, *from.data.items);
            !problem.empty())
            return core::fail(core::errc::invalid,
                              std::string(screens::trade_page_record_file) + ": " + problem);
    // (The views are drawn in the wide world only, and a view of the craft needs a game that
    // launches craft: told here, where the game's rules are known.)
    if (const auto views = (*content)->cinematic_layout())
        if (const auto fits = supply::check_cinematic_game(
                *views,
                {from.data.fight_world.world == combat::fight_world::kind::wide,
                 from.data.fight_shape.launch_types.size()},
                std::string(supply::cinematic_layout_path));
            !fits)
            return std::unexpected(fits.error());
    // (A port is a place in the wide world.)
    if ((*content)->ports() && from.data.fight_world.world != combat::fight_world::kind::wide)
        return core::fail(core::errc::invalid, core::tr("pack_game.docking_ports_work_only_where",
                                                        {std::string(supply::ports_path)}));
    // (A picture in full colour where its pixels are taken for colour numbers would be drawn as
    // noise, or its page left out without a word.)
    if (const auto faults = palette_picture_faults(files, **content); !faults.empty())
        return std::unexpected(faults.front().error());
    // (The effects' own colours take their entries before anything is coloured by the palette.)
    combat::replace_colours(from.data.fight_effects,
                            [&](int colour) { return (*content)->fight_entry(colour); });
    from.content = std::move(*content);
    auto campaign =
        common::campaign::load_with(files, save_dir, std::move(from), std::move(chance));
    if (!campaign)
        return std::unexpected(campaign.error());
    return loaded_pack{std::move(manifest), std::move(*campaign)};
}

} // namespace starspeed::games::pack
