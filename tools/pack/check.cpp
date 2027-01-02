// `starspeed-pack check`: a pack judged by the readers the game uses, and by what the game would
// find only later.
#include "audio/cue_map.h"
#include "audio/mt32_music.h"
#include "content/content.h"
#include "content/convert.h"
#include "core/json_fault.h"
#include "core/words.h"
#include "ext/mod_discovery.h"
#include "ext/mod_manifest.h"
#include "formats/modern/midi_read.h"
#include "games/builtin_modules.h"
#include "games/common/benchmark/run.h"
#include "games/common/benchmark/sequence_json.h"
#include "games/common/campaign/fleet_models.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/subsystem.h"
#include "games/common/campaign/travel.h"
#include "games/common/combat/fleet_ships.h"
#include "games/common/dialog/dialog.h"
#include "games/common/dialog/shipped_dialogs.h"
#include "games/common/hooks/fight_rules.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/hooks/scene3d_scripts.h"
#include "games/common/host/game_host.h"
#include "games/common/old_names.h"
#include "games/common/screens/drawn_entries.h"
#include "games/common/screens/form_json.h"
#include "games/common/screens/pilot.h"
#include "games/common/screens/scenery_bodies.h"
#include "games/common/screens/sprite_colour.h"
#include "games/common/screens/star_map_view.h"
#include "games/common/screens/system_view_layout.h"
#include "games/common/screens/trade_lines.h"
#include "games/common/screens/trade_page_record.h"
#include "games/common/screens/wide_fight_parts.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence.h"
#include "games/common/supply/pack_data.h"
#include "games/common/supply/picture_words.h"
#include "games/common/trade/item_table.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"
#include "games/wide/combat/wide_species.h"
#include "games/wide/pack/data_schema.h"
#include "games/wide/pack/json_kinds.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_front_end.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_module.h"
#include "games/wide/pack/palette_pictures.h"
#include "games/wide/pack/pilot_json.h"
#include "games/wide/pack/window_layout_json.h"
#include "games/wide/pack/withheld_screens.h"
#include "games/wide/present/ball_picture.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/present/surface_looks.h"
#include "games/wide/room/live_speaker.h"
#include "games/wide/room/room_base.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_figure.h"
#include "games/wide/room/room_particles.h"
#include "games/wide/room/room_script.h"
#include "games/wide/room/room_set.h"
#include "games/wide/room/room_state.h"
#include "games/wide/room/window_glass.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "games/wide/scene3d/scene3d_script.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/screens/cockpit_layout_json.h"
#include "games/wide/screens/wide_fight_parts_maker.h"
#include "games/wide/supply/body_layout_json.h"
#include "games/wide/supply/boxes_layout_json.h"
#include "games/wide/supply/cinematic_layout_json.h"
#include "games/wide/supply/encounter_base.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/mesh_content.h"
#include "games/wide/supply/pack_colours.h"
#include "games/wide/supply/place_encounter_json.h"
#include "games/wide/supply/ports_json.h"
#include "games/wide/supply/sprite_ase.h"
#include "games/wide/supply/sprite_json.h"
#include "games/wide/supply/star_map_json.h"
#include "games/wide/supply/textures_json.h"
#include "games/wide/supply/trade_refusals_json.h"
#include "input/recording.h"
#include "pack/lua_tokens.h"
#include "pack/pack_tool.h"
#include "pack/palettes.h"
#include "pack/tiled_tiles.h"
#include "platform/codes.h"
#include "render/pattern.h"
#include "render/raster.h"
#include "vfs/vfs.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <ranges>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
using nlohmann::json;
namespace gp = games::pack;

namespace {

/// The first line of a file Git LFS stands in for a large file with.
constexpr std::string_view lfs_first_line = "version https://git-lfs.github.com/spec/v1";

/// The most any one file of a pack is read as text by the checks.
constexpr std::uintmax_t largest_text = 64u * 1024u * 1024u;

/// The units of the pilot's page.
constexpr core::layout_space pilot_space{960, 540, core::layout_space::pixel_shape::square};

using texture_look_of = games::supply::texture_look;
using games::supply::moved_kind;

/// The text of `path`, none if it cannot be read.
std::optional<std::string> read_text(const fs::path& path) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > largest_text)
        return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

/// Whether `word` looks like the name of one of a pack's files (it ends in an extension the pack
/// uses).
bool looks_like_file(std::string_view word) {
    for (const std::string_view ext : {".json", ".toml", ".png", ".lua"})
        if (word.size() > ext.size() && word.ends_with(ext))
            return true;
    return false;
}

/// The checks, which add what they find to `found`.
class checker {
public:
    checker(fs::path dir, check_options options)
        : dir_(std::move(dir)), options_(std::move(options)) {}

    std::vector<problem> run() {
        std::error_code error;
        if (!fs::is_directory(dir_, error)) {
            add(dir_.generic_string(), "(directory)", core::tr("check.not_directory"));
            return found_;
        }
        list_files();
        mount();
        check_manifest();
        if (manifest_) {
            check_models(); // (first: what cannot be read is the cause of much that follows)
            check_mods();
            check_folders();
            open_content();
            check_fonts();
            check_pictures();
            check_clusters();
            check_game_files();
            check_encounters();
            check_fleets();
            check_body_layouts();
            check_lighting_format();
            check_own_light();
            check_model_looks();
            check_fight_particles();
            check_blow_sheet();
            check_ending();
            check_textures();
            check_even_light_format();
            check_mesh_lists();
            check_glass_format();
            check_cues();
            check_mark_sounds();
            check_front_end();
            check_save_dialog();
            check_layout_names();
            check_screens();
            check_trade_buttons();
            check_trade_refusals();
            check_trade_headings();
            check_chart_mode();
            check_star_map_look();
            check_system_pictures();
            check_stand_ins();
            check_cinematic();
            check_ports();
            check_scenes();
            check_sprites();
            check_scenes3d();
            check_rooms();
            check_script_room_actions();
            check_forms();
            check_benchmarks();
            check_dialogs();
            check_colours();
            check_palettes();
            check_sizes();
            check_full_colour_screens();
            check_palette_only_pictures();
            check_trade_cuts();
            check_talk_cuts();
            check_talk_text();
            check_deposit_words();
            check_data_files();
            check_bindings();
            check_script_instructions();
            if (!has_errors(found_))
                check_start();
            if (options_.unused)
                check_unused();
        }
        return finish();
    }

private:
    fs::path dir_;
    check_options options_;
    std::vector<problem> found_;
    std::vector<std::string> names_; ///< every file of the pack, as a path in it
    std::set<std::string> lfs_;      ///< those that are Git LFS pointers, normalised
    vfs::vfs files_;
    std::optional<gp::pack_manifest> manifest_;
    std::unique_ptr<games::supply::content_source> lazy_;  ///< reads what is asked for
    std::unique_ptr<games::supply::content_source> whole_; ///< with every record read, if they are
    std::optional<audio::cue_map> cues_;
    std::optional<content::font> body_;
    std::set<std::string> species_named_; ///< the game's species, once its data is read
    /// For each species by name, the kinds of ship its script places, and its fleet's 64 colours
    /// where it has colours of its own.
    std::map<std::string, std::vector<games::combat::fleet_kind>> species_kinds_;
    std::map<std::string, std::vector<std::uint8_t>> species_colours_;
    long long player_radius_ = 0;
    /// The player's ship and the fights' numbers, once the game's data is read.
    std::shared_ptr<const games::combat::ship_layout> ship_layout_;
    std::optional<games::combat::fight_world> fight_world_;
    std::set<int> cluster_numbers_;
    /// What the cinematic views are judged against (when the numbers were read).
    std::optional<games::supply::cinematic_game> cinematic_game_;
    /// The bodies of scenery and of the sky the fight's numbers allow (when they were read).
    int scenery_allowed_ = 0, sky_allowed_ = 0;
    bool numbers_read_ =
        false; ///< the numbers and the list of items were read, so the content is whole
    /// The game's list of items (when the numbers were read): a page of one page has a heading for
    /// each family.
    std::shared_ptr<const games::trade::item_table> items_;
    int component_places_ = 0,
        resource_places_ = 0; ///< the places a side of a table has, by the rules
    std::map<std::string, std::string> mod_dirs_; ///< each bundled mod's id, and its directory
    /// What the checks need to know of a picture of the pack.
    struct picture_facts {
        picture_kind kind;
        int width, height;
        std::optional<content::palette> pal;
        /// The pixels of each entry from 240 to 255 whose colour in the picture's palette is not
        /// the toolkit's (the game puts the toolkit's in those entries where it draws a menu page,
        /// a sequence or a default page).
        std::map<int, std::size_t> toolkit_pixels;
    };
    std::map<std::string, std::optional<picture_facts>> facts_; ///< what is known of pictures read
    /// The sets of meshes read (`meshes_of`), and the content they were read from.
    std::map<std::string, core::result<std::shared_ptr<const games::supply::mesh_set>>> meshes_;
    const games::supply::content_source* meshes_from_ = nullptr;
    std::map<std::string, core::result<std::shared_ptr<const games::supply::model_moves>>> moves_;
    const games::supply::content_source* moves_from_ = nullptr;
    bool animation_told_ = false; ///< that the pack's format is before the one that moves models
    /// A sprite read, without the pictures of its frames: only their places and their format.
    struct known_sprite {
        core::result<std::shared_ptr<const games::animation::sprite_sheet>> sheet;
        /// Of the sprite and then each of its layers, where it has a dye mask, a row of each colour
        /// the mask has where the sprite is not clear.
        std::vector<content::image> masks;
    };
    /// One kept for the next check: with the files it was read from, by their hashes, and what is
    /// known of those that are pictures.
    struct remembered_sprite {
        known_sprite sprite;
        std::vector<std::pair<std::string, std::pair<std::size_t, std::size_t>>> files;
        std::map<std::string, std::optional<picture_facts>> pictures;
    };
    std::map<std::string, known_sprite> sprites_; ///< by name (`known`)
    /// The files the last sprite was read from ("": an .ase), each by its hash from before it was
    /// read: one written over in the meantime is then not taken for what was read.
    std::map<std::string, std::optional<std::pair<std::size_t, std::size_t>>> sprite_files_;
    /// MIDI files for the MT-32 that were checked, with how long each plays once in nanoseconds
    /// (none for one that cannot be read)
    std::map<std::string, std::optional<std::uint64_t>> songs_told_;
    std::set<std::string> told_; ///< pictures a problem has been told of, so that it is told once
    std::set<std::string> frames_told_; ///< scenes whose frame outside the picture has been told
    /// How the conversations use each variable, by the file of each use (judged once all are read).
    std::vector<std::pair<std::string, games::dialog::variable_use>> variable_uses_;
    bool reference_read_ = false;
    /// The pack's palette, and the file it is taken from.
    std::optional<std::pair<std::string, games::supply::game_palette>> reference_;
    /// The pack's palette, as the sprites of Aseprite files are held to it.
    mutable std::optional<games::ui::colour_names> colour_names_;
    mutable bool colour_names_read_ = false;
    bool colours_format_told_ = false;
    std::optional<games::supply::game_palette> sprite_palette_;
    /// The game as the launcher loads it, its scripts and bundled mods with it (`loaded_game`),
    /// with the files and the mods it was loaded from.
    std::unique_ptr<vfs::vfs> game_files_;
    ext::player_mods game_mods_;
    input::bindings module_keys_;         ///< the default keys before the pack's own
    std::vector<std::string> key_faults_; ///< what of the pack's own keys could not be given
    std::unique_ptr<games::host::game_host> game_;
    bool game_tried_ = false;
    bool modules_told_ = false; ///< `check_game_files` has told what loading the modules said
    /// The content of the game's files as the launcher mounts them (`loaded_game`).
    std::unique_ptr<games::supply::content_source> merged_;

    /// Whether the game draws a picture of this kind where it asks for an 8-bit picture (the
    /// chart's map, a system's picture): any picture of 8-bit entries is, with a palette or without
    /// one (a grey picture).
    static bool is_8_bit(picture_kind kind) {
        return kind == picture_kind::palette || kind == picture_kind::grey;
    }

    /// Notes a problem.
    void add(std::string file, std::string place, std::string what) {
        found_.push_back({std::move(file), std::move(place), std::move(what)});
    }

    /// Notes something the game runs with but the author would want to know.
    void add_warning(std::string file, std::string place, std::string what) {
        found_.push_back({std::move(file), std::move(place), std::move(what), true});
    }

    /// Notes the pictures that are in full colour where the game can draw only a palette picture.
    void add_faults(const std::vector<gp::picture_fault>& faults) {
        for (const auto& fault : faults)
            add(fault.file, fault.place, fault.what);
    }

    /// Notes what a reader said is wrong. A reader names its file and the place in it, often as
    /// `file place: what`; `file` is the file it read when it names none.
    void add_error(const std::string& file, const core::error& error) {
        std::string at = file, place, what = error.message;
        const auto colon = what.find(": ");
        if (colon != std::string::npos) {
            const std::string head = what.substr(0, colon);
            const auto space = head.find(' ');
            const std::string word = head.substr(0, space);
            if (looks_like_file(word) && word.find(' ') == std::string::npos) {
                at = word;
                if (space != std::string::npos)
                    place = head.substr(space + 1);
                what = what.substr(colon + 2);
            }
        }
        if (place.empty()) {
            // (A reader's "is not JSON (line 3, column 5, ..., near `"a": 1`)" has no place of its
            // own: the colon in it belongs to the words of the file.)
            // So does one further on in a sentence, as before an example.
            const auto inner = what.starts_with(core::tr("check.not_json", {""}))
                                   ? std::string::npos
                                   : what.find(": ");
            const std::string head = what.substr(0, inner);
            if (inner != std::string::npos && head.find(", ") == std::string::npos &&
                head.find(". ") == std::string::npos) {
                place = what.substr(0, inner);
                what = what.substr(inner + 2);
            } else {
                place = "(file)";
            }
        }
        add(at, place, what);
    }

    /// Whether the pack has a file at `path`.
    bool has(const std::string& path) const { return files_.exists(path); }

    /// The pack's files directly in `folder` whose names end as `ending` does.
    std::vector<std::string> in_folder(const std::string& folder, std::string_view ending) const {
        std::vector<std::string> out;
        for (const auto& name : names_)
            if (name.starts_with(folder + "/") &&
                name.find('/', folder.size() + 1) == std::string::npos && name.ends_with(ending))
                out.push_back(name);
        return out;
    }

    /// The part of `path` between its folder and its extension.
    static std::string stem_of(const std::string& path) { return fs::path(path).stem().string(); }

    /// Lists the pack's files and finds those that are LFS pointers.
    void list_files() {
        std::error_code error;
        for (fs::recursive_directory_iterator
                 it(dir_, fs::directory_options::skip_permission_denied, error),
             end;
             !error && it != end; it.increment(error)) {
            std::error_code ignored;
            if (!it->is_regular_file(ignored))
                continue;
            const std::string name = fs::relative(it->path(), dir_, ignored).generic_string();
            names_.push_back(name);
            if (it->file_size(ignored) <= 1024) {
                const auto text = read_text(it->path());
                if (text && text->starts_with(lfs_first_line)) {
                    lfs_.insert(vfs::normalise_path(name));
                    add(name, "(file)", "LFS pointer, not the file");
                }
            }
        }
        std::ranges::sort(names_);
    }

    /// Mounts the pack's files for the readers.
    void mount() {
        auto source = vfs::directory_source::open(dir_);
        if (source)
            files_.mount("pack", std::move(*source));
    }

    /// Reads `game.toml`.
    void check_manifest() {
        const auto modules = games::pack_module_names();
        auto manifest = gp::read_manifest(files_, modules);
        if (!manifest) {
            add_error(std::string(gp::manifest_file), manifest.error());
            return;
        }
        manifest_ = std::move(*manifest);
    }

    /// The game's own limit on its scripts' calls (`script_instructions`) needs its pack format.
    void check_script_instructions() {
        if (manifest_->script_instructions > 0 &&
            manifest_->format < gp::script_instructions_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.script_instructions_need_format",
                         {std::to_string(gp::script_instructions_format)}));
    }

    /// A call of `starspeed.data` in a script: the name it is given as a text of its own, or none
    /// where the script puts the name together.
    struct data_call {
        int line = 1;
        std::optional<std::string> name;
    };

    /// The calls of `starspeed.data` that `script` writes out, by that name of the table or by
    /// another that the script gives it (`local ss = starspeed`).
    static std::vector<data_call> data_calls(const std::string& script) {
        const auto tokens = lua_tokens(script);
        const auto is = [&](std::size_t at, std::string_view word) {
            return at < tokens.size() && tokens[at].is != lua_token::kind::text &&
                   tokens[at].text == word;
        };
        std::set<std::string_view> tables{"starspeed"};
        for (std::size_t at = 0; at < tokens.size(); ++at)
            if (tokens[at].is == lua_token::kind::name && is(at + 1, "=") &&
                is(at + 2, "starspeed") && !is(at + 3, ".") && !is(at + 3, "["))
                tables.insert(tokens[at].text);
        std::vector<data_call> out;
        for (std::size_t at = 0; at + 2 < tokens.size(); ++at) {
            if (tokens[at].is != lua_token::kind::name || !tables.contains(tokens[at].text) ||
                !is(at + 1, ".") || !is(at + 2, "data") || (at > 0 && is(at - 1, ".")) ||
                (is(at + 3, "=") && !is(at + 4, "=")))
                continue;
            data_call call{tokens[at].line, std::nullopt};
            const std::size_t given = is(at + 3, "(") ? at + 4 : at + 3;
            if (given < tokens.size() && tokens[given].is == lua_token::kind::text &&
                (given == at + 3 || is(given + 1, ")")))
                call.name = std::string(tokens[given].text);
            out.push_back(std::move(call));
        }
        return out;
    }

    /// The data files of the pack's own and of the mods it bundles (`data/`): each is JSON, as its
    /// schema says where it has one, and each that a script names is there. (A pack from before
    /// them may have a folder of that name for something else: it is left alone.)
    void check_data_files() {
        namespace gs = games::supply;
        std::set<std::string> named; // (in small letters, as the game looks them up)
        bool called = false, all_named = true;
        for (const auto& file : names_) {
            if (!file.ends_with(".lua") || is_workfile(file) ||
                lfs_.contains(vfs::normalise_path(file)))
                continue;
            const auto script = read_text(dir_ / file);
            if (!script || script->find("data") == std::string::npos)
                continue;
            for (const auto& call : data_calls(*script)) {
                if (!std::exchange(called, true) && manifest_->format < gp::data_files_format)
                    add(std::string(gp::manifest_file), "format",
                        core::tr("check.script_that_reads_data",
                                 {file, std::to_string(gp::data_files_format)}));
                if (!call.name) {
                    all_named = false;
                    continue;
                }
                const auto place = "line " + std::to_string(call.line);
                const auto path = gs::data_path(*call.name);
                if (!path) {
                    add(file, place, path.error().message);
                    continue;
                }
                named.insert(vfs::normalise_path(*path));
                if (!has(*path) && std::ranges::none_of(mod_dirs_, [&](const auto& mod) {
                        return has(mod.second + "/" + *path);
                    }))
                    add(file, place, core::tr("lua_mod_loader.ss_data_no_file", {*path}));
            }
        }
        if (!called && manifest_->format < gp::data_files_format)
            return;
        std::vector<std::string> roots{""};
        for (const auto& [id, mod_dir] : mod_dirs_)
            roots.push_back(mod_dir + "/");
        for (const auto& root : roots)
            for (const auto& file : names_) {
                if (!file.starts_with(root + "data/") || !file.ends_with(".json") ||
                    lfs_.contains(vfs::normalise_path(file)))
                    continue;
                const auto path = file.substr(root.size());
                if (gs::is_data_schema(path)) {
                    check_data_schema(file, path);
                    continue;
                }
                if (!gs::data_name(path)) {
                    add_warning(file, "(file)", core::tr("check.data_file_name", {path}));
                    continue;
                }
                check_data_file(root, file, path);
                if (all_named && !named.contains(vfs::normalise_path(path)))
                    add_warning(file, "(file)",
                                core::tr("check.data_file_unread", {*gs::data_name(path)}));
            }
    }

    /// The text of a data file or a schema of one as JSON, or none where it cannot be read, which
    /// is told of `file` where `tell` says so.
    std::optional<nlohmann::ordered_json> data_json(const std::string& file, bool tell) {
        const auto text = read_text(dir_ / file);
        const auto fault =
            text ? games::supply::data_text_fault(file, *text) : core::tr("check.cannot_read");
        if (fault) {
            if (tell)
                add(file, "(file)", *fault);
            return std::nullopt;
        }
        return nlohmann::ordered_json::parse(*text);
    }

    void add_data_faults(const std::string& file, const std::vector<gp::data_fault>& faults) {
        for (const auto& fault : faults)
            add(file, fault.at.empty() ? "(file)" : fault.at, fault.what);
    }

    /// The schema `file`, at `path` in the pack or in the mod that has it.
    void check_data_schema(const std::string& file, const std::string& path) {
        if (const auto schema = data_json(file, true))
            add_data_faults(file, gp::schema_faults(*schema));
        // (A mod may have a schema for a file of the pack's.)
        const auto stem = path.substr(0, path.size() - std::string_view(".schema.json").size());
        const auto of = stem + ".json";
        if (!has(of) && std::ranges::none_of(
                            mod_dirs_, [&](const auto& mod) { return has(mod.second + "/" + of); }))
            add_warning(file, "(file)", core::tr("check.data_schema_alone", {of}));
    }

    /// The data file `file`, at `path` in what has it, the pack or the mod in the folder `root`:
    /// by the schema beside it, else, for a mod's in the place of the pack's, by the pack's.
    void check_data_file(const std::string& root, const std::string& file,
                         const std::string& path) {
        const auto doc = data_json(file, true);
        auto schema_file = root + games::supply::data_schema_path(path);
        if (!has(schema_file))
            schema_file = games::supply::data_schema_path(path);
        if (!doc || !has(schema_file) || lfs_.contains(vfs::normalise_path(schema_file)))
            return;
        // (What is wrong with the schema is told of it.)
        const auto schema = data_json(schema_file, false);
        if (schema && gp::schema_faults(*schema).empty())
            add_data_faults(file, gp::data_faults(*schema, *doc));
    }

    /// The game's own default keys (`[bindings]`): each is for an action of the program's, and no
    /// two actions used on one screen have a key in common because of them, or because of a key the
    /// game's scripts register (warnings).
    void check_bindings() {
        if (manifest_->bindings.all().empty() && manifest_->shared_keys.empty() &&
            manifest_->script.empty() && manifest_->bundled_mods.empty())
            return;
        const std::string file(gp::manifest_file);
        if (!manifest_->bindings.all().empty() && manifest_->format < gp::bindings_format)
            add(file, "format",
                core::tr("check.bindings_need_format", {std::to_string(gp::bindings_format)}));
        if (!manifest_->shared_keys.empty() && manifest_->format < gp::shared_keys_format)
            add(file, "format",
                core::tr("check.shared_keys_need_format",
                         {std::to_string(gp::shared_keys_format)}));
        // (A game that does not load has told why.)
        const auto* const game = loaded_game();
        if (!game)
            return;
        for (const auto& fault : key_faults_)
            add_warning(file, "[bindings]", fault);
        for (const auto& [action, codes] : manifest_->bindings.all())
            for (const auto& code : codes)
                if (!platform::is_code(code))
                    add_warning(file, "[bindings]",
                                core::tr("check.bindings_code", {code, action}));
        const auto& table = game->actions()->table();
        const auto keys = game->actions()->defaults();
        // (A sharing that is not there: a name or a key written wrong, or one moved since.)
        for (const auto& [code, actions] : manifest_->shared_keys)
            for (const auto& action : actions)
                if (std::ranges::find(keys.codes(action), code) == keys.codes(action).end())
                    add_warning(file, "[shared_keys]",
                                core::tr("check.shared_keys_not_there", {code, action}));
        // (What the module's own keys share is no fault of the pack's. The rest is told where it
        // comes from: a script's `register_action`, or the table.)
        auto modules_own = module_keys_;
        for (const auto& known : table)
            if (known.action.starts_with("mod."))
                modules_own.erase(known.action);
        const auto before = games::ui::binding_conflicts(modules_own, table);
        const auto scripts = games::ui::binding_conflicts(module_keys_, table);
        for (const auto& clash :
             games::ui::binding_conflicts(keys, table, game->actions()->shared())) {
            if (std::ranges::find(before, clash) != before.end())
                continue;
            const bool registered = std::ranges::find(scripts, clash) != scripts.end();
            // (The game's own script has the game's id; the others are bundled mods.)
            const bool own = !manifest_->script.empty() &&
                             clash.find("mod." + manifest_->id + ".") != std::string::npos;
            add_warning(registered && own ? manifest_->script : file,
                        registered ? "register_action" : "[bindings]",
                        core::tr("check.bindings_clash", {clash}));
        }
    }

    /// The game's own script and bundled mods.
    void check_mods() {
        if (auto script = gp::own_script_mod(dir_, *manifest_); !script)
            add_error("game.toml", script.error());
        auto dirs = gp::bundled_mod_dirs(dir_, *manifest_);
        if (!dirs) {
            add_error("game.toml", dirs.error());
            return;
        }
        std::set<std::string> ids{manifest_->id};
        for (std::size_t i = 0; i < dirs->size(); ++i) {
            const std::string where = manifest_->bundled_mods[i] + "/mod.toml";
            const auto text = read_text((*dirs)[i] / "mod.toml");
            if (!text) {
                add(where, "(file)", core::tr("check.cannot_read"));
                continue;
            }
            const auto mod = ext::parse_manifest(*text);
            if (!mod) {
                add_error(where, mod.error());
                continue;
            }
            mod_dirs_[mod->id] = manifest_->bundled_mods[i];
            if (!ids.insert(mod->id).second)
                add(where, "id", core::tr("check.id_pack_another_mods", {mod->id}));
        }
    }

    /// Every JSON file of the pack and of the mods it bundles in the folder its content belongs
    /// to, as `starspeed-pack folders` judges it: a misplaced file, or any left directly in
    /// `scenes/`, is a fault; a file that fits two kinds, fits none where it is read, or lies where
    /// nothing reads it is a warning.
    void check_folders() {
        for (auto& f : judge_folders(dir_)) {
            if (f.error)
                add(std::move(f.file), "(file)", std::move(f.what));
            else
                add_warning(std::move(f.file), "(file)", std::move(f.what));
        }
    }

    /// Starts the game as the launcher does, which finds what no check above looks for (the saves
    /// go to a folder that is made for this and removed).
    void check_start() {
        std::error_code error;
        const fs::path saves =
            fs::temp_directory_path(error) /
            ("starspeed-pack-check-" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        auto loaded = gp::load_pack(files_, *manifest_, saves);
        fs::remove_all(saves, error);
        if (!loaded)
            add_error("(pack)", loaded.error());
    }

    /// Opens the pack's content two ways: the whole of it as the game reads it, and one file at a
    /// time (so that a file after the first that is wrong is still looked at).
    void open_content() {
        // (How many items the game has, for the trading page's record; what is wrong with its
        // numbers or its list is told by starting the game.)
        // (When the numbers or the list cannot be read, how many items there are is not known: the
        // trading page's record is then not read, so that it is not judged by the originals' 23.)
        games::hooks::game_data data;
        const bool numbers_read = static_cast<bool>(gp::read_pack_numbers(files_, data));
        numbers_read_ = numbers_read;
        if (numbers_read) {
            items_ = data.items;
            component_places_ = data.numbers.component_places;
            resource_places_ = data.numbers.resource_places;
        }
        // (A game with fights and a ship flies its fights only with a table of launched craft: with
        // none, every fight is refused at the moment it is asked for, and nothing else says why.)
        // (A pack on the pack module that does not list its subsystems has all of them, but only
        // one that gives the rules of a ship is taken to fly: the others are charts and trade. A
        // pack on a module of the program has that module's table of craft.)
        if (numbers_read) {
            const bool own_module =
                gp::module_of(*manifest_) == std::string(games::pack::pack_module_id);
            const auto has_part = [&](const char* name) {
                if (!manifest_->subsystems)
                    return own_module && has("rules/ship.json");
                return std::ranges::find(*manifest_->subsystems, std::string(name)) !=
                       manifest_->subsystems->end();
            };
            if (has_part("fights") && has_part("ship") && data.fight_shape.launch_types.empty())
                add("rules/fight_shape.json", "launch_types",
                    core::tr("check.game_fights_ship_needs_least"));
            if (!(data.fight_shape.without == games::combat::weapons_left_out{}) &&
                manifest_->format < gp::weapons_left_out_format)
                add("rules/fight_shape.json", "without",
                    core::tr("check.without_needs_format",
                             {std::to_string(gp::weapons_left_out_format)}));
            // (A game made of files flies its fights in the wide world only: without it no cockpit
            // is made.)
            if (has_part("fights") && has_part("ship") &&
                data.fight_world.world != games::combat::fight_world::kind::wide)
                add("rules/fight_world.json", "world",
                    core::tr("check.game_fights_ship_flies_them"));
        }
        // (A list of items that could not be read gives no item to check the trading page against.)
        if (numbers_read) {
            lazy_ = gp::open_pack_content(files_, data.items);
        } else {
            lazy_ = gp::open_pack_content(files_, std::size_t{0});
        }
        scenery_allowed_ = data.fight_world.scenery_bodies;
        sky_allowed_ = data.fight_world.sky_bodies;
        if (numbers_read)
            cinematic_game_ = games::supply::cinematic_game{
                data.fight_world.world == games::combat::fight_world::kind::wide,
                data.fight_shape.launch_types.size()};
        auto whole = numbers_read ? gp::read_pack_content(files_, data.items, data.ship_layout)
                                  : gp::read_pack_content(files_, std::size_t{0});
        if (!whole)
            add_error("(pack)", whole.error());
        else
            whole_ = std::move(*whole);
        if (!has("fonts/body.json")) {
            add("fonts/body.json", "(file)", core::tr("check.pack_has_no_body_font"));
        } else if (auto fonts = lazy_->fonts("body"); fonts) {
            // (The game takes its message font from the first of the list and its body font from
            // the second, which is the one its menus and sequences are drawn in.)
            if (fonts->size() < 2)
                add("fonts/body.json", "(file)", core::tr("check.body_font_must_list_two"));
            else
                body_ = std::move((*fonts)[1]);
        }
    }

    /// The content to ask what the game would make of the pack: the whole if it read, else what can
    /// be read one file at a time.
    const games::supply::content_source& content() const { return whole_ ? *whole_ : *lazy_; }

    /// Every font's file, read as the game reads it.
    void check_fonts() {
        for (const auto& path : in_folder("fonts", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            if (auto fonts = lazy_->fonts(stem_of(path)); !fonts)
                add_error(path, fonts.error());
            else
                check_font_ink(path);
        }
    }

    /// The name of the glyph with code `code`, for a message.
    static std::string glyph_name(int code) {
        if (code > 32 && code < 127)
            return std::string("'") + static_cast<char>(code) + "'";
        return code == 32 ? core::tr("check.space") : "code " + std::to_string(code);
    }

    /// The rows `rows` (each from 0, the top of a glyph's cell) as the text `7, 9-10`.
    static std::string row_ranges(const std::vector<int>& rows) {
        std::string out;
        for (std::size_t i = 0; i < rows.size();) {
            std::size_t j = i;
            while (j + 1 < rows.size() && rows[j + 1] == rows[j] + 1)
                ++j;
            out += (out.empty() ? "" : ", ") + std::to_string(rows[i]) +
                   (j > i ? "-" + std::to_string(rows[j]) : "");
            i = j + 1;
        }
        return out;
    }

    /// A font's glyphs have ink only in the rows the game draws. The game draws the first `height`
    /// rows of a glyph's cell (row 0 is its top) and keeps `descender` as more rows of the line,
    /// which it does not draw; the rows of the cell past `height` + `descender` it does not even
    /// read. Ink in any of them (the tail of a g drawn below the `height` rows) is cut off. Ink
    /// is what the loader keeps and the drawing could show: a pixel that is not blank in a font
    /// that is not soft, and in a soft font any share of ink at all (the blended drawing shows
    /// even a faint pixel; a soft font drawn as its bits shows only those half ink or more, and
    /// a faint pixel there is flagged all the same, to be on the safe side).
    void check_font_ink(const std::string& path) {
        const auto file = files_.read(path);
        if (!file)
            return;
        const auto list = json::parse(std::string(file->begin(), file->end()), nullptr, false);
        if (!list.is_array())
            return;
        int entry = 0;
        for (const auto& measures : list) {
            ++entry;
            if (!measures.is_object())
                continue;
            const auto whole = [&](const char* key, int otherwise) {
                const auto it = measures.find(key);
                return it != measures.end() && it->is_number_integer() ? it->get<int>() : otherwise;
            };
            const std::string atlas = measures.value("atlas", std::string());
            const auto bytes = files_.read("fonts/" + atlas);
            if (!bytes)
                continue;
            const auto image = formats::decode_png(*bytes);
            if (!image || !image->valid())
                continue;
            const int cell_w = whole("cell_width", 1), cell_h = whole("cell_height", 1);
            const int height = whole("height", 1), descender = whole("descender", 0);
            const int first = whole("first_char", 0), glyphs = whole("glyphs", 1);
            const bool soft = whole("soft", 0) != 0;
            const int columns = image->width / cell_w;
            const bool colour = image->format == content::pixel_format::rgba8;
            const auto ink = [&](int x, int y) {
                const std::size_t at =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(image->width) +
                    static_cast<std::size_t>(x);
                const int v = colour ? image->pixels[at * 4 + 3] : image->pixels[at];
                const int full = content::font::full_coverage;
                if (!soft)
                    return v != 0;
                // (How much of the pixel is ink as the loader takes it; any above 0 shows.)
                return (colour ? (v * full + 127) / 255 : v) > 0;
            };
            // The rows below `height` that each glyph has ink in, and the lowest of all.
            std::vector<std::pair<int, std::vector<int>>> cut;
            int lowest = height - 1;
            for (int g = 0; g < glyphs && columns > 0; ++g) {
                const int x0 = (g % columns) * cell_w, y0 = (g / columns) * cell_h;
                if (y0 + cell_h > image->height)
                    break;
                std::vector<int> rows;
                for (int y = height; y < cell_h; ++y)
                    for (int x = 0; x < cell_w; ++x)
                        if (ink(x0 + x, y0 + y)) {
                            rows.push_back(y);
                            break;
                        }
                if (!rows.empty()) {
                    lowest = std::max(lowest, rows.back());
                    cut.emplace_back(first + g, std::move(rows));
                }
            }
            if (cut.empty())
                continue;
            // The glyphs and their rows: the first few, then how many more there are.
            constexpr std::size_t named = 12;
            std::string which;
            bool past = false;
            for (std::size_t i = 0; i < cut.size(); ++i) {
                const auto& [code, rows] = cut[i];
                if (i < named)
                    which += (which.empty() ? "" : "; ") + glyph_name(code) +
                             (rows.size() > 1 ? " rows " : " row ") + row_ranges(rows);
                past = past || rows.back() >= height + descender;
            }
            if (cut.size() > named)
                which += core::tr("check.more", {std::to_string(cut.size() - named)});
            const int line = height + descender, new_height = lowest + 1;
            const int new_descender = std::max(0, line - new_height);
            const int new_line = new_height + new_descender;
            std::string where = core::tr("check.font", {atlas});
            // (Entries of one picture that measure it differently are told apart by their place
            // in the file; entries that measure alike are one fault, which `finish` joins.)
            const bool differs = std::ranges::any_of(list, [&](const auto& other) {
                return other.is_object() && other.value("atlas", std::string()) == atlas &&
                       other != measures;
            });
            if (differs)
                where += core::tr("check.entry_file",
                                  {std::to_string(entry), std::to_string(list.size())});
            add(path, where,
                core::tr(
                    "check.glyph_ink_below_height_rows",
                    {std::to_string(cut.size()),
                     (cut.size() > 1 ? core::tr("check.s_have") : core::tr("check.has")),
                     std::to_string(height), which, std::to_string(height - 1),
                     (descender > 0 ? core::tr("check.descender_rows_only_add_height",
                                               {std::to_string(descender)})
                                    : std::string()),
                     (past ? core::tr("check.on_height_descender_not_even",
                                      {(descender > 0 ? core::tr("check.rows_from")
                                                      : core::tr("check.rows_from_2")),
                                       std::to_string(line)})
                           : std::string()),
                     std::to_string(new_height), std::to_string(new_descender),
                     (new_line > line ? core::tr("check.grows_from_rows",
                                                 {std::to_string(line), std::to_string(new_line)})
                                      : core::tr("check.high_rows", {std::to_string(line)}))}));
        }
    }

    /// Every picture decodes.
    void check_pictures() {
        for (const auto& path : in_folder("pictures", ".png")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto bytes = files_.read(path);
            if (!bytes) {
                add(path, "(file)", bytes.error().message);
                continue;
            }
            // (What it is is kept, so that the checks after this one need not decode it again.)
            if (const auto image = formats::decode_png(*bytes); !image)
                add(path, "(file)", image.error().message);
            else
                note_facts(path, *image);
        }
    }

    /// Every cluster reads, and names the species the pack has.
    /// The highest species a system of `cluster` names.
    static std::size_t highest_species(const auto& cluster) {
        std::size_t most = 0;
        for (const auto& system : cluster.systems)
            most = std::max<std::size_t>(most, system.species);
        return most;
    }

    void check_clusters() {
        for (const auto& path : in_folder("clusters", ".json")) {
            const std::string stem = stem_of(path);
            const bool number =
                !stem.empty() && stem.size() < 6 &&
                std::ranges::all_of(
                    stem, [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
            if (!number) {
                add(path, "(file)", core::tr("check.clusters_file_named_number_clusters"));
                continue;
            }
            const int n = std::stoi(stem);
            cluster_numbers_.insert(n);
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto cluster = lazy_->cluster(n);
            if (!cluster)
                continue;
            if (!*cluster) {
                add_error(path, cluster->error());
                continue;
            }
            // (A pack that gives its species' symbols has that many species.)
            const auto& symbols = content().names().symbols;
            for (std::size_t i = 0; i < (*cluster)->systems.size() && !symbols.empty(); ++i) {
                const auto& system = (*cluster)->systems[i];
                if (system.species >= symbols.size())
                    add(path, "system " + std::to_string(i) + " ('" + system.name + "')",
                        core::tr("check.species_has_no_entry_symbols",
                                 {std::to_string(system.species),
                                  std::to_string(system.species + 1),
                                  std::to_string(symbols.size()),
                                  std::to_string(highest_species(**cluster))}));
            }
        }
        if (cluster_numbers_.empty())
            add("clusters/1.json", "(file)", core::tr("check.pack_has_no_cluster_game"));
    }

    /// What single systems change in the prices (`systems` of `prices.json`) that does not come out
    /// as written with the people who hold the system.
    void check_system_prices(const games::hooks::game_data& known) {
        namespace trade = games::trade;
        if (known.system_prices.empty())
            return;
        for (const int n : cluster_numbers_) {
            const auto cluster = lazy_->cluster(n);
            if (!cluster || !*cluster)
                continue;
            for (const auto& system : (*cluster)->systems) {
                const auto found = known.system_prices.find(trade::system_key(system.key()));
                const auto* const people = known.traits(static_cast<int>(system.species));
                if (found == known.system_prices.end() || !people)
                    continue;
                const auto row = known.prices.find(people->name);
                if (row == known.prices.end())
                    continue;
                for (const auto& [side, change, prices] :
                     {std::tuple{"sells", &found->second.sells.change, &row->second.sells},
                      std::tuple{"buys", &found->second.buys.change, &row->second.buys}})
                    for (const auto& [item, by] : *change) {
                        const int price = prices->at(static_cast<std::size_t>(item));
                        const auto& id = known.items->at(item).id;
                        const std::string at =
                            "systems." + system.name + ".change." + std::string(side) + "." + id;
                        if (price == 0)
                            add_warning(
                                "prices.json", at,
                                core::tr("check.does_nothing_because_do_not", {people->name, id}));
                        else if (price + by < 1 || price + by > trade::largest_price)
                            add_warning("prices.json", at,
                                        core::tr("check.would_make_price_price_from",
                                                 {std::to_string(price + by),
                                                  std::to_string(trade::largest_price),
                                                  (price + by < 1
                                                       ? std::string("1")
                                                       : std::to_string(trade::largest_price))}));
                    }
            }
        }
    }

    /// The game's own data files (`species.json`, `clusters.json`, `encounters.json`,
    /// `prices.json`, `talk_prices.json`, `game.json`), read as the launcher reads them, and the
    /// game's modules loaded over them (which finds a name the data gives that nothing in the
    /// program answers to).
    void check_game_files() {
        constexpr std::array<std::string_view, 6> data_files{"species.json",     "clusters.json",
                                                             "encounters.json",  "prices.json",
                                                             "talk_prices.json", "game.json"};
        bool any = std::ranges::any_of(
            data_files, [&](std::string_view file) { return has(std::string(file)); });
        // (A bundled mod's data files go over the pack's as the launcher loads them, so a mod that
        // gives one is judged even when the pack gives none.)
        auto dirs = gp::bundled_mod_dirs(dir_, *manifest_);
        if (dirs)
            for (const auto& mod_dir : *dirs)
                for (const auto file : data_files) {
                    std::error_code error;
                    if (fs::exists(mod_dir / std::string(file), error))
                        any = true;
                }
        // (A module of the program may put its own copy where the pack has no such file.)
        if (gp::module_of(*manifest_) != std::string(gp::pack_module_id))
            any = true;
        if (!any)
            return;
        modules_told_ = true; // (what goes wrong from here on is told here)
        // (The pack's files with the bundled mods layered over them, as the launcher mounts them.)
        vfs::vfs files;
        if (auto source = vfs::directory_source::open(dir_))
            files.mount("pack", std::move(*source));
        ext::player_mods mods;
        // (The pack's own script is loaded as the launcher loads it: what it registers, such as the
        // makers of its species' fights, is what the data's names are judged against.)
        auto script = gp::own_script_mod(dir_, *manifest_);
        const bool has_script = script && script->has_value();
        if ((dirs && !dirs->empty()) || has_script) {
            ext::builtin_names builtins;
            for (const auto& module : games::builtin_modules())
                builtins.known.emplace_back(module.id);
            builtins.running = {std::string(games::common_module_id), gp::module_of(*manifest_)};
            // (No folder of the player's mods: only the game's own are looked for.)
            auto found = ext::find_player_mods(dir_ / "no-player-mods", std::nullopt,
                                               games::old_names::files, builtins,
                                               dirs ? *dirs : std::vector<fs::path>{});
            if (!found) {
                add_error("game.toml", found.error());
                return;
            }
            mods = std::move(*found);
            if (has_script)
                if (const auto added = gp::add_own_script(mods, std::move(*script)); !added) {
                    add_error("game.toml", added.error());
                    return;
                }
            if (const auto mounted = ext::mount_player_mods(files, mods); !mounted) {
                add_error("game.toml", mounted.error());
                return;
            }
        }
        const auto host = games::host::game_host::open_pack(files, gp::module_of(*manifest_));
        auto& data = host->data_to_set();
        // (The same steps, in the same order, as the launcher takes before its modules load.)
        std::vector<std::string> warnings;
        const auto step = [&](const core::result<void>& done) {
            if (!done)
                add_error("(pack)", done.error());
            return static_cast<bool>(done);
        };
        if (!step(gp::apply_pack_options(data, *manifest_)) ||
            !step(gp::read_pack_cues(files, data, warnings)) ||
            !step(gp::read_pack_numbers(files, data)) ||
            !step(gp::read_pack_species_fields(files, data)) ||
            !step(gp::read_pack_systems(files, data)) ||
            !step(gp::read_pack_game_data(files, data)))
            return;
        if (const auto loaded = host->load_modules(games::builtin_modules(), mods); !loaded) {
            add_module_error(loaded.error());
            return;
        }
        // Every species a cluster's system names is one the game has (0 is no one, 1 the player's
        // people).
        const auto& known = host->data();
        ship_layout_ = known.ship_layout;
        fight_world_ = known.fight_world;
        for (const auto& traits : known.species_list)
            species_named_.insert(traits.name);
        for (const auto& file : known.program_files)
            add_warning(file, "(file)", core::tr("check.pack_has_no_such_file"));
        check_system_prices(known);
        if (known.species_list.empty())
            return;
        for (const int n : cluster_numbers_) {
            if (lfs_.contains(vfs::normalise_path("clusters/" + std::to_string(n) + ".json")))
                continue;
            const auto cluster = lazy_->cluster(n);
            if (!cluster || !*cluster)
                continue;
            for (std::size_t i = 0; i < (*cluster)->systems.size(); ++i) {
                const auto& system = (*cluster)->systems[i];
                const int number = static_cast<int>(system.species);
                if (number > 1 && !known.traits(number))
                    add("clusters/" + std::to_string(n) + ".json",
                        "system " + std::to_string(i) + " ('" + system.name + "')",
                        core::tr("check.species_not_one_species_species",
                                 {std::to_string(number)}));
            }
        }
    }

    /// What the species' scripts say of the ships they place, for the encounters.
    void note_species_ships(games::host::game_host& host) {
        const auto& known = host.data();
        player_radius_ = known.fight_numbers.player_radius;
        // (A pack with no data files of the game's own: its ship and fight numbers are these.)
        if (!fight_world_) {
            ship_layout_ = known.ship_layout;
            fight_world_ = known.fight_world;
        }
        for (const auto& traits : known.species_list)
            species_named_.insert(traits.name);
        auto& services = host.services();
        if (!services.has<games::hooks::fight_rules>())
            return;
        const auto rules = ext::service_ref<games::hooks::fight_rules>(services);
        const std::map<std::string, core::byte_vector> no_files;
        for (const auto& traits : known.species_list) {
            const auto made = rules->species(
                traits.number,
                {host.species_maker_catalog().stats(), no_files,
                 [&known](games::hooks::species_number n) { return known.traits(n); }});
            const auto* const wide = made ? made->wide() : nullptr;
            if (wide && wide->places()) {
                const auto kinds = wide->kinds();
                species_kinds_[traits.name] = {kinds.begin(), kinds.end()};
            }
            const auto& files = traits.presentation.fleet_files;
            if (files.empty())
                continue;
            if (const auto colours = game_content().colours("fleet." + files.front()))
                for (std::size_t i = 192; i < 256; ++i) {
                    const auto& c = colours->colors.colors[i];
                    auto& kept = species_colours_[traits.name];
                    kept.insert(kept.end(), {c.r, c.g, c.b});
                }
        }
    }

    /// The encounters of the pack (`encounters/<name>.json`): each reads, names systems of the
    /// pack's clusters and species of the game's, and places ships their scripts can place, none
    /// over another or over the player's.
    void check_encounters() {
        std::set<std::string> systems;
        for (const int n : cluster_numbers_) {
            if (lfs_.contains(vfs::normalise_path("clusters/" + std::to_string(n) + ".json")))
                continue;
            if (const auto cluster = lazy_->cluster(n); cluster && *cluster)
                for (const auto& system : (*cluster)->systems)
                    systems.insert(system.key());
        }
        const auto files = in_folder("encounters", ".json");
        // (The species as the game loads them: a pack on a module of the program has the module's.)
        if (!files.empty() && manifest_)
            if (auto* const game = loaded_game())
                note_species_ships(*game);
        std::map<std::string, std::string> texts; // name -> the file's text
        for (const auto& path : files) {
            const auto text = read_text(dir_ / path);
            if (text && !lfs_.contains(vfs::normalise_path(path))) {
                check_encounter_text(path, *text, systems);
                texts.emplace(stem_of(path), *text);
            }
        }
        check_improved_encounters(texts);
    }

    /// The fleets of `rules/fleet_ships.json`: each holds only kinds of ship the people's script
    /// can set up, and no more of one than the script takes. And the models of its ships and
    /// weapons: each is in the list it is drawn from.
    void check_fleets() {
        if (!manifest_ || !fs::is_regular_file(dir_ / games::common::fleet_ships_file))
            return;
        auto* const game = loaded_game();
        if (!game)
            return;
        note_species_ships(*game);
        const std::string file(games::common::fleet_ships_file);
        for (const auto& [name, people] : game->data().fleet_ships.peoples) {
            const auto* const traits = game->data().traits(game->data().species_of(name));
            if (traits)
                for (const auto& wrong :
                     games::common::models_beyond(people, *traits, game_content()))
                    add(file, "peoples." + name + ".ships", wrong);
            const auto known = species_kinds_.find(name);
            if (known == species_kinds_.end())
                continue; // (its script does not say what it can set up)
            for (const auto& wrong : games::combat::fleets_beyond(people, known->second))
                add(file, "peoples." + name + ".fleets", wrong);
        }
    }

    /// The improved versions among the encounters: each stands in for one that is there, no two
    /// for the same one, and where the original has changed since it was copied, that is told.
    void check_improved_encounters(const std::map<std::string, std::string>& texts) {
        const auto file_of = [](const std::string& name) { return "encounters/" + name + ".json"; };
        const auto same = [](const std::string& a, const std::string& b) {
            return vfs::normalise_path(a) == vfs::normalise_path(b);
        };
        std::vector<games::supply::place_encounter> all;
        for (const auto& [name, text] : texts)
            if (auto read = games::supply::read_place_encounter(text, name, file_of(name)))
                all.push_back(std::move(*read));
        for (const auto& one : all) {
            if (one.improves.empty())
                continue;
            const auto original = std::ranges::find_if(
                texts, [&](const auto& it) { return same(it.first, one.improves); });
            const auto path = file_of(one.name);
            if (original == texts.end()) {
                add_warning(path, "'improves'",
                            core::tr("check.pack_has_no_encounter_file",
                                     {file_of(one.improves), one.improves}));
                continue;
            }
            std::optional<std::string> base;
            if (std::error_code error; fs::is_regular_file(dir_ / (path + ".base"), error))
                base = read_text(dir_ / (path + ".base"));
            if (const auto told = games::supply::original_moved_on(
                    path, texts.at(one.name), file_of(original->first), original->second, base))
                add_warning(path, "(file)", *told);
        }
        if (const auto replaced = games::supply::replace_improved(all); !replaced)
            add_error("encounters", replaced.error());
    }

    void check_encounter_text(const std::string& path, std::string_view text,
                              const std::set<std::string>& systems) {
        const auto read = games::supply::read_place_encounter(text, stem_of(path), path);
        if (!read) {
            add_error(path, read.error());
            return;
        }
        for (const auto& system : read->at)
            if (!systems.empty() && !systems.contains(system))
                add(path, "'at'", core::tr("check.no_system_pack_called_encounter", {system}));
        check_encounter_ships(path, *read);
        check_encounter_numbers(path, read->numbers);
        check_encounter_bodies(path, *read);
    }

    static std::string small_letters(std::string_view text) {
        std::string out(text);
        for (auto& c : out)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return out;
    }

    /// The places the pack's own layout of the system named `system` gives (none: none).
    body_places layout_of(const std::string& system) const {
        // (Looked for afresh: the studio writes one while its checker is held.)
        std::error_code error;
        for (const auto& entry : fs::directory_iterator(dir_ / "bodies", error)) {
            if (entry.path().extension() != ".json")
                continue;
            const std::string path = "bodies/" + entry.path().filename().string();
            if (const auto text = read_text(dir_ / path))
                if (const auto read = games::supply::read_body_layout(*text, path);
                    read && small_letters(read->system) == small_letters(system))
                    return read->places;
        }
        return {};
    }

    /// How far a place of a system's map is from the middle of the space.
    static double far_from(const std::array<int, 3>& a, const std::array<int, 3>& b = {}) {
        double sum = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            const double d = static_cast<double>(a[k]) - b[k];
            sum += d * d;
        }
        return std::sqrt(sum);
    }

    /// The bodies `moved` puts somewhere in the system named `system`: it has each, none covers
    /// where the ship arrives, none is farther than the sky reaches and none lies in another.
    void check_moved_bodies(const std::string& path, const std::string& system,
                            const body_places& moved, const body_places& all) {
        const auto there = bodies_of(system, all);
        for (const auto& [id, place] : moved) {
            const std::string where = "'bodies' '" + id + "'";
            const auto body = std::ranges::find(there, id, &body_fact::id);
            if (body == there.end()) {
                std::string has;
                for (const auto& one : there)
                    has += (has.empty() ? "" : ", ") + one.id;
                add(path, where,
                    has.empty() ? core::tr("check.packs_scenery_shows_no_bodies", {system})
                                : core::tr("check.system_has_no_bodies", {system, id, has}));
                continue;
            }
            const auto units = static_cast<long long>(far_from(place));
            if (units <= body->radius) {
                const std::string said =
                    core::tr("check.body_put_over_where_ship",
                             {system, std::to_string(units), std::to_string(body->radius)});
                // (A second body with hit boxes may leave the middle of its sphere open.)
                if (id == "sys.second")
                    add_warning(path, where, said);
                else
                    add(path, where, said);
            }
            if (sky_too_far(system, id, units, body->radius))
                add(path, where, core::tr("check.body_too_far_off_true", {system}));
            for (const auto& other : there)
                if (other.id != id && (!moved.contains(other.id) || other.id < id) &&
                    far_from(place, other.place) < static_cast<double>(body->radius + other.radius))
                    add_warning(
                        path, where,
                        core::tr("check.body_lies_move_them_least",
                                 {system, other.id, std::to_string(body->radius + other.radius)}));
        }
    }

    bool sky_too_far(const std::string& system, const std::string& id, long long units,
                     long long radius) const {
        const auto& places = content().cockpit().scenery.sky.places;
        const auto found = places.find(small_letters(system));
        if (found == places.end() || id == "sys.second" || radius <= 0)
            return false;
        const bool world = id == "sys.world";
        if (world ? !found->second.has_world : !found->second.has_sun)
            return false;
        const auto& body = world ? found->second.world : found->second.sun;
        return static_cast<double>(body.radius) * static_cast<double>(units) /
                   static_cast<double>(radius) >
               static_cast<double>(1LL << 40);
    }

    /// The models a pack's lighting keeps in their own light are models of the game's.
    void check_own_light() {
        const auto lighting = game_content().lighting();
        if (!lighting)
            return;
        const auto& c = game_content();
        games::scene3d::model_table models(games::scene3d::model_table::source{
            [&c](std::string_view name) -> std::shared_ptr<const formats::model_catalog> {
                return c.has_models(name) ? c.model_set(name) : nullptr;
            },
            [&c](std::string_view name) { return c.mesh_names(name); },
            [&c](std::string_view name) { return c.model_set_fault(name); },
            [&c](std::string_view name, std::string_view mesh) {
                return c.moves_of_model(name, mesh);
            }});
        for (const auto& name : lighting->own_light) {
            const auto colon = name.find(':');
            const std::string set = name.substr(0, colon), entry = name.substr(colon + 1);
            const std::string file(games::supply::lighting_path);
            if (!c.has_models(set))
                add(file, "own_light", core::tr("check.names_set_which_game_has", {name, set}));
            else if (const auto found = models.find(set, entry); !found)
                add(file, "own_light", "'" + name + "': " + found.error().message);
        }
    }

    /// The sets that have the model `name` (as `content/model_looks.json` names models), each with
    /// the mesh's name.
    std::vector<std::pair<std::string, std::string>> models_named(const std::string& name) {
        std::vector<std::string> sets;
        std::error_code missing;
        for (const auto& entry : fs::directory_iterator(dir_ / "models", missing))
            if (entry.path().extension() == ".json")
                sets.push_back(entry.path().stem().string());
        std::vector<std::pair<std::string, std::string>> out;
        const auto colon = name.find(':');
        const auto mesh = name.substr(colon == std::string::npos ? 0 : colon + 1);
        for (const auto& set : sets)
            if (colon == std::string::npos || set == name.substr(0, colon))
                for (const auto& [entry, radius] : game_content().mesh_names(set))
                    if (entry == mesh)
                        out.emplace_back(set, mesh);
        return out;
    }

    /// The textures of `textures/textures.json` are pictures that can be laid on models, and what
    /// `content/model_looks.json` has models wear can be worn.
    void check_textures() {
        const std::string file(games::supply::textures_path);
        games::supply::texture_list list;
        const bool listed = files_.exists(file);
        if (listed) {
            const auto bytes = files_.read(file);
            // (Of a wrong form: told where the pack's content is read.)
            const auto read = bytes ? games::supply::read_textures_json(
                                          std::string(bytes->begin(), bytes->end()), file)
                                    : std::unexpected(bytes.error());
            if (!read)
                return;
            list = *read;
            need_textures_format(file);
        }
        std::map<std::string, std::shared_ptr<const render::pattern>> patterns;
        std::size_t total = 0;
        for (const auto& [name, entry] : list)
            if (auto made = read_texture(file, name, entry)) {
                for (const auto& level : made->levels)
                    total += level.pixels.size();
                patterns.emplace(name, std::make_shared<const render::pattern>(std::move(*made)));
            }
        if (total > games::supply::most_texture_bytes)
            add(file, "textures",
                core::tr("check.textures_take_mib_together_their", {std::to_string(total >> 20)}));
        for (const auto& path : in_folder("textures", ".png"))
            if (const auto stem = fs::path(path).stem().string(); !list.contains(stem))
                add_warning(path, "(file)",
                            core::tr("check.picture_not_no_model_can", {file, stem}));
        const std::string looks_file(games::supply::looks_path);
        const auto bytes = files_.exists(looks_file)
                               ? files_.read(looks_file)
                               : core::result<core::byte_vector>(core::fail(
                                     core::errc::not_found, core::tr("check.there_no_looks")));
        const auto looks = bytes ? games::supply::read_model_looks_json(
                                       std::string(bytes->begin(), bytes->end()), looks_file)
                                 : std::unexpected(bytes.error());
        if (!looks)
            return;
        std::set<std::string> models, worn;
        for (const auto& [name, parts] : looks->parts)
            for (const auto& [part, look] : parts)
                if (look.texture) {
                    models.insert(name);
                    worn.insert(look.texture->texture);
                }
        for (const auto& [name, areas] : looks->areas) {
            models.insert(name);
            for (const auto& area : areas)
                worn.insert(area.look.texture);
        }
        for (const auto& [name, marks] : looks->marks) {
            models.insert(name);
            for (const auto& mark : marks)
                worn.insert(mark.texture);
        }
        if (!models.empty() && !listed)
            need_textures_format(core::tr("check.textures", {looks_file}));
        for (const auto& name : models)
            check_dress(looks_file, name, *looks, list, patterns);
        for (const auto& [name, entry] : list)
            if (!worn.contains(name))
                add_warning(file, "'" + name + "'",
                            core::tr("check.no_model_wears_texture_name", {looks_file}));
    }

    /// A pack with evenly lit meshes, or textures stronger than 100 per cent, says the format that
    /// brought them.
    void check_even_light_format() {
        if (!manifest_ || manifest_->format >= gp::even_light_format)
            return;
        const auto need = [&](const std::string& what) {
            add(std::string(gp::manifest_file), "format",
                core::tr("check.pack_has_which_needs_pack",
                         {what, std::to_string(gp::even_light_format)}));
        };
        const auto text = [&](const std::string& path) {
            const auto bytes = files_.read(path);
            return bytes ? std::string(bytes->begin(), bytes->end()) : std::string();
        };
        // (A file of a wrong form is told of where the pack's content is read.)
        for (const auto& path : in_folder("models", ".json"))
            if (const auto list = games::supply::read_mesh_list_json(text(path), path))
                for (const auto& entry : list->entries)
                    if (entry.smooth) {
                        need(core::tr("check.smooth_on_mesh", {path, entry.name}));
                        break;
                    }
        const std::string looks_file(games::supply::looks_path);
        if (!files_.exists(looks_file))
            return;
        const auto looks = games::supply::read_model_looks_json(text(looks_file), looks_file);
        if (!looks)
            return;
        const auto strong = [](const games::supply::texture_look& look) {
            return look.strength.value_or(0) > games::supply::most_strength_on_plain;
        };
        std::set<std::string> models;
        for (const auto& [name, parts] : looks->parts)
            for (const auto& [part, look] : parts)
                if (look.texture && strong(*look.texture))
                    models.insert(name);
        for (const auto& [name, areas] : looks->areas)
            for (const auto& area : areas)
                if (strong(area.look))
                    models.insert(name);
        if (!models.empty())
            need(core::tr("check.textures_strength_above_100_on", {looks_file, *models.begin()}));
    }

    /// A pack that has parts of glass says the format that brought them.
    void check_glass_format() {
        const std::string file(games::supply::looks_path);
        if (!manifest_ || manifest_->format >= gp::glass_format || !files_.exists(file))
            return;
        const auto bytes = files_.read(file);
        // (A file of a wrong form is told of where the pack's content is read.)
        const auto looks = bytes ? games::supply::read_model_looks_json(
                                       std::string(bytes->begin(), bytes->end()), file)
                                 : std::unexpected(bytes.error());
        if (!looks)
            return;
        for (const auto& [name, parts] : looks->parts)
            for (const auto& [part, look] : parts)
                if (look.glass > 0) {
                    add(std::string(gp::manifest_file), "format",
                        core::tr("check.pack_has_glass_on_which",
                                 {file, name, std::to_string(gp::glass_format)}));
                    return;
                }
    }

    /// The lists of `models/` and the models they name, each once: one that cannot be read, and a
    /// picture that one is painted with and the game cannot use, and what else a model holds that
    /// the game makes nothing of.
    void check_models() {
        std::set<std::string> told;
        for (const auto& path : in_folder("models", ".json")) {
            const auto bytes = files_.read(path);
            const auto list = bytes ? games::supply::read_mesh_list_json(
                                          std::string(bytes->begin(), bytes->end()), path)
                                    : std::unexpected(bytes.error());
            if (!list) {
                if (!lfs_.contains(vfs::normalise_path(path)))
                    add_error(path, list.error());
                continue;
            }
            check_shared_clips(path, *list);
            for (const auto& entry : list->entries) {
                std::vector<std::string> files{entry.file};
                for (const auto& level : entry.levels)
                    files.push_back(level.file);
                for (const auto& name : files) {
                    const std::string file = "models/" + name;
                    if (lfs_.contains(vfs::normalise_path(file)) || !told.insert(file).second)
                        continue;
                    const auto held = files_.read(file);
                    const auto model = held ? games::supply::read_mesh_file(*held, entry.scale)
                                            : std::unexpected(held.error());
                    if (model)
                        check_model(file, *model);
                    else if (held)
                        add(file, "(file)", model.error().message);
                    else
                        add(path, "'" + entry.name + "'",
                            core::tr("check.model_file_cannot_read", {file, held.error().message}));
                }
            }
        }
    }
    /// The clips the models of a list share and the marks of its clips: the files are there and
    /// made for the models' skeletons, and each mark is a moment of a clip, with a sound the game
    /// has.
    void check_shared_clips(const std::string& path, const games::supply::mesh_list& list) {
        const auto pointer = [this](const std::string& file) {
            return lfs_.contains(vfs::normalise_path("models/" + file));
        };
        std::set<std::string> told, used;
        for (const auto& entry : list.entries) {
            used.insert(entry.file);
            used.insert(entry.clips.begin(), entry.clips.end());
            if (!entry.clips.empty())
                need_animation_format(core::tr("check.mesh_with_clips", {path, entry.name}));
            if (!entry.actions.empty())
                need_animation_format(core::tr("check.mesh_with_actions", {path, entry.name}));
            if (!entry.expressions.empty() || entry.mouth)
                need_animation_format(core::tr("check.mesh_with_face", {path, entry.name}));
            if (!entry.moves.empty())
                need_animation_format(core::tr("check.mesh_with_moves", {path, entry.name}));
            if ((entry.clips.empty() && list.marks.empty() && entry.expressions.empty() &&
                 !entry.mouth && entry.actions.empty() && entry.moves.empty()) ||
                pointer(entry.file) || std::ranges::any_of(entry.clips, pointer))
                continue;
            const auto moves =
                games::supply::moves_of_mesh(list, entry, [this](const std::string& file) {
                    return files_.read("models/" + file);
                });
            if (!moves)
                continue; // (told of with its file)
            for (const auto& why : moves->left_out)
                if (told.insert(why).second)
                    add(path, "'" + entry.name + "'", why);
            for (const auto& [file, parts] : moves->lacking) {
                std::string names;
                for (const auto& part : parts)
                    names += (names.empty() ? "'" : ", '") + part + "'";
                add_warning(path, "'" + entry.name + "'",
                            core::tr("check.clips_move_parts_model_lacks", {file, names}));
            }
        }
        if (!list.marks.empty())
            need_animation_format(core::tr("check.list_with_marks", {path}));
        for (const auto& [file, clips] : list.marks) {
            if (!used.contains(file))
                add(path, "marks", core::tr("check.marks_of_no_model", {file}));
            for (const auto& [clip, marks] : clips)
                for (const auto& mark : marks)
                    if (!mark.sound.empty())
                        mark_sounds_.push_back(
                            {path, "marks: '" + file + "': '" + clip + "'", mark.sound});
        }
    }
    /// The sounds of marks, each judged once `cues.json` has been read.
    struct mark_sound {
        std::string file, place, sound;
    };
    std::vector<mark_sound> mark_sounds_;
    /// The 3D models of the pack's rooms, each read once.
    games::room::figure_store figures_{
        [this](const std::string& file) { return files_.read("models/" + file); }};
    void check_mark_sounds() {
        for (const auto& one : mark_sounds_)
            if (!cues_ || !cues_->find(one.sound))
                add(one.file, one.place,
                    core::tr("check.sound_not_cue",
                             {one.sound,
                              (cues_ ? "cues.json" : core::tr("check.pack_has_no_usable_cues"))}));
    }

    void check_model(const std::string& file, const formats::gltf_model& model) {
        for (const auto& why : games::present::pictures_of(model).refused)
            add_warning(file, "(model)", why);
        for (const auto& what : model.ignored)
            add_warning(file, "(model)", what);
        if (!model.motion_fault.empty())
            add_warning(file, "(model)", model.motion_fault);
    }

    /// The lists of meshes in `models/`: one the game cannot read, where nothing has told of it yet
    /// (it then shows none of its meshes, saying nothing); and the pictures the meshes are painted
    /// from as balls: each is there and of a form a ball can have, and a pack with one in full
    /// colour says the format that brought it.
    void check_mesh_lists() {
        std::string newer; // (the first thing that needs the format)
        for (const auto& path : in_folder("models", ".json")) {
            const auto bytes = files_.read(path);
            const auto list = bytes ? games::supply::read_mesh_list_json(
                                          std::string(bytes->begin(), bytes->end()), path)
                                    : std::unexpected(bytes.error());
            if (!list) {
                if (std::ranges::none_of(
                        found_, [&](const problem& p) { return !p.warning && p.file == path; }))
                    add_error(path, list.error());
                continue;
            }
            for (const auto& entry : list->entries) {
                if (entry.ball.empty())
                    continue;
                if (entry.ball_night && newer.empty())
                    newer = core::tr("check.ball_night_on_mesh", {path, entry.name});
                const std::string picture = "models/" + entry.ball;
                if (lfs_.contains(vfs::normalise_path(picture)))
                    continue;
                const auto refused = [&](const std::string& why) {
                    add(path, "'" + entry.name + "'",
                        core::tr("check.balls_picture_cannot_used", {picture, why}));
                };
                const auto file = files_.read(picture);
                if (!file) {
                    refused(file.error().message);
                    continue;
                }
                const auto about = formats::describe_png(*file);
                if (!about) {
                    refused(about.error().message);
                    continue;
                }
                if (const auto fits = games::present::ball_picture_fits(*about); !fits)
                    refused(fits.error().message);
                // (Its pixels too: the game cannot use a picture that is damaged further in.)
                else if (const auto whole = formats::decode_png(*file); !whole)
                    refused(whole.error().message);
                else if (!about->pal && newer.empty())
                    newer = core::tr("check.ball_in_full_colour", {path, entry.name});
                else if (about->pal && entry.ball_night)
                    add_warning(path, "'" + entry.name + "'",
                                core::tr("check.ball_night_with_palette", {picture}));
            }
        }
        if (manifest_ && !newer.empty() && manifest_->format < gp::full_colour_balls_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.pack_has_which_needs_pack",
                         {newer, std::to_string(gp::full_colour_balls_format)}));
    }

    /// A pack that has textures says the format that brought them.
    void need_textures_format(const std::string& what) {
        if (manifest_ && manifest_->format < gp::textures_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.pack_has_which_needs_pack",
                         {what, std::to_string(gp::textures_format)}));
    }

    /// The texture `name` of the list `file`, if its picture can be used; what is wrong with it,
    /// and what will not look right, is told.
    std::optional<render::pattern> read_texture(const std::string& file, const std::string& name,
                                                const games::supply::texture_entry& entry) {
        const auto path = games::supply::texture_picture(name);
        if (lfs_.contains(vfs::normalise_path(path)))
            return std::nullopt;
        if (!files_.exists(path)) {
            add(file, "'" + name + "'",
                core::tr("check.textures_picture_not_pack_add", {path, name}));
            return std::nullopt;
        }
        const auto bytes = files_.read(path);
        const auto image = bytes ? formats::decode_png(*bytes) : std::unexpected(bytes.error());
        const auto rgba =
            image ? games::supply::texture_pixels(*image) : std::unexpected(image.error());
        if (!rgba) {
            add(path, "(file)", rgba.error().message);
            return std::nullopt;
        }
        auto made = render::make_pattern(*rgba, entry.kind);
        if (!made) {
            add(path, "(file)", core::tr("check.texture_cannot_used", {made.error().message}));
            return std::nullopt;
        }
        if (entry.kind == render::pattern::kind::detail) {
            if (render::has_colour(*rgba))
                add(path, "(file)", core::tr("check.texture_kind_detail_which_made"));
            if (const double off = render::grey_balance(*rgba);
                std::abs(off) > render::grey_balance_most)
                add(path, "(file)",
                    core::tr("check.greys_picture_on_whole_texture",
                             {std::to_string(std::lround(off + 128)),
                              (off > 0 ? core::tr("check.darker") : core::tr("check.lighter"))}));
        }
        if (entry.kind != render::pattern::kind::mark && !made->round && !joins(*rgba))
            add_warning(path, "(file)", core::tr("check.pictures_opposite_edges_do_not"));
        return std::move(*made);
    }

    /// Whether a picture's opposite edges differ no more than its neighbouring rows and columns
    /// do (by some room).
    static bool joins(const content::image& rgba) {
        const auto differ = [&](int x0, int y0, int x1, int y1) {
            const auto at = [&](int x, int y) {
                return rgba.pixels.data() +
                       (static_cast<std::size_t>(y) * static_cast<std::size_t>(rgba.width) +
                        static_cast<std::size_t>(x)) *
                           4;
            };
            double sum = 0;
            for (int ch = 0; ch < 3; ++ch)
                sum += std::abs(int{at(x0, y0)[ch]} - int{at(x1, y1)[ch]});
            return sum / 3;
        };
        const int w = rgba.width, h = rgba.height;
        // (The greatest mean step from any column to the next, and from any row to the next.)
        double columns = 0, rows = 0, side = 0, ends = 0;
        for (int x = 0; x < w; ++x) {
            double sum = 0;
            for (int y = 0; y < h; ++y)
                sum += differ(x, y, (x + 1) % w, y);
            (x + 1 < w ? columns : side) = x + 1 < w ? std::max(columns, sum / h) : sum / h;
        }
        for (int y = 0; y < h; ++y) {
            double sum = 0;
            for (int x = 0; x < w; ++x)
                sum += differ(x, y, x, (y + 1) % h);
            (y + 1 < h ? rows : ends) = y + 1 < h ? std::max(rows, sum / w) : sum / w;
        }
        return side <= columns * 1.5 + 4 && ends <= rows * 1.5 + 4;
    }

    /// What `looks` has the model `name` wear can be worn by it.
    void
    check_dress(const std::string& file, const std::string& name,
                const games::supply::model_looks& looks, const games::supply::texture_list& list,
                const std::map<std::string, std::shared_ptr<const render::pattern>>& patterns) {
        using games::supply::texture_look;
        using kind = render::pattern::kind;
        games::present::model_dress dress;
        if (const auto at = looks.parts.find(name); at != looks.parts.end())
            for (const auto& [part, look] : at->second)
                if (look.texture)
                    dress.parts.emplace(part, *look.texture);
        if (const auto at = looks.areas.find(name); at != looks.areas.end())
            dress.areas = at->second;
        if (const auto at = looks.marks.find(name); at != looks.marks.end())
            dress.marks = at->second;
        const auto has_texture = [&](const std::string& key, const std::string& whose,
                                     const std::string& texture) {
            if (list.contains(texture))
                return true;
            std::string names;
            for (const auto& [known, entry] : list)
                names += (names.empty() ? "" : ", ") + known;
            add(file, key,
                core::tr("check.there_no_texture_has",
                         {whose, texture, std::string(games::supply::textures_path),
                          (names.empty() ? core::tr("check.none") : names)}));
            return false;
        };
        const auto laid = [&](const std::string& key, const std::string& whose,
                              const texture_look& look) {
            if (look.texture.empty() || !has_texture(key, whose, look.texture))
                return;
            if (list.at(look.texture).kind == kind::mark) {
                add(file, key,
                    core::tr("check.texture_kind_mark_which_laid", {whose, look.texture}));
                return;
            }
            const auto at = patterns.find(look.texture);
            if (at == patterns.end() || !look.lay)
                return;
            const bool round =
                *look.lay == texture_look::way::round || *look.lay == texture_look::way::sun;
            if (round != at->second->round)
                add(file, key,
                    core::tr("check.texture",
                             {whose, look.texture,
                              (round ? core::tr("check.one_square_picture_lay_round")
                                     : core::tr("check.six_squares_one_under_another"))}));
        };
        const std::string whose = "'" + name + "': ";
        for (const auto& [part, look] : dress.parts)
            laid("parts", core::tr("check.part", {whose, part}), look);
        for (std::size_t n = 0; n < dress.areas.size(); ++n)
            laid("areas", whose + "entry " + std::to_string(n + 1) + ": ", dress.areas[n].look);
        for (std::size_t n = 0; n < dress.marks.size(); ++n) {
            const auto of = whose + "entry " + std::to_string(n + 1) + ": ";
            const auto& texture = dress.marks[n].texture;
            if (has_texture("marks", of, texture) && list.at(texture).kind != kind::mark)
                add(file, "marks",
                    core::tr("check.texture_not_kind_mark_name",
                             {of, texture, std::string(games::supply::textures_path)}));
        }
        const auto found = models_named(name);
        if (found.empty()) {
            add(file, "textures", core::tr("check.not_name_model_game_has", {name}));
            return;
        }
        for (const auto& [set, mesh] : found)
            check_worn(file, name, set, mesh, dress, list, patterns);
    }

    /// The same on the mesh `mesh` of the set `set`: each part and area is one of its own, each
    /// marking falls on something, and no pattern repeats so often that it is only noise.
    void check_worn(const std::string& file, const std::string& name, const std::string& set,
                    const std::string& mesh, const games::present::model_dress& dress,
                    const games::supply::texture_list& list,
                    const std::map<std::string, std::shared_ptr<const render::pattern>>& patterns) {
        const auto meshes = meshes_of(set);
        if (!meshes || !*meshes)
            return;
        const auto at =
            std::ranges::find((*meshes)->models, mesh, &games::supply::mesh_model_entry::name);
        if (at == (*meshes)->models.end())
            return;
        const std::string whose = "'" + name + "': ";
        const bool ball = is_ball(set, mesh);
        if (ball) {
            if (!dress.marks.empty() || !dress.areas.empty())
                add(file, dress.marks.empty() ? "areas" : "marks",
                    core::tr("check.drawn_smooth_ball_which_can", {whose, set, mesh}));
            for (const auto& [part, look] : dress.parts) {
                const auto pattern = patterns.find(look.texture);
                if (part != games::supply::all_parts ||
                    (pattern != patterns.end() && !pattern->second->round))
                    add(file, "parts",
                        core::tr("check.drawn_smooth_ball_give_texture", {whose, set, mesh}));
            }
            return;
        }
        std::set<std::string> lit, lamps;
        std::array<float, 3> lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
        for (const auto& part : at->model.meshes) {
            const bool lamp = std::ranges::any_of(part.emissive, [](float c) { return c > 0; });
            (lamp ? lamps : lit).insert(part.material);
            for (const auto& p : part.positions)
                for (std::size_t k = 0; k < 3; ++k)
                    lo[k] = std::min(lo[k], p[k]), hi[k] = std::max(hi[k], p[k]);
        }
        std::string names;
        for (const auto& material : lit)
            names += (names.empty() ? "" : ", ") + material;
        const auto part_known = [&](const std::string& key, const std::string& of,
                                    const std::string& part) {
            if (part == games::supply::all_parts || lit.contains(part))
                return;
            add(file, key,
                core::tr("check.parts_can_wear_one",
                         {of,
                          (lamps.contains(part) ? core::tr("check.part_lamp_which_wears_no", {part})
                                                : core::tr("check.model_has_no_part", {part})),
                          set, mesh, (names.empty() ? core::tr("check.none") : names)}));
        };
        const float length = std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]});
        const auto big_enough = [&](const std::string& key, const std::string& of,
                                    const texture_look_of& look) {
            const auto entry = list.find(look.texture);
            const auto pattern = patterns.find(look.texture);
            if (entry == list.end() || pattern == patterns.end() || pattern->second->round ||
                look.lay == texture_look_of::way::file)
                return;
            const float size = look.size.value_or(entry->second.size);
            if (size * 200 < length)
                add_warning(file, key,
                            core::tr("check.one_repeat_covers_units_model",
                                     {of, look.texture, short_of(size), short_of(length),
                                      short_of(length / 16)}));
        };
        for (const auto& [part, look] : dress.parts) {
            const auto of = core::tr("check.part", {whose, part});
            if (!look.texture.empty() || !lamps.contains(part))
                part_known("parts", of, part);
            big_enough("parts", of, look);
        }
        for (std::size_t n = 0; n < dress.areas.size(); ++n) {
            const auto of = whose + "entry " + std::to_string(n + 1) + ": ";
            part_known("areas", of, dress.areas[n].part);
            big_enough("areas", of, dress.areas[n].look);
        }
        for (std::size_t n = 0; n < dress.marks.size(); ++n)
            for (const auto& part : dress.marks[n].parts)
                part_known("marks", whose + "entry " + std::to_string(n + 1) + ": ", part);
        // (Dressed as the game dresses it, in the units of its file.)
        auto model = games::present::make_mesh_model(at->model, 1.0f);
        const auto done =
            games::present::dress_model(model, dress, 1.0f, [&](const std::string& texture) {
                const auto one = patterns.find(texture);
                return one == patterns.end()
                           ? games::present::found_texture{}
                           : games::present::found_texture{one->second, list.at(texture).size};
            });
        for (std::size_t n = 0; n < done.marked.size(); ++n)
            if (!done.marked[n] && patterns.contains(dress.marks[n].texture) &&
                list.at(dress.marks[n].texture).kind == render::pattern::kind::mark)
                add(file, "marks",
                    core::tr("check.entry_marking_falls_on_no",
                             {whose, std::to_string(n + 1), dress.marks[n].texture, set, mesh,
                              short_of(-hi[0]), short_of(lo[2]), short_of(lo[1]), short_of(-lo[0]),
                              short_of(hi[2]), short_of(hi[1])}));
            else if (done.marked[n] && !done.shown[n])
                add_warning(file, "marks",
                            core::tr("check.entry_marking_not_seen_because",
                                     {whose, std::to_string(n + 1), dress.marks[n].texture}));
        for (std::size_t n = 0; n < done.areas.size(); ++n)
            if (!done.areas[n])
                add_warning(
                    file, "areas",
                    core::tr("check.entry_no_face_part_has", {whose, std::to_string(n + 1)}));
    }

    /// Whether the mesh `mesh` of `models/<set>.json` is painted from a picture as a ball.
    bool is_ball(const std::string& set, const std::string& mesh) {
        const std::string path = "models/" + set + ".json";
        const auto text = files_.read(path);
        if (!text)
            return false;
        const auto list =
            games::supply::read_mesh_list_json(std::string(text->begin(), text->end()), path);
        return list && std::ranges::any_of(list->entries, [&](const auto& entry) {
                   return entry.name == mesh && !entry.ball.empty();
               });
    }

    /// A number in few words: two places, no more than are needed.
    static std::string short_of(float v) {
        std::ostringstream out;
        out << std::round(v * 100) / 100;
        return out.str();
    }

    /// The models `content/model_looks.json` names are models of the game's, and the parts it has
    /// shine, or be glass, are parts of theirs that are lit.
    void check_model_looks() {
        const std::string file(games::supply::looks_path);
        if (!files_.exists(file))
            return;
        const auto bytes = files_.read(file);
        if (!bytes)
            return;
        // (Of a wrong form: told where the pack's content is read.)
        const auto looks =
            games::supply::read_model_looks_json(std::string(bytes->begin(), bytes->end()), file);
        if (!looks)
            return;
        const auto having = [this](const std::string& name) { return models_named(name); };
        const auto unknown = [&](const char* key, const std::string& name) {
            add(file, key, core::tr("check.not_name_model_game_has", {name}));
        };
        for (const auto& [name, lights] : looks->lamps)
            if (having(name).empty())
                unknown("lamps", name);
        for (const auto& [name, parts] : looks->parts) {
            const auto found = having(name);
            if (found.empty())
                unknown("parts", name);
            // (A set whose mesh has an entry of its own takes nothing from the one by the mesh's
            // name alone.)
            std::vector<std::pair<std::string, std::string>> taking;
            for (const auto& [set, mesh] : found)
                if (name == set + ":" + mesh || !looks->parts.contains(set + ":" + mesh))
                    taking.emplace_back(set, mesh);
            check_shine(file, name, parts, taking);
        }
        for (const auto& [name, emitters] : looks->emitters)
            if (having(name).empty())
                unknown("emitters", name);
        // (A part that a lamp or an emitter is fixed to is one of each model it is given to.)
        const auto fixed = [&](const char* key, const std::string& name, const auto& all) {
            for (const auto& one : all) {
                if (one.node.empty())
                    continue;
                need_animation_format(core::tr("check.looks_with_node", {file, name}));
                for (const auto& [set, mesh] : having(name))
                    check_moves(file, std::string(key) + "." + name + " ('" + one.id + "')",
                                set + ":" + mesh, one.node, moved_kind::part);
            }
        };
        for (const auto& [name, lights] : looks->lamps)
            fixed("lamps", name, lights);
        for (const auto& [name, emitters] : looks->emitters)
            fixed("emitters", name, emitters);
        check_emitters(file, *looks);
    }

    /// The radius of the largest of the models `name` stands for (0: none is known).
    double largest_radius(const std::string& name) {
        double largest = 0;
        for (const auto& [set, mesh] : models_named(name)) {
            const std::string path = "models/" + set + ".json";
            const auto text = files_.read(path);
            const auto list = text ? games::supply::read_mesh_list_json(
                                         std::string(text->begin(), text->end()), path)
                                   : core::fail(core::errc::not_found, path);
            if (list)
                for (const auto& entry : list->entries)
                    if (entry.name == mesh)
                        largest = std::max(largest, static_cast<double>(entry.radius));
        }
        return largest;
    }

    /// Each emitter gives off a kind of particles that the pack has and that has a rate, from a
    /// nozzle no larger than its model.
    void check_emitters(const std::string& file, const games::supply::model_looks& looks) {
        const auto kinds = particle_kinds();
        if (!kinds)
            return;
        for (const auto& [name, emitters] : looks.emitters)
            for (const auto& emitter : emitters) {
                if (const auto largest = largest_radius(name);
                    largest > 0 && std::max(emitter.nozzle[0], emitter.nozzle[1]) > largest)
                    add_warning(
                        file, "emitters",
                        core::tr("check.emitter_nozzle_larger_than_whole",
                                 {name, emitter.id, short_of(static_cast<float>(largest))}));
                const std::string whose = core::tr("check.emitter", {name, emitter.id});
                if (const auto wrong = effect_fault(*kinds, emitter.effect); !wrong.empty())
                    add(file, "emitters", whose + wrong);
                else if (kinds->at(emitter.effect).in_air())
                    add_warning(
                        file, "emitters",
                        core::tr("check.kind_particles_has_fall_drag", {whose, emitter.effect}));
            }
    }

    /// Each kind of particles the blows and blasts of `rules/fight_effects.json` let off is one the
    /// pack has, with a burst; and the pack asks for the lighting they are drawn with (a warning).
    void check_fight_particles() {
        const std::string file(games::common::fight_effects_file);
        const std::string kinds_file(games::supply::particles_path);
        const auto* const game = loaded_game();
        const auto kinds = particle_kinds();
        if (!game || !kinds)
            return; // (told of where the game is started, or the file is read)
        const auto& effects = game->data().fight_effects;
        std::string known;
        for (const auto& [name, one] : *kinds)
            if (one.burst > 0)
                known += (known.empty() ? "" : ", ") + name;
        bool any = false;
        const auto judge = [&](const std::string& place, const std::vector<std::string>& names,
                               bool blast) {
            for (const auto& name : names) {
                any = true;
                const auto kind = kinds->find(name);
                if (kind != kinds->end() && kind->second.burst > 0) {
                    if (kind->second.in_air())
                        add_warning(file, place + ".particles",
                                    core::tr("check.kind_particles_has_fall_drag_sway",
                                             {name, kinds_file}));
                    if (blast && kind->second.spread < 180)
                        add_warning(
                            file, place + ".particles",
                            core::tr("check.kind_particles_has_spread_under", {name, kinds_file}));
                    continue;
                }
                add(file, place + ".particles",
                    (kind == kinds->end()
                         ? core::tr("check.has_no_kind_particles", {kinds_file, name})
                         : core::tr("check.kind_particles_has_no_burst", {name, kinds_file})) +
                        (known.empty() ? core::tr("check.add_one_there_burst_12")
                                       : core::tr("check.kinds_come_burst", {known})));
            }
        };
        static constexpr std::array<const char*, 5> weapons{"bolt", "missile", "ram", "beam",
                                                            "ray"};
        static constexpr std::array<const char*, 3> results{"hull", "shield", "turned"};
        for (const bool ours : {false, true})
            for (std::size_t w = 0; w < weapons.size(); ++w)
                for (std::size_t r = 0; r < results.size(); ++r)
                    judge(std::string(ours ? "taken" : "dealt") + "." + weapons[w] + "." +
                              results[r],
                          effects.look(static_cast<int>(w), static_cast<int>(r), ours).particles,
                          false);
        for (std::size_t k = 0; k < effects.destroyed.size(); ++k)
            judge("destroyed[" + std::to_string(k) + "]", effects.destroyed[k].particles, true);
        if (any && !files_.exists(std::string(games::supply::lighting_path)))
            add_warning(file, "particles",
                        core::tr("check.pack_has_no_no_particles",
                                 {std::string(games::supply::lighting_path)}));
    }

    /// The picture the sprites of a blow are cut from (`sheet` of `rules/fight_effects.json`) and
    /// its cuts are there and hold what the looks name: a fight goes on without them, so each is a
    /// warning. One in full colour needs the pack format that brought it.
    void check_blow_sheet() {
        const std::string file(games::common::fight_effects_file);
        const auto* const game = loaded_game();
        if (!game || game->data().fight_effects.sheet.empty())
            return;
        const auto& effects = game->data().fight_effects;
        const auto path = "pictures/" + effects.sheet + ".png";
        if (lfs_.contains(vfs::normalise_path(path)))
            return;
        const auto tell = [&](const std::string& what) { add_warning(file, "'sheet'", what); };
        const auto picture = content().picture(effects.sheet);
        if (!picture)
            return tell(core::tr("check.blow_sheet_no_picture", {effects.sheet}));
        if (picture->format == content::pixel_format::rgba8 && manifest_ &&
            manifest_->format < gp::full_colour_views_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.blow_sheet_needs_format",
                         {file, path, std::to_string(gp::full_colour_views_format)}));
        const auto cuts = content().picture_cuts(effects.sheet);
        if (!cuts)
            return tell(core::tr("check.blow_sheet_no_cuts", {effects.sheet}));
        std::string wrong;
        std::vector<std::string> lacks;
        if (!games::screens::make_wide_fight_parts()->read_blow_art(*cuts, *picture, effects, wrong,
                                                                    lacks))
            return tell(core::tr("check.blow_sheet_cuts_wrong", {effects.sheet, wrong}));
        const std::set<std::string> each(lacks.begin(), lacks.end());
        for (const auto& what : each)
            tell(core::tr("check.blow_sheet_lacks", {effects.sheet, what}));
    }

    /// The scenes the ending's outcomes name read as the game reads them (the ending's own scene
    /// and its pictures are told of with the screens the game cannot make), and an ending with a
    /// picture in full colour is of a game that says the pack format that brought it.
    void check_ending() {
        const std::string file = "layouts/ending.json";
        const auto& ending = content().ending();
        const auto& listed = manifest_ ? manifest_->subsystems : std::nullopt;
        if (!ending.layout || (listed && std::ranges::find(*listed, "ending") == listed->end()))
            return;
        std::string full; // (the first of its pictures in full colour)
        const auto judge = [&](const std::string& path) {
            const auto f = facts_of(path);
            if (full.empty() && f && !is_8_bit(f->kind))
                full = path;
        };
        judge("pictures/" + ending.picture + ".png");
        if (!ending.glow.empty())
            judge("pictures/" + ending.glow + ".png");
        const auto judge_scene = [&](const std::string& name) {
            const auto text = read_text(dir_ / (std::string(gp::scenes_2d) + name + ".json"));
            const auto in = text ? json::parse(*text, nullptr, false) : json();
            if (in.is_object() && in.contains("picture") && in.at("picture").is_string())
                judge(std::string(gp::scenes_2d) + in.at("picture").get<std::string>());
        };
        judge_scene("ending");
        for (std::size_t i = 0; i < ending.layout->outcomes.size(); ++i) {
            const auto& name = ending.layout->outcomes[i].scene;
            const std::string scene = std::string(gp::scenes_2d) + name + ".json";
            if (name.empty() || lfs_.contains(vfs::normalise_path(scene)))
                continue;
            judge_scene(name);
            if (!has(scene))
                add(file, "outcome " + std::to_string(i),
                    core::tr("campaign_chart.ending_scene_not_there", {name}));
            else if (const auto fault = content().ending_scene_fault(name);
                     !fault.empty() && lfs_.empty() && told_.insert(scene).second)
                add_error(scene, core::error{core::errc::invalid, fault});
        }
        const std::string planet = "pictures/" + ending.picture + ".png";
        if (const auto f = facts_of(planet); f && !is_8_bit(f->kind) && !reference())
            add_warning(file, "(file)", core::tr("check.ending_no_palette", {planet}));
        if (full.empty() || !manifest_)
            return;
        if (manifest_->format < gp::full_colour_views_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.ending_needs_format",
                         {full, std::to_string(gp::full_colour_views_format)}));
        // (A room or a sprite in full colour has the whole game drawn with its own colours kept.)
        if (!(manifest_->display && manifest_->display->truecolour) &&
            !gp::has_full_colour_room(files_) && !gp::has_full_colour_sprite(files_))
            add_warning(file, "(file)", core::tr("check.ending_not_truecolour", {full}));
    }

    /// Each part of `parts` is a material of the model `name` in one of the sets `found` (each with
    /// the mesh's name) at least, and not a lamp in all of those that have it.
    void check_shine(const std::string& file, const std::string& name,
                     const std::map<std::string, games::supply::part_look>& parts,
                     const std::vector<std::pair<std::string, std::string>>& found) {
        std::set<std::string> lit, lamps; // (the materials of any of them)
        std::string accepted;
        for (const auto& [set, mesh] : found) {
            const auto meshes = meshes_of(set);
            // (A set that cannot be read is told of where the models are; what it has is not
            // known.)
            if (!meshes || !*meshes)
                return;
            std::set<std::string> here;
            for (const auto& model : (*meshes)->models)
                for (const auto& part : model.model.meshes) {
                    if (model.name != mesh || part.material.empty())
                        continue;
                    const bool lamp = std::ranges::any_of(
                        part.emissive, [](float channel) { return channel > 0; });
                    (lamp ? lamps : here).insert(part.material);
                }
            lit.insert(here.begin(), here.end());
            std::string names;
            for (const auto& material : here)
                names += (names.empty() ? "" : ", ") + material;
            accepted += core::tr("check.parts_can_shine",
                                 {set, mesh, (names.empty() ? core::tr("check.none") : names)});
        }
        if (found.empty())
            return;
        for (const auto& [part, look] : parts) {
            // (What it says of a texture is judged by `check_textures`.)
            if (lit.contains(part) || (look.texture && look.shine == 0 && look.glass == 0))
                continue;
            if (!lamps.contains(part))
                add(file, "parts", core::tr("check.model_has_no_part_2", {name, part, accepted}));
            else if (look.shine > 0)
                add(file, "parts",
                    core::tr("check.part_lamp_which_gives_light", {name, part, accepted}));
            else if (look.glass > 0)
                add(file, "parts",
                    core::tr("check.part_lamp_which_gives_light_itself", {name, part, accepted}));
        }
    }

    /// A pack that asks for lighting says the format that brought it.
    void check_lighting_format() {
        std::string own(games::supply::lighting_path);
        if (!files_.exists(own))
            own = games::supply::looks_path;
        if (!files_.exists(own))
            own = games::supply::particles_path;
        if (!files_.exists(own) || !manifest_ || manifest_->format >= gp::lighting_format)
            return;
        add(std::string(gp::manifest_file), "format",
            core::tr("check.pack_has_which_needs_pack_format",
                     {own, std::to_string(gp::lighting_format)}));
    }

    /// A pack that puts bodies somewhere says the format that brought that.
    void need_body_places_format(const std::string& what) {
        if (manifest_ && manifest_->format < gp::body_places_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.pack_has_which_needs_pack_format_but",
                         {what, std::to_string(gp::body_places_format)}));
    }

    /// What an encounter moves, at each of its systems, over the pack's own layout of it.
    void check_encounter_bodies(const std::string& path,
                                const games::supply::place_encounter& met) {
        const auto& moved = met.numbers.body_place;
        if (moved.empty())
            return;
        need_body_places_format(core::tr("check.bodys_place", {path}));
        for (const auto& system : met.at) {
            auto all = moved;
            const auto own = layout_of(system);
            all.insert(own.begin(), own.end());
            check_moved_bodies(path, system, moved, all);
            // (A ship inside a body moved there cannot get out of it.)
            for (const auto& body : bodies_of(system, all)) {
                if (!moved.contains(body.id) || body.id == "sys.second")
                    continue;
                for (std::size_t i = 0; i < met.ships.size(); ++i)
                    if (far_from(met.ships[i].ship.at, body.place) <
                        static_cast<double>(body.radius))
                        add(path, core::tr("check.ships_entry", {std::to_string(i + 1)}),
                            core::tr("check.ship_inside_where_encounter_puts", {system, body.id}));
                if (met.player &&
                    far_from(met.player->at, body.place) < static_cast<double>(body.radius))
                    add(path, core::tr("check.player_place"),
                        core::tr("check.your_ship_inside_where_encounter", {system, body.id}));
            }
        }
    }

    /// The bodies the scenery gives the system named `system`, those of `moved` where it says.
    std::vector<body_fact> bodies_of(const std::string& system, const body_places& moved) {
        std::vector<body_fact> out;
        const auto& look = content().cockpit().scenery;
        if (!look.models.present || !look.bodies.present)
            return out;
        const auto name = small_letters(system);
        const auto direction = games::screens::system_direction(look.directions, name);
        const auto place = look.models.places.find(name);
        if (!direction || place == look.models.places.end())
            return out;
        const auto parts = games::screens::make_wide_fight_parts();
        const auto seen =
            parts->look_of_system(content(), look, name, place->second, *direction, {}, moved);
        const auto note = [&out](const std::string& id, const std::array<int, 3>& at,
                                 long long radius) {
            if (games::supply::is_body_id(id))
                out.push_back({id, at, radius});
        };
        for (const auto& item : seen.bodies.items)
            note(item.id, item.map_at, item.map_radius);
        for (const auto& item : seen.sky.items)
            note(item.id, item.map_at, item.map_radius);
        std::ranges::sort(out, {}, [](const body_fact& one) {
            return one.id == "sys.world" ? 0 : one.id == "sys.second" ? 1 : 2;
        });
        return out;
    }

    void check_body_text(const std::string& path, std::string_view text,
                         const std::set<std::string>& systems) {
        const auto read = games::supply::read_body_layout(text, path);
        if (!read) {
            add_error(path, read.error());
            return;
        }
        std::string system;
        for (const auto& one : systems)
            if (small_letters(one) == small_letters(read->system))
                system = one;
        if (system.empty()) {
            if (!systems.empty())
                add(path, "'system'",
                    core::tr("check.no_system_pack_called_layout",
                             {read->system, *systems.begin()}));
            return;
        }
        need_body_places_format(path);
        check_moved_bodies(path, system, read->places, read->places);
    }

    /// The pack's own layouts of its systems (`bodies/<name>.json`): each reads, names a system
    /// of the pack that no other names, and moves bodies the system has.
    void check_body_layouts() {
        const auto files = in_folder("bodies", ".json");
        if (files.empty())
            return;
        std::set<std::string> systems;
        for (const int n : cluster_numbers_) {
            if (lfs_.contains(vfs::normalise_path("clusters/" + std::to_string(n) + ".json")))
                continue;
            if (const auto cluster = lazy_->cluster(n); cluster && *cluster)
                for (const auto& one : (*cluster)->systems)
                    systems.insert(one.key());
        }
        std::map<std::string, std::string> named;
        for (const auto& path : files) {
            const auto text = read_text(dir_ / path);
            if (!text || lfs_.contains(vfs::normalise_path(path)))
                continue;
            check_body_text(path, *text, systems);
            if (const auto read = games::supply::read_body_layout(*text, path))
                if (const auto [found, fresh] = named.emplace(small_letters(read->system), path);
                    !fresh)
                    add(path, "'system'",
                        core::tr("check.gives_layout_already_game_takes",
                                 {found->second, read->system}));
        }
    }

public:
    /// Reads what the encounters are judged by, without the rest of the checks.
    encounter_facts prepare_encounters() {
        encounter_facts facts;
        std::error_code error;
        if (!fs::is_directory(dir_, error))
            return facts;
        list_files();
        mount();
        check_manifest();
        if (!manifest_)
            return facts;
        check_mods();
        open_content();
        check_clusters();
        check_game_files();
        for (const int n : cluster_numbers_) {
            if (lfs_.contains(vfs::normalise_path("clusters/" + std::to_string(n) + ".json")))
                continue;
            if (const auto cluster = lazy_->cluster(n); cluster && *cluster)
                for (const auto& system : (*cluster)->systems) {
                    if (!system.retired)
                        facts.systems.push_back({system.key(), n, system.name});
                    encounter_systems_.insert(system.key());
                }
        }
        if (auto* const game = loaded_game()) {
            note_species_ships(*game);
            for (const auto& traits : game->data().species_list) {
                const auto kinds = species_kinds_.find(traits.name);
                encounter_facts::species one{traits.name, {}};
                if (kinds != species_kinds_.end())
                    for (const auto& k : kinds->second)
                        one.kinds.push_back({k.name, k.size, k.most});
                facts.peoples.push_back(std::move(one));
            }
        }
        facts.player_radius = player_radius_;
        if (ship_layout_) {
            facts.has_hull = static_cast<bool>(ship_layout_->hull);
            for (const auto& bay : ship_layout_->bays) {
                encounter_facts::bay one{bay.name, {}};
                for (const auto& socket : bay.sockets) {
                    std::vector<std::string> takes;
                    for (const int item : socket.takes)
                        if (static_cast<std::size_t>(item) < ship_layout_->item_ids.size())
                            takes.push_back(ship_layout_->item_ids[static_cast<std::size_t>(item)]);
                    one.sockets.push_back(std::move(takes));
                }
                facts.bays.push_back(std::move(one));
            }
        }
        if (fight_world_) {
            facts.has_thrust = fight_world_->thrust_accel > 0;
            facts.has_gravity = fight_world_->gravity_constant > 0;
        }
        return facts;
    }

    std::vector<body_fact> bodies_for(const std::string& system, const body_places& moved) {
        return lazy_ ? bodies_of(system, moved) : std::vector<body_fact>{};
    }

    std::vector<problem> check_one_encounter(const std::string& path, std::string_view text) {
        found_.clear();
        if (path.starts_with("bodies/"))
            check_body_text(path, text, encounter_systems_);
        else
            check_encounter_text(path, text, encounter_systems_);
        return found_;
    }

private:
    std::set<std::string> encounter_systems_;

    void check_encounter_ships(const std::string& path, const games::supply::place_encounter& met) {
        if (species_named_.empty())
            return;
        const auto where = [](std::size_t i) {
            return core::tr("check.ships_entry", {std::to_string(i + 1)});
        };
        std::map<std::pair<std::string, std::string>, int> count;
        std::set<std::string> said;
        for (std::size_t i = 0; i < met.ships.size(); ++i) {
            const auto& one = met.ships[i];
            if (!species_named_.contains(one.species)) {
                add(path, where(i), core::tr("check.game_has_no_species_called", {one.species}));
                continue;
            }
            const auto kinds = species_kinds_.find(one.species);
            if (kinds == species_kinds_.end() || kinds->second.empty()) {
                if (said.insert(one.species).second)
                    add(path, where(i),
                        core::tr("check.script_species_places_no_ships", {one.species}));
                continue;
            }
            const auto kind =
                std::ranges::find(kinds->second, one.ship.kind, &games::combat::fleet_kind::name);
            if (kind == kinds->second.end()) {
                std::string known;
                for (const auto& k : kinds->second)
                    known += (known.empty() ? "" : ", ") + k.name;
                add(path, where(i),
                    core::tr("check.species_has_no_kind_ship",
                             {one.species, one.ship.kind, known}));
                continue;
            }
            if (kind->most > 0 && ++count[{one.species, one.ship.kind}] == kind->most + 1)
                add(path, where(i),
                    core::tr("check.species_can_lead_only_kind",
                             {one.species, std::to_string(kind->most), one.ship.kind}));
        }
        check_encounter_room(path, met);
        check_encounter_colours(path, met);
    }

    /// Ships over each other or over the player's are refused; close ones and far ones are told.
    void check_encounter_room(const std::string& path, const games::supply::place_encounter& met) {
        struct stand {
            std::string what;
            std::array<int, 3> at;
            long long size;
        };
        std::vector<stand> stands{{core::tr("check.your_ship"),
                                   met.player ? met.player->at : std::array<int, 3>{},
                                   player_radius_}};
        for (std::size_t i = 0; i < met.ships.size(); ++i) {
            const auto& one = met.ships[i];
            long long size = 0;
            if (const auto kinds = species_kinds_.find(one.species); kinds != species_kinds_.end())
                for (const auto& k : kinds->second)
                    if (k.name == one.ship.kind)
                        size = k.size;
            stands.push_back({"ship " + std::to_string(i + 1), one.ship.at, size});
        }
        // (A ship far off takes long to come: this many units from yours is told.)
        constexpr long long far_off = 60000;
        const auto apart = [](const stand& a, const stand& b) {
            double sum = 0;
            for (std::size_t k = 0; k < 3; ++k) {
                const double d = static_cast<double>(a.at[k]) - b.at[k];
                sum += d * d;
            }
            return std::sqrt(sum);
        };
        for (std::size_t i = 1; i < stands.size(); ++i) {
            const auto name = core::tr("check.ships_entry", {std::to_string(i)});
            if (apart(stands[0], stands[i]) > static_cast<double>(far_off))
                add_warning(path, name, core::tr("check.ship_more_than_60000_units"));
            for (std::size_t j = 0; j < i; ++j) {
                if (stands[i].size <= 0 || stands[j].size <= 0)
                    continue;
                const double between = apart(stands[i], stands[j]);
                const auto sizes = static_cast<double>(stands[i].size + stands[j].size);
                if (between < sizes)
                    add(path, name,
                        core::tr(
                            "check.ship_overlaps_move_least_units",
                            {stands[j].what, std::to_string(stands[i].size + stands[j].size)}));
                else if (between < 2 * sizes)
                    add_warning(path, name,
                                core::tr("check.ship_close_units_more_between",
                                         {stands[j].what,
                                          std::to_string(2 * (stands[i].size + stands[j].size))}));
            }
        }
    }

    /// One picture has one set of 64 colours for the enemy's ships, so fleets with different ones
    /// cannot be drawn together.
    void check_encounter_colours(const std::string& path,
                                 const games::supply::place_encounter& met) {
        auto there = met.species();
        // (Only those whose ships can be placed are drawn.)
        std::erase_if(there,
                      [this](const std::string& name) { return !species_kinds_.contains(name); });
        for (std::size_t i = 1; i < there.size(); ++i)
            if (species_colours_[there[i]] != species_colours_[there[0]])
                add(path, "'ships'",
                    core::tr("check.fleets_have_colours_their_own", {there[0], there[i]}));
    }

    /// What an encounter changes of the ship and the bodies can be given: the bays and items are
    /// the ship's, and the game has what each number changes.
    void check_encounter_numbers(const std::string& path,
                                 const games::supply::encounter_numbers& numbers) {
        if (!fight_world_)
            return; // (the game's data did not read; that is told of already)
        for (const auto& [name, ids] : numbers.fitted) {
            const std::string where = core::tr("check.player_fitted", {name});
            const games::combat::ship_layout::bay* bay = nullptr;
            if (ship_layout_)
                for (const auto& one : ship_layout_->bays)
                    if (one.name == name)
                        bay = &one;
            if (!bay) {
                add(path, where, core::tr("check.ship_has_no_bay_called", {name}));
                continue;
            }
            if (ids.size() > bay->sockets.size()) {
                add(path, where,
                    core::tr("check.lists_sockets_but_bay_has",
                             {std::to_string(ids.size()), std::to_string(bay->sockets.size())}));
                continue;
            }
            for (std::size_t i = 0; i < ids.size(); ++i)
                if (!ids[i].empty() && std::ranges::none_of(bay->sockets[i].takes, [&](int item) {
                        return static_cast<std::size_t>(item) < ship_layout_->item_ids.size() &&
                               ship_layout_->item_ids[static_cast<std::size_t>(item)] == ids[i];
                    }))
                    add(path, where,
                        core::tr("check.socket_does_not_take_give",
                                 {std::to_string(i + 1), ids[i]}));
        }
        if ((numbers.hull || numbers.hull_strength_percent != 100) &&
            !(ship_layout_ && ship_layout_->hull))
            add(path, "'player'", core::tr("check.ship_has_no_hull_hull"));
        if (numbers.thrust_percent != 100 && fight_world_->thrust_accel <= 0)
            add(path, core::tr("check.player_thrust_percent"),
                core::tr("check.ship_game_does_not_fly"));
        if (!numbers.body_mass_percent.empty() && fight_world_->gravity_constant <= 0)
            add(path, "'bodies'", core::tr("check.game_has_no_gravity_mass"));
    }

    /// Notes what loading the modules said. A bundled mod's data file that is wrong is said as
    /// `mod <id>: <file>: <what>`: it is told as the mod's file in the pack.
    void add_module_error(const core::error& error) {
        const std::string& said = error.message;
        if (said.starts_with("mod ")) {
            const auto colon = said.find(": ");
            const auto inner = colon == std::string::npos ? colon : said.find(": ", colon + 2);
            const auto found = colon == std::string::npos
                                   ? mod_dirs_.end()
                                   : mod_dirs_.find(said.substr(4, colon - 4));
            if (found != mod_dirs_.end() && inner != std::string::npos) {
                const std::string file = said.substr(colon + 2, inner - colon - 2);
                if (looks_like_file(file)) {
                    add(found->second + "/" + file, "(file)", said.substr(inner + 2));
                    return;
                }
            }
        }
        add_error("(pack)", error);
    }

    /// A recording, MIDI file or SoundFont a cue names is a file of the pack.
    void need_sound_file(const std::string& cue, const std::string& file) {
        if (!has(file))
            add("cues.json", "cue '" + cue + "'", core::tr("check.there_no_file", {file}));
    }

    /// A MIDI file a cue plays on the MT-32: it is read as the game reads it, and what the MT-32
    /// cannot play as the file means is told. (Each file once, whatever the cues that name it.)
    void check_mt32_song(const std::string& cue, const std::string& file, bool loop) {
        need_sound_file(cue, file);
        if (!has(file) || lfs_.contains(vfs::normalise_path(file)))
            return;
        const std::string place = "cue '" + cue + "'";
        const std::uint64_t shortest = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(audio::shortest_mt32_loop)
                .count());
        if (const auto told = songs_told_.find(file); told != songs_told_.end()) {
            // (Its other findings were told with the first cue that named it.)
            if (loop && told->second && *told->second < shortest)
                add("cues.json", place, short_loop_words(file));
            return;
        }
        songs_told_[file] = std::nullopt;
        const auto bytes = files_.read(file);
        if (!bytes) {
            add(file, "(file)", core::tr("check.cannot_read_2", {bytes.error().message}));
            return;
        }
        if (bytes->size() > audio::cue_player::largest_file) {
            add(file, "(file)", core::tr("check.larger_than_game_reads"));
            return;
        }
        const auto song = formats::decode_midi(*bytes);
        if (!song) {
            add(file, "(file)", song.error().message);
            return;
        }
        const auto made = audio::mt32_song::make(*song);
        if (!made) {
            add(file, "(file)", made.error().message);
            return;
        }
        const auto& f = made->facts();
        songs_told_[file] = made->length();
        if (loop && made->length() < shortest)
            add("cues.json", place, short_loop_words(file));
        if (!f.sets_part_channels && f.melodic.size() > 8)
            add_warning(file, place,
                        core::tr("check.strikes_notes_on_channels_besides",
                                 {std::to_string(f.melodic.size())}));
        else if (!f.sets_part_channels && f.melodic.size() == 1 && f.melodic.front() == 1)
            add_warning(file, place, core::tr("check.strikes_notes_on_channel_1"));
        if (f.peak_messages > audio::most_mt32_messages_a_second)
            add_warning(file, place,
                        core::tr("check.sends_up_messages_second_counted",
                                 {std::to_string(f.peak_messages),
                                  std::to_string(audio::most_mt32_messages_a_second)}));
        if (f.longest_system > audio::longest_mt32_hardware_message)
            add_warning(file, place,
                        core::tr("check.has_system_exclusive_message_bytes",
                                 {std::to_string(f.longest_system),
                                  std::to_string(audio::longest_mt32_hardware_message)}));
        if (f.foreign_system > 0)
            add_warning(file, place,
                        core::tr("check.system_exclusive_message_s_not",
                                 {std::to_string(f.foreign_system)}));
        if (f.seconds <= 0)
            add_warning(file, place, core::tr("check.has_no_length_plays_nothing"));
    }

    /// What is wrong with a looping MIDI file that lasts less than the game's smallest loop.
    static std::string short_loop_words(const std::string& file) {
        return core::tr("check.loops_but_plays_less_than",
                        {file, std::to_string(audio::shortest_mt32_loop.count())});
    }

    /// `cues.json`: it reads, and the files it names are there.
    void check_cues() {
        const std::string path(gp::cues_file);
        if (!has(path) || lfs_.contains(path))
            return;
        const auto text = read_text(dir_ / path);
        if (!text) {
            add(path, "(file)", core::tr("check.cannot_read"));
            return;
        }
        auto cues = audio::cue_map::parse(*text);
        if (!cues) {
            add_error(path, cues.error());
            return;
        }
        for (const auto& name : cues->names()) {
            const auto* const cue = cues->find(name);
            for (const auto& source : cue->sources) {
                if (const auto* r = std::get_if<audio::recording_source>(&source))
                    need_sound_file(name, r->file);
                else if (const auto* m = std::get_if<audio::midi_source>(&source))
                    need_sound_file(name, m->file);
                else if (const auto* t = std::get_if<audio::mt32_source>(&source))
                    check_mt32_song(name, t->file, t->loop);
            }
        }
        if (!cues->soundfont().empty() && !has(cues->soundfont()))
            add(path, "soundfont", core::tr("check.there_no_file", {cues->soundfont()}));
        cues_ = std::move(*cues);
    }

    /// The width of `text` in the body font, in units.
    int width_of(const std::string& text) const { return render::raster::text_width(*body_, text); }

    /// Notes words that stand out of their page: `x` is where they are put against, as `place`
    /// says.
    void check_in_space(const std::string& file, const std::string& where, const std::string& words,
                        int x, games::sequence::align place, int space) {
        if (!body_ || words.empty())
            return;
        const int w = width_of(words);
        const int left = place == games::sequence::align::left     ? x
                         : place == games::sequence::align::centre ? x - w / 2
                                                                   : x - w;
        if (left < 0 || left + w > space)
            add(file, where,
                core::tr("check.words_units_wide_body_font",
                         {words, std::to_string(w), std::to_string(space)}));
    }

    /// A picture the menus or a sequence show is there.
    void need_picture(const std::string& file, const std::string& where, const std::string& name) {
        if (!has("pictures/" + name + ".png"))
            add(file, where, core::tr("check.there_no_picture_pictures_png", {name}));
    }

    /// The entries from 240 to 255 that a palette picture's pixels name, and takes in colours other
    /// than the toolkit's, with how many pixels name each.
    static std::map<int, std::size_t> toolkit_entries_used(const content::image& image) {
        std::map<int, std::size_t> out;
        if (image.format != content::pixel_format::indexed8 || !image.pal)
            return out;
        const auto toolkit = games::ui::toolkit_colours();
        std::array<std::size_t, 16> count{};
        for (const auto pixel : image.pixels)
            if (pixel >= 240)
                ++count[pixel - 240];
        for (std::size_t i = 0; i < 16; ++i)
            if (count[i] > 0 && image.pal->colors[240 + i] != toolkit[i])
                out[240 + static_cast<int>(i)] = count[i];
        return out;
    }

    /// What `path` (a picture of the pack) is, as the game reads it; none if it is not there, is an
    /// LFS pointer or does not decode (`check_pictures` says so). Each is read once.
    std::optional<picture_facts> facts_of(const std::string& path) {
        if (const auto found = facts_.find(path); found != facts_.end())
            return found->second;
        if (!decode_picture(path))
            return facts_.emplace(path, std::nullopt).first->second;
        return facts_.at(path);
    }

    /// Keeps what `image`, the picture at `path`, is, for `facts_of` (the latest read of it).
    void note_facts(const std::string& path, const content::image& image) {
        facts_.insert_or_assign(path, picture_facts{kind_of(image), image.width, image.height,
                                                    image.pal, toolkit_entries_used(image)});
    }

    /// `path` (a picture of the pack) decoded, for a check that needs its pixels: none if it is not
    /// there, is an LFS pointer or does not decode. The picture is not kept (a check works out what
    /// it needs from it and lets it go, so that no picture of the pack stays in memory); what
    /// `facts_of` tells of it is.
    std::optional<content::image> decode_picture(const std::string& path) {
        if (!has(path) || lfs_.contains(vfs::normalise_path(path)))
            return std::nullopt;
        const auto bytes = files_.read(path);
        if (!bytes)
            return std::nullopt;
        auto image = formats::decode_png(*bytes);
        if (!image)
            return std::nullopt;
        note_facts(path, *image);
        return std::move(*image);
    }

    /// The file the pack's palette is taken from, as a path in the pack, and the palette: the
    /// pack's colours file, or else the picture behind the menus, if it is a palette picture.
    const std::pair<std::string, games::supply::game_palette>* reference() {
        if (!reference_read_) {
            reference_read_ = true;
            if (auto pal = games::supply::game_palette_in(files_); pal && *pal) {
                const auto background = menu_background_of(dir_);
                reference_ =
                    std::make_pair(has(games::supply::colours_file) ? games::supply::colours_file
                                   : background                     ? background->path
                                                                    : std::string(),
                                   std::move(**pal));
            }
        }
        return reference_ ? &*reference_ : nullptr;
    }

    /// How a message tells of making the picture at `path` again, as large as `width` by `height`
    /// (0: as it is): in full colour, or on the pack's palette where it is a palette picture.
    std::string convert_words(const std::string& path, int width = 0, int height = 0) {
        const std::string size =
            width > 0 ? " --size " + std::to_string(width) + "x" + std::to_string(height)
                      : std::string();
        const auto f = facts_of(path);
        if (f && !is_8_bit(f->kind))
            return core::tr("check.starspeed_pack_picture_png", {path, size});
        const auto* const ref = reference();
        return core::tr("check.starspeed_pack_picture_png_palette",
                        {path, (ref ? ref->first : core::tr("check.palette_picture_pack")), size});
    }

    /// Notes a picture drawn whole, at its own size in a space `space_w` by `space_h`, that is more
    /// than twice as wide or as high as the space: most of it would lie off the screen.
    void check_picture_size(const std::string& file, const std::string& place,
                            const std::string& path, int space_w, int space_h) {
        const auto f = facts_of(path);
        if (!f || (f->width <= 2 * space_w && f->height <= 2 * space_h))
            return;
        add_warning(file, place,
                    core::tr("check.more_than_twice_space_drawn",
                             {path, std::to_string(f->width), std::to_string(f->height),
                              std::to_string(space_w), std::to_string(space_h),
                              convert_words(path, space_w, space_h)}));
    }

    /// A picture a menu page or a sequence draws is drawn with the toolkit's colours in the entries
    /// 240 to 255 (the page's words and bar use them), whatever the picture's palette says there:
    /// a pixel of the picture in one of them is drawn in the toolkit's colour, not its own.
    void check_toolkit_entries(const std::string& file, const std::string& place,
                               const std::string& path) {
        const auto f = facts_of(path);
        if (!f || f->toolkit_pixels.empty() || !told_.insert(file + "|toolkit|" + path).second)
            return;
        std::string entries;
        std::size_t pixels = 0;
        for (const auto& [entry, n] : f->toolkit_pixels) {
            entries += (entries.empty() ? "" : ", ") + std::to_string(entry) + " (" +
                       std::to_string(n) + " pixels)";
            pixels += n;
        }
        add_warning(
            file, place,
            core::tr("check.names_where_game_draws_menu",
                     {path,
                      (f->toolkit_pixels.size() == 1 ? core::tr("check.entry")
                                                     : core::tr("check.entries")),
                      entries, std::to_string(pixels), convert_words(path, f->width, f->height)}));
    }

    /// A page's background is a palette picture not much larger than the page, or one in full
    /// colour of the page's shape. (A grey one says no colours for the page's words.)
    void check_background(const std::string& file, const std::string& place,
                          const std::string& name, const core::layout_space& space) {
        const std::string path = "pictures/" + name + ".png";
        const auto f = facts_of(path);
        if (!f)
            return;
        if (f->kind != picture_kind::palette && f->kind != picture_kind::grey) {
            check_full_colour_alone(file, place, name, &space);
            return;
        }
        if (f->kind == picture_kind::grey) {
            add(file, place,
                core::tr("check.background_pages_colours_palette_entries",
                         {name, path, kind_words(f->kind)}));
            return;
        }
        check_picture_size(file, place, path, space.width, space.height);
        check_toolkit_entries(file, place, path);
    }

    /// A picture drawn in full colour over a page's background: there, in full colour, in the
    /// page's shape and fine enough, over a background that gives the page its colours, in a game
    /// that draws full colour and says the pack format that brought it.
    void check_full_colour_view(const std::string& file, const std::string& place,
                                const std::string& name, const std::string& under,
                                const char* under_key, const core::layout_space& space) {
        need_picture(file, place, name);
        const std::string path = "pictures/" + name + ".png";
        if (under.empty())
            add(file, place, core::tr("check.full_colour_names_there_no", {path, under_key}));
        check_full_colour_game(file, place, path);
        const auto f = facts_of(path);
        if (!f)
            return;
        if (f->kind == picture_kind::palette || f->kind == picture_kind::grey) {
            add(file, place,
                core::tr("check.full_colour_names_which_must",
                         {path, kind_words(f->kind), under_key}));
            return;
        }
        check_full_colour_size(file, place, path, space);
    }

    /// The game that has `path` drawn in full colour over a palette picture draws full colour, and
    /// says the pack format that brought it.
    void check_full_colour_game(const std::string& file, const std::string& place,
                                const std::string& path) {
        if (manifest_ && !(manifest_->display && manifest_->display->truecolour))
            add_warning(file, place, core::tr("check.full_colour_names_game_not", {path}));
        if (manifest_ && manifest_->format < gp::full_colour_views_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.names_picture_full_colour_full",
                         {file, std::to_string(gp::full_colour_views_format)}));
    }

    /// `path`, drawn as large as `space`, has its shape and is no coarser.
    void check_full_colour_size(const std::string& file, const std::string& place,
                                const std::string& path, const core::layout_space& space) {
        const auto f = facts_of(path);
        if (f && (f->width * space.height != f->height * space.width || f->width < space.width))
            add_warning(
                file, place,
                core::tr("check.drawn_large_page_stretched_coarse",
                         {path, std::to_string(f->width), std::to_string(f->height),
                          std::to_string(space.width), std::to_string(space.height),
                          std::to_string(2 * space.width), std::to_string(2 * space.height)}));
    }

    /// The colours the pack gives names to; null where its file of them cannot be read (which has
    /// been told of), so that nothing is said of the names.
    const games::ui::colour_names* colour_names() const {
        if (!colour_names_read_) {
            colour_names_read_ = true;
            if (auto names = games::supply::colour_names_in(files_))
                colour_names_ = std::move(*names);
        }
        return colour_names_ ? &*colour_names_ : nullptr;
    }

    /// How a message tells of the colour `c`: its name in the pack, or red, green and blue.
    std::string colour_words(const content::rgb& c) {
        const std::string parts = "[" + std::to_string(c.r) + ", " + std::to_string(c.g) + ", " +
                                  std::to_string(c.b) + "]";
        if (const auto* const names = colour_names())
            for (const auto& [name, colour] : *names)
                if (colour == c)
                    return "\"" + name + "\" " + parts;
        return parts;
    }

    /// Whether the pack is drawn in true colour, where the colours of its layouts need no entries.
    bool draws_own_colours() const {
        return manifest_ && manifest_->display && manifest_->display->truecolour;
    }

    /// Notes the colours no entry of a page's palette was left for.
    void warn_left_out(const std::string& file, const std::string& place,
                       const std::vector<content::rgb>& colours) {
        for (const auto& c : colours)
            add_warning(file, place, core::tr("check.colour_gets_no_entry", {colour_words(c)}));
    }

    /// Notes, once, that `file` gives a colour as no entry where the pack is of a format before.
    void need_colours_format(const std::string& file) {
        if (!manifest_ || manifest_->format >= gp::colours_format || colours_format_told_)
            return;
        colours_format_told_ = true;
        add(std::string(gp::manifest_file), "format",
            core::tr("check.drawn_colours_need_format",
                     {file, std::to_string(gp::colours_format)}));
    }

    /// The same of a form's look, with the colours that got no entry.
    void check_look_colours(const std::string& file, const games::screens::form_look& look) {
        if (look.own_colours)
            need_colours_format(file);
        warn_left_out(file, "(file)", look.left_out);
    }

    /// The `colours` a file gives (as a layout holds them), of which some may be no entries: they
    /// need the pack format that brought them, and are put in entries that `pictures`, which they
    /// are drawn over, leave free. (The first of those with a palette gives the page's.)
    void check_drawn_colours(const std::string& file, const std::string& place,
                             std::vector<int> colours, const std::vector<std::string>& pictures) {
        if (std::ranges::none_of(colours, games::ui::is_own_colour))
            return;
        need_colours_format(file);
        std::bitset<256> used;
        std::optional<content::palette> palette;
        for (const auto& name : pictures) {
            const auto picture = name.empty() || !whole_ ? nullptr : content().picture(name);
            if (!picture)
                continue;
            used |= games::ui::entries_used(*picture);
            if (picture->pal)
                palette = *picture->pal;
        }
        check_colours_over(file, place, std::move(colours), used, palette);
    }

    /// The same over what is drawn in the entries `used` of `palette`.
    void check_colours_over(const std::string& file, const std::string& place,
                            std::vector<int> colours, const std::bitset<256>& used,
                            std::optional<content::palette> palette) {
        if (!palette)
            return; // (what it is drawn in is known only as the game is played)
        if (draws_own_colours())
            return; // (each is drawn as it is)
        std::ranges::copy(games::ui::toolkit_colours(), palette->colors.begin() + 240);
        games::ui::colour_places places(*palette);
        places.keep(used);
        std::vector<int*> each;
        for (int& colour : colours)
            each.push_back(&colour);
        places.place(each);
        warn_left_out(file, place, places.left_out());
    }

    /// The same of the colours of a box of words or of choices.
    void check_box_colours(const std::string& file, const std::string& place,
                           games::ui::box_record box, const std::vector<std::string>& pictures) {
        std::vector<int> colours;
        for (const int* const colour : games::ui::colours_of(box))
            colours.push_back(*colour);
        check_drawn_colours(file, place, std::move(colours), pictures);
    }

    /// The menus, the sequences, and what they name.
    void check_front_end() {
        const std::string menus_path(gp::menus_file);
        if (has(menus_path) && !lfs_.contains(menus_path)) {
            if (const auto text = read_text(dir_ / menus_path)) {
                if (auto menus = games::sequence::read_menus(*text, menus_path, colour_names());
                    !menus) {
                    add_error(menus_path, menus.error());
                } else {
                    check_menus(menus_path, *menus);
                }
            }
            read_front_files();
        } else if (has(std::string(games::common::new_game_file))) {
            read_front_files(); // (a sequence a new game starts with, in a pack with no menus)
        }
        check_new_game();
        for (const auto& path : in_folder("sequences", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            auto sequence = games::sequence::read_sequence(*text, path, colour_names());
            if (!sequence) {
                add_error(path, sequence.error());
                continue;
            }
            check_sequence(path, *sequence);
        }
    }

    /// A game that names where it may be saved (rules/saving.json) opens the save and load dialog
    /// with Alt and G, Alt and L: a window page, which is drawn in the cockpit or as
    /// layouts/window_pages.json lays it out. Without either the keys do nothing at all, and the
    /// game says nothing of it. A game that draws the dialog and gives it no words, or too few, has
    /// the program's for the rest (a warning).
    void check_save_dialog() {
        if (!whole_)
            return;
        if (gp::content_draws_window_pages(content())) {
            const std::string file = "content/screen_words.json";
            std::size_t given = 0;
            if (const auto text = has(file) ? read_text(dir_ / file) : std::nullopt)
                if (const auto words = json::parse(*text, nullptr, false); words.is_object())
                    if (const auto list = words.find("file_dialog"); list != words.end())
                        given = list->size();
            if (given < games::supply::file_dialog_words)
                add_warning(file, "file_dialog",
                            core::tr("check.file_dialog_words_missing",
                                     {std::to_string(games::supply::file_dialog_words),
                                      std::to_string(given)}));
            return;
        }
        if (!has("rules/saving.json"))
            return;
        add("rules/saving.json", "(file)", core::tr("check.game_says_where_may_saved"));
    }

    /// What reading the front end as the game starts it finds (names of pages, sequences and
    /// screens).
    void read_front_files() {
        // (Content that could not be read whole has told why. What it would make is not known
        // then: the screens a menu may open are all taken to be made, and the settings to be drawn,
        // so that nothing is said of them that is not about the menus.)
        std::vector<std::string> screens;
        for (const auto name : gp::screens_with_rules())
            if (gp::opens_from_a_menu(name) && (!whole_ || gp::content_makes(content(), name)))
                screens.emplace_back(name);
        const auto pictures = [this](std::string_view name) { return content().picture(name); };
        auto front = gp::read_front_files(files_, pictures, screens,
                                          !whole_ || gp::content_draws_window_pages(content()));
        if (!front) {
            // (What is wrong with where a new game starts is told of that file.)
            const std::string start(games::common::new_game_file);
            add_error(front.error().message.starts_with(start) ? start : "menus.json",
                      front.error());
        }
    }

    /// The pictures, clusters and words of the menus.
    void check_menus(const std::string& file, const games::sequence::menus& menus) {
        for (const auto& [name, page] : menus.pages) {
            const std::string at = "page '" + name + "'";
            std::vector<int> colours;
            auto drawn = page;
            for (const int* const colour : drawn.drawn_colours())
                colours.push_back(*colour);
            check_drawn_colours(file, at, std::move(colours), {page.background});
            if (!page.background.empty()) {
                need_picture(file, at, page.background);
                check_background(file, at, page.background, page.space);
            }
            if (!page.full_colour.empty())
                check_full_colour_view(file, at, page.full_colour, page.background, "background",
                                       page.space);
            for (std::size_t i = 0; i < page.words.size(); ++i)
                check_in_space(file, at + ", words " + std::to_string(i + 1), page.words[i].words,
                               page.words[i].x, page.words[i].place, page.space.width);
            for (std::size_t i = 0; i < page.choices.size(); ++i) {
                const auto& choice = page.choices[i];
                const std::string line = at + ", choice " + std::to_string(i + 1);
                if (choice.what == games::sequence::menu_choice::action::new_game &&
                    !cluster_numbers_.contains(choice.cluster))
                    add(file, line,
                        core::tr("check.starts_game_cluster_there_no",
                                 {std::to_string(choice.cluster)}));
                const int room = body_ ? page.words_room(body_->rows_in_units()) : 0;
                if (body_ && width_of(choice.label) > room)
                    add(file, line,
                        core::tr("check.label_units_wide_body_font",
                                 {choice.label, std::to_string(width_of(choice.label)),
                                  (page.buttons ? core::tr("check.button_has_room")
                                                : core::tr("check.line")),
                                  std::to_string(room)}));
            }
        }
    }

    /// The pictures, sounds and words of a sequence.
    void check_sequence(const std::string& file, const games::sequence::sequence& sequence) {
        using kind = games::sequence::step::kind;
        // (What is up as a step's words come: all shown since the page was last cleared.)
        std::vector<std::string> pictures;
        std::vector<int> colours;
        for (std::size_t i = 0; i < sequence.steps.size(); ++i) {
            const auto& step = sequence.steps[i];
            const std::string at = "step " + std::to_string(i + 1);
            if (step.what == kind::clear)
                pictures.clear(), colours.clear();
            if (step.what == kind::picture)
                pictures.push_back(step.name);
            if (step.what == kind::clear || step.what == kind::text)
                colours.push_back(step.number);
            // (A picture that comes after the words may leave them no entry.)
            if (step.what == kind::picture || games::ui::is_own_colour(step.number))
                check_drawn_colours(file, at, colours, pictures);
            if (step.what == kind::picture) {
                need_picture(file, at, step.name);
                check_toolkit_entries(file, at, "pictures/" + step.name + ".png");
            } else if (step.what == kind::text)
                check_in_space(file, at, step.name, step.x, step.place, sequence.space.width);
            else if (step.what == kind::sound && (!cues_ || !cues_->find(step.name)))
                add(file, at,
                    core::tr("check.sound_not_cue",
                             {step.name,
                              (cues_ ? "cues.json" : core::tr("check.pack_has_no_usable_cues"))}));
        }
    }

    /// Notes a layout's name of a picture that is not there.
    void layout_picture(const std::string& file, const std::string& place, const json& in,
                        const char* key) {
        if (in.is_object() && in.contains(key) && in.at(key).is_string())
            need_picture(file, place + " '" + key + "'", in.at(key).get<std::string>());
    }

    /// Notes a layout's name of a font that is not there.
    void layout_font(const std::string& file, const std::string& place, const std::string& name) {
        if (!has("fonts/" + name + ".json"))
            add(file, place, core::tr("check.there_no_font_fonts_json", {name}));
    }

    /// The numbers of `colours`, which a layout's list of its colours points at.
    static std::vector<int> colour_values(const std::vector<int*>& colours) {
        std::vector<int> out;
        for (const int* const colour : colours)
            out.push_back(*colour);
        return out;
    }

    /// The colours the layouts of the chart, the system page, the trading page, the talk, the
    /// engine room and the ending give as no entries. (The runs of entries a page is drawn in, or
    /// whose colours change, go with them as numbers: no colour may take one of those.)
    void check_page_colours() {
        if (!whole_)
            return;
        const auto run = [](std::vector<int>& colours, int first, int count) {
            for (int i = first; i < first + count && i < 256; ++i)
                colours.push_back(i);
        };
        auto chart = content().chart_layout();
        auto of_chart = colour_values(games::screens::chart_colours(chart));
        std::vector<std::string> pictures;
        if (const auto& map = chart.map) {
            if (map->dim)
                pictures.push_back(map->dim->picture);
            if (map->tide)
                pictures.push_back(map->tide->picture);
            if (map->dial)
                pictures.push_back(map->dial->sheet);
            pictures.push_back(map->picture);
        } else {
            pictures.push_back(content().cockpit().picture);
            run(of_chart, chart.below.star_colours, 32);
            for (const auto& planet : chart.below.planets) {
                run(of_chart, planet.colours, 32);
                run(of_chart, planet.upper.value_or(planet.colours), 32);
            }
            run(of_chart, chart.below.other_planet.colours, 32);
        }
        check_drawn_colours("layouts/chart.json", "(file)", of_chart, pictures);
        auto system = content().system_view();
        check_drawn_colours("layouts/system_view.json", "colours",
                            colour_values(games::screens::system_view_colours(system)), {});
        if (const auto& page = content().trading().page) {
            auto layout = page->page.layout;
            check_drawn_colours(games::screens::trade_page_record_file, "(file)",
                                colour_values(games::screens::trade_colours(layout)),
                                {layout.sheet, layout.backdrop});
        }
        if (const auto& room = content().engine_room()) {
            auto layout = room->layout;
            const auto& named = layout.pictures;
            check_drawn_colours("layouts/engine_room.json", "(file)",
                                colour_values(games::screens::engine_room_colours(layout)),
                                {named.sheet_a, named.sheet_b, named.fans, named.backdrop});
        }
        if (auto talk = content().translator().layout) {
            const std::string file = "layouts/talk.json";
            const auto colours = colour_values(games::screens::talk_colours(*talk));
            check_drawn_colours(file, "(file)", colours, {talk->buttons_picture});
            const auto buttons = content().picture(talk->buttons_picture);
            if (std::ranges::any_of(colours, games::ui::is_own_colour))
                for (const auto& path : in_folder("scenes/2d", ".json")) {
                    const auto name = path.substr(path.rfind('/') + 1);
                    const auto terrain =
                        content().terrain(name.substr(0, name.size() - std::size(".json") + 1));
                    if (!terrain || !terrain->pal)
                        continue;
                    auto used = games::ui::entries_used(*terrain);
                    if (buttons)
                        used |= games::ui::entries_used(*buttons);
                    for (const auto& sprite : content().terrain_sprites(
                             name.substr(0, name.size() - std::size(".json") + 1)))
                        if (sprite.sheet)
                            used |= games::screens::entries_drawn(*sprite.sheet);
                    check_colours_over(file, "over " + path, colours, used, terrain->pal);
                }
        }
        if (auto ending = content().ending().layout) {
            auto colours = colour_values(games::common::ending_colours(*ending));
            run(colours, ending->glow_first, ending->glow_last - ending->glow_first + 1);
            for (const auto& fade : ending->fades)
                run(colours, fade.first, fade.last - fade.first + 1);
            check_drawn_colours("layouts/ending.json", "(file)", colours,
                                {content().ending().picture});
        }
    }

    /// The pictures and fonts the layouts name are the pack's.
    void check_layout_names() {
        check_page_colours();
        if (const auto* const boxes = whole_ ? content().boxes() : nullptr)
            for (const auto& [name, box] : boxes->boxes)
                check_box_colours(std::string(games::supply::boxes_layout_path), "'" + name + "'",
                                  box, {});
        const auto read = [&](const std::string& path) -> std::optional<json> {
            if (!has(path) || lfs_.contains(path))
                return std::nullopt;
            const auto text = read_text(dir_ / path);
            if (!text)
                return std::nullopt;
            auto in = json::parse(*text, nullptr, false);
            if (in.is_discarded() || !in.is_object())
                return std::nullopt; // (the game's own reader has told of it)
            return in;
        };
        if (const auto in = read("layouts/engine_room.json")) {
            if (in->contains("pictures"))
                for (const char* key : {"backdrop", "sheet_a", "sheet_b", "fans"})
                    layout_picture("layouts/engine_room.json", "pictures", in->at("pictures"), key);
            if (in->contains("font") && in->at("font").is_object() &&
                in->at("font").contains("name") && in->at("font").at("name").is_string())
                layout_font("layouts/engine_room.json", "font",
                            in->at("font").at("name").get<std::string>());
        }
        if (const auto in = read("layouts/trade.json")) {
            if (in->contains("pictures"))
                for (const char* key : {"sheet", "backdrop"})
                    layout_picture("layouts/trade.json", "pictures", in->at("pictures"), key);
            if (in->contains("fonts") && in->at("fonts").is_object())
                for (const char* key : {"labels", "buttons"}) {
                    const auto& fonts = in->at("fonts");
                    if (fonts.contains(key) && fonts.at(key).is_object() &&
                        fonts.at(key).contains("name") && fonts.at(key).at("name").is_string())
                        layout_font("layouts/trade.json", std::string("fonts '") + key + "'",
                                    fonts.at(key).at("name").get<std::string>());
                }
        }
        if (const auto in = read("layouts/window_pages.json")) {
            if (in->contains("backdrop") && in->at("backdrop").is_string()) {
                const auto name = in->at("backdrop").get<std::string>();
                if (name != "cockpit" && !name.empty())
                    need_picture("layouts/window_pages.json", "'backdrop'", name);
            }
            if (const auto text = read_text(dir_ / "layouts/window_pages.json"))
                if (auto pages = gp::read_window_pages_layout(*text, "layouts/window_pages.json",
                                                              colour_names())) {
                    if (!pages->over_cockpit())
                        check_full_colour_alone("layouts/window_pages.json", "'backdrop'",
                                                pages->backdrop, &pages->space);
                    if (!pages->full_colour.empty())
                        check_full_colour_view("layouts/window_pages.json", "'full_colour'",
                                               pages->full_colour, pages->backdrop, "backdrop",
                                               pages->space);
                    std::vector<int> colours;
                    for (const int* const colour : games::screens::window_colours(*pages))
                        colours.push_back(*colour);
                    check_drawn_colours(
                        "layouts/window_pages.json", "(file)", colours,
                        {pages->over_cockpit() ? content().cockpit().picture : pages->backdrop});
                }
        }
        if (const auto in = read("layouts/ending.json"))
            if (in->contains("fonts") && in->at("fonts").is_string())
                layout_font("layouts/ending.json", "'fonts'", in->at("fonts").get<std::string>());
    }

    /// Whether a Lua file of the pack hears the button action `action`: it asks for the
    /// `trade_button` event and names the action in quotes. (Reading the scripts' text finds what
    /// they say, not what they do: a script that builds the name does not count.)
    bool script_handles(const std::string& action) const {
        for (const auto& name : names_) {
            if (!name.ends_with(".lua") || lfs_.contains(vfs::normalise_path(name)))
                continue;
            const auto text = read_text(dir_ / name);
            if (text && text->find("trade_button") != std::string::npos &&
                (text->find("\"" + action + "\"") != std::string::npos ||
                 text->find("'" + action + "'") != std::string::npos))
                return true;
        }
        return false;
    }

    /// Whether the pack has a Lua file at all.
    bool has_script() const {
        return std::ranges::any_of(names_,
                                   [](const std::string& n) { return n.ends_with(".lua"); });
    }

    /// An action of a trade page's button that no script of the pack handles is a warning (the
    /// button then does nothing unless a mod handles it); the words say whether the pack has any
    /// script.
    void check_button_action(const std::string& file, const std::string& place,
                             const std::string& action) {
        if (script_handles(action))
            return;
        add_warning(file, place,
                    has_script() ? core::tr("check.no_lua_file_pack_handles", {action})
                                 : core::tr("check.pack_has_no_lua_script", {action}));
    }

    /// The buttons a pack adds to the trading page: those of its own layout lie inside the page's
    /// space and clear of the page's buttons and of each other; those of the default page, and the
    /// actions of both, are handled by a script (a warning if not). The words and pages of a button
    /// are judged as the file is read.
    void check_trade_buttons() {
        if (!whole_ || !numbers_read_)
            return;
        const auto& trading = whole_->trading();
        const std::string own = games::screens::trade_page_record_file;
        if (trading.page) {
            const auto& page = trading.page->page;
            const auto& l = page.layout;
            const auto area = [&](std::size_t k) {
                const auto& e = l.extra_buttons[k];
                const int x = e.at ? e.at->x : 0, y = e.at ? e.at->y : 0;
                const int w = e.size ? e.size->x : l.pieces.button.w;
                const int h = e.size ? e.size->y : l.pieces.button.h;
                return games::screens::trade_page_cut{x, y, x + w, y + h};
            };
            const auto apart = [](const games::screens::trade_page_cut& a,
                                  const games::screens::trade_page_cut& b) {
                return a.x1 <= b.x0 || b.x1 <= a.x0 || a.y1 <= b.y0 || b.y1 <= a.y0;
            };
            const auto where = [&](std::size_t k) {
                return core::tr("check.extra_buttons",
                                {std::to_string(k), l.extra_buttons[k].label});
            };
            for (std::size_t k = 0; k < l.extra_buttons.size(); ++k) {
                const auto a = area(k);
                if (a.x0 < 0 || a.y0 < 0 || a.x1 > l.space.width || a.y1 > l.space.height)
                    add(own, where(k),
                        core::tr("check.button_not_inside_pages_space",
                                 {std::to_string(a.x1 - a.x0), std::to_string(a.y1 - a.y0),
                                  std::to_string(a.x0), std::to_string(a.y0),
                                  std::to_string(l.space.width), std::to_string(l.space.height)}));
                for (std::size_t b = 0; b < l.buttons.size(); ++b)
                    if (!apart(a, l.buttons[b].area))
                        add(own, where(k),
                            core::tr(
                                "check.overlaps_click_area_pages_own",
                                {std::string(b < l.page_buttons() ? core::tr("check.button")
                                                                  : core::tr("check.scroll_arrow")),
                                 std::to_string(b < l.page_buttons() ? b : b - l.page_buttons())}));
                // (The buttons are tried before the rows, so a button over a row takes that row's
                // clicks.)
                const auto rows = [&](const std::vector<games::screens::trade_page_cut>& slots,
                                      const char* name) {
                    for (std::size_t r = 0; r < slots.size(); ++r)
                        if (!apart(a, slots[r]))
                            add_warning(own, where(k),
                                        core::tr("check.overlaps_row_list_click_there",
                                                 {name, std::to_string(r)}));
                };
                rows(l.left_slots, "page.left_rows");
                rows(l.right_slots, "page.right_rows");
                for (std::size_t r = 0; r < l.resources.hits.size(); ++r)
                    if (!apart(a, l.resources.hits[r].area))
                        add_warning(own, where(k),
                                    core::tr("check.overlaps_resources_hits_click_area",
                                             {std::to_string(r)}));
                for (std::size_t j = 0; j < k; ++j)
                    if (!apart(a, area(j)))
                        add(own, where(k),
                            core::tr("check.overlaps_extra_buttons_move",
                                     {std::to_string(j), l.extra_buttons[j].label}));
                if (!l.extra_buttons[k].action.empty())
                    check_button_action(own, where(k), l.extra_buttons[k].action);
            }
        }
        const std::string plain = games::screens::trade_buttons_file;
        if (has(plain) && !lfs_.contains(plain)) {
            if (trading.page)
                add_warning(plain, "(file)", core::tr("check.pack_lays_trading_page_out", {own}));
            for (std::size_t k = 0; k < trading.default_extra_buttons.size(); ++k)
                if (!trading.default_extra_buttons[k].action.empty())
                    check_button_action(
                        plain,
                        core::tr("check.extra_buttons",
                                 {std::to_string(k), trading.default_extra_buttons[k].label}),
                        trading.default_extra_buttons[k].action);
        }
    }

    /// The trading table's refusals (their items are judged as the file is read): a pack that has
    /// them says the format that brought them, and lays the trading page out as one page or not
    /// at all, as a page of two tables takes no refusals.
    void check_trade_refusals() {
        const std::string own = games::supply::trade_refusals_file;
        if (!has(own) || lfs_.contains(own))
            return;
        if (manifest_ && manifest_->format < gp::trade_refusals_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.pack_has_which_needs_pack_format_but_game",
                         {own, std::to_string(gp::trade_refusals_format)}));
        if (whole_ && numbers_read_) {
            const auto& page = whole_->trading().page;
            if (page && !page->page.layout.one_page)
                add_warning(own, "(file)",
                            core::tr("check.none_refusals_file_will_happen",
                                     {games::screens::trade_page_record_file}));
        }
    }

    /// A page of one page draws a heading for each family of the game's list of items, in the font
    /// of its lists, from where an item's words start (or in the middle of the row): a heading
    /// wider than the room a row leaves is cut off by the next list or the page's edge, so it is a
    /// warning, with the family's name and how much too wide it is.
    void check_trade_headings() {
        if (!whole_ || !numbers_read_ || !items_)
            return;
        const auto& trading = whole_->trading();
        if (!trading.page || !trading.page->page.layout.one_page)
            return;
        const auto& l = trading.page->page.layout;
        const std::string own = games::screens::trade_page_record_file;
        // A heading in a colour the page also draws behind it, or round the row beneath it, is not
        // seen: the background, the panel, and the two colours of the mark that blinks round a row.
        const int heading = l.one_page->heading;
        for (const auto& [name, colour] :
             std::vector<std::pair<std::string, int>>{{"background", l.colours.background},
                                                      {"panel", l.colours.panel},
                                                      {"mark", l.colours.mark},
                                                      {"mark_alternate", l.colours.mark_alternate}})
            if (colour == heading)
                add_warning(
                    own, "colours.heading",
                    core::tr("check.same_palette_entry_colours_which",
                             {std::to_string(heading), name,
                              (name.starts_with("mark") ? core::tr("check.blinking_box_round_row")
                                                        : core::tr("check.ground"))}));
        // The table is one table for every kind of item, and a side of it may hold what the rules'
        // two tables would together (the parts' places and the goods'): with fewer places, a deal
        // the session allows cannot be put on it.
        const int needed = component_places_ + resource_places_;
        for (const auto& [name, slots] : std::vector<std::pair<std::string, std::size_t>>{
                 {"page.offer", l.offer_slots.size()}, {"page.request", l.request_slots.size()}})
            if (static_cast<int>(slots) < needed)
                add_warning(own, name,
                            core::tr("check.has_places_page_one_page",
                                     {std::to_string(slots), std::to_string(needed)}));
        const auto fonts = content().fonts(l.label_font.name);
        if (!fonts || l.label_font.index < 0 ||
            static_cast<std::size_t>(l.label_font.index) >= fonts->size())
            return; // (the font is told of where it is read)
        const auto& font = (*fonts)[static_cast<std::size_t>(l.label_font.index)];
        // (The narrowest row of either list is the room.)
        int room = -1;
        for (const auto* slots : {&l.left_slots, &l.right_slots})
            for (const auto& slot : *slots) {
                const int wide = slot.x1 - slot.x0 - (l.one_page->centred ? 0 : l.list_text.x);
                room = room < 0 ? wide : std::min(room, wide);
            }
        if (room < 0)
            return;
        for (const auto& family : items_->families()) {
            const auto words = games::screens::trade_heading_words(family);
            const int wide = render::raster::text_width(font, words);
            if (wide > room)
                add_warning(
                    own, core::tr("check.words_family", {family}),
                    core::tr("check.heading_units_wide_row_list",
                             {words, std::to_string(wide), std::to_string(std::max(room, 0)),
                              (l.one_page->centred ? core::tr("check.rows_width")
                                                   : core::tr("check.from_page_left_rows_list")),
                              std::to_string(wide - room)}));
        }
    }

    /// A screen the game has but cannot make from what the pack gives: it is reported when the pack
    /// gives some of the screen's own files but not all it is made from, or when `subsystems` lists
    /// the screen's subsystem and the pack still lacks what it is made from. The talk and the
    /// trading page are the exception to the second reason: a game that gives no layout for them
    /// is played with the game's own plain page (a system's page opens them), so listing their
    /// subsystems with none of their files is not a fault.
    void check_screens() {
        // (A pack whose content could not be read whole has told why; what the content then lacks
        // is not what the game lacks. So it is when the items are not known, and the trading page's
        // record is not read.)
        if (!whole_ || !numbers_read_)
            return;
        struct screen_files {
            std::string_view name;
            std::string_view words; ///< the screen as the message calls it
            bool plain_page;        ///< the game has a page of its own where the pack gives none
            std::vector<std::string_view> files;
        };
        static const std::vector<screen_files> screens{
            {"talk", "talk", true, {"layouts/talk.json", "fonts/talk.json"}},
            {"trade", core::tr("check.trading_page"), true, {"layouts/trade.json"}},
            {"ending",
             "ending",
             false,
             {"layouts/ending.json", "scenes/2d/ending.json", "pictures/ending.png"}},
            {"engine_room", core::tr("check.engine_room"), false, {"layouts/engine_room.json"}},
            {"cockpit", "cockpit", false, {"layouts/cockpit.json"}},
            {"system_view", core::tr("check.system_view"), false, {"layouts/system_view.json"}},
        };
        const auto& listed = manifest_->subsystems;
        for (const auto& screen : screens) {
            const std::string owner(games::common::owner_of_screen(screen.name));
            const bool in_list = listed && std::ranges::find(*listed, owner) != listed->end();
            if (listed && !in_list)
                continue; // (the game leaves the subsystem out)
            const auto lacks = gp::content_lacks(content(), screen.name);
            if (lacks.empty())
                continue;
            std::string file;
            for (const auto name : screen.files)
                if (has(std::string(name))) {
                    file = name;
                    break;
                }
            if (file.empty() && (!in_list || screen.plain_page))
                continue;
            if (file.empty())
                file = "game.toml";
            add(file, "screen '" + std::string(screen.name) + "'",
                core::tr("check.game_will_have_no_give",
                         {std::string(screen.words), lacks,
                          (listed ? core::tr("check.leave_out_subsystems", {owner})
                                  : core::tr("check.give_subsystems_leave_out", {owner}))}));
        }
    }

    /// The cinematic views (`layouts/cinematic.json`): the views are drawn in the wide world only,
    /// a view of the craft needs a game that launches craft, and what the file allows but is
    /// probably not meant (the warnings of `cinematic_warnings`).
    void check_cinematic() {
        if (!whole_ || !cinematic_game_)
            return;
        const auto layout = whole_->cinematic_layout();
        if (!layout)
            return;
        const std::string path(games::supply::cinematic_layout_path);
        if (const auto fits = games::supply::check_cinematic_game(*layout, *cinematic_game_, path);
            !fits)
            add_error(path, fits.error());
        for (const auto& warning : games::supply::cinematic_warnings(*layout))
            add_warning(path, warning.place, warning.what);
    }

    /// A clamp's push away that ends past `approach` of the mark, on a body with hull boxes: the
    /// hull is solid again while the ship is still being pushed, and may throw it aside.
    void check_port_clamps() {
        for (const auto& [system, second] : whole_->cockpit().scenery.second.places) {
            if (second.hull.empty())
                continue;
            for (const auto& record : second.ports) {
                const auto port = games::supply::joined_port(record, system, whole_->ports());
                // (A speed unit is an eighth of a unit of distance a frame.)
                const int pushed = port.release_speed * port.release_frames / 8;
                if (port.clamp && pushed > port.approach)
                    add_warning(std::string(games::supply::ports_path),
                                "'ports' '" + system + "." + port.id + "'",
                                core::tr("check.push_away_from_clamp_goes",
                                         {std::to_string(pushed), std::to_string(port.approach)}));
            }
        }
    }

    /// A port that lets the ship dock as fast as its body's hull strikes it: a good docking that
    /// touches the hull would hurt.
    void check_bump_speed() {
        const auto* const rules = whole_->ports();
        if (!rules || rules->bump_speed <= 0)
            return;
        for (const auto& [system, second] : whole_->cockpit().scenery.second.places) {
            if (second.hull.empty())
                continue;
            for (const auto& record : second.ports) {
                const auto port = games::supply::joined_port(record, system, rules);
                if (port.speed >= rules->bump_speed)
                    add_warning(
                        std::string(games::supply::ports_path),
                        "'ports' '" + system + "." + port.id + "'",
                        core::tr("check.ship_may_dock_here_speed",
                                 {std::to_string(port.speed), std::to_string(rules->bump_speed),
                                  std::to_string(rules->bump_speed / 2)}));
            }
        }
    }

    /// A clamp holds the ship until the undock key is pressed: a game whose modules leave that
    /// action without a key holds the ship for good, unless the player binds one.
    void check_undock_key() {
        const auto* const ports = whole_->ports();
        if (!ports || std::ranges::none_of(ports->ports, [](const auto& port) {
                return port.second.clamp.value_or(false);
            }))
            return;
        const auto* const game = loaded_game();
        if (game && game->actions()->defaults().codes("flight.undock").empty())
            add_warning(std::string(games::supply::ports_path), "'ports'",
                        core::tr("check.port_holds_ship_action_flight"));
    }

    /// A game that shows the docking readout and gives it no words shows it in English.
    void check_readout_words() {
        const auto layout = whole_->cockpit_layout();
        const auto views = whole_->cinematic_layout();
        const bool shown = (layout && layout->dock_readout) || (views && views->port_readout);
        if (shown && whole_->fight().port_readout == games::supply::port_readout_words{})
            add_warning("content/fight_words.json", "'port_readout'",
                        core::tr("check.game_shows_docking_readout_gives"));
    }

    /// The docking ports: the file `rules/ports.json` is for a game in the wide world (what else
    /// is wrong with it the reading of the content has told), and a port on a body that is never
    /// placed is probably not meant.
    void check_ports() {
        if (!whole_ || !cinematic_game_)
            return;
        const std::string path(games::supply::ports_path);
        if (!cinematic_game_->wide_world) {
            if (whole_->ports())
                add(path, "(file)", core::tr("check.docking_ports_work_only_where"));
            return;
        }
        check_port_clamps();
        check_readout_words();
        check_bump_speed();
        check_undock_key();
        const auto& scenery = whole_->cockpit().scenery;
        for (const auto& [system, second] : scenery.second.places) {
            const auto model = scenery.models.places.find(system);
            if (second.ports.empty() || model == scenery.models.places.end())
                continue;
            // (What a system's bodies take of each kind: see the placing of a system's look.)
            const auto sky = scenery.sky.places.find(system);
            const bool sky_world = sky != scenery.sky.places.end() && sky->second.has_world;
            const bool sun = scenery.sun.present && !model->second.sun.empty();
            const bool sky_sun = sun && sky != scenery.sky.places.end() && sky->second.has_sun;
            const int world = model->second.still.empty() ? 1 : 2;
            const int solid = (sky_world ? 0 : world) + 1 + (sun && !sky_sun ? 1 : 0);
            const int skied = (sky_world ? world : 0) + (sky_sun ? 1 : 0);
            std::string why;
            if (!scenery.bodies.present)
                why = core::tr("check.scenery_content_cockpit_json_has");
            else if (solid > scenery_allowed_)
                why = core::tr("check.system_has_bodies_scenery_scenery",
                               {std::to_string(solid), std::to_string(scenery_allowed_)});
            else if (skied > sky_allowed_)
                why = core::tr("check.system_has_bodies_sky_sky",
                               {std::to_string(skied), std::to_string(sky_allowed_)});
            if (!why.empty())
                add_warning("content/cockpit.json", "scenery.second.places." + system,
                            core::tr("check.body_has_docking_port_but", {why}));
        }
    }

    /// A system's picture that the system page looks for and the pack does not have. The page looks
    /// for `pictures/<folder>/<name>.png` where `layouts/system_view.json` gives a `picture` area,
    /// `name` the system's name in lower case or else its plain file name
    /// (`screens::system_picture_names`), each only at a plain path; a game with no system view,
    /// or with no such area, looks for none.
    void check_system_pictures() {
        if (!whole_ || !numbers_read_)
            return;
        const auto& listed = manifest_->subsystems;
        if (listed && std::ranges::find(*listed, std::string(games::common::owner_of_screen(
                                                     "system_view"))) == listed->end())
            return; // (the game leaves the system view out)
        if (!gp::content_lacks(content(), "system_view").empty() || !content().gives_system_view())
            return; // (the screen is not made, which check_screens says)
        const auto& area = content().system_view().picture;
        if (!area)
            return;
        for (const int n : cluster_numbers_) {
            const std::string file = "clusters/" + std::to_string(n) + ".json";
            if (lfs_.contains(vfs::normalise_path(file)))
                continue;
            const auto cluster = lazy_->cluster(n);
            if (!cluster || !*cluster)
                continue;
            // (The file each system's page reads, and the first system that reads it.)
            std::map<std::string, std::size_t, std::less<>> read_by;
            for (std::size_t i = 0; i < (*cluster)->systems.size(); ++i) {
                const auto& system_name = (*cluster)->systems[i].name;
                const std::string place =
                    "system " + std::to_string(i) + " ('" + system_name + "')";
                // (The page reads the first of the names the pack has, and only at a plain path:
                // a file named with a space or an apostrophe is as no file.)
                const auto names =
                    games::screens::system_picture_names((*cluster)->systems[i].key());
                std::optional<std::string> found, not_plain;
                for (const auto& name : names) {
                    const std::string path = "pictures/" + area->folder + "/" + name + ".png";
                    if (!gp::plain_pack_path(area->folder + "/" + name)) {
                        if (has(path))
                            not_plain = path;
                        continue;
                    }
                    if (lfs_.contains(vfs::normalise_path(path)) || has(path) ||
                        content().picture(area->folder + "/" + name)) {
                        found = path;
                        break;
                    }
                }
                // Two systems whose names come to one file show one picture: a warning, as a
                // pack may mean it.
                const std::string wanted = "pictures/" + area->folder + "/" + names.back() + ".png";
                const bool readable = gp::plain_pack_path(area->folder + "/" + names.back());
                if (const std::string& reads = found ? *found : wanted; found || readable) {
                    if (const auto [at, first] = read_by.emplace(reads, i); !first)
                        add_warning(file, place,
                                    core::tr("check.page_shows_same_picture_system",
                                             {reads, std::to_string(at->second),
                                              (*cluster)->systems[at->second].name}));
                }
                if (found) {
                    auto view = content().system_view();
                    if (told_.insert("system colours|" + *found).second)
                        check_drawn_colours(
                            "layouts/system_view.json", "colours over " + *found,
                            colour_values(games::screens::system_view_colours(view)),
                            {found->substr(9, found->size() - 9 - 4)}); // (no "pictures/", ".png")
                    // (The default page has always shown one in full colour.)
                    if (!area->fitted && !lfs_.contains(vfs::normalise_path(*found)) &&
                        told_.insert(*found).second)
                        check_full_colour_alone("layouts/system_view.json", "picture",
                                                found->substr(9, found->size() - 9 - 4), nullptr);
                    continue;
                }
                if (!readable) {
                    // (No file is read for it: its name has no letter or digit of ASCII, or its
                    // file name would be longer than a pack's paths may be.)
                    add(file, place, core::tr("check.system_page_can_show_no"));
                    continue;
                }
                add(file, place,
                    core::tr("check.system_page_looks_picture_picture",
                             {wanted, (not_plain ? core::tr("check.not_read_name_not_being",
                                                            {*not_plain, wanted})
                                                 : std::string())}));
            }
        }
    }

    /// The pack's pictures share one palette: a layout or menu names a colour by its entry number,
    /// and the game puts up the palette of the picture a screen shows. A palette picture whose
    /// palette differs from the one behind the menus (the pack's) in some entries is a warning:
    /// what is drawn in those entries on its screen changes colour. (A picture that is not a
    /// palette picture is told where the game needs one.)
    void check_palettes() {
        const auto* const ref = reference();
        if (!ref)
            return;
        for (const auto& path : picture_files(dir_)) {
            if (path == ref->first)
                continue;
            const auto f = facts_of(path);
            if (!f || f->kind != picture_kind::palette || !f->pal)
                continue;
            const auto runs = games::supply::differing_entries(*f->pal, ref->second);
            if (!runs.empty())
                add_warning(path, "(file)",
                            core::tr("check.palette_differs_from_packs_behind",
                                     {ref->second.from, runs_text(runs), convert_words(path)}));
        }
    }

    /// The pack's colours file (its reader's faults are told as the content is read): the pack says
    /// it needs the format that brought it.
    void check_colours() {
        if (has(games::supply::colours_file) && manifest_->format < gp::colours_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.colours_file_needs_format",
                         {games::supply::colours_file, std::to_string(gp::colours_format)}));
        const auto* const names = colour_names();
        if (!names || names->empty() || draws_own_colours())
            return;
        // (With a palette picture behind the menus a colour may have to be put in an entry that the
        // picture leaves free; with none, those that got one are known.)
        const auto background = menu_background_of(dir_);
        const auto f = background ? facts_of(background->path) : std::nullopt;
        if (f && f->kind == picture_kind::palette) {
            std::vector<int> colours;
            for (const auto& [name, colour] : *names)
                colours.push_back(games::ui::own_colour(colour));
            const auto name = stem_of(background->path);
            check_drawn_colours(games::supply::colours_file, "(file)", std::move(colours), {name});
        } else if (const auto* const ref = reference()) {
            for (const auto& [name, colour] : *names)
                if (!ref->second.named.contains(name))
                    warn_left_out(games::supply::colours_file, "(file)", {colour});
        }
    }

    /// The pictures in full colour of the chart's map, the engine room and the cockpit, each drawn
    /// over a palette picture and as large as it.
    void check_full_colour_screens() {
        if (!whole_ || !numbers_read_)
            return;
        const auto over = [this](const std::string& file, const std::string& place,
                                 const std::string& name, const std::string& under,
                                 const char* under_key) {
            if (name.empty())
                return;
            const auto f = facts_of("pictures/" + under + ".png");
            check_full_colour_view(file, place, name, under, under_key,
                                   f ? core::layout_space{f->width, f->height}
                                     : content().chart_layout().space);
        };
        if (const auto& map = content().chart_layout().map) {
            const std::string file = "layouts/chart.json";
            const auto& page = content().chart_layout().space;
            const core::layout_space room{page.width - map->at.x, page.height - map->at.y,
                                          page.shape};
            check_full_colour_alone(file, "map.picture", map->picture, &room);
            if (map->dim)
                check_full_colour_alone(file, "map.dim.picture", map->dim->picture, &room);
            over(file, "map.full_colour", map->full_colour, map->picture, "picture");
            if (map->dim)
                over(file, "map.dim.full_colour", map->dim->full_colour, map->dim->picture,
                     "picture");
            // (A dimmed square of one kind on a map of the other is seen as a patch.)
            if (map->dim && map->full_colour.empty() != map->dim->full_colour.empty())
                add_warning(file, "map.dim", core::tr("check.dim_map_full_colour_both"));
        }
        if (const auto& room = content().engine_room()) {
            const auto& l = room->layout;
            const core::layout_space rest{l.space.width - l.backdrop_at.x,
                                          l.space.height - l.backdrop_at.y, l.space.shape};
            const std::string file = "layouts/engine_room.json";
            check_full_colour_alone(file, "pictures.backdrop", l.pictures.backdrop, &rest);
            over("layouts/engine_room.json", "pictures.full_colour",
                 room->layout.pictures.full_colour, room->layout.pictures.backdrop, "backdrop");
        }
        // (One of the trade page's may be in full colour beside the other since an older format.)
        if (const auto& trade = content().trading().page) {
            const auto &sheet = trade->page.layout.sheet, &backdrop = trade->page.layout.backdrop;
            const auto cut = facts_of("pictures/" + sheet + ".png");
            if (cut && !is_8_bit(cut->kind))
                check_full_colour_alone(games::screens::trade_page_record_file, "pictures.backdrop",
                                        backdrop, nullptr);
        }
        const auto& cockpit = content().cockpit();
        over("content/cockpit.json", "'full_colour'", cockpit.full_colour, cockpit.picture,
             "picture");
        const auto layout = content().cockpit_layout();
        const auto space = layout ? layout->space : core::layout_space{};
        if (cockpit.full_colour.empty())
            check_full_colour_alone("content/cockpit.json", "'picture'", cockpit.picture, &space);
        check_full_colour_alone("content/cockpit.json", "'bracket_picture'",
                                cockpit.bracket_picture, &space);
        if (layout)
            check_cockpit_pictures(*layout, "layouts/cockpit.json");
        // (The effects take their entries after the cockpit's files, as in the game.)
        if (const auto text = read_text(dir_ / "rules/fight_effects.json")) {
            games::hooks::game_data made;
            if (games::common::add_game_data(made, "rules/fight_effects.json", *text,
                                             colour_names()))
                games::combat::replace_colours(
                    made.fight_effects, [&](int colour) { return content().fight_entry(colour); });
        }
        if (content().fight_colours().empty() && content().fight_colours_left_out().empty())
            return;
        if (manifest_ && manifest_->format < gp::full_colour_alone_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.cockpit_colours_format",
                         {std::to_string(gp::full_colour_alone_format)}));
        warn_left_out("layouts/cockpit.json", "(cockpit and fights)",
                      content().fight_colours_left_out());
    }

    /// The pictures the cockpit layout `layout`, read from `file`, names.
    void check_cockpit_pictures(const games::screens::cockpit_layout& layout,
                                const std::string& file) {
        using part = gp::named_picture::part;
        for (const auto& one : gp::cockpit_pictures(layout, file)) {
            check_full_colour_alone(one.file, one.place, one.name,
                                    one.what == part::whole ? &layout.space : nullptr);
            if (one.what != part::glow)
                continue;
            const std::string path = "pictures/" + one.name + ".png";
            need_picture(one.file, one.place, one.name);
            if (const auto f = facts_of(path);
                f && (f->kind == picture_kind::palette || f->kind == picture_kind::grey))
                add(one.file, one.place,
                    core::tr("check.glow_must_be_full_colour", {path, kind_words(f->kind)}));
        }
    }

    /// The picture `name`, which may be in full colour with no palette picture beside it: if it
    /// is, the game draws full colour and says the pack format that brought it. One drawn as large
    /// as `space` (null: a part of a screen) has its shape.
    void check_full_colour_alone(const std::string& file, const std::string& place,
                                 const std::string& name, const core::layout_space* space) {
        const std::string path = "pictures/" + name + ".png";
        const auto f = name.empty() ? std::nullopt : facts_of(path);
        if (!f || f->kind == picture_kind::palette || f->kind == picture_kind::grey)
            return;
        if (manifest_ && !(manifest_->display && manifest_->display->truecolour))
            add_warning(file, place, core::tr("check.full_colour_in_nearest", {path}));
        check_alone_format(file, path);
        if (space)
            check_full_colour_size(file, place, path, *space);
    }

    /// The pack says the format that brought `path`, a picture in full colour that `file` names
    /// where a palette picture was needed before.
    void check_alone_format(const std::string& file, const std::string& path) {
        if (manifest_ && manifest_->format < gp::full_colour_alone_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.full_colour_alone_format",
                         {file, path, std::to_string(gp::full_colour_alone_format)}));
    }

    /// The `palette` that `keys`, a page of controls or its look in `file`, names: the format, if
    /// it is in full colour.
    void check_named_palette(const std::string& file, const json& keys) {
        if (!keys.is_object() || !keys.contains("palette") || !keys.at("palette").is_string())
            return;
        const std::string path = "pictures/" + keys.at("palette").get<std::string>() + ".png";
        if (const auto f = facts_of(path); f && !is_8_bit(f->kind))
            check_alone_format(file, path);
    }

    /// The frames of a speaker's flip-book, where they are in full colour.
    void check_full_colour_speaker(const std::string& scene) {
        const auto text = read_text(dir_ / scene);
        const auto in = text ? json::parse(*text, nullptr, false) : json();
        if (!in.is_object() || !in.contains("picture") || !in.at("picture").is_string())
            return;
        const std::string path = std::string(gp::scenes_2d) + in.at("picture").get<std::string>();
        const auto f = facts_of(path);
        if (!f || is_8_bit(f->kind))
            return;
        if (manifest_ && !(manifest_->display && manifest_->display->truecolour))
            add_warning(scene, "picture", core::tr("check.full_colour_in_nearest", {path}));
        check_alone_format(scene, path);
    }

    /// The pictures of the trading page that say no colours for it (the game refuses the pack, in
    /// the same words).
    void check_palette_only_pictures() {
        if (whole_ && numbers_read_)
            add_faults(gp::palette_picture_faults(files_, content()));
    }

    /// A layout's pictures and cuts are drawn at their own size in the layout's units: one more
    /// than twice as wide or as high as the space it is drawn in is a warning (a picture made by an
    /// image generator at its own size, not scaled to the space).
    void check_sizes() {
        if (!whole_ || !numbers_read_)
            return;
        if (const auto& room = content().engine_room();
            room && !room->layout.pictures.backdrop.empty())
            if (const auto f = facts_of("pictures/" + room->layout.pictures.backdrop + ".png");
                f && is_8_bit(f->kind))
                check_picture_size("layouts/engine_room.json", core::tr("check.pictures_backdrop"),
                                   "pictures/" + room->layout.pictures.backdrop + ".png",
                                   room->layout.space.width, room->layout.space.height);
        if (const auto& trade = content().trading().page;
            trade && !trade->page.layout.backdrop.empty())
            check_picture_size("layouts/trade.json", core::tr("check.pictures_backdrop"),
                               "pictures/" + trade->page.layout.backdrop + ".png",
                               trade->page.layout.space.width, trade->page.layout.space.height);
        if (const auto& talk = content().translator().layout) {
            const std::pair<const char*, render::rect> cuts[] = {
                {"scroll_up", talk->scroll_up_cut},
                {"scroll_down", talk->scroll_down_cut},
                {"button", talk->button_cut},
                {"scroll_up_lit", talk->scroll_up_lit_cut},
                {"scroll_down_lit", talk->scroll_down_lit_cut},
                {"button_lit", talk->button_lit_cut}};
            const auto big = [&](const char* name, const render::rect& r) {
                if (r.w > 2 * talk->space.width || r.h > 2 * talk->space.height)
                    add_warning("layouts/talk.json", std::string("sprites '") + name + "'",
                                core::tr("check.cut_from_buttons_picture_more",
                                         {std::to_string(r.w), std::to_string(r.h),
                                          std::to_string(talk->space.width),
                                          std::to_string(talk->space.height)}));
            };
            for (const auto& [name, r] : cuts)
                big(name, r);
            if (talk->right_button_cut)
                big("right_button", *talk->right_button_cut);
            if (talk->right_button_lit_cut)
                big("right_button_lit", *talk->right_button_lit_cut);
        }
    }

    // ------------------------------------------------------------ cuts and sizes against places

    /// How many units a picture may differ from the place it is drawn in before it is told (a click
    /// area is one unit short of its picture's edge in the original games' own layouts).
    static constexpr int size_slack = 2;

    /// Whether the rectangle `r` lies wholly inside a picture of `w` by `h`.
    static bool inside_picture(const render::rect& r, int w, int h) {
        return r.x >= 0 && r.y >= 0 && r.x + r.w <= w && r.y + r.h <= h;
    }

    /// Whether the rectangle `r` shares no pixel with a picture of `w` by `h` (nothing of it is
    /// drawn; a cut that only reaches past the edge has the rest drawn clear).
    static bool misses_picture(const render::rect& r, int w, int h) {
        return r.x >= w || r.y >= h || r.x + r.w <= 0 || r.y + r.h <= 0;
    }

    static bool near_size(int a, int b) { return std::abs(a - b) <= size_slack; }

    static std::string by(int w, int h) { return std::to_string(w) + " by " + std::to_string(h); }

    static std::string rectangle(const render::rect& r) {
        return rectangle(std::array<int, 4>{r.x, r.y, r.w, r.h});
    }

    /// The share of a picture of `w` by `h` that `x` by `y` of it is, in whole percent (at least
    /// 1).
    static std::string percent_of(int x, int y, int w, int h) {
        return std::to_string(std::max<long long>(1, static_cast<long long>(x) * y * 100 /
                                                         (static_cast<long long>(w) * h)));
    }

    /// `name[i, j, k]` for the numbers in `at`.
    static std::string indexed(const std::string& name, const std::vector<int>& at) {
        std::string out = name + "[";
        for (std::size_t i = 0; i < at.size(); ++i)
            out += (i ? ", " : "") + std::to_string(at[i]);
        return out + "]";
    }

    /// The sizes of numbered places, grouped: `name[0, 1] are 64 by 24; name[2] is 28 by 28`,
    /// leaving out those near enough `w` by `h` (none left: empty).
    static std::string unlike_places(const std::string& name,
                                     const std::vector<std::pair<int, std::array<int, 2>>>& sizes,
                                     int w, int h) {
        std::map<std::pair<int, int>, std::vector<int>> groups;
        for (const auto& [at, size] : sizes)
            if (!near_size(size[0], w) || !near_size(size[1], h))
                groups[{size[0], size[1]}].push_back(at);
        std::string out;
        for (const auto& [size, at] : groups)
            out += (out.empty() ? "" : "; ") + indexed(name, at) +
                   (at.size() > 1 ? " are " : " is ") + by(size.first, size.second);
        return out;
    }

    /// How to bring the picture at `path` to `w` by `h`: the pack tool's command.
    std::string scale_words(const std::string& path, int w, int h) {
        return core::tr("check.fit_stretch_when_proportions_not",
                        {convert_words(path, w, h), std::to_string(w), std::to_string(h)});
    }

    /// What to do when cuts reach past a picture of `sw` by `sh` (they reach `rx` by `ry`).
    /// Scaling the picture is the right fix only when it is the cuts' canvas at another scale
    /// (the same proportions, within 3%, and larger or smaller both ways); otherwise it would
    /// move the cuts that are inside it, and the cuts or the sheet's grid are what to change.
    std::string outside_fix(const std::string& path, int sw, int sh, int rx, int ry) {
        const long long across = static_cast<long long>(sw) * ry,
                        down = static_cast<long long>(sh) * rx;
        const bool alike = rx > 0 && ry > 0 && (sw < rx) == (sh < ry) && sw != rx && sh != ry &&
                           std::abs(across - down) * 100 <= 3 * down;
        const std::string sizes = core::tr("check.picture_cuts_reach", {by(sw, sh), by(rx, ry)});
        if (alike)
            return core::tr("check.same_proportions_may_cuts_canvas",
                            {sizes, core::tr("check.fit_stretch", {convert_words(path, rx, ry)})});
        return core::tr("check.change_layouts_cuts_pictures_own", {sizes});
    }

    /// The trading page's sheet and what is cut from it: every piece and item picture should lie
    /// inside the sheet (what lies outside is drawn clear; a cut that misses it is drawn as
    /// nothing, an error), and a sheet far larger than the cuts reach is one made at another
    /// scale.
    void check_trade_sheet(const std::string& file, const games::screens::trade_page_layout& l) {
        const std::string path = "pictures/" + l.sheet + ".png";
        const auto f = facts_of(path);
        if (!f)
            return;
        std::vector<std::pair<std::string, render::rect>> cuts{
            {"pieces.button", l.pieces.button},
            {"pieces.marked_button", l.pieces.marked_button},
            {"pieces.marker", l.pieces.marker},
            {"pieces.bar", l.pieces.bar}};
        if (l.pieces.blinked_button)
            cuts.emplace_back("pieces.blinked_button", *l.pieces.blinked_button);
        for (std::size_t i = 0; i < l.item_cuts.size(); ++i)
            cuts.emplace_back("items.cuts[" + std::to_string(i) + "]", l.item_cuts[i]);
        int reach_x = 0, reach_y = 0;
        for (const auto& cut : cuts) {
            reach_x = std::max(reach_x, cut.second.x + cut.second.w);
            reach_y = std::max(reach_y, cut.second.y + cut.second.h);
        }
        std::size_t outside = 0, told = 0, unseen = 0;
        for (const auto& [name, r] : cuts) {
            if (inside_picture(r, f->width, f->height))
                continue;
            ++outside;
            const bool nothing = misses_picture(r, f->width, f->height);
            if (told++ >= 6) {
                unseen += nothing ? 1 : 0;
                continue;
            }
            const std::string what = core::tr(
                "check.cut_sheet",
                {rectangle(r),
                 (nothing ? core::tr("check.wholly_outside") : core::tr("check.reaches_past_edge")),
                 path, by(f->width, f->height),
                 (nothing ? core::tr("check.nothing_drawn")
                          : core::tr("check.game_draws_what_lies_outside")),
                 outside_fix(path, f->width, f->height, reach_x, reach_y)});
            if (nothing)
                add(file, name, what);
            else
                add_warning(file, name, what);
        }
        if (outside > told) {
            const auto what = core::tr("check.more_cuts_reach_past_sheet",
                                       {std::to_string(outside - told), path});
            if (unseen > 0)
                add(file, "(cuts)", what);
            else
                add_warning(file, "(cuts)", what);
        }
        if (outside == 0 && (f->width > 2 * reach_x || f->height > 2 * reach_y))
            add_warning(file, "pictures.sheet",
                        core::tr("check.cuts_reach_only_sheet_game",
                                 {by(reach_x, reach_y), path, by(f->width, f->height),
                                  percent_of(reach_x, reach_y, f->width, f->height),
                                  scale_words(path, reach_x, reach_y)}));
    }

    /// The words on the trading page's buttons, and the width of the button each is drawn on.
    struct button_word {
        std::string where, text;
        int area_w;
        bool extra = false; ///< an extra button: its area starts where its picture does
    };

    /// The trading page's buttons against the pieces drawn on them, and the buttons' words against
    /// the buttons, in the buttons' font.
    void check_trade_buttons_fit(const std::string& file,
                                 const games::screens::trade_page::assets& a) {
        const auto& l = a.layout;
        const std::size_t faces = std::min(l.page_buttons(), l.buttons.size());
        // (A piece is never larger than the sheet it is cut from: the game cuts it down to it.)
        const auto sheet = facts_of("pictures/" + l.sheet + ".png");
        const auto drawn = [&](render::rect r) {
            if (sheet)
                r.w = std::clamp(r.w, 0, sheet->width), r.h = std::clamp(r.h, 0, sheet->height);
            return r;
        };
        // The pieces drawn on the buttons (each at its own size, from the button's corner).
        std::vector<std::pair<std::string, render::rect>> pieces{
            {"pieces.button", drawn(l.pieces.button)},
            {"pieces.marked_button", drawn(l.pieces.marked_button)}};
        if (l.pieces.blinked_button)
            pieces.emplace_back("pieces.blinked_button", drawn(*l.pieces.blinked_button));
        // The size of each button's click area, and of each extra button's.
        std::vector<std::pair<int, std::array<int, 2>>> own, extra;
        for (std::size_t i = 0; i < faces; ++i)
            own.push_back({static_cast<int>(i),
                           {l.buttons[i].area.x1 - l.buttons[i].area.x0,
                            l.buttons[i].area.y1 - l.buttons[i].area.y0}});
        for (std::size_t k = 0; k < l.extra_buttons.size(); ++k) {
            const auto& e = l.extra_buttons[k];
            extra.push_back({static_cast<int>(k),
                             {e.size ? e.size->x : drawn(l.pieces.button).w,
                              e.size ? e.size->y : drawn(l.pieces.button).h}});
        }
        for (const auto& [name, r] : pieces) {
            std::string unlike = unlike_places("page.buttons", own, r.w, r.h);
            if (const auto more = unlike_places("extra_buttons", extra, r.w, r.h); !more.empty())
                unlike += (unlike.empty() ? "" : "; ") + more;
            if (!unlike.empty())
                add_warning(file, name,
                            core::tr("check.game_draws_on_each_button", {by(r.w, r.h), unlike}));
        }
        // (The blink area is used only where the marked button's other colour is made from it.)
        if (const auto& blink = l.pieces.blink_area;
            !l.pieces.blinked_button && blink.w > 0 && blink.h > 0 &&
            !inside_picture(blink, l.pieces.marked_button.w, l.pieces.marked_button.h))
            add_warning(file, "pieces.blink_area",
                        core::tr("check.area_not_inside_marked_button",
                                 {rectangle(blink),
                                  by(l.pieces.marked_button.w, l.pieces.marked_button.h)}));
        // The words: each against the button it is drawn on.
        const auto fonts = content().fonts(l.button_font.name);
        if (!fonts || fonts->empty() || faces == 0)
            return;
        const auto& font = (*fonts)[std::min<std::size_t>(
            static_cast<std::size_t>(std::max(l.button_font.index, 0)), fonts->size() - 1)];
        std::vector<button_word> words;
        const std::size_t stride = l.page_buttons();
        // (The second set of buttons' words and the resources page are for a page with two tables;
        // a page of one page has one set of words, and no tables of its own to count.)
        const bool two_tables = !l.one_page && l.tables.size() >= 2;
        for (std::size_t set = 0; set < (two_tables ? 2u : 1u); ++set)
            for (std::size_t i = 0; i < stride && i < faces; ++i) {
                const std::size_t at = set * stride + i;
                // (The first set has no button to the other table, the last of its buttons.)
                if ((set == 0 && i + 1 == stride && two_tables) || at >= a.labels.size())
                    continue;
                words.push_back(
                    {"words.buttons[" + std::to_string(at) + "]", a.labels[at], own[i].second[0]});
            }
        for (std::size_t i = 0; two_tables && i < a.resource_labels.size() && i < faces; ++i)
            words.push_back({"words.resource_buttons[" + std::to_string(i) + "]",
                             a.resource_labels[i], own[i].second[0]});
        // (The values view draws its words on the first three buttons, the fourth on the third.)
        for (std::size_t i = 0; l.values_view && i < a.value_labels.size(); ++i)
            words.push_back(
                {"words.value_buttons[" + std::to_string(i) + "]", a.value_labels[i],
                 own[std::min<std::size_t>(i, std::min<std::size_t>(2, faces - 1))].second[0]});
        for (std::size_t k = 0; k < l.extra_buttons.size(); ++k)
            words.push_back({"extra_buttons[" + std::to_string(k) + "].label",
                             l.extra_buttons[k].label, extra[k].second[0], true});
        const int picture_w = drawn(l.pieces.button).w;
        std::size_t told = 0, more = 0;
        for (const auto& w : words) {
            if (w.text.empty())
                continue;
            const int wide = render::raster::text_width(font, w.text);
            // (Centred, the words go across the picture; else from `words.x` in the button.)
            // (An extra button's corner is its picture's place less the face's offset, and its area
            // starts at the picture: so the words may reach the picture's offset past the area.)
            const int room = l.face.centre ? std::min(w.area_w, picture_w)
                             : w.extra     ? l.face.picture.x + std::min(w.area_w, picture_w)
                                           : std::min(w.area_w, l.face.picture.x + picture_w);
            const int used = l.face.centre ? wide : l.face.words.x + wide;
            if (used <= room)
                continue;
            if (told++ >= 8) {
                ++more;
                continue;
            }
            add_warning(file, w.where,
                        core::tr("check.label_units_wide_buttons_font",
                                 {w.text, std::to_string(wide), l.button_font.name,
                                  std::to_string(l.button_font.index),
                                  (l.face.centre ? core::tr("check.centred_on_picture")
                                                 : core::tr("check.set_units_from_corner",
                                                            {std::to_string(l.face.words.x)})),
                                  std::to_string(w.area_w), std::to_string(picture_w)}));
        }
        if (more > 0)
            add_warning(file, "(words)",
                        core::tr("check.more_labels_wider_than_their", {std::to_string(more)}));
    }

    /// The trading page's words against the places they are drawn in: a row's count and price from
    /// the row's corner to its far edge, and the caption's words across its width.
    void check_trade_words(const std::string& file, const games::screens::trade_page::assets& a) {
        const auto& l = a.layout;
        const auto fonts = content().fonts(l.label_font.name);
        if (!fonts || fonts->empty())
            return;
        const auto& font = (*fonts)[std::min<std::size_t>(
            static_cast<std::size_t>(std::max(l.label_font.index, 0)), fonts->size() - 1)];
        const auto wide_of = [&](const std::string& text) {
            return render::raster::text_width(font, text);
        };
        const std::string font_words =
            core::tr("check.labels_font", {l.label_font.name, std::to_string(l.label_font.index)});
        // A row's words (a format filled with the widest numbers a row holds), from the row's
        // corner: a count of up to two digits, and a price that is a signed byte.
        const auto row_words = [&](const std::string& where, const std::string& format, int a_n,
                                   int b_n, int room) {
            if (format.empty() || room <= 0)
                return;
            const std::string text = games::screens::fill_trade_format(format, a_n, b_n);
            const int wide = wide_of(text);
            if (wide > room)
                add_warning(
                    file, where,
                    core::tr("check.rows_words_widest_numbers_row",
                             {text, std::to_string(wide), font_words, std::to_string(room)}));
        };
        constexpr int widest_count = 99, widest_price = -128;
        const auto room_of = [](const std::vector<games::screens::trade_page_cut>& rows, int dx) {
            int room = rows.empty() ? 0 : 1 << 20;
            for (const auto& row : rows)
                room = std::min(room, row.x1 - row.x0 - dx);
            return room;
        };
        row_words("words.count", a.count_format, widest_count, widest_price,
                  room_of(l.left_slots, l.list_text.x));
        if (l.unwanted)
            row_words("words.unwanted_count", a.unwanted_count_format, widest_count, widest_price,
                      room_of(l.left_slots, l.list_text.x));
        row_words("words.price", a.price_format, widest_price, 0,
                  room_of(l.right_slots, l.list_text.x));
        // The resources page draws a held row (its count and price, or the unwanted words) only in
        // its left list, to the edge of the list's cleared area; its right list holds the price.
        int resource_room = l.resources.left_slots.empty() ? 0 : 1 << 20;
        for (const auto& slot : l.resources.left_slots)
            resource_room =
                std::min(resource_room, l.resources.left_clear.x + l.resources.left_clear.w -
                                            (slot.x + l.resources.text.x));
        row_words("words.resource_count", a.resource_count_format, widest_count, widest_price,
                  resource_room);
        if (l.unwanted)
            row_words("words.unwanted_count", a.unwanted_count_format, widest_count, widest_price,
                      resource_room);
        // The caption's words are centred across its width, and not wrapped or cut.
        std::vector<std::pair<std::string, std::string>> caption;
        for (std::size_t i = 0; i < a.item_names.size(); ++i)
            if (i >= a.item_about.size() || a.item_about[i].empty())
                caption.emplace_back("words.items[" + std::to_string(i) + "]", a.item_names[i]);
        for (std::size_t i = 0; i < a.item_about.size(); ++i)
            caption.emplace_back("words.about[" + std::to_string(i) + "]", a.item_about[i]);
        if (a.refusals) {
            const auto& r = *a.refusals;
            const std::pair<const char*, const std::string*> said[] = {
                {"nothing", &r.nothing},
                {"nothing_asked", &r.nothing_asked},
                {"nothing_offered", &r.nothing_offered},
                {"not_enough", &r.not_enough},
                {"too_much", &r.too_much},
                {"no_use", &r.no_use}};
            for (const auto& [name, text] : said)
                caption.emplace_back(std::string("words.refusals.") + name, *text);
        }
        caption.emplace_back("words.not_bought", a.not_bought);
        std::size_t told = 0, more = 0;
        for (const auto& [where, text] : caption) {
            if (text.empty())
                continue;
            const int wide = wide_of(text);
            if (wide <= l.caption.width)
                continue;
            if (told++ >= 6) {
                ++more;
                continue;
            }
            add_warning(file, where,
                        core::tr("check.units_wide_caption_said_wide",
                                 {text, std::to_string(wide), font_words,
                                  std::to_string(l.caption.width)}));
        }
        if (more > 0)
            add_warning(file, "(words)",
                        core::tr("check.more_words_wider_than_caption", {std::to_string(more)}));
    }

    /// What the trading page's layout cuts and draws, against the sheet it cuts from, the buttons
    /// it draws on and the columns its words go in (a pack that lays the page out itself).
    void check_trade_cuts() {
        if (!whole_ || !numbers_read_)
            return;
        const auto& page = content().trading().page;
        if (!page)
            return;
        const std::string file = games::screens::trade_page_record_file;
        check_trade_sheet(file, page->page.layout);
        check_trade_buttons_fit(file, page->page);
        check_trade_words(file, page->page);
    }

    /// The talk page's button cuts: each inside the buttons' picture, and each the size of the
    /// places it is drawn in.
    void check_talk_cuts() {
        if (!whole_ || !numbers_read_)
            return;
        const auto& layout = content().translator().layout;
        if (!layout)
            return;
        const std::string file = "layouts/talk.json";
        const auto& t = *layout;
        const std::string path = "pictures/" + t.buttons_picture + ".png";
        const auto sheet = facts_of(path);
        check_talk_flash(t, path);
        const auto place_size = [&](int number) -> std::optional<std::array<int, 2>> {
            if (number < 1 || static_cast<std::size_t>(number) > t.places.size())
                return std::nullopt;
            const auto& p = t.places[static_cast<std::size_t>(number - 1)];
            return std::array<int, 2>{p.right - p.left, p.bottom - p.top};
        };
        struct sprite {
            std::string name;
            render::rect cut;
            int first, count;  ///< the places it is drawn in (numbered from 1)
            std::string drawn; ///< where it is drawn, as the game draws it
        };
        const std::string up = core::tr("check.scroll_up_scroll_up_place");
        const std::string down = core::tr("check.scroll_down_scroll_down_place");
        const std::string up_lit = core::tr("check.from_corner_scroll_up_place");
        const std::string down_lit = core::tr("check.from_corner_scroll_down_place");
        const std::string choices = core::tr("check.from_corner_each_choices_places");
        const std::string buttons = core::tr("check.from_corner_each_buttons_places");
        const int at_choice = t.first_choice(), at_button = t.first_button();
        const std::vector<sprite> sprites{
            {"scroll_up", t.scroll_up_cut, 1, 1, up},
            {"scroll_down", t.scroll_down_cut, 2, 1, down},
            {"button", t.button_cut, at_choice, t.choice_count, choices},
            {"scroll_up_lit", t.scroll_up_lit_cut, 1, 1, up_lit},
            {"scroll_down_lit", t.scroll_down_lit_cut, 2, 1, down_lit},
            {"button_lit", t.button_lit_cut, at_choice, t.choice_count, choices},
            {t.right_button_cut ? "right_button" : "button",
             t.right_button_cut.value_or(t.button_cut), at_button, t.button_count, buttons},
            {t.right_button_lit_cut ? "right_button_lit" : "button_lit",
             t.right_button_lit_cut.value_or(t.button_lit_cut), at_button, t.button_count,
             buttons}};
        int reach_x = 0, reach_y = 0;
        for (const auto& s : sprites) {
            reach_x = std::max(reach_x, s.cut.x + s.cut.w);
            reach_y = std::max(reach_y, s.cut.y + s.cut.h);
        }
        for (const auto& s : sprites) {
            const std::string place = "sprites '" + s.name + "'";
            if (sheet && !inside_picture(s.cut, sheet->width, sheet->height) &&
                told_.insert(file + "|outside|" + s.name).second) {
                const bool nothing = misses_picture(s.cut, sheet->width, sheet->height);
                const std::string what =
                    core::tr("check.cut_buttons_picture",
                             {rectangle(s.cut),
                              (nothing ? core::tr("check.wholly_outside")
                                       : core::tr("check.reaches_past_edge")),
                              path, by(sheet->width, sheet->height),
                              (nothing ? core::tr("check.nothing_drawn")
                                       : core::tr("check.game_draws_what_lies_outside_clear")),
                              outside_fix(path, sheet->width, sheet->height, reach_x, reach_y)});
                if (nothing)
                    add(file, place, what);
                else
                    add_warning(file, place, what);
            }
            std::vector<std::pair<int, std::array<int, 2>>> sizes;
            for (int n = s.first; n < s.first + s.count; ++n)
                if (const auto size = place_size(n))
                    sizes.emplace_back(n - 1, *size);
            const auto unlike = unlike_places("places", sizes, s.cut.w, s.cut.h);
            if (!unlike.empty() &&
                told_.insert(file + "|size|" + s.name + "|" + std::to_string(s.first)).second)
                add_warning(file, place,
                            core::tr("check.cut_from_buttons_picture_drawn",
                                     {by(s.cut.w, s.cut.h), s.drawn, unlike}));
        }
    }

    /// The lit pictures of a talk's buttons in full colour each have something near the colour that
    /// flashes, as only that is seen to flash.
    void check_talk_flash(const games::screens::talk_layout& t, const std::string& path) {
        const auto facts = facts_of(path);
        const auto* const colours = reference();
        if (!facts || is_8_bit(facts->kind) || facts->kind == picture_kind::grey || !colours)
            return;
        const auto sheet = decode_picture(path);
        if (!sheet)
            return;
        const std::pair<const char*, render::rect> lit[] = {
            {"button_lit", t.button_lit_cut},
            {"right_button_lit", t.right_button_lit_cut.value_or(t.button_lit_cut)}};
        const auto flashing =
            games::ui::is_own_colour(t.choice_colour)
                ? games::ui::rgb_of_own(t.choice_colour)
                : colours->second.colours.colors[static_cast<std::uint8_t>(t.choice_colour)];
        for (const auto& [name, cut] : lit) {
            if (std::string_view(name) == "right_button_lit" && !t.right_button_lit_cut)
                continue;
            const auto part = games::screens::recoloured_part(*sheet, cut, flashing, flashing);
            bool any = false;
            for (std::size_t i = 3; i < part.pixels.size() && !any; i += 4)
                any = part.pixels[i] != 0;
            if (!any)
                add_warning("layouts/talk.json", "choice_colour",
                            core::tr("check.lit_button_does_not_flash",
                                     {name, path,
                                      (games::ui::is_own_colour(t.choice_colour)
                                           ? std::string("'choice_colour'")
                                           : core::tr("check.entry_of_games_palette",
                                                      {std::to_string(t.choice_colour)})),
                                      std::to_string(flashing.r), std::to_string(flashing.g),
                                      std::to_string(flashing.b)}));
        }
    }

    /// The numbers of `list` when it is a list of `n` whole numbers.
    static std::optional<std::vector<int>> whole_numbers(const json& list, std::size_t n) {
        if (!list.is_array() || list.size() != n)
            return std::nullopt;
        std::vector<int> out;
        for (const auto& v : list) {
            if (!v.is_number_integer() || v.get<long long>() < -1000000 ||
                v.get<long long>() > 1000000)
                return std::nullopt;
            out.push_back(v.get<int>());
        }
        return out;
    }

    /// The scenes of `scenes/2d/`: a speaker's frames against the picture they are cut from, and a
    /// terrain's picture against the size it is drawn at.
    void check_scenes() {
        for (const auto& path : in_folder("scenes/2d", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            const auto in = json::parse(*text, nullptr, false);
            if (!in.is_object() || !in.contains("picture") || !in.at("picture").is_string())
                continue; // (not a scene, or the reader tells of it)
            // (A picture is a plain file name of the scenes' folder; the reader tells of any
            // other.)
            const auto name = in.at("picture").get<std::string>();
            if (name.empty() || name.front() == '.' || !std::ranges::all_of(name, [](char c) {
                    return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                           c == '_';
                }))
                continue;
            const std::string picture = std::string(gp::scenes_2d) + name;
            if (in.contains("kind") && in.at("kind") == "terrain")
                check_terrain_scene(path, in, picture);
            else if (in.contains("frames") && in.at("frames").is_array())
                check_speaker_scene(path, in, picture);
        }
    }

    /// The sprite `sprites/<name>.ase` (an Aseprite file) read as the game reads it.
    core::result<std::shared_ptr<const games::animation::sprite_sheet>>
    read_drawn_sprite(const std::string& name) {
        sprite_files_.emplace(std::string(), std::nullopt);
        const std::string path = std::string(games::supply::sprites_folder) + name + ".ase";
        const auto bytes = files_.read(path);
        if (!bytes)
            return core::fail(core::errc::invalid, core::tr("check.cannot_read_3", {path}));
        auto sprite = games::supply::read_aseprite_sprite(
            *bytes, path, sprite_palette_ ? &*sprite_palette_ : nullptr);
        if (!sprite)
            return std::unexpected(sprite.error());
        return std::make_shared<const games::animation::sprite_sheet>(std::move(*sprite));
    }

    /// The sprite `sprites/<name>.json` read as the game reads it, with the sprites its layers
    /// name where `layers`; or else, as the game does, `sprites/<name>.ase`.
    core::result<std::shared_ptr<const games::animation::sprite_sheet>>
    read_sprite_file(const std::string& name, bool layers) {
        const std::string path = std::string(games::supply::sprites_folder) + name + ".json";
        sprite_files_.try_emplace(path, hash_of(path));
        const auto text = read_text(dir_ / path);
        if (!text) {
            if (has(std::string(games::supply::sprites_folder) + name + ".ase"))
                return read_drawn_sprite(name);
            return core::fail(core::errc::invalid,
                              core::tr("check.there_no_such_file_nor", {path, name}));
        }
        auto sprite = games::supply::read_sprite(
            *text, path,
            [this](const std::string& file) -> core::result<content::image> {
                const auto picture = std::string(games::supply::sprites_folder) + file;
                sprite_files_.try_emplace(picture, hash_of(picture));
                if (auto image = decode_picture(picture))
                    return std::move(*image);
                return core::fail(core::errc::invalid,
                                  core::tr("check.sprites_not_there_not_picture", {file}));
            },
            layers ? games::supply::sprite_loader([this](const std::string& layer) {
                return read_sprite_file(layer, false);
            })
                   : games::supply::sprite_loader());
        if (!sprite)
            return std::unexpected(sprite.error());
        return std::make_shared<const games::animation::sprite_sheet>(std::move(*sprite));
    }

    /// The same with its layers, but with no pictures in its frames, and what the checks ask of
    /// those: each sprite is read once, however many rooms and actors have it. One of a check
    /// before in this program is taken again where every file it was read from is as it was (the
    /// studio checks a pack after each change, and most of the time went into its sprites).
    const known_sprite& known(const std::string& name) {
        if (const auto found = sprites_.find(name); found != sprites_.end())
            return found->second;
        static std::mutex guard;
        static std::map<std::string, remembered_sprite> remembered; // (the last of each name)
        {
            const std::lock_guard hold(guard);
            if (const auto last = remembered.find(name);
                last != remembered.end() && std::ranges::all_of(last->second.files, [&](auto& f) {
                    return hash_of(f.first) == f.second;
                })) {
                for (const auto& [path, facts] : last->second.pictures)
                    facts_.emplace(path, facts);
                return sprites_.emplace(name, last->second.sprite).first->second;
            }
        }
        sprite_files_.clear();
        const auto read = read_sprite_file(name, true);
        const auto& made = sprites_.emplace(name, without_pictures(read)).first->second;
        // (An Aseprite file is read with the game's palette too, and is not remembered.)
        if (read && !sprite_files_.contains(std::string())) {
            remembered_sprite kept{made, {}, {}};
            for (const auto& [path, hash] : sprite_files_) {
                if (!hash)
                    return made;
                kept.files.emplace_back(path, *hash);
                if (const auto facts = facts_.find(path); facts != facts_.end())
                    kept.pictures.insert(*facts);
            }
            const std::lock_guard hold(guard);
            remembered.insert_or_assign(name, std::move(kept));
        }
        return made;
    }

    /// What tells the file at `path` from another, by all it holds; none where it cannot be read.
    std::optional<std::pair<std::size_t, std::size_t>> hash_of(const std::string& path) const {
        const auto bytes = files_.read(path);
        if (!bytes)
            return std::nullopt;
        const std::string_view all(reinterpret_cast<const char*>(bytes->data()), bytes->size());
        return std::pair(all.size(), std::hash<std::string_view>{}(all));
    }

    static known_sprite without_pictures(
        const core::result<std::shared_ptr<const games::animation::sprite_sheet>>& read) {
        known_sprite out{read, {}};
        const auto bare = [&out](const games::animation::sprite_sheet& sheet) {
            auto kept = std::make_shared<games::animation::sprite_sheet>();
            std::set<std::uint32_t> shades;
            content::image mask;
            for (const auto& f : sheet.frames) {
                games::animation::sprite_frame place{f.x,        f.y,        f.w,     f.h,
                                                     f.origin_x, f.origin_y, f.ticks, {},
                                                     f.part_x,   f.part_y,   {}};
                place.picture.format = f.picture.format;
                kept->frames.push_back(std::move(place));
                if (f.dye_mask.pixels.empty()) // (no mask, or a frame wholly clear)
                    continue;
                mask.format = f.dye_mask.format;
                const auto wide = static_cast<std::size_t>(mask.bytes_per_pixel());
                std::uint32_t last = 0;
                for (std::size_t i = 0; i * 4 < f.picture.pixels.size(); ++i) {
                    if (f.picture.pixels[i * 4 + 3] == 0)
                        continue;
                    std::uint32_t shade = 0;
                    std::memcpy(&shade, f.dye_mask.pixels.data() + i * wide, wide);
                    if (shades.empty() || shade != last)
                        shades.insert(shade);
                    last = shade;
                }
            }
            for (const auto shade : shades) {
                const auto* const bytes = reinterpret_cast<const std::uint8_t*>(&shade);
                mask.pixels.insert(mask.pixels.end(), bytes, bytes + mask.bytes_per_pixel());
            }
            mask.width = static_cast<int>(shades.size());
            mask.height = 1;
            out.masks.push_back(std::move(mask));
            kept->tags = sheet.tags;
            kept->points = sheet.points;
            kept->layers = sheet.layers;
            kept->hit = sheet.hit;
            kept->palette = sheet.palette;
            kept->masked = sheet.masked;
            kept->pal_first = sheet.pal_first, kept->pal_last = sheet.pal_last;
            return kept;
        };
        if (read) {
            auto sheet = bare(**read);
            for (auto& layer : sheet->layers) {
                if (layer.sheet)
                    layer.sheet = bare(*layer.sheet);
                else
                    out.masks.emplace_back();
            }
            out.sheet = std::move(sheet);
        }
        return out;
    }

    /// The sprites of `sprites/`: each read as the game reads it (what is wrong is told in the
    /// reader's words, which name the file and the place), and a sprite that no speaker (a 2D scene
    /// of kind "sprite"), terrain or layer names is a warning: the game never shows it. An Aseprite
    /// file
    /// (`sprites/<name>.ase`) is read too; where a JSON of the same name is there, the game reads
    /// the JSON, and one that is not what the .ase imports to is a warning. A pack with sprites or
    /// a sprite speaker that does not say it needs the pack format that brought them is a fault.
    void check_sprites() {
        // (The game's palette as the game finds it: in its files as the launcher mounts them,
        // bundled mods over the pack, where they can be had. Looked for only where there is an
        // Aseprite file to hold to it.)
        if (!in_folder("sprites", ".ase").empty()) {
            const auto* const game = manifest_ ? loaded_game() : nullptr;
            // (A colours file that cannot be read has been told of.)
            if (auto pal = games::supply::game_palette_in(game ? game_files() : files_))
                sprite_palette_ = std::move(*pal);
        }
        std::set<std::string> named;
        std::string first_sprite; // (the first file that needs the format of sprites)
        std::string first_moving; // (the first terrain with sprites, which need a later one)
        for (const auto& path : in_folder("scenes/2d", ".json")) {
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            const auto in = json::parse(*text, nullptr, false);
            // (A terrain's sprites play over it.)
            if (in.is_object() && in.contains("sprites") && in.at("sprites").is_array())
                for (const auto& given : in.at("sprites"))
                    if (given.is_object() && given.contains("sprite") &&
                        given.at("sprite").is_string()) {
                        named.insert(given.at("sprite").get<std::string>());
                        if (first_moving.empty())
                            first_moving = path;
                    }
            if (!games::supply::is_sprite_scene(*text))
                continue;
            if (first_sprite.empty())
                first_sprite = path;
            if (in.contains("sprite") && in.at("sprite").is_string())
                named.insert(in.at("sprite").get<std::string>());
        }
        // (A room's objects name sprites too: those of its set files, the pack's and its bundled
        // mods'.)
        std::vector<std::string> room_folders{"rooms"};
        for (const auto& [id, mod_dir] : mod_dirs_)
            room_folders.push_back(mod_dir + "/rooms");
        std::vector<std::string> room_files;
        for (const auto& folder : room_folders)
            for (auto& path : in_folder(folder, ".json"))
                room_files.push_back(std::move(path));
        for (const auto& path : room_files) {
            const auto text = read_text(dir_ / path);
            if (!text || text->size() > games::room::ceilings::file_bytes)
                continue;
            const auto in = json::parse(*text, nullptr, false);
            if (in.is_object() && in.contains("objects") && in.at("objects").is_array())
                for (const auto& object : in.at("objects"))
                    if (object.is_object() && object.contains("sprite") &&
                        object.at("sprite").is_string() &&
                        !games::room::names_model(object.at("sprite").get<std::string>()))
                        named.insert(object.at("sprite").get<std::string>());
            // (And its actors' costumes.)
            if (in.is_object() && in.contains("actors") && in.at("actors").is_array())
                for (const auto& actor : in.at("actors"))
                    if (actor.is_object() && actor.contains("costume") &&
                        actor.at("costume").is_string() &&
                        !games::room::names_model(actor.at("costume").get<std::string>()))
                        named.insert(actor.at("costume").get<std::string>());
        }
        // (And the pilot page's suits, which a room's pilot wears too.)
        if (const auto text = read_text(dir_ / "pilot.json")) {
            const auto in = json::parse(*text, nullptr, false);
            if (in.is_object() && in.contains("background") && in.at("background").is_string())
                check_full_colour_alone("pilot.json", "background",
                                        in.at("background").get<std::string>(), &pilot_space);
            if (in.is_object() && in.contains("suits") && in.at("suits").is_array())
                for (const auto& suit : in.at("suits"))
                    if (suit.is_object() && suit.contains("costume") &&
                        suit.at("costume").is_string())
                        named.insert(suit.at("costume").get<std::string>());
        }
        std::vector<std::string> read;
        std::string first_full; // (the first sprite in full colour, which needs a later format)
        const auto full_colour = [&](const std::string& path,
                                     const games::animation::sprite_sheet& sprite) {
            if (first_full.empty() &&
                sprite.frames.front().picture.format == content::pixel_format::rgba8)
                first_full = path;
        };
        for (const auto& path : in_folder("sprites", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto name = stem_of(path);
            if (first_sprite.empty())
                first_sprite = path;
            // (What its layers name is named, whether or not the sprite can be read.)
            if (const auto text = read_text(dir_ / path)) {
                const auto in = json::parse(*text, nullptr, false);
                if (in.is_object() && in.contains("layers") && in.at("layers").is_object())
                    for (const auto& [layer, given] : in.at("layers").items())
                        if (given.is_object() && given.contains("sprite") &&
                            given.at("sprite").is_string())
                            named.insert(given.at("sprite").get<std::string>());
            }
            const auto& sprite = known(name).sheet;
            if (!sprite) {
                add_error(path, sprite.error());
                continue;
            }
            read.push_back(path);
            full_colour(path, **sprite);
            // (An .ase beside it is what the JSON was imported from, or should be.)
            const std::string drawn = std::string(games::supply::sprites_folder) + name + ".ase";
            if (!has(drawn) || lfs_.contains(vfs::normalise_path(drawn)))
                continue;
            // (Compared with its pictures, which `known` has let go of.)
            const auto whole = read_sprite_file(name, true);
            if (const auto ase = read_drawn_sprite(name); ase && whole) {
                if (const auto differs = games::supply::sprite_difference(**whole, **ase);
                    !differs.empty())
                    add_warning(path, "(file)",
                                core::tr("check.not_what_imports_game_reads", {drawn, differs}));
            }
        }
        for (const auto& path : in_folder("sprites", ".ase")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto name = stem_of(path);
            if (first_sprite.empty())
                first_sprite = path;
            const bool beside_json =
                has(std::string(games::supply::sprites_folder) + name + ".json");
            const auto sprite = read_drawn_sprite(name);
            if (!sprite) {
                // (Beside a JSON of its name the game reads only the JSON: the .ase is the source
                // it was imported from, and one that cannot be read is told, not a fault.)
                if (beside_json) {
                    const std::string prefix = path + ": ";
                    auto what = sprite.error().message;
                    if (what.starts_with(prefix))
                        what = what.substr(prefix.size());
                    add_warning(path, "(file)",
                                core::tr("check.cannot_imported_again_game_reads", {what, name}));
                } else {
                    add_error(path, sprite.error());
                }
                continue;
            }
            // (Beside a JSON of its name the .ase is the JSON's source, which is checked above.)
            if (!beside_json) {
                read.push_back(path);
                full_colour(path, **sprite);
            }
        }
        for (const auto& path : read)
            if (!named.contains(stem_of(path)))
                add_warning(path, "(file)", core::tr("check.no_speaker_scene_scenes_2d"));
        // (A starspeed from before sprites reads such a pack all the same, and shows its talks
        // without their speakers, saying nothing: the format makes it refuse the pack, saying a
        // newer starspeed is needed.)
        if (manifest_ && !first_sprite.empty() && manifest_->format < gp::sprites_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.game_has_sprites_which_pack",
                         {first_sprite, std::to_string(gp::sprites_format)}));
        if (manifest_ && !first_moving.empty() && manifest_->format < gp::full_colour_views_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.terrain_sprites_need_format",
                         {first_moving, std::to_string(gp::full_colour_views_format)}));
        if (manifest_ && !first_full.empty() && manifest_->format < gp::full_colour_sprites_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.sprite_full_colour_which_pack",
                         {first_full, std::to_string(gp::full_colour_sprites_format)}));
        check_pilot_cloths();
    }

    /// The cloths of the pilot page's suits: one whose colour a costume's dye mask shows nowhere is
    /// a warning, as its schemes then change nothing.
    void check_pilot_cloths() {
        const std::string file(gp::pilot_file);
        const auto text = read_text(dir_ / file);
        const auto names = games::supply::colour_names_in(files_);
        if (!text || !names)
            return;
        // (Only a suit with such cloths is worth reading the whole of a costume for.)
        const auto in = json::parse(*text, nullptr, false);
        const auto has_cloths = [](const json& suit) {
            return suit.is_object() && suit.contains("ramps") && suit.at("ramps").is_object() &&
                   std::ranges::any_of(suit.at("ramps"),
                                       [](const json& ramp) { return ramp.is_object(); });
        };
        if (!in.is_object() || !in.contains("suits") || !in.at("suits").is_array() ||
            std::ranges::none_of(in.at("suits"), has_cloths))
            return;
        // (What is wrong with the file is told of where the pack's content is read.)
        const auto page = gp::read_pilot_page(
            *text, file, files_, [this](const std::string& name) { return known(name).sheet; },
            &*names);
        if (!page)
            return;
        for (const auto& suit : page->suits) {
            const auto cloths = games::screens::pilot_dye(suit, 0).cloths;
            std::set<int> seen;
            const auto& masks = known(suit.costume).masks;
            const auto look = [&](const games::animation::sprite_sheet& sheet, std::size_t at) {
                if (!sheet.masked || cloths.empty() || at >= masks.size())
                    return;
                const auto& colours = games::screens::mask_colours(sheet);
                for (int i = 0; i < masks[at].width; ++i)
                    seen.insert(games::screens::cloth_at(masks[at], static_cast<std::size_t>(i),
                                                         cloths, colours));
            };
            look(*suit.sheet, 0);
            // (What the costume wears over it is dyed with it.)
            for (std::size_t n = 0; n < suit.sheet->layers.size(); ++n)
                if (const auto& layer = suit.sheet->layers[n].sheet)
                    look(*layer, n + 1);
            for (std::size_t n = 0; n < cloths.size(); ++n)
                if (!seen.contains(static_cast<int>(n)))
                    add_warning(file, "'" + suit.ramps[n].id + "'",
                                core::tr("check.cloth_not_in_mask",
                                         {suit.id, suit.ramps[n].id, suit.costume}));
        }
    }

    /// A speaker's frames: each inside the picture (an error: the scene cannot be made), the
    /// frames covering most of the picture, and each showing something.
    void check_speaker_scene(const std::string& file, const json& in, const std::string& picture) {
        const auto image = decode_picture(picture);
        if (!image || !image->valid())
            return;
        const std::string scene = stem_of(file);
        std::vector<std::pair<std::size_t, std::array<int, 4>>> frames;
        for (std::size_t i = 0; i < in.at("frames").size(); ++i)
            if (const auto r = whole_numbers(in.at("frames")[i], 4);
                r && (*r)[2] > 0 && (*r)[3] > 0)
                frames.push_back({i, {(*r)[0], (*r)[1], (*r)[2], (*r)[3]}});
        int reach_x = 0, reach_y = 0, frames_x = 0, frames_y = 0;
        for (const auto& [i, f] : frames) {
            frames_x = std::max(frames_x, f[0] + f[2]);
            frames_y = std::max(frames_y, f[1] + f[3]);
        }
        std::vector<int> clear, flat;
        std::set<int> flat_entries;
        for (const auto& [i, f] : frames) {
            if (f[0] < 0 || f[1] < 0 || f[0] + f[2] > image->width || f[1] + f[3] > image->height) {
                // (Told here, with the fix, in place of the reader's words for the same frame
                // when a conversation names the scene; the reader's other faults are still told.)
                frames_told_.insert(file);
                add(file, "frames[" + std::to_string(i) + "]",
                    core::tr(
                        "check.frame_not_inside_picture_scene",
                        {rectangle(f), picture, by(image->width, image->height),
                         outside_fix(picture, image->width, image->height, frames_x, frames_y)}));
                continue;
            }
            reach_x = std::max(reach_x, f[0] + f[2]);
            reach_y = std::max(reach_y, f[1] + f[3]);
            if (image->format != content::pixel_format::indexed8) {
                bool nothing = true;
                for (int y = f[1]; y < f[1] + f[3] && nothing; ++y)
                    for (int x = f[0]; x < f[0] + f[2] && nothing; ++x)
                        nothing = image->pixels[(static_cast<std::size_t>(y) *
                                                     static_cast<std::size_t>(image->width) +
                                                 static_cast<std::size_t>(x)) *
                                                    4 +
                                                3] == 0;
                if (nothing)
                    clear.push_back(static_cast<int>(i));
                continue;
            }
            const auto at = [&](int x, int y) {
                return image
                    ->pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(image->width) +
                             static_cast<std::size_t>(x)];
            };
            const auto first = at(f[0], f[1]);
            bool same = true;
            for (int y = f[1]; y < f[1] + f[3] && same; ++y)
                for (int x = f[0]; x < f[0] + f[2] && same; ++x)
                    same = at(x, y) == first;
            if (same && first == 0)
                clear.push_back(static_cast<int>(i));
            else if (same) {
                flat.push_back(static_cast<int>(i));
                flat_entries.insert(first);
            }
        }
        if (reach_x > 0 && (image->width > 2 * reach_x || image->height > 2 * reach_y))
            add_warning(file, "frames",
                        core::tr("check.frames_cover_only_picture_they",
                                 {percent_of(reach_x, reach_y, image->width, image->height),
                                  picture, by(reach_x, reach_y), by(image->width, image->height),
                                  scale_words(picture, reach_x, reach_y)}));
        const auto list = [](const std::vector<int>& at) {
            std::string out;
            for (std::size_t i = 0; i < at.size(); ++i)
                out += (i == 0 ? "" : i + 1 == at.size() ? " and " : ", ") + std::to_string(at[i]);
            return out;
        };
        if (!clear.empty())
            add_warning(file, indexed("frames", clear),
                        core::tr("check.all_clear_entry_0_sheet",
                                 {std::string(clear.size() > 1 ? core::tr("check.frames")
                                                               : core::tr("check.frame")),
                                  list(clear), scene,
                                  (clear.size() > 1 ? core::tr("check.show_nothing_they")
                                                    : core::tr("check.shows_nothing"))}));
        if (!flat.empty()) {
            std::string entries;
            for (const int e : flat_entries)
                entries += (entries.empty() ? "" : ", ") + std::to_string(e);
            add_warning(
                file, indexed("frames", flat),
                core::tr("check.all_one_colour_entry_nothing",
                         {std::string(flat.size() > 1 ? core::tr("check.frames")
                                                      : core::tr("check.frame")),
                          list(flat), scene,
                          (flat.size() > 1 ? core::tr("check.are") : core::tr("check.is")), entries,
                          (flat.size() > 1 ? core::tr("check.them") : core::tr("check.it"))}));
        }
    }

    /// A terrain's picture is drawn whole at its own size from the talk layout's `scene` corner,
    /// and what lies past the page's space is cut off; the scene's `size` note says the size the
    /// author meant. A picture that is not the size noted, or is larger than the space it is
    /// drawn in, is a warning (the game runs, showing the top left corner of it).
    void check_terrain_scene(const std::string& file, const json& in, const std::string& picture) {
        const auto f = facts_of(picture);
        if (!f)
            return;
        if (!is_8_bit(f->kind) && f->kind != picture_kind::grey)
            check_full_colour_terrain(file, in, picture);
        const auto note = in.contains("size") ? whole_numbers(in.at("size"), 2) : std::nullopt;
        std::string says;
        int want_w = 0, want_h = 0;
        if (note && ((*note)[0] != f->width || (*note)[1] != f->height)) {
            says = core::tr("check.scenes_size_note_says", {by((*note)[0], (*note)[1])});
            want_w = (*note)[0], want_h = (*note)[1];
        }
        const auto* const talk = whole_ && numbers_read_ && content().translator().layout
                                     ? &*content().translator().layout
                                     : nullptr;
        if (talk) {
            const int room_w = talk->space.width - talk->scene.x;
            const int room_h = talk->space.height - talk->scene.y;
            if (f->width > room_w || f->height > room_h) {
                says += core::tr("check.talk_pages_space_scene_starts",
                                 {(says.empty() ? "" : core::tr("check.and")),
                                  by(talk->space.width, talk->space.height),
                                  std::to_string(talk->scene.x), std::to_string(talk->scene.y),
                                  by(std::min(f->width, room_w), std::min(f->height, room_h))});
                if (want_w == 0)
                    want_w = room_w, want_h = room_h;
            }
        }
        if (says.empty())
            return;
        const bool larger = f->width > want_w || f->height > want_h;
        const bool smaller = f->width < want_w || f->height < want_h;
        add_warning(
            file, "picture",
            core::tr("check.but_game_draws_terrain_own",
                     {picture, by(f->width, f->height), says,
                      (larger ? core::tr("check.cutting_off_what_lies_outside") : ""),
                      (larger && smaller ? core::tr("check.and") : ""),
                      (smaller ? core::tr("check.leaving_rest_scene_clear", {(larger ? "" : ", ")})
                               : ""),
                      scale_words(picture, want_w, want_h)}));
    }

    /// A terrain in full colour: the pack says the format that brought it, has a palette for the
    /// talk's words and buttons, and does not count on colours that turn.
    void check_full_colour_terrain(const std::string& file, const json& in,
                                   const std::string& picture) {
        if (manifest_ && manifest_->format < gp::full_colour_views_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.full_colour_terrain_needs_format",
                         {file, picture, std::to_string(gp::full_colour_views_format)}));
        if (!reference())
            add_warning(file, "picture",
                        core::tr("check.full_colour_terrain_no_palette", {picture}));
        if (in.contains("turns") && !in.at("turns").empty())
            add_warning(file, "turns", core::tr("check.full_colour_terrain_turns", {picture}));
    }

    /// The game as the launcher loads it: the pack's files with its bundled mods over them, its own
    /// script and its mods loaded, as `check_game_files` loads them for a pack on the pack module
    /// (null where that fails; what fails is told here only where no other check tells it).
    games::host::game_host* loaded_game() {
        if (game_tried_)
            return game_.get();
        game_tried_ = true;
        const auto tell = [this](const core::error& error) {
            if (!modules_told_)
                add_error("(pack)", error);
        };
        game_files_ = std::make_unique<vfs::vfs>();
        if (auto source = vfs::directory_source::open(dir_))
            game_files_->mount("pack", std::move(*source));
        auto dirs = gp::bundled_mod_dirs(dir_, *manifest_);
        auto script = gp::own_script_mod(dir_, *manifest_);
        if (!dirs || !script)
            return nullptr; // (told by check_mods)
        const bool has_script = script->has_value();
        if (!dirs->empty() || has_script) {
            ext::builtin_names builtins;
            for (const auto& module : games::builtin_modules())
                builtins.known.emplace_back(module.id);
            builtins.running = {std::string(games::common_module_id), gp::module_of(*manifest_)};
            auto found = ext::find_player_mods(dir_ / "no-player-mods", std::nullopt,
                                               games::old_names::files, builtins, *dirs);
            if (!found) {
                tell(found.error());
                return nullptr;
            }
            game_mods_ = std::move(*found);
            if (has_script)
                if (const auto added = gp::add_own_script(game_mods_, std::move(*script)); !added) {
                    tell(added.error());
                    return nullptr;
                }
            if (const auto mounted = ext::mount_player_mods(*game_files_, game_mods_); !mounted) {
                tell(mounted.error());
                return nullptr;
            }
        }
        auto host = games::host::game_host::open_pack(*game_files_, gp::module_of(*manifest_));
        auto& data = host->data_to_set();
        std::vector<std::string> warnings;
        // (The same steps, in the same order, as the launcher takes before its modules load;
        // what fails is told by the reading of the files, or by starting the game.)
        if (!gp::apply_pack_options(data, *manifest_) ||
            !gp::read_pack_cues(*game_files_, data, warnings) ||
            !gp::read_pack_numbers(*game_files_, data) ||
            !gp::read_pack_species_fields(*game_files_, data) ||
            !gp::read_pack_systems(*game_files_, data) ||
            !gp::read_pack_game_data(*game_files_, data))
            return nullptr;
        if (const auto loaded = host->load_modules(games::builtin_modules(), game_mods_); !loaded) {
            if (!modules_told_)
                add_module_error(loaded.error());
            return nullptr;
        }
        // (The pack's own default keys, as the launcher gives them.)
        module_keys_ = host->actions()->defaults();
        key_faults_ = gp::apply_pack_bindings(host->actions_to_set(), *manifest_);
        gp::leave_out_weapon_actions(host->actions_to_set(), host->data().fight_shape.without);
        // (The content as the game reads it whole, else a file at a time.)
        if (auto whole =
                gp::read_pack_content(*game_files_, host->data().items, host->data().ship_layout))
            merged_ = std::move(*whole);
        else
            merged_ = gp::open_pack_content(*game_files_, host->data().items);
        game_ = std::move(host);
        return game_.get();
    }

    /// Where a box lies off the space `space` (empty: it does not, as far as its record says).
    static std::string box_off_space(const games::ui::box_record& box,
                                     const core::layout_space& space) {
        const int w = box.w ? *box.w : box.width ? *box.width : 0;
        const auto off = [](std::optional<int> at, int size, int room) {
            return at && (*at >= room || *at + size > room);
        };
        const int h = box.h ? *box.h : 0;
        if (!off(box.x, w, space.width) && !off(box.y, h, space.height))
            return {};
        return core::tr(
            "check.laid_out_off_scenes_space",
            {std::to_string(box.x.value_or(0)), std::to_string(box.y.value_or(0)),
             (w > 0 || h > 0 ? core::tr("check.and_by", {std::to_string(w), std::to_string(h)})
                             : std::string()),
             std::to_string(space.width), std::to_string(space.height)});
    }

    /// The game's files as the launcher mounts them (the pack's with its bundled mods over them)
    /// where they could be had, else the pack's alone.
    const vfs::vfs& game_files() const { return game_ ? *game_files_ : files_; }
    /// The content read from those files.
    const games::supply::content_source& game_content() const {
        return merged_ ? *merged_ : content();
    }

    /// The meshes of the set `set` of that content, read once for each content: many checks ask for
    /// them, a model or a part at a time.
    const core::result<std::shared_ptr<const games::supply::mesh_set>>&
    meshes_of(const std::string& set) {
        const auto& from = game_content();
        if (meshes_from_ != &from) {
            meshes_.clear();
            meshes_from_ = &from;
        }
        auto found = meshes_.find(set);
        if (found == meshes_.end())
            found = meshes_.emplace(set, from.meshes(set)).first;
        return found->second;
    }

    /// A 3D scene's set file judged against the game as the launcher loads it (the pack with its
    /// bundled mods over it): its models, owners, cockpits, cameras of `layouts/cinematic.json`,
    /// star system and boxes, as the game would take them (what reading it alone cannot say).
    void check_set3d(const std::string& file, const games::scene3d::set_record& set,
                     const games::hooks::game_data* data) {
        namespace s3 = games::scene3d;
        const auto& c = game_content();
        const auto& files = game_files();
        // (The models as the scene finds them: a set of the game's and a mesh of it.)
        s3::model_table models(s3::model_table::source{
            [&c](std::string_view name) -> std::shared_ptr<const formats::model_catalog> {
                return c.has_models(name) ? c.model_set(name) : nullptr;
            },
            [&c](std::string_view name) { return c.mesh_names(name); },
            [&c](std::string_view name) { return c.model_set_fault(name); },
            [&c](std::string_view name, std::string_view mesh) {
                return c.moves_of_model(name, mesh);
            }});
        const auto species_known = [&](const std::string& name) {
            return !data || data->species_of(name) != games::hooks::no_species;
        };
        for (std::size_t i = 0; i < set.bodies.size(); ++i) {
            const auto& b = set.bodies[i];
            const std::string at = "bodies[" + std::to_string(i) + "] ('" + b.id + "')";
            if (!c.has_models(b.set))
                add(file, at, core::tr("check.model_names_set_which_game", {b.set}));
            else if (const auto found = models.find(b.set, b.entry); !found)
                add(file, at, "'model': " + found.error().message);
            else if (!b.animate.clip.empty()) {
                need_animation_format(core::tr("check.body_that_animates", {file, b.id}));
                check_moves(file, at + ".animate", b.set + ":" + b.entry, b.animate.clip,
                            moved_kind::clip);
            }
            if (!b.expression.empty()) {
                need_animation_format(core::tr("check.body_with_expression", {file, b.id}));
                check_moves(file, at + ".expression", b.set + ":" + b.entry, b.expression,
                            moved_kind::expression);
            }
            if (b.held) {
                need_animation_format(core::tr("check.body_that_is_held", {file, b.id}));
                for (const auto& by : set.bodies)
                    if (by.id == b.held->by)
                        check_moves(file, at + ".held", by.set + ":" + by.entry, b.held->part,
                                    moved_kind::part);
            }
            // (The game plays a body of any owner: one that is no species is of no one's side.)
            if (b.owner != "player" && b.owner != "none" && !species_known(b.owner))
                add_warning(file, at, core::tr("check.owner_which_not_player_none", {b.owner}));
        }
        if (!set.palette_species.empty() && !species_known(set.palette_species))
            add(file, "palette_species",
                core::tr("check.names_which_no_species_game", {set.palette_species}));
        const auto cinematic = c.cinematic_layout();
        for (const auto& camera : set.cameras)
            if (!camera.cinematic.empty() && (!cinematic || !cinematic->find(camera.cinematic)))
                add(file, "cameras." + camera.id,
                    core::tr("check.cinematic_names_view_which",
                             {camera.cinematic,
                              (cinematic ? core::tr("check.layouts_cinematic_json_has_not")
                                         : core::tr("check.game_has_not_has_no"))}));
        using layout_kind = s3::cockpit_record::layout_kind;
        const auto layout = c.cockpit_layout();
        const std::size_t launch_kinds = data              ? data->fight_shape.launch_types.size()
                                         : cinematic_game_ ? cinematic_game_->launch_kinds
                                                           : 0;
        for (const auto& cockpit : set.cockpits) {
            const std::string at = "cockpits." + cockpit.id;
            if (cockpit.layout == layout_kind::ship) {
                if (const auto lacks = gp::content_lacks(c, "cockpit"); !lacks.empty())
                    add(file, at, core::tr("check.layout_ship_games_cockpit_game", {lacks}));
            } else if (cockpit.layout == layout_kind::craft) {
                // (The craft's own panel of the cockpit layout, the size of its space, else the
                // missile's: with neither, the game refuses the cockpit.)
                const auto whole = [&](const std::string& name) {
                    if (!layout || name.empty())
                        return false;
                    const auto picture = c.picture(name);
                    return picture && (picture->format == content::pixel_format::rgba8 ||
                                       (picture->width == layout->space.width &&
                                        picture->height == layout->space.height));
                };
                const auto* own =
                    layout && cockpit.craft >= 0 ? layout->craft_of(cockpit.craft) : nullptr;
                const bool own_panel = own && whole(own->panel);
                if (layout && !own_panel && !whole(c.cockpit().bracket_picture))
                    add(file, at,
                        core::tr("check.layout_craft_crafts_panel_game",
                                 {std::to_string(layout->space.width),
                                  std::to_string(layout->space.height),
                                  (cockpit.craft >= 0 ? core::tr("check.nor_panel_own_craft_crafts",
                                                                 {std::to_string(cockpit.craft)})
                                                      : std::string())}));
                else if (cockpit.craft >= 0 &&
                         static_cast<std::size_t>(cockpit.craft) >= launch_kinds && !own_panel)
                    add_warning(file, at,
                                core::tr("check.craft_launch_types_rules_fight",
                                         {std::to_string(cockpit.craft),
                                          (launch_kinds == 0
                                               ? core::tr("check.game_launches_no_craft")
                                               : core::tr("check.games_kinds_craft_numbered_0",
                                                          {std::to_string(launch_kinds - 1)}))}));
            } else if (cockpit.layout == layout_kind::named) {
                const std::string named = "layouts/cockpits/" + cockpit.layout_name + ".json";
                if (!files.exists(named))
                    add(file, at, core::tr("check.layout_names_which_not_there", {named}));
                if (!cockpit.picture.empty() && !c.picture(cockpit.picture))
                    add(file, at + " 'picture'",
                        core::tr("check.there_no_picture_pictures_png", {cockpit.picture}));
                check_full_colour_alone(file, at + " 'picture'", cockpit.picture, nullptr);
                if (const auto bytes = files.read(named))
                    if (const auto own = games::screens::read_cockpit_layout(
                            std::string_view(reinterpret_cast<const char*>(bytes->data()),
                                             bytes->size()),
                            named);
                        own && told_.insert("dials|" + named).second)
                        check_cockpit_pictures(*own, named);
            }
        }
        if (set.system) {
            using at_kind = s3::system_record::at_kind;
            const auto& sys = *set.system;
            const auto lower = [](std::string text) {
                std::ranges::transform(text, text.begin(), [](unsigned char ch) {
                    return static_cast<char>(std::tolower(ch));
                });
                return text;
            };
            std::set<int> numbers = cluster_numbers_;
            if (data)
                for (const auto& cluster : data->clusters)
                    numbers.insert(cluster.number);
            if (sys.at == at_kind::name) {
                bool found = false;
                for (const int n : numbers)
                    if (const auto cluster = c.cluster(n); cluster && *cluster)
                        for (const auto& one : (*cluster)->systems)
                            found = found || lower(one.key()) == lower(sys.name);
                if (!found)
                    add(file, "system", core::tr("check.names_no_cluster_game_has", {sys.name}));
            } else if (sys.at == at_kind::place) {
                const auto cluster = c.cluster(sys.cluster);
                if (!cluster)
                    add(file, "system",
                        core::tr("check.names_cluster_there_no_clusters",
                                 {std::to_string(sys.cluster)}));
                else if (*cluster &&
                         static_cast<std::size_t>(sys.index) >= (*cluster)->systems.size())
                    add(file, "system",
                        core::tr("check.names_system_place_from_0",
                                 {std::to_string(sys.index), std::to_string(sys.cluster),
                                  std::to_string((*cluster)->systems.size())}));
            }
        }
        // The boxes as the scene lays them: the pack's with the set's over them, in the scene's
        // space (its own, or the cockpit's). A box the set gives or changes is the set's; one of
        // the pack's alone is told as the pack's, and only where the scene would use it unasked
        // (`words`, `answers`, `menu`): a box of another name is laid only where a script names
        // it. The game draws a box off the space cut at its edge: the pack's is a warning.
        for (const auto& [name, box] : set.boxes.boxes)
            if (!box.font.empty() && !files.exists("fonts/" + box.font + ".json"))
                add(file, "boxes." + name, core::tr("check.there_no_font_fonts_json", {box.font}));
        std::optional<core::layout_space> space = set.space;
        if (!space && layout)
            space = layout->space;
        if (!space)
            return;
        games::ui::boxes_layout laid = set.boxes;
        if (const auto* pack_boxes = c.boxes())
            laid = games::ui::lay_over(*pack_boxes, set.boxes);
        for (const auto& [name, box] : laid.boxes) {
            const auto off = box_off_space(box, *space);
            if (off.empty())
                continue;
            if (set.boxes.find(name))
                add(file, "boxes." + name, core::tr("check.box_laid_over_packs", {off}));
            else if (name == "words" || name == "answers" || name == "menu")
                add_warning(std::string(games::supply::boxes_layout_path), "'" + name + "'",
                            core::tr("check.box_game_draws_cut_there", {off, file}));
        }
    }

    /// A pack with something that moves in a model says the format that brought it (told once).
    void need_animation_format(const std::string& what) {
        if (!manifest_ || manifest_->format >= gp::animation_format ||
            std::exchange(animation_told_, true))
            return;
        add(std::string(gp::manifest_file), "format",
            core::tr("check.pack_has_which_needs_pack",
                     {what, std::to_string(gp::animation_format)}));
    }

    /// Why the game's model `model` (`<set>:<mesh>`) has none of the kind called
    /// `name`, or nothing where it has. (One whose file cannot be read is told of with the models.)
    std::string not_moved(const std::string& model, const std::string& name, moved_kind kind) {
        const auto colon = model.find(':');
        if (colon == std::string::npos)
            return {};
        const auto& from = game_content();
        if (std::exchange(moves_from_, &from) != &from)
            moves_.clear();
        auto at = moves_.find(model);
        if (at == moves_.end())
            at = moves_
                     .emplace(model,
                              from.moves_of_model(model.substr(0, colon), model.substr(colon + 1)))
                     .first;
        if (!at->second)
            return {};
        const auto& moves = **at->second;
        if (moves.has(kind, name))
            return {};
        return games::supply::not_of_model(moves, model, name, kind);
    }
    void check_moves(const std::string& file, const std::string& place, const std::string& model,
                     const std::string& name, moved_kind kind) {
        if (const auto why = not_moved(model, name, kind); !why.empty())
            add(file, place, why);
    }

    /// The clips, parts, shapes and expressions of models that the scripts name as written, in a
    /// timeline's clip or after `body("<id>"):`, are in the model of the body of that id, in the
    /// sets the script names. (Reading the text finds no name that a script puts together, and no
    /// body but by its id: playing the scenes, `--walk`, finds what this does not.)
    void check_script_moves(const std::map<std::string, std::string>& sets) {
        using token = lua_token;
        const auto one_of = [](std::string_view word, std::initializer_list<const char*> words) {
            return std::ranges::find(words, word) != words.end();
        };
        // (Each set the scripts name is read once, however many bodies of it they move.)
        using set_read =
            decltype(games::scene3d::read_set(std::string(), std::string(), colour_names()));
        std::map<std::string, set_read> read;
        for (const auto& name : names_) {
            if (!name.ends_with(".lua") || lfs_.contains(vfs::normalise_path(name)))
                continue;
            const auto script = read_text(dir_ / name).value_or(std::string());
            const auto tokens = lua_tokens(script);
            if (std::ranges::none_of(tokens, [](const token& one) {
                    return one.text.find("scene3d") != std::string_view::npos ||
                           one.text.find("timeline") != std::string_view::npos;
                }))
                continue;
            // Whether the token at `at` is a text, or the name or sign `word`.
            const auto is_text = [&](std::size_t at) {
                return at < tokens.size() && tokens[at].is == token::kind::text;
            };
            const auto is = [&](std::size_t at, std::string_view word) {
                return at < tokens.size() && !is_text(at) && tokens[at].text == word;
            };
            const auto is_one_of = [&](std::size_t at, std::initializer_list<const char*> words) {
                return at < tokens.size() && !is_text(at) && one_of(tokens[at].text, words);
            };
            std::set<std::string_view> texts;
            for (const auto& one : tokens)
                if (one.is == token::kind::text)
                    texts.insert(one.text);
            const auto judge = [&](std::string_view body, std::string_view what, moved_kind kind) {
                std::string why;
                for (const auto& [set_name, path] : sets) {
                    if (!texts.contains(set_name))
                        continue;
                    auto at = read.find(path);
                    if (at == read.end())
                        at = read.emplace(path, games::scene3d::read_set(
                                                    read_text(dir_ / path).value_or(std::string()),
                                                    path, colour_names()))
                                 .first;
                    if (!at->second)
                        continue;
                    for (const auto& b : at->second->bodies)
                        if (b.id == body) {
                            why = not_moved(b.set + ":" + b.entry, std::string(what), kind);
                            if (why.empty())
                                return; // (one of them has it)
                        }
                }
                if (!why.empty())
                    add(name, "'" + std::string(body) + "'", why);
            };
            bool animates_by_call = false;

            // The tables with none inside them, by their brackets.
            const auto next_brace = [&](std::size_t at) {
                while (at < tokens.size() && !is(at, "{") && !is(at, "}"))
                    ++at;
                return at;
            };
            for (std::size_t at = 0; at < tokens.size(); ++at) {
                if (!is(at, "{"))
                    continue;
                auto end = next_brace(at + 1);
                // Whether the table gives `key` anything, and the first text it gives it.
                const auto has_key = [&](std::string_view key) {
                    for (auto i = at + 1; i < end; ++i)
                        if (is(i, key) && is(i + 1, "="))
                            return true;
                    return false;
                };
                const auto text_of = [&](std::string_view key) -> std::optional<std::string_view> {
                    for (auto i = at + 1; i < end; ++i)
                        if (is(i, key) && is(i + 1, "=") && is_text(i + 2))
                            return tokens[i + 2].text;
                    return std::nullopt;
                };
                // (What a call is given before any table in its own.)
                if (at >= 2 &&
                    ((is(at - 2, ":") && is(at - 1, "follow") && has_key("part")) ||
                     (is(at - 2, ".") && is_one_of(at - 1, {"say", "choice"}) && has_key("body"))))
                    animates_by_call = true;
                // (What holds a body may have its place in a list of numbers, which holds no name.)
                while (is(end, "{")) {
                    auto close = end + 1;
                    while (close < tokens.size() && (tokens[close].is == token::kind::number ||
                                                     is_one_of(close, {".", ",", "-"})))
                        ++close;
                    end = is(close, "}") ? next_brace(close + 1) : tokens.size();
                }
                if (end >= tokens.size())
                    continue;
                const auto kind = text_of("kind");
                if (!kind || !one_of(*kind, {"hold", "express", "animate"}))
                    continue;
                need_animation_format(core::tr("check.script_that_animates", {name}));
                const auto body = text_of(*kind == "hold" ? "by" : "body"),
                           what = text_of(*kind == "hold"      ? "part"
                                          : *kind == "express" ? "expression"
                                                               : "clip");
                if (body && what)
                    judge(*body, *what,
                          *kind == "hold"      ? moved_kind::part
                          : *kind == "express" ? moved_kind::expression
                                               : moved_kind::clip);
            }

            // The calls. (A script may have a method of such a name of its own, which is none of
            // the scene's.)
            const std::initializer_list<const char*> methods{"animate",   "turn_part", "slide_part",
                                                             "express",   "shape",     "wait_clip",
                                                             "wait_part", "wait_mark", "on_mark"};
            bool own_method = false;
            for (std::size_t at = 0; at < tokens.size(); ++at) {
                if (is(at, "function")) {
                    auto last = at + 1;
                    while (is_one_of(last + 1, {".", ":"}))
                        last += 2;
                    own_method = own_method || (last > at + 1 && is_one_of(last, methods));
                }
                own_method = own_method ||
                             (is_one_of(at, methods) && is(at + 1, "=") && is(at + 2, "function"));
                if (is(at, "letters_per_second") && is(at + 1, "="))
                    animates_by_call = true;
                if (is(at, ".") && is(at + 2, "(") &&
                    is_one_of(at + 1, {"wait_clip", "wait_part", "wait_mark", "on_mark"}))
                    animates_by_call = true;
                if (!is(at, ":") || !is(at + 2, "("))
                    continue;
                if (is_one_of(at + 1, {"animate", "turn_part", "slide_part"}) ||
                    (is(at + 1, "express") && (is_text(at + 3) || is(at + 3, "false"))) ||
                    (is(at + 1, "shape") && is_text(at + 3)))
                    animates_by_call = true;
                // `body("<id>"):<method>("<name>"`
                if (at >= 4 && is(at - 4, "body") && is(at - 3, "(") && is_text(at - 2) &&
                    is(at - 1, ")") && is_text(at + 3) &&
                    is_one_of(at + 1, {"animate", "turn_part", "slide_part", "express", "shape"}))
                    judge(tokens[at - 2].text, tokens[at + 3].text,
                          is(at + 1, "animate")   ? moved_kind::clip
                          : is(at + 1, "express") ? moved_kind::expression
                          : is(at + 1, "shape")   ? moved_kind::shape
                                                  : moved_kind::part);
            }
            if (animates_by_call && !own_method)
                need_animation_format(core::tr("check.script_that_animates", {name}));
        }
    }

    /// A script whose room runs an action of its conversations (`r.action("mod.my-pack.ring")`; to
    /// register one, `starspeed.action` is given its function too) says the format that brought it:
    /// a starspeed from before ends the room with an error at the call. (A script may have an
    /// `action` of its own, which is not the room's.)
    void check_script_room_actions() {
        using token = lua_token;
        for (const auto& name : names_) {
            if (!name.ends_with(".lua") || lfs_.contains(vfs::normalise_path(name)))
                continue;
            const auto script = read_text(dir_ / name).value_or(std::string());
            const auto tokens = lua_tokens(script);
            const auto is = [&](std::size_t at, std::string_view word) {
                return at < tokens.size() && tokens[at].is != token::kind::text &&
                       tokens[at].text == word;
            };
            bool runs = false, own = false, rooms = false;
            for (std::size_t at = 0; at < tokens.size(); ++at) {
                rooms = rooms || is(at, "room") || is(at, "room_add");
                if (!is(at, "action"))
                    continue;
                own = own || (is(at + 1, "=") && is(at + 2, "function")) ||
                      (at >= 3 && is(at - 1, ".") && is(at - 3, "function"));
                runs = runs || (at >= 2 && is(at - 1, ".") && is(at + 1, "(") && is(at + 3, ")"));
            }
            if (runs && rooms && !own)
                need_animation_format(core::tr("check.script_with_room_action", {name}));
        }
    }

    /// The strings of `root` that ask for a 3D scene in a conversation (`scene3d:<name>` or
    /// `scene3d_after:<name>`), with where each is. (Gone through with a list of its own, not by
    /// calls inside calls, and each place kept as its step from its parent: objects and lists
    /// however deep inside each other take no more than the file's own size.)
    static void talk_scenes(const json& root, std::vector<std::pair<std::string, std::string>>& out,
                            std::initializer_list<std::string_view> heads = {"scene3d:",
                                                                             "scene3d_after:"}) {
        struct step {
            const json* node;
            std::size_t parent; ///< (the root's own place: itself)
            std::string name;   ///< ".key" or "[i]" (the root: empty)
        };
        std::vector<step> seen{{&root, 0, {}}};
        std::vector<std::size_t> to_do{0};
        const auto where = [&seen](std::size_t at) {
            std::vector<const std::string*> parts;
            for (; at != 0; at = seen[at].parent)
                parts.push_back(&seen[at].name);
            std::string text;
            for (auto part = parts.rbegin(); part != parts.rend(); ++part)
                text += **part;
            return text.starts_with('.') ? text.substr(1) : text;
        };
        while (!to_do.empty()) {
            const std::size_t at = to_do.back();
            to_do.pop_back();
            const json& node = *seen[at].node;
            if (node.is_string()) {
                const auto& text = node.get_ref<const std::string&>();
                for (const std::string_view head : heads)
                    if (text.starts_with(head))
                        out.emplace_back(where(at), text.substr(head.size()));
                continue;
            }
            // (Each child, pushed last first, so that they are gone through in order.)
            const std::size_t first = seen.size();
            if (node.is_object())
                for (const auto& [key, value] : node.items())
                    seen.push_back({&value, at, "." + key});
            else if (node.is_array())
                for (std::size_t i = 0; i < node.size(); ++i)
                    seen.push_back({&node[i], at, "[" + std::to_string(i) + "]"});
            for (std::size_t i = seen.size(); i > first; --i)
                if (seen[i - 1].node->is_structured() || seen[i - 1].node->is_string())
                    to_do.push_back(i - 1);
        }
    }

    /// The 3D scenes: every set file of `scenes/3d/` (the pack's and its bundled mods') read as the
    /// game reads it and judged against the pack; then, with the game's scripts loaded as the
    /// launcher loads them, every scene they register has its set file, every set file is one a
    /// scene is played with, and every menu line, sequence step and conversation action that
    /// names a 3D scene names one a script registers.
    void check_scenes3d() {
        namespace s3 = games::scene3d;
        // The set files, by the name a scene's `set` gives.
        std::map<std::string, std::string> sets; // name -> the file, as a path in the pack
        std::vector<std::string> folders{"scenes/3d"};
        for (const auto& [id, mod_dir] : mod_dirs_)
            folders.push_back(mod_dir + "/scenes/3d");
        std::vector<std::string> set_files;
        for (const auto& folder : folders)
            for (const auto& path : in_folder(folder, ".json"))
                if (!lfs_.contains(vfs::normalise_path(path)))
                    set_files.push_back(path);
        // What names a scene: menu lines, sequence steps and conversations' actions.
        const auto named = scene3d_names();
        // (A pack with nothing of 3D scenes, and no script that registers one, is not loaded for
        // them.)
        const bool registers = std::ranges::any_of(names_, [this](const std::string& n) {
            if (!n.ends_with(".lua") || lfs_.contains(vfs::normalise_path(n)))
                return false;
            const auto text = read_text(dir_ / n);
            return text && text->find("scene3d") != std::string::npos;
        });
        if (set_files.empty() && named.empty() && !registers)
            return;
        bool wide_told = false;
        auto* const game = loaded_game();
        const games::hooks::game_data* const data = game ? &game->data() : nullptr;
        for (const auto& path : set_files) {
            sets.emplace(stem_of(path), path);
            const auto text = read_text(dir_ / path);
            if (!text) {
                add(path, "(file)", core::tr("check.cannot_read"));
                continue;
            }
            auto set = s3::read_set(*text, path, colour_names());
            if (!set) {
                add_error(path, set.error());
                continue;
            }
            for (const auto& [name, box] : set->boxes.boxes)
                check_box_colours(path, "boxes." + name, box, {});
            // (The game's numbers as its mods leave them, where it could be loaded.)
            const bool wide =
                data ? data->fight_world.world == games::combat::fight_world::kind::wide
                     : !cinematic_game_ || cinematic_game_->wide_world;
            if (!wide && !wide_told) {
                wide_told = true;
                add(path, "(file)", core::tr("check.3d_scenes_played_wide_world"));
            }
            if (set->light && !files_.exists(games::supply::lighting_path))
                add(path, "light",
                    core::tr("check.scenes_strengths_do_nothing_because",
                             {std::string(games::supply::lighting_path)}));
            check_set3d(path, *set, data);
        }
        check_script_moves(sets);
        // (Without the game's scripts loaded, what they register is not known.)
        const games::hooks::scene3d_scripts* scripts = nullptr;
        if (game && game->services().has<games::hooks::scene3d_scripts>())
            scripts = &*ext::service_ref<games::hooks::scene3d_scripts>(game->services());
        if (!scripts) {
            if (game)
                for (const auto& [file, place, name] : named)
                    add(file, place, core::tr("check.names_3d_scene_program_runs", {name}));
            return;
        }
        check_scene3d_names(*scripts, sets, named);
    }

    /// The sequences of the pack's `benchmarks/` that read, by their files; what does not read is
    /// told by `check_benchmarks`.
    std::vector<std::pair<std::string, games::benchmark::sequence>> benchmark_sequences() const {
        std::vector<std::pair<std::string, games::benchmark::sequence>> out;
        for (const auto& path : in_folder("benchmarks", ".json"))
            if (!lfs_.contains(vfs::normalise_path(path)))
                if (const auto text = read_text(dir_ / path))
                    if (auto read = games::benchmark::parse_sequence(*text, stem_of(path)))
                        out.emplace_back(path, std::move(*read));
        return out;
    }

    /// The benchmark's sequences: each reads, its recording reaches the end of what is measured
    /// and its fight is against a species the game has. The scenes, rooms and entries they name
    /// are judged with the others that are named (`check_scenes3d`, `check_rooms`). No sequence
    /// is played.
    void check_benchmarks() {
        namespace bm = games::benchmark;
        for (const auto& path : in_folder("benchmarks", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text) {
                add(path, "(file)", core::tr("check.cannot_read"));
                continue;
            }
            if (auto read = bm::parse_sequence(*text, stem_of(path)); !read)
                add_error(path, read.error());
        }
        // (The benchmark asks each picture at a size, which only a truecolour pack is drawn at.)
        if (manifest_ && !benchmark_sequences().empty() &&
            !(manifest_->display && manifest_->display->truecolour))
            add(std::string(gp::manifest_file), "display.truecolour",
                core::tr("check.benchmark_sets_size_picture_which"));
        std::map<std::string, std::string> titles; // title -> the first file with it
        for (const auto& [path, s] : benchmark_sequences()) {
            const auto [first, fresh] = titles.emplace(s.title, path);
            if (!fresh)
                add_warning(
                    path, "title",
                    core::tr("check.title_too_summary_shows_both", {s.title, first->second}));
            if (s.draw && s.scored && s.frames < bm::fewest_scored_frames)
                add_warning(path, "frames",
                            core::tr("check.under_frames_sequence_measured_but",
                                     {std::to_string(bm::fewest_scored_frames)}));
            if (s.expect.empty())
                add_warning(path, "(file)", core::tr("check.has_no_expect_run_cannot"));
            const std::uint64_t end =
                s.skip_ticks + bm::measured_ticks(s.frames, bm::run_options{}.tick_rate);
            for (std::size_t i = 0; i < s.expect.size(); ++i)
                if (s.expect[i].tick >= end)
                    add(path, "expect[" + std::to_string(i) + "].tick",
                        core::tr("check.names_tick_run_ends_before",
                                 {std::to_string(s.expect[i].tick), std::to_string(end - 1)}));
            if (s.kind != bm::sequence_kind::replay && !s.answers && script_may_ask(s))
                add_warning(path, "answers", core::tr("check.not_given_script_can_ask", {s.scene}));
            if (s.kind == bm::sequence_kind::replay)
                check_benchmark_replay(path, s);
        }
    }

    /// Whether a script that registers the scene or room `s` names, by that name as written, holds
    /// a call that waits for the player. (Without playing it: the call may be another scene's of
    /// the same file, and a name a script puts together is not found.)
    bool script_may_ask(const games::benchmark::sequence& s) const {
        const bool room = s.kind == games::benchmark::sequence_kind::room;
        const std::string by_name = std::string(room ? "room(\"" : "scene3d(\"") + s.scene + "\"";
        for (const auto& name : names_) {
            if (!name.ends_with(".lua") || lfs_.contains(vfs::normalise_path(name)))
                continue;
            const auto text = read_text(dir_ / name);
            if (text && text->find(by_name) != std::string::npos &&
                std::ranges::any_of(
                    std::array{"choice(", "choice{", "wait_key", "key = true", "key=true"},
                    [&text](const char* word) { return text->find(word) != std::string::npos; }))
                return true;
        }
        return false;
    }

    void check_benchmark_replay(const std::string& path, const games::benchmark::sequence& s) {
        namespace bm = games::benchmark;
        if (s.fight) {
            if (const auto* const game = loaded_game();
                game && !game->data().traits(s.fight->species))
                add(path, "fight.species",
                    core::tr("check.species_not_one_game_has", {std::to_string(s.fight->species)})
                        .c_str());
        }
        const std::string file = "recordings/" + s.recording;
        if (!has(file)) {
            add(path, "recording", core::tr("check.names_which_pack_has_not", {file}).c_str());
            return;
        }
        const auto text = read_text(dir_ / file);
        if (!text) {
            add(file, "(file)", core::tr("check.cannot_read").c_str());
            return;
        }
        const auto read = input::parse_recording(*text, file);
        if (!read) {
            add_error(file, read.error());
            return;
        }
        const std::uint64_t needed =
            s.skip_ticks + bm::measured_ticks(s.frames, bm::run_options{}.tick_rate);
        if (read->end < needed)
            add(path, "recording",
                core::tr("check.ends_tick_before_measured_part",
                         {file, std::to_string(read->end), std::to_string(needed)})
                    .c_str());
    }

    /// The places rules/new_game.json starts a new game at, each with where in the file it is (none
    /// where the file cannot be read, which reading the game's data tells).
    std::vector<std::pair<std::string, games::hooks::new_game_place>> new_game_places() const {
        const std::string path(games::common::new_game_file);
        games::hooks::new_game_start start;
        if (has(path) && !lfs_.contains(path))
            if (const auto text = read_text(dir_ / path)) {
                try {
                    games::hooks::read_new_game(json::parse(*text), start);
                } catch (const std::exception&) {
                    return {};
                }
            }
        std::vector<std::pair<std::string, games::hooks::new_game_place>> out;
        for (std::size_t i = 0; i < start.places.size(); ++i)
            out.emplace_back(core::tr("check.starts_place", {std::to_string(i + 1)}).c_str(),
                             std::move(start.places[i]));
        return out;
    }

    /// Where a new game starts, and a room that is a checkpoint itself, need the pack format that
    /// brought them; and what the file names must be there: a screen the pack's content can make,
    /// a system of a cluster. (Its rooms and 3D scenes are judged with those the menus name.)
    void check_new_game() {
        const std::string path(games::common::new_game_file);
        const bool given = has(path);
        const auto* const game = given || has("rules/saving.json") ? loaded_game() : nullptr;
        const bool room_kept =
            game && game->data().saving.declared && game->data().saving.is_checkpoint("room");
        if (manifest_ && (given || room_kept) && manifest_->format < gp::new_game_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.which_pack_format_brought_say",
                         {(given ? core::tr("check.pack_says_where_new_game", {path}).c_str()
                                 : core::tr("check.game_saved_room_itself_room").c_str()),
                          std::to_string(gp::new_game_format)})
                    .c_str());
        for (const auto& [place, start] : new_game_places())
            if (start.what == games::hooks::new_game_place::kind::screen && whole_ &&
                !gp::content_makes(content(), start.name))
                add(path, place,
                    core::tr("check.new_game_starts_screen_pack", {start.name}).c_str());
        if (!game || game->data().new_game.system.empty())
            return;
        const auto wanted = games::trade::system_key(game->data().new_game.system);
        std::string some; // (a system there is, for the example)
        for (const int n : cluster_numbers_)
            if (const auto cluster = lazy_->cluster(n); cluster && *cluster)
                for (const auto& system : (*cluster)->systems) {
                    if (games::trade::system_key(system.key()) == wanted)
                        return;
                    if (some.empty())
                        some = system.key();
                }
        add(path, "system",
            core::tr("check.ship_new_game_starts_system", {game->data().new_game.system, some})
                .c_str());
    }

    /// The menu lines, sequence steps and conversations' actions that name a 3D scene: the file,
    /// the place in it and the name.
    std::vector<std::tuple<std::string, std::string, std::string>> scene3d_names() const {
        std::vector<std::tuple<std::string, std::string, std::string>> named;
        const std::string menus_path(gp::menus_file);
        if (has(menus_path) && !lfs_.contains(menus_path))
            if (const auto text = read_text(dir_ / menus_path))
                if (const auto menus =
                        games::sequence::read_menus(*text, menus_path, colour_names()))
                    for (const auto& [page_name, page] : menus->pages)
                        for (std::size_t i = 0; i < page.choices.size(); ++i)
                            if (page.choices[i].what ==
                                games::sequence::menu_choice::action::scene3d)
                                named.emplace_back(menus_path,
                                                   core::tr("check.page_choice",
                                                            {page_name, std::to_string(i + 1)})
                                                       .c_str(),
                                                   page.choices[i].target);
        for (const auto& path : in_folder("sequences", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            if (const auto sequence = games::sequence::read_sequence(*text, path, colour_names()))
                for (std::size_t i = 0; i < sequence->steps.size(); ++i)
                    if (sequence->steps[i].what == games::sequence::step::kind::scene3d)
                        named.emplace_back(path, "step " + std::to_string(i + 1),
                                           sequence->steps[i].name);
        }
        for (const char* folder : {"dialog", "words"})
            for (const auto& path : in_folder(folder, ".json")) {
                if (lfs_.contains(vfs::normalise_path(path)))
                    continue;
                const auto text = read_text(dir_ / path);
                if (!text)
                    continue;
                const auto in = json::parse(*text, nullptr, false);
                if (in.is_discarded())
                    continue;
                std::vector<std::pair<std::string, std::string>> asked;
                talk_scenes(in, asked);
                for (const auto& [place, name] : asked)
                    named.emplace_back(path, place.empty() ? "(file)" : place, name);
            }
        for (const auto& [path, s] : benchmark_sequences())
            if (s.kind == games::benchmark::sequence_kind::scene3d)
                named.emplace_back(path, "scene3d", s.scene);
        for (const auto& [place, start] : new_game_places())
            if (start.what == games::hooks::new_game_place::kind::scene3d)
                named.emplace_back(std::string(games::common::new_game_file), place, start.name);
        return named;
    }

    /// What the scripts register against what the pack gives and names: each scene's set file is
    /// there, each set file is one a scene is played with (a warning), and each name `named` gives
    /// is a scene registered. `sets` are the set files by their names.
    void check_scene3d_names(
        const games::hooks::scene3d_scripts& scripts,
        const std::map<std::string, std::string>& sets,
        const std::vector<std::tuple<std::string, std::string, std::string>>& named) {
        namespace s3 = games::scene3d;
        const auto registered = scripts.names();
        std::set<std::string> used;
        for (const auto& name : registered) {
            const auto options = scripts.options(name);
            if (!options || !options->set)
                continue;
            used.insert(*options->set);
            const std::string path = s3::set_path(*options->set);
            if (!sets.contains(*options->set) && !has(path))
                add(path, "(file)",
                    core::tr("check.not_there_3d_scene_registered", {name, scripts.mod_of(name)})
                        .c_str());
        }
        for (const auto& [name, path] : sets)
            if (!used.contains(name))
                add_warning(path, "(file)",
                            core::tr("check.no_script_registers_3d_scene", {name}).c_str());
        std::string all;
        for (const auto& r : registered)
            all += (all.empty() ? "" : ", ") + r;
        for (const auto& [file, place, name] : named)
            if (std::ranges::find(registered, name) != registered.end())
                continue;
            else if (file == games::common::new_game_file)
                add(file, place,
                    core::tr(
                        "check.new_game_starts_3d_scene",
                        {name, (registered.empty()
                                    ? core::tr("check.scripts_register_no_3d_scene", {name}).c_str()
                                    : core::tr("check.scenes_registered_name_one_them",
                                               {all, registered.front()})
                                          .c_str())})
                        .c_str());
            else
                add(file, place,
                    core::tr("check.names_3d_scene_which_no",
                             {name, (registered.empty()
                                         ? std::string()
                                         : core::tr("check.scenes_registered", {all}).c_str())})
                        .c_str());
    }

    /// The rooms: every set file of `rooms/` (the pack's and its bundled mods') read as the game
    /// reads it and judged against the pack (its backdrop, its objects' sprites and their states'
    /// tags, an object off the room's space); then, with the game's scripts loaded as the launcher
    /// loads them, every room they register has its set file, every set file is one a room is
    /// entered with, and every conversation action that names a room names one a script
    /// registers. A pack with rooms that does not say the pack format that brought them is a fault.
    /// A Tiled map beside a room's set file (`rooms/<name>.tmj`), which the set file was imported
    /// from, or should be: the game reads the set file, and one that is not what the map imports
    /// to now is a warning, as is a map that cannot be imported or has no set file beside it.
    void check_tiled_map(const std::string& path) {
        const std::string set_path =
            (fs::path(path).parent_path() / (stem_of(path) + ".json")).generic_string();
        std::string again = "starspeed-pack room import " + path;
        if (std::error_code error; !fs::is_regular_file(dir_ / set_path, error)) {
            add_warning(path, "(file)",
                        core::tr("check.tiled_map_no_set_file", {set_path, again}).c_str());
            return;
        }
        const auto map = read_text(dir_ / path);
        const auto set = read_text(dir_ / set_path);
        if (!map) {
            add_warning(path, "(file)",
                        core::tr("check.cannot_read_cannot_imported_again", {set_path}).c_str());
            return;
        }
        if (!set)
            return; // (told where the set file is read)
        tiled_context context;
        context.file = dir_ / path;
        context.pack = dir_;
        context.shown = path;
        context.kept_from = *set;
        context.kept_shown = set_path;
        // (A set file a person has taken over from the map is meant to differ: what is told is
        // that the map now imports to something other than the version they started from.)
        const auto now = json::parse(*set, nullptr, false);
        const bool taken = now.is_object() && now.contains("improved_from");
        std::optional<std::string> base;
        if (std::error_code error; taken && fs::is_regular_file(dir_ / (set_path + ".base"), error))
            if (auto kept = read_text(dir_ / (set_path + ".base"))) {
                base = std::move(*kept);
                context.kept_from = *base;
            }
        context.judge_backdrop = false; // (the pictures are judged as pictures)
        // (Tiles are drawn as the import draws them, to be held to the picture there: not where the
        // pack's pictures are not all fetched from Git LFS.)
        context.draw_tiles = lfs_.empty();
        if (const auto pal = games::supply::game_palette_in(files_);
            pal && *pal && (*pal)->stated.all()) {
            context.palette = (*pal)->colours;
            context.palette_from = (*pal)->from;
        }
        // (A backdrop on the palette that the map does not ask for was asked for as the map was
        // imported, with --paletted, or was drawn before full colour was the way.)
        if (now.is_object() && now.contains("backdrop") && now.at("backdrop").is_string())
            if (const auto f =
                    facts_of("pictures/" + now.at("backdrop").get<std::string>() + ".png"))
                context.paletted = is_8_bit(f->kind);
        auto made = room_from_tiled(*map, context);
        if (!made && context.paletted) {
            context.paletted = false; // (as with a layer half clear, which no palette picture has)
            made = room_from_tiled(*map, context);
        }
        if (made && made->drawn && context.paletted && !made->asks_paletted)
            again += " --paletted";
        if (!made) {
            auto what = made.error().message;
            if (what.starts_with(path + ": "))
                what = what.substr(path.size() + 2);
            add_warning(
                path, "(file)",
                core::tr("check.cannot_imported_again_game_reads_not", {what, set_path}).c_str());
            return;
        }
        if (taken) {
            if (const auto told = games::room::generated_moved_on(set_path, *set, base, made->text))
                add_warning(set_path, "(file)", *told);
            return;
        }
        if (made->drawn)
            check_drawn_backdrop(path, *made, again);
        const auto then = json::parse(made->text, nullptr, false);
        if (now.is_discarded() || now == then)
            return; // (a set file that is not JSON is told as the game reads it)
        // (The first place they differ, as a JSON pointer: /objects/2/walk_to.)
        std::string where;
        const auto patch = json::diff(now, then);
        if (!patch.empty() && patch[0].contains("path") && patch[0]["path"].is_string())
            where = patch[0]["path"].get<std::string>();
        add_warning(set_path, "(file)",
                    core::tr("check.not_what_imports_game_reads_file",
                             {path,
                              (where.empty() ? core::tr("check.they_differ").c_str()
                                             : core::tr("check.they_differ_2", {where}).c_str()),
                              again})
                        .c_str());
    }

    /// The backdrop the tiles of the map `path` are drawn into is the picture the pack has: one
    /// that is not is a warning, as the game shows the picture.
    void check_drawn_backdrop(const std::string& path, const tiled_room& made,
                              const std::string& again) {
        const std::string picture = "pictures/" + made.drawn_name + ".png";
        const auto bytes = files_.read(picture);
        if (!bytes) {
            add_warning(picture, "(file)",
                        core::tr("check.not_there_picture_tiles_drawn", {path, again}).c_str());
            return;
        }
        const auto there = formats::decode_png(*bytes);
        if (!there)
            return; // (told as the pictures are read)
        const auto& now = *made.drawn;
        std::string how;
        if (there->width != now.width || there->height != now.height)
            how = core::tr("check.pixels_map",
                           {std::to_string(there->width), std::to_string(there->height),
                            std::to_string(now.width), std::to_string(now.height)})
                      .c_str();
        else if (now.format == content::pixel_format::rgba8 && there->format != now.format)
            how = core::tr("check.map_drawn_full_colour", {kind_words(kind_of(*there))}).c_str();
        else if (now.format != content::pixel_format::rgba8 &&
                 there->format == content::pixel_format::rgba8)
            how = core::tr("check.map_drawn_on_palette", {kind_words(kind_of(*there))}).c_str();
        else if (now.format != content::pixel_format::rgba8 &&
                 (!there->pal || !now.pal ||
                  !games::supply::differing_entries(*there->pal, *now.pal).empty()))
            how = core::tr("check.palette_another").c_str();
        else if (const auto at = std::ranges::mismatch(there->pixels, now.pixels).in1;
                 at != there->pixels.end()) {
            const auto index = (at - there->pixels.begin()) / now.bytes_per_pixel();
            how = core::tr("check.they_differ_first",
                           {std::to_string(index % now.width), std::to_string(index / now.width)})
                      .c_str();
        }
        if (!how.empty())
            add_warning(picture, "(file)",
                        core::tr("check.not_what_tiles_drawn_game", {path, how, again}).c_str());
    }

    /// The picture in full colour of a skin that was read: the game can show it, and it has the
    /// shape of the backdrop it is drawn over. (Its reader tells of one that is not there.)
    void check_skin_view(const std::string& file, const json& skin) {
        const auto name_at = [&skin](const char* key) {
            const auto at = skin.is_object() ? skin.find(key) : skin.end();
            return at != skin.end() && at->is_string() ? at->get<std::string>() : std::string();
        };
        const auto view = name_at("full_colour"), backdrop = name_at("backdrop");
        if (view.empty())
            return;
        const std::string path = "pictures/" + view + ".png";
        check_full_colour_game(file, "'full_colour'", path);
        if (const auto under = facts_of("pictures/" + backdrop + ".png"))
            check_full_colour_size(file, "'full_colour'", path,
                                   core::layout_space{under->width, under->height});
    }

    /// The pictures the parts of a skin are cut from: one in full colour needs the pack format that
    /// brought it. (Its reader tells of one that is not there or cannot be shown.)
    void check_skin_parts(const std::string& file, const json& skin) {
        const auto looks = skin.is_object() ? skin.find("looks") : skin.end();
        if (!manifest_ || manifest_->format >= gp::full_colour_views_format ||
            looks == skin.end() || !looks->is_object())
            return;
        for (const auto& look : *looks)
            for (const auto& state : look.is_object() ? look : json::object()) {
                const auto at = state.is_object() ? state.find("picture") : state.end();
                if (at == state.end() || !at->is_string())
                    continue;
                const auto path = "pictures/" + at->get<std::string>() + ".png";
                const auto facts = facts_of(path);
                if (!facts || is_8_bit(facts->kind) || facts->kind == picture_kind::grey)
                    continue;
                add(std::string(gp::manifest_file), "format",
                    core::tr("check.form_picture_needs_format",
                             {file, path, std::to_string(gp::full_colour_views_format)}));
                return; // (once for a skin)
            }
    }

    /// The pictures a script writes out by name for its forms (`picture`, `palette`, and the
    /// `backdrop` and `full_colour` of a skin): one that is not there or cannot be shown is a
    /// warning, as the page is only a message in its place. (A name the script puts together is
    /// not seen here.)
    void check_form_pictures(const std::string& file, const std::string& script) {
        const auto tokens = lua_tokens(script);
        const auto is_sign = [&](std::size_t at, std::string_view sign) {
            return at < tokens.size() && tokens[at].is == lua_token::kind::sign &&
                   tokens[at].text == sign;
        };
        std::set<std::pair<std::string, std::string>> told;
        for (std::size_t at = 0; at + 2 < tokens.size(); ++at) {
            if (tokens[at].is != lua_token::kind::name || !is_sign(at + 1, "=") ||
                tokens[at + 2].is != lua_token::kind::text)
                continue;
            const std::string key(tokens[at].text), name(tokens[at + 2].text);
            if ((key != "picture" && key != "palette" && key != "backdrop" &&
                 key != "full_colour") ||
                name.empty() || name.find('\n') != std::string::npos ||
                (is_sign(at + 3, ".") && is_sign(at + 4, ".")))
                continue;
            if (!told.emplace(key, name).second)
                continue;
            const std::string place = "line " + std::to_string(tokens[at].line);
            // (A mod's own pictures go in with the pack's.)
            std::string path = "pictures/" + name + ".png";
            for (const auto& [id, mod_dir] : mod_dirs_)
                if (!has(path) && has(mod_dir + "/pictures/" + name + ".png"))
                    path = mod_dir + "/pictures/" + name + ".png";
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto facts = facts_of(path);
            const bool full = facts && !is_8_bit(facts->kind) && facts->kind != picture_kind::grey;
            const bool view = key == "full_colour";
            if (!has(path))
                add_warning(file, place, core::tr("check.form_picture_not_there", {key, path}));
            else if (!facts)
                add_warning(file, place, core::tr("check.form_picture_not_read", {key, path}));
            else if (facts->kind == picture_kind::grey || (!full && view))
                add_warning(file, place,
                            view ? core::tr("check.form_view_wrong_kind",
                                            {key, path, kind_words(facts->kind)})
                                 : core::tr("check.form_picture_wrong_kind",
                                            {key, path, kind_words(facts->kind)}));
            else if (view)
                check_full_colour_game(file, place, path);
            else if (full && key == "backdrop")
                check_full_colour_alone(file, place, name, nullptr);
            else if (full && key == "palette")
                check_alone_format(file, path);
            else if (full && manifest_ && manifest_->format < gp::full_colour_views_format)
                add(std::string(gp::manifest_file), "format",
                    core::tr("check.form_picture_needs_format",
                             {file, path, std::to_string(gp::full_colour_views_format)}));
        }
    }

    /// The looks of forms (a script's page of the interface's controls, `kind = "form"`): every
    /// file of layouts/controls/ reads as a form's look and is one a script names, and every look
    /// of layouts/control_skins/ is one a page uses. What is on a form only its function says: the
    /// walk opens each.
    void check_forms() {
        namespace sc = games::screens;
        if (const auto page = read_text(dir_ / "layouts/controls_test.json"))
            check_named_palette("layouts/controls_test.json", json::parse(*page, nullptr, false));
        std::vector<std::string> files, skins;
        for (const auto& [folder, into] :
             {std::pair{std::string("layouts/controls"), &files},
              std::pair{std::string("layouts/control_skins"), &skins}}) {
            std::vector<std::string> folders{folder};
            for (const auto& [id, mod_dir] : mod_dirs_)
                folders.push_back(mod_dir + "/" + folder);
            for (const auto& in : folders)
                for (const auto& path : in_folder(in, ".json"))
                    if (!lfs_.contains(vfs::normalise_path(path)))
                        into->push_back(path);
        }
        std::string scripts;
        std::vector<std::pair<std::string, std::string>> script_files;
        bool has_form = false;
        for (const auto& n : names_)
            if (n.ends_with(".lua") && !lfs_.contains(vfs::normalise_path(n))) {
                const auto text = read_text(dir_ / n).value_or(std::string());
                static const std::regex form(R"(kind\s*=\s*["']form["'])");
                has_form = has_form || std::regex_search(text, form);
                scripts += text + "\n";
                script_files.emplace_back(n, text);
            }
        if (has_form)
            for (const auto& [path, text] : script_files)
                check_form_pictures(path, text);
        if (files.empty() && skins.empty() && !has_form)
            return;
        if (manifest_ && has_form && manifest_->format < gp::forms_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.script_game_has_page_kind", {std::to_string(gp::forms_format)})
                    .c_str());
        auto* const game = loaded_game();
        if (!game)
            return;
        const auto named = [](const std::string& text, const std::string& path) {
            const auto name = stem_of(path);
            return text.find('"' + name + '"') != std::string::npos ||
                   text.find('\'' + name + '\'') != std::string::npos;
        };
        sc::form_sources sources;
        sources.in_full_colour = draws_own_colours();
        sources.files =
            [game](const std::string& path) -> std::optional<std::vector<std::uint8_t>> {
            auto bytes = game->files().read(path);
            if (!bytes)
                return std::nullopt;
            return std::move(*bytes);
        };
        sources.pictures = [this](std::string_view name) { return content().picture(name); };
        // (A look that names no palette is drawn in the one of the game's pages: any will do here.)
        auto any = std::make_shared<content::image>();
        any->pal.emplace();
        sources.palette = std::move(any);
        if (const auto* const names = colour_names())
            sources.names = std::make_shared<const games::ui::colour_names>(*names);
        for (const auto& path : files) {
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            sc::form_look_asked asked;
            asked.keys = json::parse(*text, nullptr, false);
            asked.what = core::tr("check.look_form").c_str();
            if (asked.keys.is_discarded())
                continue; // (told as every file that is not JSON is)
            check_named_palette(path, asked.keys);
            if (const auto read = sc::read_form_look(asked, sources); !read)
                add(path, "(file)", read.error().message);
            else if (check_look_colours(path, *read);
                     asked.keys.contains("skin") && asked.keys.at("skin").is_object()) {
                check_skin_view(path, asked.keys.at("skin"));
                check_skin_parts(path, asked.keys.at("skin"));
            }
            if (!named(scripts, path))
                add_warning(path, "(file)",
                            core::tr("check.no_script_names_look_layout", {stem_of(path)}).c_str());
        }
        for (const auto& path : skins) {
            const auto asked = [&](const std::string& file) {
                return named(read_text(dir_ / file).value_or(std::string()), path);
            };
            const auto text = read_text(dir_ / path);
            const auto keys = json::parse(text.value_or(std::string()), nullptr, false);
            check_skin_view(path, keys);
            check_skin_parts(path, keys);
            // (A skin a look's file names was read with it; any other is read here, named by a
            // script or by none.)
            if (!keys.is_discarded() && std::ranges::none_of(files, asked)) {
                sc::form_look_asked look;
                look.keys = json::object({{"skin", stem_of(path)}});
                look.what = core::tr("check.look_form").c_str();
                if (const auto read = sc::read_form_look(look, sources); !read)
                    add(path, "(file)", read.error().message);
                else
                    check_look_colours(path, *read);
            }
            if (!named(scripts, path) && std::ranges::none_of(files, asked) &&
                !(has("layouts/controls_test.json") && asked("layouts/controls_test.json")))
                add_warning(path, "(file)",
                            core::tr("check.no_page_has_look_skin", {stem_of(path)}).c_str());
        }
    }

    /// A set file a person has made their own, where its generator has since written beside it
    /// (`<file>.new`) something other than the version they started from.
    void check_generated_again(const std::string& set_path) {
        std::error_code error;
        if (!fs::is_regular_file(dir_ / (set_path + ".new"), error))
            return;
        const auto set = read_text(dir_ / set_path);
        const auto now = read_text(dir_ / (set_path + ".new"));
        if (!set || !now)
            return;
        std::optional<std::string> base;
        if (fs::is_regular_file(dir_ / (set_path + ".base"), error))
            if (auto kept = read_text(dir_ / (set_path + ".base")))
                base = std::move(*kept);
        if (const auto told = games::room::generated_moved_on(set_path, *set, base, *now))
            add_warning(set_path, "(file)", *told);
    }

    void check_rooms() {
        namespace rm = games::room;
        std::map<std::string, std::string> sets; // name -> the file, as a path in the pack
        std::vector<std::string> folders{"rooms"};
        for (const auto& [id, mod_dir] : mod_dirs_)
            folders.push_back(mod_dir + "/rooms");
        std::vector<std::string> set_files;
        for (const auto& folder : folders)
            for (const auto& path : in_folder(folder, ".json"))
                if (!lfs_.contains(vfs::normalise_path(path)))
                    set_files.push_back(path);
        for (const auto& folder : folders)
            for (const auto& path : in_folder(folder, ".tmj"))
                if (!lfs_.contains(vfs::normalise_path(path)))
                    check_tiled_map(path);
        for (const auto& path : set_files)
            check_generated_again(path);
        // What names a room: conversations' actions, menu lines and sequence steps (with an entry,
        // `<name>:<entry>`).
        std::vector<std::tuple<std::string, std::string, std::string>> named;
        bool room_state_used = false, front_end_rooms = false;
        for (const char* folder : {"dialog", "words"})
            for (const auto& path : in_folder(folder, ".json")) {
                if (lfs_.contains(vfs::normalise_path(path)))
                    continue;
                const auto text = read_text(dir_ / path);
                if (!text)
                    continue;
                const auto in = json::parse(*text, nullptr, false);
                if (in.is_discarded())
                    continue;
                std::vector<std::pair<std::string, std::string>> asked;
                talk_scenes(in, asked, {"room:"});
                for (const auto& [place, name] : asked)
                    named.emplace_back(path, place.empty() ? "(file)" : place, name);
                // (A room changed from a talk: what `room_state:` says must be read.)
                std::vector<std::pair<std::string, std::string>> states;
                talk_scenes(in, states, {"room_state:"});
                for (const auto& [place, arg] : states) {
                    room_state_used = true;
                    if (auto read = rm::read_room_state(arg); !read)
                        add(path, place.empty() ? "(file)" : place, read.error().message);
                }
            }
        // ... and menu lines and sequence steps (`<name>:<entry>` where they give an entry).
        {
            const std::string menus_path(gp::menus_file);
            if (has(menus_path) && !lfs_.contains(menus_path))
                if (const auto text = read_text(dir_ / menus_path))
                    if (const auto menus =
                            games::sequence::read_menus(*text, menus_path, colour_names()))
                        for (const auto& [page_name, page] : menus->pages)
                            for (std::size_t i = 0; i < page.choices.size(); ++i)
                                if (page.choices[i].what ==
                                    games::sequence::menu_choice::action::room) {
                                    named.emplace_back(menus_path,
                                                       core::tr("check.page_choice",
                                                                {page_name, std::to_string(i + 1)}),
                                                       page.choices[i].target +
                                                           (page.choices[i].entry.empty()
                                                                ? std::string()
                                                                : ":" + page.choices[i].entry));
                                    front_end_rooms = true;
                                }
            for (const auto& path : in_folder("sequences", ".json")) {
                if (lfs_.contains(vfs::normalise_path(path)))
                    continue;
                const auto text = read_text(dir_ / path);
                if (!text)
                    continue;
                if (const auto sequence =
                        games::sequence::read_sequence(*text, path, colour_names()))
                    for (std::size_t i = 0; i < sequence->steps.size(); ++i)
                        if (sequence->steps[i].what == games::sequence::step::kind::room) {
                            const auto& step = sequence->steps[i];
                            named.emplace_back(path, "step " + std::to_string(i + 1),
                                               step.name + (step.entry.empty() ? std::string()
                                                                               : ":" + step.entry));
                            front_end_rooms = true;
                        }
            }
        }
        for (const auto& [path, s] : benchmark_sequences())
            if (s.kind == games::benchmark::sequence_kind::room)
                named.emplace_back(path, "room",
                                   s.scene + (s.entry.empty() ? std::string() : ":" + s.entry));
        for (const auto& [place, start] : new_game_places())
            if (start.what == games::hooks::new_game_place::kind::room)
                named.emplace_back(std::string(games::common::new_game_file), place,
                                   start.name +
                                       (start.entry.empty() ? std::string() : ":" + start.entry));
        const bool registers = std::ranges::any_of(names_, [this](const std::string& n) {
            if (!n.ends_with(".lua") || lfs_.contains(vfs::normalise_path(n)))
                return false;
            const auto text = read_text(dir_ / n);
            return text && text->find("room") != std::string::npos;
        });
        if (set_files.empty() && named.empty() && !registers)
            return;
        auto* const game = loaded_game();
        std::map<std::string, rm::room_set> read_sets; // name -> the set file as read
        for (const auto& path : set_files) {
            sets.emplace(stem_of(path), path);
            const auto text = read_text(dir_ / path);
            if (!text) {
                add(path, "(file)", core::tr("check.cannot_read"));
                continue;
            }
            auto set = rm::read_set(*text, path, colour_names());
            if (!set) {
                add_error(path, set.error());
                continue;
            }
            check_room_set(path, *set);
            check_drawn_colours(path, "'colour'", {set->colour}, {set->backdrop});
            if (const auto* const boxes = whole_ ? content().boxes() : nullptr)
                for (const auto* const name : {"speech", "strip"})
                    if (const auto* const box = boxes->find(name))
                        check_box_colours(path, std::string("the box '") + name + "'", *box,
                                          {set->backdrop});
            if (!set->font.empty())
                layout_font(path, "'font'", set->font);
            read_sets.emplace(stem_of(path), std::move(*set));
        }
        // The boxes a room's words and choices are laid in: the pack's `speech` (a words box) and
        // `strip` (an answers box); one of another kind the game leaves out.
        if (const auto* boxes = content().boxes())
            for (const auto& [name, kind, word] :
                 {std::tuple{"speech", games::ui::box_kind::words, "words"},
                  std::tuple{"strip", games::ui::box_kind::answers, "answers"}})
                if (const auto* box = boxes->find(name); box && box->kind != kind)
                    add(std::string(games::supply::boxes_layout_path),
                        std::string("'") + name + "'",
                        core::tr("check.room_lays_over_box_which",
                                 {(kind == games::ui::box_kind::words ? core::tr("check.words")
                                                                      : core::tr("check.choices")),
                                  word}));
        // (A starspeed from before rooms switches the pack's script off at `ss.room`, and shows the
        // game without them, saying so only in its log.)
        const games::hooks::room_scripts* scripts = nullptr;
        if (game && game->services().has<games::hooks::room_scripts>())
            scripts = &*ext::service_ref<games::hooks::room_scripts>(game->services());
        const bool has_rooms = !set_files.empty() || (scripts && !scripts->names().empty());
        // (A starspeed from before walking refuses a set file of format 2 only as its room is
        // entered, in the middle of the game.)
        if (manifest_ && manifest_->format < gp::walking_format)
            for (const auto& [name, set] : read_sets)
                if (set.format >= 2)
                    add(std::string(gp::manifest_file), "format",
                        core::tr("check.rooms_set_file_has_walking",
                                 {rm::set_path(name), std::to_string(gp::walking_format)}));
        // (And one from before windows a set file of format 4.)
        if (manifest_ && manifest_->format < gp::room_windows_format)
            for (const auto& [name, set] : read_sets)
                if (set.format >= 4)
                    add(std::string(gp::manifest_file), "format",
                        core::tr("check.rooms_set_file_has_windows",
                                 {rm::set_path(name), std::to_string(gp::room_windows_format)}));
        // (And one from before emitters a set file of format 5.)
        if (manifest_ && manifest_->format < gp::room_emitters_format)
            for (const auto& [name, set] : read_sets)
                if (set.format >= 5)
                    add(std::string(gp::manifest_file), "format",
                        core::tr("check.rooms_set_file_has_emitters",
                                 {rm::set_path(name), std::to_string(gp::room_emitters_format)}));
        // (And one from before rooms had 3D models a set file of format 7.)
        for (const auto& [name, set] : read_sets)
            if (set.format >= rm::models_format)
                need_animation_format(core::tr("check.room_with_models", {rm::set_path(name)}));
        // (And one from before the arrows walked a set file of format 6.)
        if (manifest_ && manifest_->format < gp::room_arrows_format)
            for (const auto& [name, set] : read_sets)
                if (set.format >= 6)
                    add(std::string(gp::manifest_file), "format",
                        core::tr("check.rooms_set_file_format_6",
                                 {rm::set_path(name), std::to_string(gp::room_arrows_format)}));
        // (A starspeed from before entries and exits refuses a set file of format 3 as its room is
        // entered, and a menu or a sequence that enters a room, or a room inside a checkpoint, as
        // the game starts.)
        if (manifest_ && manifest_->format < gp::room_exits_format) {
            const auto needs = [&](const std::string& file, const std::string& what) {
                add(std::string(gp::manifest_file), "format",
                    core::tr("check.has_which_pack_format_brought",
                             {file, what, std::to_string(gp::room_exits_format)}));
            };
            for (const auto& [name, set] : read_sets)
                if (set.format >= 3)
                    needs(rm::set_path(name), core::tr("check.entries_exits_format_3"));
            if (front_end_rooms)
                needs(core::tr("check.menus_sequence"), core::tr("check.line_step_enters_room"));
            if (room_state_used)
                needs("a conversation", core::tr("check.action_room_state"));
            for (const auto& [file, place, name] : named)
                // (A sequence's entry asks for nothing the set file that gives it does not.)
                if (name.find(':') != std::string::npos && !file.starts_with("benchmarks/")) {
                    needs(file, core::tr("check.action_enters_room_entry_room"));
                    break;
                }
            if (game && game->data().saving.allows("room") && game->data().saving.declared)
                needs("rules/saving.json", core::tr("check.room_inside_checkpoint_saving_rooms"));
        }
        if (manifest_ && has_rooms && manifest_->format < gp::rooms_format)
            add(std::string(gp::manifest_file), "format",
                core::tr(
                    "check.game_has_rooms_which_pack",
                    {(set_files.empty() ? core::tr("check.registered_scripts") : set_files.front()),
                     std::to_string(gp::rooms_format)}));
        if (!scripts) {
            if (game)
                for (const auto& [file, place, name] : named)
                    add(file, place, core::tr("check.names_room_program_runs_no", {name}));
            return;
        }
        if (const auto* const ports = whole_ ? whole_->ports() : nullptr)
            for (const auto& [name, rule] : ports->ports)
                if (!rule.board_room.empty())
                    named.emplace_back(std::string(games::supply::ports_path),
                                       core::tr("check.ports_board", {name}),
                                       rule.board_room + (rule.board_entry.empty()
                                                              ? std::string()
                                                              : ":" + rule.board_entry));
        if (const auto layout = whole_ ? whole_->cockpit_layout() : std::nullopt;
            layout && layout->hoist)
            named.emplace_back("layouts/cockpit.json", "'hoist'",
                               layout->hoist->room + (layout->hoist->entry.empty()
                                                          ? std::string()
                                                          : ":" + layout->hoist->entry));
        const auto registered = scripts->names();
        std::set<std::string> used;
        for (const auto& name : registered) {
            const auto options = scripts->options(name);
            if (!options || !options->set)
                continue;
            used.insert(*options->set);
            const std::string path = rm::set_path(*options->set);
            if (!sets.contains(*options->set) && !has(path))
                add(path, "(file)",
                    core::tr("check.not_there_room_registered_mod", {name, scripts->mod_of(name)}));
        }
        for (const auto& [name, path] : sets)
            if (!used.contains(name))
                add_warning(path, "(file)",
                            core::tr("check.no_script_registers_room_entered", {name}));
        // The talks the rooms show (`talks`): each said by an object of the room's set file (a
        // warning: its script may make it), of a species the game has a conversation with.
        struct listed {
            std::set<int> species;
            std::set<std::string> names;
            /// The graphs of each, by "species <n>" or the name.
            std::map<std::string, std::set<std::string>> graphs;
        };
        std::optional<listed> talking;
        for (const auto& name : registered) {
            const auto options = scripts->options(name);
            if (!options || options->talks.empty())
                continue;
            if (manifest_ && manifest_->subsystems &&
                std::ranges::find(*manifest_->subsystems,
                                  std::string(games::common::subsystem_names::talks)) ==
                    manifest_->subsystems->end()) {
                add(std::string(gp::manifest_file), "subsystems",
                    core::tr("check.room_shows_talks_left_out", {name}));
                continue;
            }
            if (!talking) {
                talking.emplace();
                // (The pack's list of conversations, and those of its bundled mods, which the
                // launcher mounts over it.)
                if (const auto index = conversation_index_path(); !index.empty()) {
                    std::vector<std::string> lists{index};
                    for (const auto& [id, mod_dir] : mod_dirs_)
                        lists.push_back(mod_dir + "/" + index);
                    for (const auto& list : lists)
                        if (const auto text = read_text(dir_ / list)) {
                            const auto in = json::parse(*text, nullptr, false);
                            if (in.is_array())
                                for (const auto& entry : in)
                                    if (entry.is_object())
                                        talking_to(entry, talking->species, talking->names,
                                                   talking->graphs);
                        }
                }
            }
            const std::string file =
                options->set ? rm::set_path(*options->set)
                             : core::tr("check.room_mod", {name, scripts->mod_of(name)});
            const auto set = options->set ? read_sets.find(*options->set) : read_sets.end();
            for (const auto& [talk, said] : options->talks) {
                const std::string place = "talks." + talk;
                const std::string whose =
                    said.talk.empty() ? "species " + std::to_string(said.species) : said.talk;
                if (!said.talk.empty() && !talking->names.contains(said.talk))
                    add(file, place,
                        core::tr(
                            "check.room_shows_talk_named",
                            {name, said.talk,
                             (conversation_index_path().empty() ? core::tr("check.lists_none")
                                                                : conversation_index_path())}));
                else if (said.talk.empty() && !talking->species.contains(said.species))
                    add(file, place,
                        core::tr(
                            "check.room_shows_talk_species_game",
                            {name, std::to_string(said.species),
                             (conversation_index_path().empty() ? core::tr("check.lists_none")
                                                                : conversation_index_path())}));
                const auto is_it = [&](const rm::object_record& o) { return o.id == said.by; };
                if (!said.by.empty() && set != read_sets.end() &&
                    std::ranges::none_of(set->second.objects, is_it) &&
                    std::ranges::none_of(set->second.actors, is_it))
                    add_warning(file, place, core::tr("check.talk_said_which_set_file", {said.by}));
                // (Those a state of it names as its speaker.)
                if (set == read_sets.end())
                    continue;
                for (const auto& graph : talking->graphs[whose])
                    for (const auto& who : speakers_of(graph)) {
                        const auto is_they = [&](const rm::object_record& o) {
                            return o.id == who;
                        };
                        if (std::ranges::none_of(set->second.objects, is_they) &&
                            std::ranges::none_of(set->second.actors, is_they))
                            add_warning(file, place,
                                        core::tr("check.talk_speaker_not_in_set", {graph, who}));
                    }
            }
        }
        std::string all;
        for (const auto& r : registered)
            all += (all.empty() ? "" : ", ") + r;
        // (The set file a room is entered with, as read, where there is one.)
        const auto set_of = [&](const std::string& room) -> const rm::room_set* {
            const auto options = scripts->options(room);
            if (!options || !options->set)
                return nullptr;
            const auto at = read_sets.find(*options->set);
            return at == read_sets.end() ? nullptr : &at->second;
        };
        // A room named, by an entry: the room is registered, and its set file has the entry.
        const auto judge_named = [&](const std::string& file, const std::string& place,
                                     const std::string& asked, const std::string& what) {
            const auto colon = asked.find(':');
            const std::string name = asked.substr(0, colon);
            const std::string entry =
                colon == std::string::npos ? std::string() : asked.substr(colon + 1);
            if (file == games::common::new_game_file) {
                judge_start_room(file, place, name, entry, registered, set_of(name));
                return;
            }
            if (std::ranges::find(registered, name) == registered.end()) {
                add(file, place,
                    core::tr("check.room_which_no_script_game",
                             {what, name,
                              (registered.empty() ? std::string()
                                                  : core::tr("check.rooms_registered", {all}))}));
                return;
            }
            if (entry.empty())
                return;
            const auto options = scripts->options(name);
            const auto* const set = set_of(name);
            if (!options || !options->set)
                add(file, place, core::tr("check.room_entry_room_has_no", {what, name, entry}));
            else if (set && !set->entry(entry))
                add(file, place,
                    core::tr("check.room_entry_which_has_not",
                             {what, name, entry, rm::set_path(*options->set)}));
        };
        for (const auto& [file, place, name] : named)
            judge_named(file, place, name, "names");
        // The exits of the set files: each to a room registered, by an entry it has.
        for (const auto& [set_name, set] : read_sets)
            for (std::size_t i = 0; i < set.objects.size(); ++i) {
                const auto& exit = set.objects[i].exit;
                if (!exit || exit->leave)
                    continue;
                judge_named(rm::set_path(set_name),
                            core::tr("check.objects_exit", {std::to_string(i), set.objects[i].id}),
                            exit->room + (exit->entry.empty() ? std::string() : ":" + exit->entry),
                            core::tr("check.goes"));
            }
    }

    /// The room a new game starts in: one the scripts register, by an entry its set file has.
    void judge_start_room(const std::string& file, const std::string& place,
                          const std::string& name, const std::string& entry,
                          const std::vector<std::string>& registered,
                          const games::room::room_set* set) {
        if (std::ranges::find(registered, name) == registered.end()) {
            std::string all;
            for (const auto& r : registered)
                all += (all.empty() ? "" : ", ") + r;
            add(file, place,
                core::tr("check.new_game_starts_room_no",
                         {name, (registered.empty()
                                     ? core::tr("check.scripts_register_no_room_all", {name})
                                     : core::tr("check.rooms_registered_name_one_them",
                                                {all, registered.front()}))}));
            return;
        }
        if (entry.empty() || (set && set->entry(entry)))
            return;
        std::string some;
        if (set)
            for (const auto& e : set->entries)
                some += (some.empty() ? "" : ", ") + e.id;
        add(file, place,
            core::tr("check.new_game_starts_room_entry",
                     {name, entry,
                      (some.empty() ? core::tr("check.has_no_entries_leave_entry", {name})
                                    : core::tr("check.has_name_one_them_room",
                                               {some, name, set->entries.front().id}))}));
    }

    /// A room's set file judged against the pack: its backdrop is a picture of the pack's (and,
    /// with a space, of its size: a warning), and each object's sprite is one of the pack's
    /// with the tags its states play, and is on the room's space (a warning).
    void check_room_set(const std::string& file, const games::room::room_set& set) {
        check_room_models(file, set);
        namespace rm = games::room;
        core::layout_space space = set.space;
        core::layout_space backdrop = space; // (the backdrop's own size, where it can be read)
        if (!set.backdrop.empty()) {
            const std::string picture = "pictures/" + set.backdrop + ".png";
            const auto image = has(picture) ? decode_picture(picture) : std::nullopt;
            if (!image || !image->valid()) {
                add(file, "backdrop", core::tr("check.names_picture_which_pack_has", {picture}));
            } else {
                backdrop.width = image->width;
                backdrop.height = image->height;
            }
            const bool known = image && image->valid();
            if (known && !set.space_given) {
                space = backdrop;
            } else if (known &&
                       (backdrop.width != space.width || backdrop.height != space.height)) {
                add_warning(
                    file, "backdrop",
                    core::tr("check.rooms_space_drawn_own_size",
                             {picture, std::to_string(image->width), std::to_string(image->height),
                              std::to_string(set.space.width), std::to_string(set.space.height)}));
            }
        }
        for (std::size_t i = 0; i < set.objects.size(); ++i) {
            const auto& o = set.objects[i];
            const std::string place = "objects[" + std::to_string(i) + "] (" + o.id + ")";
            std::optional<render::rect> box;
            if (!o.sprite.empty()) {
                const auto sprite = looks_of(set, o);
                if (!sprite) {
                    if (!in_lfs_alone(o.sprite))
                        add(file, place + ".sprite",
                            core::tr(rm::names_model(o.sprite)
                                         ? "check.names_model_it_has_not"
                                         : "check.names_sprite_which_cannot_had",
                                     {o.sprite, sprite.error().message}));
                    continue;
                }
                for (const auto& [name, state] : o.states)
                    if ((*sprite)->tag_index(state.tag) < 0) {
                        std::string tags;
                        for (const auto& t : (*sprite)->tags)
                            tags += (tags.empty() ? "" : ", ") + t.name;
                        add(file, place + ".states." + name,
                            core::tr("check.plays_tag_which_sprite_has",
                                     {state.tag, o.sprite, tags}));
                    }
                // (The frame the object first shows: the first its starting state's tag plays.)
                const auto& sheet = **sprite;
                const auto start = o.states.find(o.state);
                const int tag = start == o.states.end() ? -1 : sheet.tag_index(start->second.tag);
                int frame = 0;
                if (tag >= 0) {
                    const auto& t = sheet.tags[static_cast<std::size_t>(tag)];
                    const bool backward =
                        t.direction == games::animation::sprite_direction::reverse ||
                        t.direction == games::animation::sprite_direction::pingpong_reverse;
                    frame = backward ? t.to : t.from;
                }
                if (frame >= 0 && static_cast<std::size_t>(frame) < sheet.frames.size()) {
                    const auto& f = sheet.frames[static_cast<std::size_t>(frame)];
                    const bool flipped =
                        tag >= 0 && sheet.tags[static_cast<std::size_t>(tag)].mirrored;
                    const int left = flipped ? -(f.w - 1 - f.origin_x) : -f.origin_x;
                    box = render::rect{o.x + left, o.y - f.origin_y, f.w, f.h};
                }
            }
            if (o.area.what == rm::area_record::kind::box) {
                box = render::rect{o.x + o.area.x, o.y + o.area.y, o.area.w, o.area.h};
            } else if (o.area.what == rm::area_record::kind::poly) {
                int left = INT32_MAX, top = INT32_MAX, right = INT32_MIN, bottom = INT32_MIN;
                for (const auto& [px, py] : o.area.points) {
                    left = std::min(left, px), right = std::max(right, px);
                    top = std::min(top, py), bottom = std::max(bottom, py);
                }
                box = render::rect{o.x + left, o.y + top, right - left + 1, bottom - top + 1};
            }
            if (box && (box->x >= space.width || box->y >= space.height || box->x + box->w <= 0 ||
                        box->y + box->h <= 0))
                add_warning(file, place,
                            core::tr("check.wholly_off_rooms_space_never",
                                     {std::to_string(space.width), std::to_string(space.height)}));
        }
        check_room_windows(file, set, space);
        check_room_emitters(file, set, space);
        check_room_walking(file, set);
        check_walk_behinds(file, set, backdrop);
    }

    /// The kinds of particles the pack has; none where the file is of a wrong form (told where the
    /// pack's content is read).
    std::optional<games::supply::particle_effects> particle_kinds() {
        const std::string file(games::supply::particles_path);
        if (!files_.exists(file))
            return games::supply::particle_effects{};
        const auto bytes = files_.read(file);
        if (!bytes)
            return std::nullopt;
        auto kinds =
            games::supply::read_particles_json(std::string(bytes->begin(), bytes->end()), file);
        if (!kinds)
            return std::nullopt;
        return std::move(*kinds);
    }

    /// What is wrong with an emitter giving off `effect` (empty: nothing).
    static std::string effect_fault(const games::supply::particle_effects& kinds,
                                    const std::string& effect) {
        const std::string file(games::supply::particles_path);
        const auto kind = kinds.find(effect);
        if (kind != kinds.end() && kind->second.rate > 0)
            return {};
        std::string known;
        for (const auto& [name, one] : kinds)
            if (one.rate > 0)
                known += (known.empty() ? "" : ", ") + name;
        return (kind == kinds.end()
                    ? core::tr("check.has_no_kind_particles", {file, effect})
                    : core::tr("check.kind_particles_has_no_rate", {effect, file})) +
               (known.empty() ? core::tr("check.add_one_there_rate_16")
                              : core::tr("check.kinds_emitter_can_give_off", {known}));
    }

    /// A room's emitters: each gives off a kind of particles the pack has, from a place in the room
    /// (a warning), in a pack that asks for lighting (a warning).
    void check_room_emitters(const std::string& file, const games::room::room_set& set,
                             const core::layout_space& space) {
        if (set.emitters.empty())
            return;
        if (!files_.exists(std::string(games::supply::lighting_path)))
            add_warning(file, "emitters",
                        core::tr("check.pack_has_no_no_particles",
                                 {std::string(games::supply::lighting_path)}));
        const auto kinds = particle_kinds();
        if (!kinds)
            return;
        for (std::size_t i = 0; i < set.emitters.size(); ++i) {
            const auto& e = set.emitters[i];
            const std::string place = "emitters[" + std::to_string(i) + "] (" + e.id + ")";
            if (const auto wrong = effect_fault(*kinds, e.effect); !wrong.empty())
                add(file, place + ".effect", wrong);
            else if (games::room::groups_of({&e, 1}, *kinds, space).empty())
                add_warning(file, place,
                            core::tr("check.none_particles_come_into_room",
                                     {std::to_string(space.width), std::to_string(space.height)}));
        }
    }

    /// A room's windows: the mask of a window's glass is a grey picture of the pack's of the size
    /// of the box about its corners; the system it names is one of the pack's, and has the body the
    /// window is on; and the pane is on the room's space, over a backdrop, in a game whose flights
    /// are in the wide world (warnings).
    void check_room_windows(const std::string& file, const games::room::room_set& set,
                            const core::layout_space& space) {
        namespace rm = games::room;
        if (set.windows.empty())
            return;
        if (set.backdrop.empty())
            add_warning(file, "windows", core::tr("check.room_has_no_backdrop_nothing"));
        if (game_ && game_->data().fight_world.world != games::combat::fight_world::kind::wide)
            add_warning(file, "windows", core::tr("check.games_flights_not_wide_world"));
        std::set<std::string> systems;
        std::vector<std::string> spelled; // (the same, as the clusters spell them)
        for (const int n : cluster_numbers_)
            if (!lfs_.contains(vfs::normalise_path("clusters/" + std::to_string(n) + ".json")))
                if (const auto cluster = lazy_->cluster(n); cluster && *cluster)
                    for (const auto& one : (*cluster)->systems) {
                        systems.insert(small_letters(one.key()));
                        spelled.push_back(one.key());
                    }
        // Whether any system of the pack has a body of this name.
        const auto somewhere = [&](const std::string& body) {
            return std::ranges::any_of(spelled, [&](const std::string& system) {
                const auto there = bodies_of(system, layout_of(system));
                return std::ranges::find(there, body, &body_fact::id) != there.end();
            });
        };
        for (std::size_t i = 0; i < set.windows.size(); ++i) {
            const auto& w = set.windows[i];
            const std::string place = "windows[" + std::to_string(i) + "] (" + w.id + ")";
            const auto box = rm::box_of(w.corners);
            if (box.x >= space.width || box.y >= space.height || box.x + box.w <= 0 ||
                box.y + box.h <= 0)
                add_warning(file, place,
                            core::tr("check.wholly_off_rooms_space_never_seen",
                                     {std::to_string(space.width), std::to_string(space.height)}));
            const std::string picture = "pictures/" + w.glass + ".png";
            if (!w.glass.empty() && !lfs_.contains(vfs::normalise_path(picture))) {
                const auto mask = has(picture) ? decode_picture(picture) : std::nullopt;
                if (!mask || !mask->valid())
                    add(file, place + ".glass",
                        core::tr("check.names_picture_which_pack_has", {picture}));
                else if (const auto wrong = rm::mask_fault(w, *mask); !wrong.empty())
                    add(file, place + ".glass", picture + ": " + wrong);
            }
            if (w.system.empty()) {
                if (w.on != "ship" && !spelled.empty() && !somewhere(w.on))
                    add_warning(file, place + ".on",
                                core::tr("check.no_system_pack_has_body", {w.on}));
                continue;
            }
            if (!systems.empty() && !systems.contains(small_letters(w.system))) {
                add(file, place + ".system",
                    core::tr("check.no_system_pack_called_use", {w.system}));
            } else if (w.on == "ship") {
                add_warning(file, place + ".system",
                            core::tr("check.window_on_players_ship_which", {w.system}));
            } else {
                const auto there = bodies_of(w.system, layout_of(w.system));
                if (std::ranges::find(there, w.on, &body_fact::id) == there.end())
                    add(file, place + ".on",
                        core::tr("check.system_has_no_there_nothing", {w.system, w.on}));
            }
        }
    }

    /// The sprite of an object or an actor of the room `set`, or what its 3D model has in place of
    /// one, which the room's camera and its height have a say in.
    core::result<std::shared_ptr<const games::animation::sprite_sheet>>
    looks_of(const games::room::room_set& set, const games::room::object_record& o) {
        if (!games::room::names_model(o.sprite))
            return known(o.sprite).sheet;
        const auto model = figures_.find(o.sprite, games::room::asked_by(set.camera, o));
        if (!model)
            return std::unexpected(model.error());
        return (*model)->sheet;
    }

    /// Whether the files of the model `name` are not here but as pointers of Git LFS, which is told
    /// of once for all.
    bool in_lfs_alone(const std::string& name) const {
        if (!games::room::names_model(name))
            return false;
        const auto colon = name.find(':');
        const auto pointer = [this](const std::string& file) {
            return lfs_.contains(vfs::normalise_path("models/" + file));
        };
        const std::string file = name.substr(0, colon) + ".json";
        if (pointer(file))
            return true;
        const auto bytes = files_.read("models/" + file);
        const auto list = bytes ? games::supply::read_mesh_list_json(
                                      std::string(bytes->begin(), bytes->end()), file)
                                : std::unexpected(bytes.error());
        const auto* const entry =
            list ? games::supply::mesh_called(*list, name.substr(colon + 1)) : nullptr;
        return entry && (pointer(entry->file) || std::ranges::any_of(entry->clips, pointer));
    }

    /// What a room's 3D models need: the pack's format, a clip for those that walk, and for one
    /// that is held, another of the room with the part that holds it.
    void check_room_models(const std::string& file, const games::room::room_set& set) {
        namespace rm = games::room;
        std::vector<std::pair<std::string, const rm::object_record*>> all;
        for (std::size_t i = 0; i < set.objects.size(); ++i)
            all.emplace_back("objects[" + std::to_string(i) + "] (" + set.objects[i].id + ")",
                             &set.objects[i]);
        for (std::size_t i = 0; i < set.actors.size(); ++i)
            all.emplace_back("actors[" + std::to_string(i) + "] (" + set.actors[i].id + ")",
                             &set.actors[i]);
        for (const auto& [place, o] : all) {
            if (!rm::names_model(o->sprite))
                continue;
            const auto model = figures_.find(o->sprite, rm::asked_by(set.camera, *o));
            if (!model)
                continue; // (told of with its sprite or its costume)
            const auto action = [&](const char* tag) {
                const auto& m = **model;
                return m.tags[static_cast<std::size_t>(m.sheet->tag_index(tag))].action;
            };
            if (o->actor && action("walk") == action("stand"))
                add_warning(file, place + ".costume",
                            core::tr("check.model_has_no_walk", {o->sprite}));
            if (!o->model.held)
                continue;
            const auto& held = *o->model.held;
            const auto by = std::ranges::find_if(
                all, [&](const auto& other) { return other.second->id == held.by; });
            if (by == all.end() || by->second == o || !rm::names_model(by->second->sprite)) {
                add(file, place + ".held", core::tr("check.held_by_no_model", {held.by}));
                continue;
            }
            const auto& holder = *by->second;
            const auto hand = figures_.find(holder.sprite, rm::asked_by(set.camera, holder));
            if (hand && !(*hand)->moves->has_part(held.part))
                add(file, place + ".held",
                    games::supply::not_of_model(*(*hand)->moves, holder.sprite, held.part,
                                                games::supply::moved_kind::part));
            const rm::object_record* above = &holder;
            for (std::size_t n = 0; above && above != o && n < all.size(); ++n) {
                const auto next =
                    above->model.held
                        ? std::ranges::find_if(all,
                                               [&](const auto& other) {
                                                   return other.second->id == above->model.held->by;
                                               })
                        : all.end();
                above = next == all.end() ? nullptr : next->second;
            }
            if (above == o)
                add(file, place + ".held", core::tr("check.held_by_what_it_holds", {held.by}));
        }
    }

    /// A room's walking: each actor's costume is a sprite of the pack's with the tags an actor
    /// stands and walks by; an actor stands in a walkable area, and a place an object walks the
    /// player's actor to is in one and can be reached from where that actor stands (warnings);
    /// and a player's actor needs walkable areas (a warning).
    void check_room_walking(const std::string& file, const games::room::room_set& set) {
        namespace rm = games::room;
        const rm::walk_map* walks = set.walks.get();
        int player = -1;
        for (std::size_t i = 0; i < set.actors.size(); ++i) {
            const auto& a = set.actors[i];
            const std::string place = "actors[" + std::to_string(i) + "] (" + a.id + ")";
            if (a.actor && a.actor->player)
                player = static_cast<int>(i);
            const auto sprite = looks_of(set, a);
            if (!sprite) {
                if (!in_lfs_alone(a.sprite))
                    add(file, place + ".costume",
                        core::tr(rm::names_model(a.sprite) ? "check.names_model_it_has_not"
                                                           : "check.names_sprite_which_cannot_had",
                                 {a.sprite, sprite.error().message}));
            } else if (const auto missing = rm::costume_fault(**sprite); !missing.empty()) {
                add(file, place + ".costume", core::tr("check.sprite", {a.sprite, missing}));
            }
            if (!walks) {
                if (a.actor && a.actor->player)
                    add_warning(file, place, core::tr("check.players_actor_room_has_no"));
            } else if (walks->area_of({a.x, a.y}) < 0) {
                add_warning(file, place, core::tr("check.stands_outside_every_walkable_area"));
            }
        }
        // (The farther up the picture, the more nearly along itself a floor is seen.)
        if (set.camera.floor_walks && walks && !walks->empty()) {
            int top = rm::ceilings::place;
            for (const auto& area : walks->areas())
                for (const auto& corner : area.outline)
                    top = std::min(top, corner.second);
            if (!rm::director::sees_floor(set.camera, set.space, top))
                add_warning(file, "camera.walk",
                            core::tr("check.camera_sees_no_floor", {std::to_string(top)}));
        }
        for (std::size_t i = 0; i < set.objects.size(); ++i) {
            const auto& o = set.objects[i];
            if (!o.walk_to)
                continue;
            const std::string place = core::tr("check.objects_walk", {std::to_string(i), o.id});
            if (player < 0) {
                add_warning(file, place, core::tr("check.room_has_no_players_actor"));
                continue;
            }
            if (!walks)
                continue;
            const rm::walk_point to{o.walk_to->first, o.walk_to->second};
            const auto& p = set.actors[static_cast<std::size_t>(player)];
            if (walks->area_of(to) < 0) {
                add_warning(file, place, core::tr("check.outside_every_walkable_area_players"));
                continue;
            }
            // (As the game walks it: from outside every area, first to the nearest one.)
            if (!walks->find({p.x, p.y}, to).reaches)
                add_warning(file, place,
                            core::tr("check.cannot_reached_from_where_players", {p.id}));
        }
    }

    /// A room's walk-behinds: they need a backdrop, and each shape stays on it (warnings): what is
    /// past its edges has no pixels to draw.
    void check_walk_behinds(const std::string& file, const games::room::room_set& set,
                            const core::layout_space& backdrop) {
        if (set.walk_behinds.empty())
            return;
        if (set.backdrop.empty()) {
            add_warning(file, "walk_behinds", core::tr("check.room_has_no_backdrop_whose"));
            return;
        }
        for (std::size_t i = 0; i < set.walk_behinds.size(); ++i) {
            const auto& points = set.walk_behinds[i].points;
            const auto [left, right] = std::ranges::minmax(points | std::views::keys);
            const auto [top, bottom] = std::ranges::minmax(points | std::views::values);
            // (A corner on the far edge, at the width or the height, cuts no pixel past it.)
            if (left >= 0 && top >= 0 && right <= backdrop.width && bottom <= backdrop.height)
                continue;
            const bool wholly =
                right <= 0 || bottom <= 0 || left >= backdrop.width || top >= backdrop.height;
            add_warning(
                file, "walk_behinds[" + std::to_string(i) + "].poly",
                core::tr(wholly ? "check.walk_behind_wholly_off" : "check.walk_behind_leaves",
                         {std::to_string(left), std::to_string(top), std::to_string(right),
                          std::to_string(bottom), std::to_string(backdrop.width),
                          std::to_string(backdrop.height)}));
        }
    }

    /// The conversations in `dialog/`: each reads, every part of it can be reached, and every
    /// choice leads somewhere.
    void check_dialogs() {
        // (The index the game names: the launcher reads it, and tells it as it is told here.)
        std::string index_path;
        {
            games::hooks::game_data data;
            if (gp::apply_pack_options(data, *manifest_) && !data.program.conversations.empty()) {
                const std::string& name = data.program.conversations;
                index_path = "dialog/" + name + ".json";
                if (!has(index_path) && games::dialogs::shipped(name).empty())
                    add(index_path, "(file)", core::tr("check.there_no_such_file_program"));
            }
        }
        const auto of_names = graphs_of_names(index_path);
        for (const auto& path : in_folder("dialog", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            const auto in = json::parse(*text, nullptr, false);
            if (path == index_path && (in.is_discarded() || !in.is_array())) {
                if (in.is_discarded()) {
                    add(path, "(file)", core::tr("check.not_json", {core::json_fault_note(*text)}));
                    continue;
                }
                const char* is = in.is_object()    ? core::tr("check.object").c_str()
                                 : in.is_string()  ? "text"
                                 : in.is_number()  ? "a number"
                                 : in.is_boolean() ? "true or false"
                                                   : "null";
                add(path, "(file)", core::tr("check.must_list_conversations_one_object", {is}));
                continue;
            }
            if (!in.is_discarded() && in.is_array()) {
                check_conversation_index(path, in);
                continue;
            }
            if (in.is_discarded()) {
                add(path, "(file)", core::tr("check.not_json", {core::json_fault_note(*text)}));
                continue;
            }
            if (!in.is_object()) {
                add(path, "(file)", core::tr("check.not_json_object"));
                continue;
            }
            if (in.contains("states")) {
                check_conversation(path, in);
                const auto name = of_names.find(stem_of(path));
                check_end_states(path, in, name == of_names.end() ? std::string() : name->second);
            } else {
                check_graph(path, in);
            }
        }
        check_variable_kinds();
    }

    /// A variable holds a whole number or a text. One a conversation uses as a text (compares
    /// with a text, or sets to one) is a text throughout the game's conversations; a variable the
    /// program keeps (`games::program_number`: `species.*`, `system.*`, `room.*`, `score.*`,
    /// `chart.*`, `status.*`, ...) and one the game fills in or computes is a number. A use of the
    /// other kind is told, naming both places. (What a script sets is not seen here.)
    void check_variable_kinds() {
        using as = games::dialog::variable_use::as;
        struct known {
            bool text = false;
            std::string why; ///< where it was found to be of its kind
        };
        std::map<std::string, known> kinds;
        const auto kept = [](const std::string& name) { return games::program_number(name); };
        const auto said = [](const std::string& file, const games::dialog::variable_use& use) {
            return file + " " + use.where + ": " + use.how;
        };
        for (const auto& [file, use] : variable_uses_)
            if (kept(use.variable))
                kinds.try_emplace(use.variable,
                                  known{false, core::tr("check.program_keeps_number")});
        for (const bool text : {true, false})
            for (const auto& [file, use] : variable_uses_)
                if (use.kind == (text ? as::text : as::number))
                    kinds.try_emplace(use.variable, known{text, said(file, use)});
        // (A copy makes the two of one kind: what is known of one is known of the other.)
        for (bool more = true; more;) {
            more = false;
            for (const auto& [file, use] : variable_uses_) {
                if (use.kind != as::same_as)
                    continue;
                const auto to = kinds.find(use.variable), from = kinds.find(use.other);
                if (to == kinds.end() && from != kinds.end())
                    more |=
                        kinds.try_emplace(use.variable, known{from->second.text, said(file, use)})
                            .second;
                else if (from == kinds.end() && to != kinds.end())
                    more |= kinds.try_emplace(use.other, known{to->second.text, said(file, use)})
                                .second;
            }
        }
        std::set<std::string> told;
        for (const auto& [file, use] : variable_uses_) {
            const auto it = kinds.find(use.variable);
            if (it == kinds.end())
                continue;
            const auto& [text, why] = it->second;
            std::string what;
            if (use.kind == as::same_as) {
                const auto from = kinds.find(use.other);
                if (from != kinds.end() && from->second.text != text)
                    what = core::tr(
                        "check.copies_which_holds_which_holds",
                        {use.other,
                         (from->second.text ? core::tr("check.text") : core::tr("check.number")),
                         from->second.why, use.variable,
                         (text ? core::tr("check.text") : core::tr("check.number")), why});
            } else if (text && use.kind == as::number) {
                what =
                    core::tr("check.holds_text_here_text_compared", {use.variable, why, use.how});
            } else if (!text && use.kind == as::text) {
                what = core::tr("check.holds_number_here_variable_holds",
                                {use.variable, why, use.how});
            }
            if (!what.empty() && told.insert(file + use.where + what).second)
                add(file, use.where, what);
        }
    }

    /// What stands in for the game's pictures, terrains and models (`content/stand_ins.json`) is
    /// there, and stands in for something the game has. (The file itself is read with the content.)
    void check_stand_ins() {
        const std::string file = "content/stand_ins.json";
        if (!whole_ || !has(file) || lfs_.contains(file))
            return;
        const auto& lists = content().stood_in();
        const auto each = [&](const std::string& family, const auto& names, const auto& check) {
            for (const auto& [name, list] : names) {
                const std::string place = family + "." + name;
                check(place, name);
                for (const auto& shown : list.of)
                    check(place, shown);
            }
        };
        each("pictures", lists.pictures, [&](const std::string& place, const std::string& name) {
            const std::string path = "pictures/" + name + ".png";
            // (One that `check_pictures` decoded need not be again.)
            if (const auto known = facts_.find(path); known != facts_.end() && known->second)
                return;
            if (!lfs_.contains(vfs::normalise_path(path)) && !content().picture(name))
                add(file, place, core::tr("check.names_which_not_there_cannot", {path}));
        });
        each("terrains", lists.terrains, [&](const std::string& place, const std::string& name) {
            const std::string scene = std::string(gp::scenes_2d) + name + ".json";
            if (!has(scene) && !lfs_.contains(vfs::normalise_path(scene)))
                add(file, place, core::tr("check.names_which_not_there_add", {scene}));
            else
                check_scene(file, place, "of", name, true);
        });
        const auto& set = content().cockpit().scenery.models.set;
        const auto meshes = content().mesh_names(set);
        each("models", lists.models, [&](const std::string& place, const std::string& name) {
            if (std::ranges::find(meshes, name, &std::pair<std::string, int>::first) ==
                meshes.end())
                add(file, place,
                    core::tr("check.names_model_which_scenerys_set",
                             {name, set,
                              (meshes.empty()
                                   ? std::string()
                                   : core::tr("check.for_example", {meshes.front().first}))}));
        });
    }

    /// A scene a conversation names (`pan`: the speaker's flip-book; `terrain` and `ship_terrain`:
    /// the picture behind it) reads as the game reads it. Told in the reader's own words, which
    /// name the scene's file (and say when its picture is not one the scene takes), once for each
    /// scene.
    void check_scene(const std::string& file, const std::string& place, const std::string& key,
                     const std::string& name, bool terrain) {
        const std::string scene = std::string(gp::scenes_2d) + name + ".json";
        if (lfs_.contains(vfs::normalise_path(scene)) || !told_.insert(scene).second)
            return;
        if (!has(scene)) {
            add(file, place, core::tr("check.names_which_not_there", {key, scene}));
            return;
        }
        // (A speaker may be a sprite: it is read as the game reads one.)
        if (const auto text = read_text(dir_ / scene);
            !terrain && text && games::supply::is_sprite_scene(*text)) {
            if (games::room::is_model_speaker(*text))
                need_animation_format(core::tr("check.speaker_that_is_model", {scene}));
            if (lazy_->sprite_speaker(name))
                return;
            const auto fault = lazy_->sprite_speaker_fault(name);
            add_error(
                scene,
                core::error{core::errc::invalid,
                            fault.empty() ? core::tr("check.cannot_read_sprite_speaker") : fault});
            return;
        }
        if (terrain ? static_cast<bool>(lazy_->terrain(name))
                    : static_cast<bool>(lazy_->animation(name))) {
            if (!terrain)
                check_full_colour_speaker(scene);
            return;
        }
        const auto fault = terrain ? lazy_->terrain_fault(name) : lazy_->animation_fault(name);
        if (frames_told_.contains(scene) &&
            fault.find("is not wholly inside the picture") != std::string::npos)
            return; // (told, with the fix, by the check of the scene's frames)
        add_error(scene, core::error{core::errc::invalid,
                                     fault.empty() ? core::tr("check.cannot_read_scene") : fault});
    }

    /// The index of the conversations a game's `[program] conversations` names: a list of entries,
    /// each an object whose `graph` is a conversation of this folder.
    void check_conversation_index(const std::string& path, const json& in) {
        for (std::size_t i = 0; i < in.size(); ++i) {
            const std::string place = "entry " + std::to_string(i);
            if (!in[i].is_object()) {
                add(path, place, core::tr("check.not_object"));
                continue;
            }
            const auto graph = in[i].find("graph");
            if (graph == in[i].end() || !graph->is_string()) {
                add(path, place, core::tr("check.graph_must_name_conversation_folder"));
                continue;
            }
            if (!std::filesystem::exists(dir_ / "dialog" / (graph->get<std::string>() + ".json")))
                add(path, place,
                    core::tr("check.graph_names_dialog_json_which", {graph->get<std::string>()}));
            for (const char* key : {"pan", "terrain", "ship_terrain"})
                if (const auto name = in[i].find(key);
                    name != in[i].end() && name->is_string() && !name->get<std::string>().empty())
                    check_scene(path, place, key, name->get<std::string>(),
                                std::string(key) != "pan");
            if (const auto bin = in[i].find("bin"); bin != in[i].end() && bin->is_string())
                check_inserts(path, place, graph->get<std::string>(), bin->get<std::string>());
            if (const auto pan = in[i].find("pan"); pan != in[i].end() && pan->is_string())
                check_expressions(graph->get<std::string>(), pan->get<std::string>());
        }
    }

    /// The expressions the states of the conversation `graph` give the one it is with, who is the
    /// 3D model of the scene `pan`: the model has them. (One that is a sprite has no face; the
    /// model of a room the talk is shown in is known only as the game runs.)
    void check_expressions(const std::string& graph, const std::string& pan) {
        const std::string file = "dialog/" + graph + ".json";
        const auto scene = read_text(dir_ / (std::string(gp::scenes_2d) + pan + ".json"));
        const auto text = read_text(dir_ / file);
        const auto in = text ? json::parse(*text, nullptr, false) : json();
        if (!scene || !games::room::is_model_speaker(*scene) || !in.is_object())
            return;
        const auto parsed = games::dialog::parse_conversation(in);
        if (!parsed) // (told of with the conversation)
            return;
        const auto model = json::parse(*scene, nullptr, false)["sprite"].get<std::string>();
        for (const auto& [id, state] : parsed->states)
            if (!state.expression.empty() && state.speaker.empty() &&
                state.expression.find('{') == std::string::npos)
                if (const auto why = not_moved(model, state.expression, moved_kind::expression);
                    !why.empty() && told_.insert(file + " " + id + " " + model).second)
                    add_warning(file, "state '" + id + "'",
                                core::tr("check.speaker_has_no_expression", {why}));
    }

    /// Notes whom an entry of a list of conversations is with, and its graph.
    static void talking_to(const json& entry, std::set<int>& species, std::set<std::string>& names,
                           std::map<std::string, std::set<std::string>>& graphs) {
        std::string whose;
        if (const auto of = entry.find("species"); of != entry.end()) {
            if (!of->is_number_integer())
                return;
            species.insert(of->get<int>());
            whose = "species " + std::to_string(of->get<int>());
        } else if (const auto name = entry.find("name"); name != entry.end() && name->is_string()) {
            whose = name->get<std::string>();
            names.insert(whose);
        }
        if (const auto graph = entry.find("graph"); graph != entry.end() && graph->is_string())
            graphs[whose].insert(graph->get<std::string>());
    }

    /// Those the states of the conversation `graph` of this folder name as their speaker. (One with
    /// a "{name}" in it is known only as the game runs.)
    std::set<std::string> speakers_of(const std::string& graph) {
        std::set<std::string> out;
        const auto text = read_text(dir_ / "dialog" / (graph + ".json"));
        const auto in = text ? json::parse(*text, nullptr, false) : json();
        if (!in.is_object() || !in.contains("states") || !in["states"].is_object())
            return out;
        for (const auto& state : in["states"])
            if (const auto by = state.is_object() ? state.find("speaker") : state.end();
                state.is_object() && by != state.end() && by->is_string() &&
                by->get<std::string>().find('{') == std::string::npos)
                out.insert(by->get<std::string>());
        return out;
    }

    /// Each "{name}" the words of `bin` have that the conversation `graph` gives no insert for.
    void check_inserts(const std::string& path, const std::string& place, const std::string& graph,
                       const std::string& bin) {
        const std::string file = "dialog/" + graph + ".json";
        const auto text = read_text(dir_ / file);
        const auto in = text ? json::parse(*text, nullptr, false) : json();
        const auto said = lazy_->dialogue(bin);
        if (!in.is_object() || !said || !*said || !told_.insert(file + " " + bin).second)
            return;
        const auto given = in.find("inserts");
        std::set<std::string> missing;
        const auto look = [&](const std::string& words) {
            for (auto open = words.find('{'); open != std::string::npos;
                 open = words.find('{', open + 1)) {
                const auto close = words.find('}', open);
                if (close == std::string::npos)
                    return;
                const auto name = words.substr(open + 1, close - open - 1);
                if (!name.empty() && name != "pilot" &&
                    std::ranges::all_of(name,
                                        [](char c) {
                                            return (c >= 'a' && c <= 'z') ||
                                                   (c >= '0' && c <= '9') || c == '_';
                                        }) &&
                    (given == in.end() || !given->is_object() || !given->contains(name)))
                    missing.insert(name);
            }
        };
        const auto& words = **said;
        look(words.speaker);
        for (std::size_t n = 0; n < words.nodes.size(); ++n) {
            look(words.prose(n));
            for (const auto& answer : words.options(n))
                look(answer);
        }
        // (And the texts the lines of its states' lists show, which no node need name.)
        if (const auto states = in.find("states"); states != in.end() && states->is_object())
            for (const auto& state : *states)
                if (const auto list = state.is_object() ? state.find("list") : state.end();
                    state.is_object() && list != state.end() && list->is_array())
                    for (const auto& line : *list)
                        if (line.is_object() && line.contains("text") &&
                            line["text"].is_number_integer())
                            look(words.text_at(words.offset_of(line["text"].get<int>())));
        for (const auto& name : missing)
            add_warning(path, place, core::tr("check.words_have_no_insert", {bin, name, file}));
        // (And what the graph itself writes: who says a state's words, and their names.)
        missing.clear();
        if (const auto states = in.find("states"); states != in.end() && states->is_object())
            for (const auto& state : *states)
                for (const char* key : {"speaker", "expression"})
                    if (state.is_object() && state.contains(key) && state[key].is_string())
                        look(state[key].get<std::string>());
        if (const auto names = in.find("speakers"); names != in.end() && names->is_object())
            for (const auto& name : *names)
                if (name.is_string())
                    look(name.get<std::string>());
        for (const auto& name : missing)
            add_warning(path, place, core::tr("check.speakers_have_no_insert", {file, name}));
    }

    /// A conversation graph (`start`, `nodes`).
    void check_graph(const std::string& path, const json& in) {
        const auto parsed = games::dialog::parse_graph(in);
        if (!parsed) {
            add_error(path, parsed.error());
            return;
        }
        std::set<std::string> reached;
        std::vector<std::string> pending{parsed->start};
        while (!pending.empty()) {
            const auto id = pending.back();
            pending.pop_back();
            if (!reached.insert(id).second)
                continue;
            const auto* const node = parsed->find(id);
            if (!node)
                continue;
            if (!node->next.empty())
                pending.push_back(node->next);
            for (const auto& choice : node->choices)
                if (!choice.target.empty())
                    pending.push_back(choice.target);
        }
        for (const auto& [id, node] : parsed->nodes) {
            if (!reached.contains(id))
                add(path, "node '" + id + "'",
                    core::tr("check.cannot_reached_from_start_node", {parsed->start}));
            for (std::size_t i = 0; i < node.choices.size(); ++i)
                if (node.choices[i].target.empty())
                    add(path, core::tr("check.node_choice", {id, std::to_string(i + 1)}),
                        core::tr("check.has_no_target_choice_leads"));
        }
    }

    /// A conversation of states (`start` rules, `states`).
    void check_conversation(const std::string& path, const json& in) {
        const auto parsed = games::dialog::parse_conversation(in);
        if (!parsed) {
            add_error(path, parsed.error());
            return;
        }
        const auto& conversation = *parsed;
        for (auto& use : games::dialog::variable_uses(conversation))
            variable_uses_.emplace_back(path, std::move(use));
        const auto is_state = [&](const std::string& target) {
            return !target.empty() && target.front() != '$';
        };
        std::set<std::string> reached;
        std::vector<std::string> pending;
        for (const auto& rule : conversation.start)
            pending.push_back(rule.state);
        while (!pending.empty()) {
            const auto id = pending.back();
            pending.pop_back();
            if (!reached.insert(id).second)
                continue;
            const auto* const state = conversation.find(id);
            if (!state)
                continue;
            const auto go = [&](const std::string& target) {
                if (is_state(target))
                    pending.push_back(target);
            };
            for (const auto& branch : state->branches)
                go(branch.target);
            for (const auto& choice : state->choices)
                go(choice.target);
            for (const auto& line : state->list)
                go(line.choice.target);
            go(state->continue_to);
        }
        // (A script's answers may lead to any state.)
        const bool asks = std::ranges::any_of(conversation.states, [](const auto& one) {
            return std::ranges::any_of(one.second.list,
                                       [](const auto& line) { return !line.from.empty(); });
        });
        for (const auto& [id, state] : conversation.states) {
            const std::string where = "state '" + id + "'";
            if (!reached.contains(id)) {
                if (asks)
                    add_warning(path, where, core::tr("check.reached_by_script_alone"));
                else
                    add(path, where, core::tr("check.cannot_reached_from_start_rules"));
            }
            // (Whom a speaker written with a "{name}" is, and so its name, is known only as the
            // game runs: that the graph names any is all that can be asked.)
            const bool written = state.speaker.find('{') != std::string::npos;
            if (!state.speaker.empty() && !conversation.speakers.contains(state.speaker) &&
                (!written || conversation.speakers.empty()))
                add_warning(path, where, core::tr("check.speaker_has_no_name", {state.speaker}));
            if (!state.expression.empty())
                need_animation_format(core::tr("check.state_with_expression", {path, id}));
            bool from = false, sure = !state.choices.empty() || !state.continue_to.empty();
            for (const auto& line : state.list) {
                from |= !line.from.empty();
                sure |= line.from.empty() && line.when.empty();
                if (!line.from.empty() && !line.from.starts_with("mod."))
                    add_warning(path, where, core::tr("check.from_no_script", {line.from}));
            }
            if (from && !sure)
                add_warning(path, where, core::tr("check.no_answer_but_script"));
            const auto check = [&](const std::string& target, const std::string& at) {
                if (is_state(target) && !conversation.find(target))
                    add(path, "state '" + id + "'",
                        core::tr("check.leads_which_not_state", {at, target}));
            };
            for (std::size_t i = 0; i < state.choices.size(); ++i)
                check(state.choices[i].target, "choice " + std::to_string(i + 1));
        }
    }

    /// The conversations the list `index` gives to names alone, and to no species, each with its
    /// (first) name.
    std::map<std::string, std::string> graphs_of_names(const std::string& index) {
        std::map<std::string, std::string> out;
        const auto text = has(index) ? read_text(dir_ / index) : std::nullopt;
        const auto list = text ? json::parse(*text, nullptr, false) : json();
        if (!list.is_array())
            return out;
        std::set<int> species;
        std::set<std::string> names;
        std::map<std::string, std::set<std::string>> graphs; // (by whom each is with)
        for (const auto& entry : list)
            if (entry.is_object())
                talking_to(entry, species, names, graphs);
        for (const auto& name : names)
            for (const auto& graph : graphs[name])
                out.emplace(graph, name);
        for (const auto& [whose, given] : graphs)
            if (!names.contains(whose))
                for (const auto& graph : given)
                    out.erase(graph);
        return out;
    }

    /// The states that end the conversation: what of each is never used, and the actions of each
    /// that the end of a talk cannot carry out. (It opens one page at the most, the last one asked
    /// for.) `name` is the name the conversation belongs to, where it is with no species.
    void check_end_states(const std::string& path, const json& in, const std::string& name) {
        const auto parsed = games::dialog::parse_conversation(in);
        if (!parsed) // (told of with the conversation)
            return;
        const auto trades = [](const std::string& action) {
            return action == "trade" || action.starts_with("trade_special:");
        };
        const auto opens_page = [&](const std::string& action) {
            return trades(action) || action == "signal_colony_ship" || action.starts_with("room:");
        };
        /// The last of `actions` that opens a page (empty: none does).
        const auto page_of = [&](const std::vector<std::string>& actions) {
            const auto last = std::ranges::find_if(actions.rbegin(), actions.rend(), opens_page);
            return last == actions.rend() ? std::string() : *last;
        };
        for (const auto& [id, state] : parsed->states) {
            if (!state.ends)
                continue;
            const std::string where = "state '" + id + "'";
            std::string unused;
            for (const char* const key : {"node", "switch", "continue", "list", "choices"})
                if (in.at("states").at(id).contains(key))
                    unused += (unused.empty() ? "'" : ", '") + std::string(key) + "'";
            if (!unused.empty())
                add_warning(path, where, core::tr("check.end_state_never_uses", {unused, id}));
            for (const auto& action : state.enter_actions)
                if (!name.empty() && trades(action))
                    add_warning(path, where, core::tr("check.end_trade_of_name", {action, name}));
            const auto page = page_of(state.enter_actions);
            if (page.empty())
                continue;
            const auto last =
                std::ranges::find(state.enter_actions.rbegin(), state.enter_actions.rend(), page);
            for (auto before = std::next(last); before != state.enter_actions.rend(); ++before)
                if (opens_page(*before))
                    add_warning(path, where, core::tr("check.end_opens_one_page", {*before, page}));
            for (const auto& rule : parsed->on_end)
                if (const auto after = page_of(rule.actions); !after.empty())
                    add_warning(path, where,
                                core::tr(rule.when.empty() ? "check.end_rule_opens_page"
                                                           : "check.end_rule_may_open_page",
                                         {page, after}));
            // (And the page the choice that leads here asks for, which is dropped for this one.)
            const auto led_by = [&](const std::string& from,
                                    const games::dialog::conv_choice& choice) {
                if (choice.target != id)
                    return;
                if (const auto before = page_of(choice.actions); !before.empty())
                    add_warning(path, where,
                                core::tr("check.end_page_in_place", {page, before, from}));
            };
            for (const auto& [from, other] : parsed->states) {
                if (other.ends)
                    continue;
                for (const auto& choice : other.choices)
                    led_by(from, choice);
                for (const auto& line : other.list)
                    led_by(from, line.choice);
            }
        }
    }

    /// The star map in three dimensions: the format that brought it, and the keys of the flat map
    /// that it does not read.
    void check_star_map(const std::string& file, const json& in) {
        if (manifest_->format < gp::star_map_format)
            add(std::string(gp::manifest_file), "format",
                core::tr("check.packs_has_mode_space_which",
                         {file, std::to_string(gp::star_map_format)}));
        for (const char* key : {"eye", "steps"})
            if (in.contains(key))
                add_warning(file, key, core::tr("check.star_map_three_dimensions_mode"));
        if (in.contains("map") && in.at("map").is_object() && in.at("map").contains("dim"))
            add_warning(file, "map.dim", core::tr("check.star_map_three_dimensions_mode_space"));
        for (const int n : cluster_numbers_) {
            const std::string path = "clusters/" + std::to_string(n) + ".json";
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto cluster = lazy_->cluster(n);
            if (!cluster || !*cluster || (*cluster)->systems.size() < 2)
                continue;
            const auto& systems = (*cluster)->systems;
            if (std::ranges::all_of(systems,
                                    [&](const auto& one) { return one.z == systems.front().z; }))
                add_warning(path, "systems", core::tr("check.all_systems_have_same_height"));
        }
    }

    /// How the star map looks (`content/star_map.json`): the map it is for, the systems it
    /// names, its pictures and its colours.
    void check_star_map_look() {
        const std::string file(games::supply::star_map_path);
        if (!whole_ || !has(file) || lfs_.contains(file))
            return;
        const auto text = read_text(dir_ / file);
        const auto look = text ? games::supply::read_star_map_json(*text, file)
                               : core::result<games::supply::star_map_look>{};
        if (!text || !look)
            return; // (the game's own reader has told of it)
        const auto& layout = content().chart_layout();
        if (layout.mode != games::screens::chart_layout::mode_kind::space) {
            add_warning(file, "(file)", core::tr("check.file_not_used_says_how"));
            return;
        }
        if (layout.map && layout.map->dots && layout.map->dots->colour)
            add_warning("layouts/chart.json", "map.dots.colour",
                        core::tr("check.colour_not_used_because_says", {file}));
        std::set<std::string> systems;
        for (const int n : cluster_numbers_)
            if (!lfs_.contains(vfs::normalise_path("clusters/" + std::to_string(n) + ".json")))
                if (const auto cluster = lazy_->cluster(n); cluster && *cluster)
                    for (const auto& one : (*cluster)->systems)
                        systems.insert(small_letters(one.key()));
        const auto known = [&](const std::string& name, const std::string& place) {
            if (systems.contains(name))
                return;
            std::string all;
            for (const auto& one : systems)
                all += (all.empty() ? "" : ", ") + one;
            add(file, place, core::tr("check.pack_has_no_system_called", {name, all}));
        };
        for (const auto& [name, system] : look->systems)
            known(name, "systems." + name);
        std::map<std::pair<std::string, std::string>, std::size_t> joined;
        for (std::size_t i = 0; i < look->lines.list.size(); ++i) {
            const auto& line = look->lines.list[i];
            const std::string place = "lines.list[" + std::to_string(i) + "]";
            known(line.from, place + ".from");
            known(line.to, place + ".to");
            const auto [first, fresh] = joined.emplace(std::minmax(line.from, line.to), i);
            if (!fresh)
                add(file, place,
                    core::tr("check.line_between_given_already_lines",
                             {line.from, line.to, std::to_string(first->second)}));
        }
        check_star_map_room(file, *look, layout);
        check_star_map_picture(file, "dots.picture", look->dots.picture);
        for (const auto& [name, system] : look->systems)
            check_star_map_picture(file, "systems." + name + ".picture", system.picture);
        for (const auto& [name, system] : look->systems)
            if (system.colour &&
                look->shape_of(&system) == games::supply::star_map_look::shape::picture)
                add_warning(
                    file, "systems." + name + ".colour",
                    core::tr("check.colour_not_used_because_system",
                             {(system.picture.empty()
                                   ? core::tr("check.dots_gives_all_systems", {look->dots.picture})
                                   : "'" + system.picture + "'")}));
        if (look->lines.which == games::supply::star_map_look::which_lines::near)
            check_star_map_near_lines(file);
        check_star_map_colours(file, *look, layout);
    }

    /// The room left free at the view's edges leaves some for the map.
    void check_star_map_room(const std::string& file, const games::supply::star_map_look& look,
                             const games::screens::chart_layout& layout) {
        namespace star_map = games::screens::star_map;
        const auto& room = look.turn.room;
        const auto& v = layout.view;
        if (!room || star_map::leaves_a_map({v.x, v.y, v.width, v.height,
                                             static_cast<double>(layout.centre.x),
                                             static_cast<double>(layout.centre.y)},
                                            {room->sides, room->above, room->below}))
            return;
        const auto told = [](double units) {
            return std::to_string(std::max(0L, std::lround(units)));
        };
        add(file, "turn.room",
            core::tr("check.room_left_free_edges_leaves",
                     {told(v.width - 2 * room->sides), told(v.height - room->above - room->below),
                      std::to_string(v.width), std::to_string(v.height), told(v.width / 16.0),
                      told(v.height / 10.0), told(v.height / 18.0)}));
    }

    /// Lines between all systems one leg apart: in a large cluster they hide it, and take long.
    void check_star_map_near_lines(const std::string& file) {
        constexpr std::size_t most = 400;
        namespace common = games::common;
        const auto* const game = loaded_game();
        for (const int n : cluster_numbers_) {
            const auto name = "clusters/" + std::to_string(n) + ".json";
            if (lfs_.contains(vfs::normalise_path(name)))
                continue;
            const auto cluster = lazy_->cluster(n);
            if (!cluster || !*cluster)
                continue;
            const auto* const table = game && game->data().rules.journey_meetings
                                          ? game->data().encounters_of(n)
                                          : nullptr;
            auto systems = (*cluster)->systems;
            std::erase_if(systems, [](const auto& one) { return one.retired; });
            std::size_t lines = 0;
            for (std::size_t i = 0; i < systems.size(); ++i)
                for (std::size_t j = i + 1; j < systems.size(); ++j) {
                    const auto &a = systems[i], &b = systems[j];
                    const int far = common::system_distance(b.x - a.x, b.y - a.y, b.z - a.z);
                    const auto legs = table ? common::even_journey_legs(far, table->leg_length)
                                            : common::journey_legs(far);
                    lines += static_cast<std::size_t>(legs.size() <= 1);
                }
            if (lines > most)
                add_warning(
                    file, "lines.which",
                    core::tr("check.near_draws_lines_which_hide", {std::to_string(lines), name}));
        }
    }

    void check_star_map_picture(const std::string& file, const std::string& place,
                                const std::string& name) {
        const std::string path = "pictures/" + name + ".png";
        if (name.empty() || lfs_.contains(vfs::normalise_path(path)))
            return;
        if (!has(path)) {
            add(file, place, core::tr("check.pack_has_no_picture_add", {path}));
            return;
        }
        constexpr int most = 1024;
        const auto facts = facts_of(path);
        if (!facts)
            add(file, place, core::tr("check.picture_cannot_read_shaded_ball", {path}));
        else if (facts->width > most || facts->height > most)
            add_warning(
                file, place,
                core::tr("check.picture_pixels_much_larger_than",
                         {path, std::to_string(facts->width), std::to_string(facts->height)}));
    }

    /// The colours of a pack that is not in true colour, which are drawn in palette entries: each
    /// has one near it.
    void check_star_map_colours(const std::string& file, const games::supply::star_map_look& look,
                                const games::screens::chart_layout& layout) {
        const auto picture =
            layout.map ? facts_of("pictures/" + layout.map->picture + ".png") : std::nullopt;
        if (draws_own_colours() || !picture || !picture->pal)
            return;
        const auto near = [&](const std::string& place, const std::optional<content::rgb>& wanted) {
            if (!wanted)
                return;
            const auto& got = picture->pal->colors[render::nearest_entry(*picture->pal, *wanted)];
            const auto told = [](const content::rgb& c) {
                return "[" + std::to_string(c.r) + ", " + std::to_string(c.g) + ", " +
                       std::to_string(c.b) + "]";
            };
            constexpr double far = 60;
            if (std::hypot(got.r - wanted->r, got.g - wanted->g, got.b - wanted->b) > far)
                add_warning(
                    file, place,
                    core::tr("check.colour_drawn_nearest_256_colours", {told(*wanted), told(got)}));
        };
        near("names.colour", look.names.colour);
        near("names.chosen_colour", look.names.chosen_colour);
        near("course.colour", look.course.colour);
        if (look.grid.show)
            near("grid.colour", look.grid.colour);
        if (look.dust.count > 0)
            near("dust.colour", look.dust.colour);
        if (look.lines.which != games::supply::star_map_look::which_lines::none)
            near("lines.colour", look.lines.colour);
        for (std::size_t i = 0; i < look.lines.list.size(); ++i)
            near("lines.list[" + std::to_string(i) + "].colour", look.lines.list[i].colour);
        for (const auto& [name, system] : look.systems) {
            near("systems." + name + ".colour", system.colour);
            near("systems." + name + ".frame_colour", system.frame_colour);
        }
        near("dots.frame_colour", look.dots.frame_colour);
    }

    /// Which chart draws: the layout's `mode`, or without one the first the game allows (a map
    /// whose picture is there, the cockpit's chart, the list). Said when the mode asked for can
    /// never draw, and when the chart that draws is not the one the layout's keys suggest.
    void check_chart_mode() {
        const std::string file = "layouts/chart.json";
        if (!whole_ || !has(file) || lfs_.contains(file))
            return;
        const auto& listed = manifest_->subsystems;
        if (listed && std::ranges::find(*listed, std::string("chart")) == listed->end())
            return; // (the game has no chart)
        const auto text = read_text(dir_ / file);
        if (!text)
            return;
        const auto in = json::parse(*text, nullptr, false);
        if (in.is_discarded() || !in.is_object())
            return; // (the game's own reader has told of it)
        const bool gives_map = in.contains("map") && in.at("map").is_object();
        std::string map_picture;
        for (const char* const key : {"full_colour", "picture"}) // (either alone is the map's)
            if (gives_map && in.at("map").contains(key) && in.at("map").at(key).is_string())
                map_picture = in.at("map").at(key).get<std::string>();
        const std::string map_path = "pictures/" + map_picture + ".png";
        const bool map_exists = gives_map && !map_picture.empty() && has(map_path);
        const auto map_facts = map_exists ? facts_of(map_path) : std::nullopt;
        const bool has_cockpit = !content().cockpit().picture.empty();
        const std::size_t labels = content().screens().chart.labels.size();
        const bool cockpit_chart = has_cockpit && labels >= 4;
        // Why the cockpit's chart cannot draw, or nothing.
        const std::string no_cockpit =
            !has_cockpit ? core::tr("check.game_has_no_cockpit_content")
            : labels < 4
                ? core::tr("check.chart_labels_content_screen_words", {std::to_string(labels)})
                : std::string();
        // Why the map cannot draw, or nothing.
        const std::string no_map =
            !gives_map    ? core::tr("check.layout_has_no_map")
            : !map_exists ? core::tr("check.there_no_picture_pictures_png", {map_picture})
                          : std::string();
        if (map_facts && is_8_bit(map_facts->kind))
            check_picture_size(file, "map", map_path, content().chart_layout().space.width,
                               content().chart_layout().space.height);
        if (in.contains("mode") && in.at("mode").is_string()) {
            const auto mode = in.at("mode").get<std::string>();
            if (mode == "space")
                check_star_map(file, in);
            if ((mode == "map" || mode == "space") && !no_map.empty())
                add(file, "mode", core::tr("check.can_never_draw_list_drawn", {mode, no_map}));
            else if (mode == "cockpit" && !no_cockpit.empty())
                add(file, "mode", core::tr("check.cockpit_can_never_draw_list", {no_cockpit}));
            else if (mode == "plain" && !in.contains("plain") && in.contains("space") &&
                     in.at("space") != json::parse("[320, 200]"))
                add(file, "mode", core::tr("check.plain_draws_list_layout_has"));
            return;
        }
        // No mode: the chart is the first of the map, the cockpit's and the list that the game can
        // draw.
        const std::string drawn = map_exists      ? "map"
                                  : cockpit_chart ? core::tr("check.cockpits_chart")
                                                  : "list";
        // (A map writes the list's title and help and its journey lines, so its 'plain' is used.)
        if (in.contains("plain") && !map_exists && cockpit_chart)
            add(file, "plain",
                core::tr("check.never_drawn_cockpits_chart_draws", {std::to_string(labels)}));
        if (gives_map && !map_exists)
            add(file, "map",
                core::tr("check.cannot_drawn_draws_instead_leave",
                         {no_map, drawn, core::tr("check.give_picture")}));
        if (in.contains("cockpit") && !cockpit_chart && !gives_map)
            add(file, "cockpit",
                core::tr("check.places_cockpits_picture_cockpits_chart", {no_cockpit}));
    }

    // ---------------------------------------------------------------- what is said does not fit

    /// The path of the index of the conversations (`dialog/<name>.json`, from `[program]
    /// conversations`), empty if the pack names none.
    std::string conversation_index_path() const {
        games::hooks::game_data data;
        if (gp::apply_pack_options(data, *manifest_) && !data.program.conversations.empty())
            return "dialog/" + data.program.conversations + ".json";
        return {};
    }

    /// The text of a choice of a node (`left` or `right`): a label's number or its text.
    static std::string choice_text(const json& choice, const json& labels) {
        if (choice.is_string())
            return choice.get<std::string>();
        if (choice.is_number_integer() && labels.is_array() && choice.get<long long>() >= 0 &&
            static_cast<std::size_t>(choice.get<long long>()) < labels.size() &&
            labels[static_cast<std::size_t>(choice.get<long long>())].is_string())
            return labels[static_cast<std::size_t>(choice.get<long long>())].get<std::string>();
        return {};
    }

    /// The lines of a node's `prose`: a text (a line, or lines with carriage returns) or a list.
    static std::vector<std::string> prose_lines(const json& node) {
        std::vector<std::string> lines;
        const auto prose = node.find("prose");
        if (prose == node.end())
            return lines;
        if (prose->is_string()) {
            const std::string text = prose->get<std::string>();
            for (std::size_t from = 0;;) {
                const auto cut = text.find('\r', from);
                lines.push_back(
                    text.substr(from, cut == std::string::npos ? std::string::npos : cut - from));
                if (cut == std::string::npos)
                    break;
                from = cut + 1;
            }
        } else if (prose->is_array()) {
            for (const auto& line : *prose)
                if (line.is_string())
                    lines.push_back(line.get<std::string>());
        }
        return lines;
    }

    /// The font number each conversation's words are said in, by the path of the words file: the
    /// index gives a conversation's `font`, else it is the species' number less 2, as the game
    /// takes it. A words file the index does not name is said in the first font.
    std::map<std::string, int> talk_fonts_by_file() const {
        std::map<std::string, int> font_of;
        const std::string index = conversation_index_path();
        if (!index.empty() && has(index) && !lfs_.contains(index))
            if (const auto text = read_text(dir_ / index)) {
                const auto list = json::parse(*text, nullptr, false);
                for (const auto& entry : list.is_array() ? list : json::array()) {
                    if (!entry.is_object() || !entry.contains("bin") ||
                        !entry.at("bin").is_string())
                        continue;
                    const auto number = [&](const char* key, long long otherwise) {
                        const auto at = entry.find(key);
                        return at != entry.end() && at->is_number_integer() ? at->get<long long>()
                                                                            : otherwise;
                    };
                    font_of[entry.at("bin").get<std::string>()] =
                        static_cast<int>(number("font", number("species", 0) - 2));
                }
            }
        for (const auto& path : in_folder("words", ".json"))
            font_of.try_emplace(path, 0);
        return font_of;
    }

    /// What a speaker says and the choices of a conversation (the `words/` files of the game's
    /// conversations) against the translator's layout: the window the words are drawn in, from
    /// `text_x` to the window's right edge and down `text_depth`, in the species' font of the
    /// `talk` fonts; and the buttons' labels, each from where the layout starts it to the right
    /// edge of its place. The translator draws a line as it is given, so words wider than the
    /// window are cut off and lines past the window's depth are reached only by scrolling. Each is
    /// a warning: the game runs with them. Words the game puts into a line (the ship's name, a
    /// number) are not known and are measured as written; a game that centres its translator's
    /// words is measured from `text_x` all the same.
    void check_talk_text() {
        if (!whole_ || !numbers_read_)
            return;
        const auto& layout = content().translator().layout;
        if (!layout)
            return;
        const auto talk = content().fonts("talk");
        if (!talk || talk->empty())
            return;
        const auto body = content().fonts("body");
        const int right = layout->window.x + layout->window.w;
        const int depth = layout->text_depth;
        for (const auto& [path, font_number] : talk_fonts_by_file()) {
            if (!has(path) || lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            const auto in = json::parse(*text, nullptr, false);
            if (!in.is_object() || !in.contains("nodes") || !in.at("nodes").is_array())
                continue; // (not a conversation's words, or a reader has told of it)
            const auto& font = (*talk)[std::min<std::size_t>(
                static_cast<std::size_t>(std::max(font_number, 0)), talk->size() - 1)];
            const int pitch = std::max(1, font.rows_in_units());
            const json no_labels = json::array();
            const auto& labels = in.contains("labels") ? in.at("labels") : no_labels;
            std::size_t told = 0, more = 0;
            const auto warn = [&](const std::string& place, const std::string& what) {
                if (told++ < 12)
                    add_warning(path, place, what);
                else
                    ++more;
            };
            std::set<std::string> labels_told;
            const auto& nodes = in.at("nodes");
            for (std::size_t n = 0; n < nodes.size(); ++n) {
                const auto& node = nodes[n];
                if (!node.is_object())
                    continue;
                std::string at = "nodes[" + std::to_string(n) + "]";
                if (node.contains("name") && node.at("name").is_string())
                    at += " ('" + node.at("name").get<std::string>() + "')";
                const auto lines = prose_lines(node);
                for (std::size_t i = 0; i < lines.size(); ++i) {
                    const int wide = render::raster::text_width(font, lines[i]);
                    if (layout->text_x + wide > right)
                        warn(core::tr("check.prose_line", {at, std::to_string(i + 1)}),
                             core::tr("check.units_wide_talk_font_starts",
                                      {lines[i], std::to_string(wide),
                                       std::to_string(layout->text_x),
                                       std::to_string(layout->text_x + wide), std::to_string(right),
                                       std::to_string(layout->text_x + wide - right)}));
                }
                // (The translator draws lines from the top of the window and stops after the one
                // whose end is lower than `text_depth`: that many lines are shown, the rest are
                // reached by scrolling. A talk shown with captions has no such window: it wraps the
                // words itself and turns through all of them, two lines at a time.)
                const int shown = depth / pitch + 1;
                if (!layout->captions && static_cast<int>(lines.size()) > shown)
                    warn(core::tr("check.prose", {at}),
                         core::tr("check.lines_units_talk_font_window",
                                  {std::to_string(lines.size()), std::to_string(pitch),
                                   std::to_string(shown), std::to_string(depth),
                                   std::to_string(static_cast<int>(lines.size()) - shown)}));
                // The choices' labels against their buttons.
                if (!body || body->empty())
                    continue;
                const auto& label_font =
                    (*body)[layout->label_font == 1 ? std::min<std::size_t>(1, body->size() - 1)
                                                    : 0];
                for (const bool is_left : {true, false}) {
                    const auto side = node.find(is_left ? "left" : "right");
                    if (side == node.end() || !side->is_array())
                        continue;
                    for (std::size_t e = 0; e < side->size(); ++e) {
                        const int number =
                            (is_left ? layout->first_choice() : layout->first_button()) +
                            static_cast<int>(e);
                        if (number > layout->total_places() ||
                            static_cast<std::size_t>(number) > layout->places.size())
                            continue;
                        const auto& place = layout->places[static_cast<std::size_t>(number - 1)];
                        const std::string label = choice_text((*side)[e], labels);
                        if (label.empty() || !labels_told.insert(label).second)
                            continue;
                        const int x = is_left ? place.corner.x + layout->left_label.x
                                      : layout->right_label_dx
                                          ? place.corner.x + *layout->right_label_dx
                                          : layout->right_label_x;
                        const int wide = render::raster::text_width(label_font, label);
                        // (The button's picture is drawn at its own size from the place's corner:
                        // a picture narrower than the place ends sooner.)
                        const int cut_w =
                            is_left ? layout->button_cut.w
                                    : layout->right_button_cut.value_or(layout->button_cut).w;
                        const bool by_picture = place.corner.x + cut_w < place.right;
                        const int edge = by_picture ? place.corner.x + cut_w : place.right;
                        if (x + wide > edge)
                            warn(at + (is_left ? " left " : " right ") + std::to_string(e + 1),
                                 core::tr("check.label_units_wide_starts_x",
                                          {label, std::to_string(wide), std::to_string(x),
                                           std::to_string(x + wide),
                                           (by_picture ? core::tr("check.pictures_right_edge")
                                                       : core::tr("check.right_edge")),
                                           std::to_string(edge), std::to_string(x + wide - edge)}));
                    }
                }
            }
            if (more > 0)
                add_warning(path, "(file)",
                            core::tr("check.more_places_file_too_much", {std::to_string(more)}));
        }
    }

    // ------------------------------------------------------------ the system page's deposits

    /// The kinds of deposit a game's `rules/systems.json` names (the names in order, empty if it
    /// gives none), and its `places` (0 when it names none).
    std::pair<std::vector<std::string>, int> deposit_kinds_of_game() const {
        std::vector<std::string> names;
        int places = 0;
        if (!has("rules/systems.json") || lfs_.contains("rules/systems.json"))
            return {names, places};
        const auto text = read_text(dir_ / "rules/systems.json");
        if (!text)
            return {names, places};
        const auto in = json::parse(*text, nullptr, false);
        if (!in.is_object())
            return {names, places};
        if (const auto at = in.find("places"); at != in.end() && at->is_number_integer())
            places = static_cast<int>(std::clamp<long long>(at->get<long long>(), 0, 32));
        if (const auto kinds = in.find("kinds"); kinds != in.end() && kinds->is_array())
            for (const auto& kind : *kinds)
                names.push_back(kind.is_object() && kind.contains("name") &&
                                        kind.at("name").is_string()
                                    ? kind.at("name").get<std::string>()
                                    : std::string());
        return {names, places};
    }

    /// Whether the rectangles `a` and `b` (x, y, width, height) share any area.
    static bool overlap(const std::array<int, 4>& a, const std::array<int, 4>& b) {
        return a[0] < b[0] + b[2] && b[0] < a[0] + a[2] && a[1] < b[1] + b[3] && b[1] < a[1] + a[3];
    }

    static std::string rectangle(const std::array<int, 4>& r) {
        return "[" + std::to_string(r[0]) + ", " + std::to_string(r[1]) + ", " +
               std::to_string(r[2]) + ", " + std::to_string(r[3]) + "]";
    }

    /// The kinds of deposit the game names against the words the system page says them in
    /// (`system_page.deposit_kinds` of `content/screen_words.json`; a kind with none is shown as
    /// `TYPE n`), and where the page puts its status line against the places of the deposit list.
    void check_deposit_words() {
        if (!whole_ || !numbers_read_)
            return;
        const auto& listed = manifest_->subsystems;
        if (listed && std::ranges::find(*listed, std::string(games::common::owner_of_screen(
                                                     "system_view"))) == listed->end())
            return; // (the game leaves the system view out)
        const auto [kinds, places] = deposit_kinds_of_game();
        const auto& said = content().screens().system_page.deposit_kinds;
        for (std::size_t i = 0; i < kinds.size(); ++i)
            if (i >= said.size() || said[i].empty())
                add_warning("content/screen_words.json", "system_page.deposit_kinds",
                            core::tr("check.kind_rules_systems_json_has",
                                     {std::to_string(i), kinds[i], std::to_string(kinds.size())}));
        // The status line against the deposit list: where the pack lays the page out itself.
        if (!content().gives_system_view() || !body_ ||
            !gp::content_lacks(content(), "system_view").empty())
            return;
        const auto& view = content().system_view();
        const auto fonts = content().fonts("body");
        const content::font* const font =
            fonts && !fonts->empty()
                ? &(*fonts)[view.font == games::screens::system_view_layout::body_font::small
                                ? 0
                                : std::min<std::size_t>(1, fonts->size() - 1)]
                : &*body_;
        const auto& page = content().screens().system_page;
        const int high = std::max(1, font->rows_in_units());
        // (The longest the status can be: its words and the longest kind of place.)
        const std::string lead = page.status.empty() ? "STATUS: " : page.status;
        int status_wide = render::raster::text_width(*font, lead);
        for (const auto& word : page.kinds.empty()
                                    ? std::vector<std::string>{"HOME", "COLONY", "UNINHABITED"}
                                    : page.kinds)
            status_wide = std::max(status_wide, render::raster::text_width(*font, lead + word));
        const std::array<int, 4> status{view.status.x, view.status.y, status_wide, high};
        int cell_wide = render::raster::text_width(*font, core::tr("check.type_00"));
        for (const auto& word : said)
            cell_wide = std::max(cell_wide, render::raster::text_width(*font, word));
        cell_wide += render::raster::text_width(*font, page.mined_mark.empty() ? " (MINED)"
                                                                               : page.mined_mark);
        const int columns = std::max(1, view.deposits.columns);
        const int count = places > 0 ? places : 11;
        for (int i = 0; i < count; ++i) {
            const std::array<int, 4> cell{
                view.deposits.first.x + (i % columns) * view.deposits.across,
                view.deposits.first.y + (i / columns) * view.deposits.down, cell_wide, high};
            if (!overlap(status, cell))
                continue;
            add_warning("layouts/system_view.json", "status",
                        core::tr("check.status_line_x_y_width",
                                 {rectangle(status), std::to_string(i + 1), rectangle(cell),
                                  std::to_string(count), std::to_string(columns)}));
            break;
        }
    }

    // ------------------------------------------------------------------ files no run reads

    /// Whether `path` is a file of the author's own work, which the game never asks for.
    static bool is_workfile(const std::string& path) {
        for (const std::string_view folder : {"tests/", "tools/", "recordings/", "docs/"})
            if (path.starts_with(folder))
                return true;
        // (The kept copy of the version something was taken over or copied from.)
        if (path.ends_with(".json.base"))
            return true;
        // (What the pack's own data files are judged by.)
        if (games::supply::is_data_schema(path))
            return true;
        // (A Tiled map a room's set file is imported from: the game reads the set file.)
        // (The files its tilesets name are left out by `check_unused`.)
        if (path.ends_with(".tmj") &&
            (path.starts_with("rooms/") || path.find("/rooms/") != std::string::npos))
            return true;
        std::string lower = path;
        std::ranges::transform(lower, lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        for (const std::string_view name :
             {"readme.md", "license", "licence", "assets.toml", "notices.md", "changelog.md"})
            if (lower == name)
                return true;
        // (A licence beside a font or a picture, in any folder: LICENSE-DejaVu.txt, licence.md.)
        const auto base =
            lower.substr(lower.rfind('/') == std::string::npos ? 0 : lower.rfind('/') + 1);
        return base.starts_with("license") || base.starts_with("licence");
    }

    /// With `--unused`: the pack's files that none of the runs whose traces are given read, as
    /// warnings (a trace is what `starspeed --trace-files` writes: one request to a line, the
    /// place it was found, a tab and the file's path in lower case). A file is read by a run that
    /// asked for it; the author's own files (the README, the licences, the ledger, `tests/`,
    /// `tools/`, `recordings/` and `docs/`) are not the game's and are left out.
    void check_unused() {
        std::set<std::string> read;
        for (const auto& trace : options_.traces) {
            const auto text = read_text(trace);
            if (!text) {
                add(trace.generic_string(), "(file)", core::tr("check.trace_run_cannot_read"));
                continue;
            }
            std::istringstream lines(*text);
            for (std::string line; std::getline(lines, line);) {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                const auto tab = line.find('\t');
                if (tab != std::string::npos)
                    read.insert(vfs::normalise_path(line.substr(tab + 1)));
            }
        }
        if (read.empty())
            return;
        // (What the tilesets of the pack's Tiled maps name is what the maps are drawn with.)
        for (const auto& name : names_) {
            if (!name.ends_with(".tmj") || !is_workfile(name))
                continue;
            const auto map = read_text(dir_ / name);
            if (!map)
                continue;
            for (const auto& file : tileset_files(*map, (dir_ / name).parent_path(), dir_))
                read.insert(vfs::normalise_path(file.lexically_normal()
                                                    .lexically_relative(dir_.lexically_normal())
                                                    .generic_string()));
        }
        const auto schema_of_a_mod = [&](const std::string& name) {
            return std::ranges::any_of(mod_dirs_, [&](const auto& mod) {
                return name.starts_with(mod.second + "/") &&
                       games::supply::is_data_schema(name.substr(mod.second.size() + 1));
            });
        };
        for (const auto& name : names_) {
            if (is_workfile(name) || schema_of_a_mod(name) ||
                lfs_.contains(vfs::normalise_path(name)) ||
                read.contains(vfs::normalise_path(name)))
                continue;
            add_warning(name, "(file)",
                        core::tr("check.no_run_read_file_given",
                                 {std::to_string(options_.traces.size()),
                                  (options_.traces.size() > 1 ? core::tr("check.traces")
                                                              : core::tr("check.trace"))}));
        }
    }

    /// The problems, once each, in the order they were found; those of a file that is an LFS
    /// pointer are only that.
    std::vector<problem> finish() {
        std::vector<problem> out;
        for (const auto& p : found_) {
            if (lfs_.contains(vfs::normalise_path(p.file)) && p.what != "LFS pointer, not the file")
                continue;
            if (std::ranges::find(out, p) == out.end())
                out.push_back(p);
        }
        return out;
    }
};

} // namespace

struct encounter_checker::held {
    checker rules;
    encounter_facts facts;
};

encounter_checker::encounter_checker(const fs::path& dir) : held_(new held{checker(dir, {}), {}}) {
    held_->facts = held_->rules.prepare_encounters();
}

encounter_checker::~encounter_checker() = default;

const encounter_facts& encounter_checker::facts() const {
    return held_->facts;
}

std::vector<body_fact> encounter_checker::bodies(const std::string& system,
                                                 const body_places& moved) {
    return held_->rules.bodies_for(system, moved);
}

std::vector<problem> encounter_checker::check(const std::string& path, std::string_view text) {
    return held_->rules.check_one_encounter(path, text);
}

std::vector<problem> check_pack(const fs::path& dir) {
    return checker(dir, {}).run();
}

std::vector<problem> check_pack(const fs::path& dir, const check_options& options) {
    return checker(dir, options).run();
}

} // namespace starspeed::tools::pack
