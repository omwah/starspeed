// `starspeed-pack check`: a pack judged by the readers the game uses, and by what the game would
// find only later.
#include "audio/cue_map.h"
#include "audio/mt32_music.h"
#include "content/content.h"
#include "content/convert.h"
#include "core/json_fault.h"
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
#include "games/common/screens/form_json.h"
#include "games/common/screens/scenery_bodies.h"
#include "games/common/screens/star_map_view.h"
#include "games/common/screens/system_view_layout.h"
#include "games/common/screens/trade_lines.h"
#include "games/common/screens/trade_page_record.h"
#include "games/common/screens/wide_fight_parts.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence.h"
#include "games/common/supply/picture_words.h"
#include "games/common/trade/item_table.h"
#include "games/common/ui/ui.h"
#include "games/wide/combat/wide_species.h"
#include "games/wide/pack/json_kinds.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_front_end.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_module.h"
#include "games/wide/pack/window_layout_json.h"
#include "games/wide/pack/withheld_screens.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/present/surface_looks.h"
#include "games/wide/room/room_base.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_particles.h"
#include "games/wide/room/room_script.h"
#include "games/wide/room/room_set.h"
#include "games/wide/room/room_state.h"
#include "games/wide/room/window_glass.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "games/wide/scene3d/scene3d_script.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/screens/wide_fight_parts_maker.h"
#include "games/wide/supply/body_layout_json.h"
#include "games/wide/supply/boxes_layout_json.h"
#include "games/wide/supply/cinematic_layout_json.h"
#include "games/wide/supply/encounter_base.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/mesh_content.h"
#include "games/wide/supply/place_encounter_json.h"
#include "games/wide/supply/ports_json.h"
#include "games/wide/supply/sprite_ase.h"
#include "games/wide/supply/sprite_json.h"
#include "games/wide/supply/star_map_json.h"
#include "games/wide/supply/textures_json.h"
#include "games/wide/supply/trade_refusals_json.h"
#include "input/recording.h"
#include "pack/pack_tool.h"
#include "pack/palettes.h"
#include "pack/tiled_tiles.h"
#include "render/pattern.h"
#include "render/raster.h"
#include "vfs/vfs.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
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

using texture_look_of = games::supply::texture_look;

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
            add(dir_.generic_string(), "(directory)", "is not a directory");
            return found_;
        }
        list_files();
        mount();
        check_manifest();
        if (manifest_) {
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
            check_textures();
            check_even_light_format();
            check_glass_format();
            check_cues();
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
            check_forms();
            check_benchmarks();
            check_dialogs();
            check_palettes();
            check_sizes();
            check_trade_cuts();
            check_talk_cuts();
            check_talk_text();
            check_deposit_words();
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
    bool numbers_read_ = false; ///< the numbers and the list of items were read, so the content is whole
    /// The game's list of items (when the numbers were read): a page of one page has a heading for each family.
    std::shared_ptr<const games::trade::item_table> items_;
    int component_places_ = 0, resource_places_ = 0; ///< the places a side of a table has, by the rules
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
    /// MIDI files for the MT-32 that were checked, with how long each plays once in nanoseconds
    /// (none for one that cannot be read)
    std::map<std::string, std::optional<std::uint64_t>> songs_told_;
    std::set<std::string> told_; ///< pictures a problem has been told of, so that it is told once
    std::set<std::string> frames_told_; ///< scenes whose frame outside the picture has been told
    /// How the conversations use each variable, by the file of each use (judged once all are read).
    std::vector<std::pair<std::string, games::dialog::variable_use>> variable_uses_;
    bool reference_read_ = false;
    std::optional<std::pair<std::string, content::palette>> reference_; ///< the pack's palette
    /// The pack's palette, as the sprites of Aseprite files are held to it.
    std::optional<games::supply::game_palette> sprite_palette_;
    /// The game as the launcher loads it, its scripts and bundled mods with it (`loaded_game`),
    /// with the files and the mods it was loaded from.
    std::unique_ptr<vfs::vfs> game_files_;
    ext::player_mods game_mods_;
    std::unique_ptr<games::host::game_host> game_;
    bool game_tried_ = false;
    bool modules_told_ = false; ///< `check_game_files` has told what loading the modules said
    /// The content of the game's files as the launcher mounts them (`loaded_game`).
    std::unique_ptr<games::supply::content_source> merged_;

    /// Whether the game draws a picture of this kind where it asks for an 8-bit picture (the chart's map, a
    /// system's picture): any picture of 8-bit entries is, with a palette or without one (a grey picture).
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
            const auto inner = what.starts_with("is not JSON") ? std::string::npos : what.find(": ");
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
                add(where, "(file)", "cannot be read");
                continue;
            }
            const auto mod = ext::parse_manifest(*text);
            if (!mod) {
                add_error(where, mod.error());
                continue;
            }
            mod_dirs_[mod->id] = manifest_->bundled_mods[i];
            if (!ids.insert(mod->id).second)
                add(where, "id",
                    "'" + mod->id + "' is the id of the pack or of another of its mods");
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
        // (A game with fights and a ship flies its fights only with a table of launched craft: with none, every fight
        // is refused at the moment it is asked for, and nothing else says why.)
        // (A pack on the pack module that does not list its subsystems has all of them, but only one that
        // gives the rules of a ship is taken to fly: the others are charts and trade. A pack on a module
        // of the program has that module's table of craft.)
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
                    "a game with 'fights' and 'ship' needs at least one kind of launched craft here (a craft the "
                    "ship never launches will do), or no fight can be made");
            // (A game made of files flies its fights in the wide world only: without it no cockpit
            // is made.)
            if (has_part("fights") && has_part("ship") &&
                data.fight_world.world != games::combat::fight_world::kind::wide)
                add("rules/fight_world.json", "world",
                    "a game with 'fights' and 'ship' flies them in the wide world only: give this "
                    "file with \"world\": \"wide\", or no fight and no cockpit can be made");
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
            add("fonts/body.json", "(file)",
                "the pack has no 'body' font, which all the game's words are drawn in");
        } else if (auto fonts = lazy_->fonts("body"); fonts) {
            // (The game takes its message font from the first of the list and its body font from
            // the second, which is the one its menus and sequences are drawn in.)
            if (fonts->size() < 2)
                add("fonts/body.json", "(file)",
                    "the 'body' font must list two fonts: the first for messages, the second for "
                    "the game's words");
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
        return code == 32 ? "' ' (the space)" : "code " + std::to_string(code);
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
                const std::size_t at = static_cast<std::size_t>(y) *
                                           static_cast<std::size_t>(image->width) +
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
                which += " and " + std::to_string(cut.size() - named) + " more";
            const int line = height + descender, new_height = lowest + 1;
            const int new_descender = std::max(0, line - new_height);
            const int new_line = new_height + new_descender;
            std::string where = "the font of " + atlas;
            // (Entries of one picture that measure it differently are told apart by their place
            // in the file; entries that measure alike are one fault, which `finish` joins.)
            const bool differs = std::ranges::any_of(list, [&](const auto& other) {
                return other.is_object() && other.value("atlas", std::string()) == atlas &&
                       other != measures;
            });
            if (differs)
                where += " (entry " + std::to_string(entry) + " of " + std::to_string(list.size()) +
                         " in the file)";
            add(path, where,
                std::to_string(cut.size()) + " glyph" + (cut.size() > 1 ? "s have" : " has") +
                    " ink below its 'height' of " + std::to_string(height) +
                    " rows, which is not drawn (rows count from 0 at the top of a glyph's "
                    "cell): " +
                    which +
                    ". The game draws only the first 'height' rows of a "
                    "glyph, rows 0-" +
                    std::to_string(height - 1) + " here" +
                    (descender > 0 ? "; the " + std::to_string(descender) +
                                         " 'descender' rows only add to the height of a line"
                                   : std::string()) +
                    (past ? (descender > 0 ? ", and rows from " : "; rows from ") +
                                std::to_string(line) +
                                " on ('height' + 'descender') are not even read"
                          : std::string()) +
                    ". Set 'height' to " + std::to_string(new_height) + " and 'descender' to " +
                    std::to_string(new_descender) +
                    " (every glyph is then drawn whole and a line " +
                    (new_line > line ? "grows from " + std::to_string(line) + " to " +
                                           std::to_string(new_line) + " rows"
                                     : "is as high as it was, " + std::to_string(line) + " rows") +
                    "), or redraw the glyphs in the rows that are drawn");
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
            if (const auto image = formats::decode_png(*bytes); !image)
                add(path, "(file)", image.error().message);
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
                add(path, "(file)", "a cluster's file is named by its number (clusters/1.json)");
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
                        "species " + std::to_string(system.species) +
                            " has no entry in 'symbols' of content/world_names.json: the list is "
                            "indexed by species number from 0, so it needs at least " +
                            std::to_string(system.species + 1) + " entries and has " +
                            std::to_string(symbols.size()) +
                            "; give entries up to the highest species a system names (" +
                            std::to_string(highest_species(**cluster)) +
                            " here), or leave 'symbols' out");
            }
        }
        if (cluster_numbers_.empty())
            add("clusters/1.json", "(file)",
                "the pack has no cluster, and a game needs one to start");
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
                            add_warning("prices.json", at,
                                        "does nothing, because the " + people->name +
                                            " do not trade '" + id +
                                            "' on that side; give it a "
                                            "price under \"price\" to have it traded here");
                        else if (price + by < 1 || price + by > trade::largest_price)
                            add_warning(
                                "prices.json", at,
                                "would make the price " + std::to_string(price + by) +
                                    ", and a price is from 1 to " +
                                    std::to_string(trade::largest_price) + ", so it is held to " +
                                    (price + by < 1 ? std::string("1")
                                                    : std::to_string(trade::largest_price)));
                    }
            }
        }
    }

    /// The game's own data files (`species.json`, `clusters.json`, `encounters.json`,
    /// `prices.json`, `talk_prices.json`, `game.json`), read as the launcher reads them, and the
    /// game's modules loaded over them (which finds a name the data gives that nothing in the
    /// program answers to).
    void check_game_files() {
        constexpr std::array<std::string_view, 6> data_files{
            "species.json",  "clusters.json",     "encounters.json",
            "prices.json",   "talk_prices.json",  "game.json"};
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
        // Every species a cluster's system names is one the game has (0 is no one, 1 the player's people).
        const auto& known = host->data();
        ship_layout_ = known.ship_layout;
        fight_world_ = known.fight_world;
        for (const auto& traits : known.species_list)
            species_named_.insert(traits.name);
        for (const auto& file : known.program_files)
            add_warning(file, "(file)",
                        "the pack has no such file, so the program's own copy of it is used");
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
                        "species " + std::to_string(number) +
                            " is not one of the species of species.json (0 is no one, 1 is the player's people)");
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
                            "the pack has no encounter " + file_of(one.improves) +
                                ", so this file stands in for nothing and plays as an encounter "
                                "of its own, under the name '" + one.improves +
                                "'. Name the encounter it was copied from, by its file without "
                                ".json, or leave 'improves' out.");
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
                add(path, "'at'",
                    "no system of the pack is called '" + system +
                        "', so the encounter would never happen. Use a system's name exactly "
                        "as the pack's clusters spell it, for example \"Margin\".");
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
                    has.empty()
                        ? "the pack's scenery shows no bodies at '" + system +
                              "', so there is nothing to move. A system's bodies come from "
                              "'scenery' of content/cockpit.json, which needs 'models' with a "
                              "place for the system, and 'bodies'."
                        : "the system '" + system + "' has no " + id + ". Its bodies are: " + has +
                              ".");
                continue;
            }
            const auto units = static_cast<long long>(far_from(place));
            if (units <= body->radius) {
                const std::string said =
                    "at '" + system + "' the body is put over where the ship arrives: it is " +
                    std::to_string(units) + " units from the middle of the space and " +
                    std::to_string(body->radius) + " units in radius. Put it farther off.";
                // (A second body with hit boxes may leave the middle of its sphere open.)
                if (id == "sys.second")
                    add_warning(path, where, said);
                else
                    add(path, where, said);
            }
            if (sky_too_far(system, id, units, body->radius))
                add(path, where,
                    "at '" + system +
                        "' the body is too far off: at its true size (the scenery's 'sky') it "
                        "would have to stand farther than the sky reaches. Put it nearer.");
            for (const auto& other : there)
                if (other.id != id && (!moved.contains(other.id) || other.id < id) &&
                    far_from(place, other.place) < static_cast<double>(body->radius + other.radius))
                    add_warning(path, where,
                                "at '" + system + "' the body lies in " + other.id +
                                    ". Move them at least " +
                                    std::to_string(body->radius + other.radius) + " units apart.");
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
            [&c](std::string_view name) { return c.mesh_names(name); }});
        for (const auto& name : lighting->own_light) {
            const auto colon = name.find(':');
            const std::string set = name.substr(0, colon), entry = name.substr(colon + 1);
            const std::string file(games::supply::lighting_path);
            if (!c.has_models(set))
                add(file, "own_light",
                    "'" + name + "' names the set '" + set + "', which the game has not (models/" +
                        set + ".json, or a fleet of its species). Name a model as <set>:<mesh>, "
                              "for example ships:far_world.");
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
                patterns.emplace(name,
                                 std::make_shared<const render::pattern>(std::move(*made)));
            }
        if (total > games::supply::most_texture_bytes)
            add(file, "textures",
                "The textures take " + std::to_string(total >> 20) +
                    " MiB together with their smaller copies. A pack's may take 64 MiB. Make some "
                    "of them smaller, for example 256 x 256 pixels in place of 512 x 512, which "
                    "takes a quarter.");
        for (const auto& path : in_folder("textures", ".png"))
            if (const auto stem = fs::path(path).stem().string(); !list.contains(stem))
                add_warning(path, "(file)",
                            "The picture is not in " + file +
                                ", so no model can wear it. List it there as '" + stem +
                                "', or leave the file out of the pack.");
        const std::string looks_file(games::supply::looks_path);
        const auto bytes = files_.exists(looks_file)
                               ? files_.read(looks_file)
                               : core::result<core::byte_vector>(core::fail(
                                     core::errc::not_found, "there are no looks"));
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
            need_textures_format(looks_file + " with textures");
        for (const auto& name : models)
            check_dress(looks_file, name, *looks, list, patterns);
        for (const auto& [name, entry] : list)
            if (!worn.contains(name))
                add_warning(file, "'" + name + "'",
                            "No model wears this texture. Name it in " + looks_file +
                                ", or leave it out of the pack.");
    }

    /// A pack with evenly lit meshes, or textures stronger than 100 per cent, says the format that
    /// brought them.
    void check_even_light_format() {
        if (!manifest_ || manifest_->format >= gp::even_light_format)
            return;
        const auto need = [&](const std::string& what) {
            add(std::string(gp::manifest_file), "format",
                "This pack has " + what + ", which needs pack format " +
                    std::to_string(gp::even_light_format) +
                    ", but game.toml asks for an earlier format or for none. Set format = " +
                    std::to_string(gp::even_light_format) +
                    ", so that an earlier starspeed says that it needs a newer one.");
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
                        need(path + " with 'smooth' on the mesh '" + entry.name + "'");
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
            need(looks_file + " with a texture's 'strength' above 100 on '" + *models.begin() +
                 "'");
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
                        "This pack has " + file + " with 'glass' on '" + name +
                            "', which needs pack format " + std::to_string(gp::glass_format) +
                            ", but game.toml asks for an earlier format or for none. Set format "
                            "= " +
                            std::to_string(gp::glass_format) +
                            ", so that an earlier starspeed says that it needs a newer one.");
                    return;
                }
    }

    /// A pack that has textures says the format that brought them.
    void need_textures_format(const std::string& what) {
        if (manifest_ && manifest_->format < gp::textures_format)
            add(std::string(gp::manifest_file), "format",
                "This pack has " + what + ", which needs pack format " +
                    std::to_string(gp::textures_format) +
                    ", but game.toml asks for an earlier format or for none. Set format = " +
                    std::to_string(gp::textures_format) +
                    ", so that an earlier starspeed says that it needs a newer one.");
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
                "The texture's picture " + path + " is not in the pack. Add the file, or take '" +
                    name + "' out of the list.");
            return std::nullopt;
        }
        const auto bytes = files_.read(path);
        const auto image = bytes ? formats::decode_png(*bytes) : std::unexpected(bytes.error());
        const auto rgba = image ? games::supply::texture_pixels(*image) : std::unexpected(image.error());
        if (!rgba) {
            add(path, "(file)", rgba.error().message);
            return std::nullopt;
        }
        auto made = render::make_pattern(*rgba, entry.kind);
        if (!made) {
            add(path, "(file)", "The texture cannot be used: " + made.error().message + ".");
            return std::nullopt;
        }
        if (entry.kind == render::pattern::kind::detail) {
            if (render::has_colour(*rgba))
                add(path, "(file)",
                    "The texture is of the kind \"detail\", which is made of greys, and the "
                    "picture has colours. Make it grey (red, green and blue the same in each "
                    "pixel), or give it the kind \"colour\".");
            if (const double off = render::grey_balance(*rgba);
                std::abs(off) > render::grey_balance_most)
                add(path, "(file)",
                    "The greys of the picture are " + std::to_string(std::lround(off + 128)) +
                        " on the whole. A texture of the kind \"detail\" changes nothing where it "
                        "is 128, so its mean must be near that, from 104 to 152. Make the "
                        "picture " +
                        (off > 0 ? "darker." : "lighter."));
        }
        if (entry.kind != render::pattern::kind::mark && !made->round && !joins(*rgba))
            add_warning(path, "(file)",
                        "The picture's opposite edges do not join, so a line will show at each "
                        "repeat. Draw it so that it goes on from its right edge to its left one, "
                        "and from its bottom to its top.");
        return std::move(*made);
    }

    /// Whether a picture's opposite edges differ no more than its neighbouring rows and columns
    /// do (by some room).
    static bool joins(const content::image& rgba) {
        const auto differ = [&](int x0, int y0, int x1, int y1) {
            const auto at = [&](int x, int y) {
                return rgba.pixels.data() + (static_cast<std::size_t>(y) *
                                                 static_cast<std::size_t>(rgba.width) +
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
    void check_dress(const std::string& file, const std::string& name,
                     const games::supply::model_looks& looks,
                     const games::supply::texture_list& list,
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
                whose + "there is no texture '" + texture + "' in " +
                    std::string(games::supply::textures_path) + ". It has: " +
                    (names.empty() ? "none" : names) + ".");
            return false;
        };
        const auto laid = [&](const std::string& key, const std::string& whose,
                              const texture_look& look) {
            if (look.texture.empty() || !has_texture(key, whose, look.texture))
                return;
            if (list.at(look.texture).kind == kind::mark) {
                add(file, key,
                    whose + "the texture '" + look.texture +
                        "' is of the kind \"mark\", which is laid once at a place. Put it in "
                        "'marks', or name one of the kind \"detail\" or \"colour\" here.");
                return;
            }
            const auto at = patterns.find(look.texture);
            if (at == patterns.end() || !look.lay)
                return;
            const bool round = *look.lay == texture_look::way::round ||
                               *look.lay == texture_look::way::sun;
            if (round != at->second->round)
                add(file, key,
                    whose + "the texture '" + look.texture + "' " +
                        (round ? "is one square picture, and the 'lay' \"round\" or \"sun\" "
                                 "needs six squares one under another, for example 256 x 1536 "
                                 "pixels."
                               : "is six squares one under another, for a round body. Give it "
                                 "the 'lay' \"round\" or \"sun\", or leave 'lay' out."));
        };
        const std::string whose = "'" + name + "': ";
        for (const auto& [part, look] : dress.parts)
            laid("parts", whose + "the part '" + part + "': ", look);
        for (std::size_t n = 0; n < dress.areas.size(); ++n)
            laid("areas", whose + "entry " + std::to_string(n + 1) + ": ", dress.areas[n].look);
        for (std::size_t n = 0; n < dress.marks.size(); ++n) {
            const auto of = whose + "entry " + std::to_string(n + 1) + ": ";
            const auto& texture = dress.marks[n].texture;
            if (has_texture("marks", of, texture) && list.at(texture).kind != kind::mark)
                add(file, "marks",
                    of + "the texture '" + texture +
                        "' is not of the kind \"mark\". Name one that is, or give it that kind in " +
                        std::string(games::supply::textures_path) + ".");
        }
        const auto found = models_named(name);
        if (found.empty()) {
            add(file, "textures",
                "'" + name +
                    "' is not the name of a model the game has. Name a mesh of one of its sets, "
                    "for example tug or ships:tug.");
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
        const auto meshes = game_content().meshes(set);
        if (!meshes || !*meshes)
            return;
        const auto at = std::ranges::find((*meshes)->models, mesh,
                                          &games::supply::mesh_model_entry::name);
        if (at == (*meshes)->models.end())
            return;
        const std::string whose = "'" + name + "': ";
        const bool ball = is_ball(set, mesh);
        if (ball) {
            if (!dress.marks.empty() || !dress.areas.empty())
                add(file, dress.marks.empty() ? "areas" : "marks",
                    whose + set + ":" + mesh +
                        " is drawn as a smooth ball, which can wear no markings or areas, only one "
                        "round texture on the part 'all'.");
            for (const auto& [part, look] : dress.parts) {
                const auto pattern = patterns.find(look.texture);
                if (part != games::supply::all_parts ||
                    (pattern != patterns.end() && !pattern->second->round))
                    add(file, "parts",
                        whose + set + ":" + mesh +
                            " is drawn as a smooth ball. Give it a texture of six squares on the "
                            "part 'all', for example {\"all\": {\"texture\": \"cloud_round\"}}.");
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
                of + (lamps.contains(part)
                          ? "the part '" + part + "' is a lamp, which wears no texture."
                          : "the model has no part '" + part + "'.") +
                    " The parts of " + set + ":" + mesh + " that can wear one are: " +
                    (names.empty() ? "none" : names) + ".");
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
                            of + "one repeat of '" + look.texture + "' covers " + short_of(size) +
                                " units of a model " + short_of(length) +
                                " units long, so it is repeated so often that it will look like "
                                "noise or not show. Give a greater 'size', for example " +
                                short_of(length / 16) + ".");
        };
        for (const auto& [part, look] : dress.parts) {
            const auto of = whose + "the part '" + part + "': ";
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
        const auto done = games::present::dress_model(
            model, dress, 1.0f, [&](const std::string& texture) {
                const auto one = patterns.find(texture);
                return one == patterns.end()
                           ? games::present::found_texture{}
                           : games::present::found_texture{one->second, list.at(texture).size};
            });
        for (std::size_t n = 0; n < done.marked.size(); ++n)
            if (!done.marked[n] && patterns.contains(dress.marks[n].texture) &&
                list.at(dress.marks[n].texture).kind == render::pattern::kind::mark)
                add(file, "marks",
                    whose + "entry " + std::to_string(n + 1) + ": the marking '" +
                        dress.marks[n].texture + "' falls on no face of " + set + ":" + mesh +
                        ". Its 'at' must be on the surface, or nearer to it than the marking's "
                        "longer side, and 'facing' the way that surface looks. The model reaches "
                        "from [" +
                        short_of(-hi[0]) + ", " + short_of(lo[2]) + ", " + short_of(lo[1]) +
                        "] to [" + short_of(-lo[0]) + ", " + short_of(hi[2]) + ", " +
                        short_of(hi[1]) + "] (right, ahead, up).");
            else if (done.marked[n] && !done.shown[n])
                add_warning(file, "marks",
                            whose + "entry " + std::to_string(n + 1) + ": the marking '" +
                                dress.marks[n].texture +
                                "' is not seen, because a marking before it in the list lies over "
                                "it on every face it falls on. Move one of them, or make one "
                                "smaller, so that they lie side by side.");
        for (std::size_t n = 0; n < done.areas.size(); ++n)
            if (!done.areas[n])
                add_warning(file, "areas",
                            whose + "entry " + std::to_string(n + 1) +
                                ": no face of the part has its middle in this box, so the area "
                                "changes nothing. Move or widen the box from 'min' to 'max'.");
    }

    /// Whether the mesh `mesh` of `models/<set>.json` is painted from a picture as a ball.
    bool is_ball(const std::string& set, const std::string& mesh) {
        const std::string path = "models/" + set + ".json";
        const auto text = files_.read(path);
        if (!text)
            return false;
        const auto list = games::supply::read_mesh_list_json(
            std::string(text->begin(), text->end()), path);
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
        const auto looks = games::supply::read_model_looks_json(
            std::string(bytes->begin(), bytes->end()), file);
        if (!looks)
            return;
        const auto having = [this](const std::string& name) { return models_named(name); };
        const auto unknown = [&](const char* key, const std::string& name) {
            add(file, key,
                "'" + name +
                    "' is not the name of a model the game has. Name a mesh of one of its "
                    "sets, for example tug or ships:tug.");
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
                    add_warning(file, "emitters",
                                "'" + name + "': the emitter '" + emitter.id +
                                    "': the 'nozzle' "
                                    "is larger than the whole model, whose radius is " +
                                    short_of(static_cast<float>(largest)) +
                                    ". Give the nozzle's own radius in the model's units, or "
                                    "for one with corners how far it reaches from its middle to "
                                    "each side and up and down.");
                const std::string whose = "'" + name + "': the emitter '" + emitter.id + "': ";
                if (const auto wrong = effect_fault(*kinds, emitter.effect); !wrong.empty())
                    add(file, "emitters", whose + wrong);
                else if (kinds->at(emitter.effect).in_air())
                    add_warning(file, "emitters",
                                whose + "the kind of particles '" + emitter.effect +
                                    "' has 'fall', 'drag' or 'sway', which are for the air of a "
                                    "room. Space has no air, so they do nothing here. Use a kind "
                                    "without them for a model.");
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
                                    "the kind of particles '" + name +
                                        "' has a 'fall', 'drag' or "
                                        "'sway' in " +
                                        kinds_file +
                                        ". Those work in the air of a room alone: in a fight the "
                                        "particles fly straight on. Name a kind without them, for "
                                        "example a copy of '" +
                                        name + "' with the three left out.");
                    if (blast && kind->second.spread < 180)
                        add_warning(file, place + ".particles",
                                    "the kind of particles '" + name +
                                        "' has a 'spread' under 180 "
                                        "in " +
                                        kinds_file +
                                        ", so the particles of a blast all leave to one side, "
                                        "towards the top of the map. Name a kind that flies all "
                                        "ways, with \"spread\": 180.");
                    continue;
                }
                add(file, place + ".particles",
                    (kind == kinds->end()
                         ? kinds_file + " has no kind of particles '" + name + "'."
                         : "the kind of particles '" + name + "' has no 'burst' in " + kinds_file +
                               ", so a blow or a blast lets none of it off.") +
                        (known.empty() ? " Add one there with a 'burst', for example 12."
                                       : " The kinds that come in a burst are: " + known + "."));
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
                        "The pack has no " + std::string(games::supply::lighting_path) +
                            ", so no particles are drawn. Add the file: {} is enough.");
    }

    /// Each part of `parts` is a material of the model `name` in one of the sets `found` (each with
    /// the mesh's name) at least, and not a lamp in all of those that have it.
    void check_shine(const std::string& file, const std::string& name,
                     const std::map<std::string, games::supply::part_look>& parts,
                     const std::vector<std::pair<std::string, std::string>>& found) {
        std::set<std::string> lit, lamps; // (the materials of any of them)
        std::string accepted;
        for (const auto& [set, mesh] : found) {
            const auto meshes = game_content().meshes(set);
            // (A set that cannot be read is told of where the models are; what it has is not known.)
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
            accepted += " The parts of " + set + ":" + mesh + " that can shine are: " +
                        (names.empty() ? "none" : names) + ".";
        }
        if (found.empty())
            return;
        for (const auto& [part, look] : parts) {
            // (What it says of a texture is judged by `check_textures`.)
            if (lit.contains(part) || (look.texture && look.shine == 0 && look.glass == 0))
                continue;
            if (!lamps.contains(part))
                add(file, "parts",
                    "'" + name + "': the model has no part '" + part + "'." + accepted);
            else if (look.shine > 0)
                add(file, "parts",
                    "'" + name + "': the part '" + part +
                        "' is a lamp, which gives light itself and cannot shine." + accepted);
            else if (look.glass > 0)
                add(file, "parts",
                    "'" + name + "': the part '" + part +
                        "' is a lamp, which gives light itself and cannot be glass." + accepted);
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
            "This pack has " + own + ", which needs pack format " +
                std::to_string(gp::lighting_format) +
                ", but game.toml asks for an earlier format or for none. Set format = " +
                std::to_string(gp::lighting_format) +
                ", so that an earlier starspeed says that it needs a newer one and does not leave "
                "the file unread.");
    }

    /// A pack that puts bodies somewhere says the format that brought that.
    void need_body_places_format(const std::string& what) {
        if (manifest_ && manifest_->format < gp::body_places_format)
            add(std::string(gp::manifest_file), "format",
                "This pack has " + what + ", which needs pack format " +
                    std::to_string(gp::body_places_format) +
                    ", but game.toml asks for an earlier format or for none. Set format = " +
                    std::to_string(gp::body_places_format) +
                    " in game.toml. Without it an older starspeed would load the pack and leave "
                    "the bodies where the scenery puts them, or refuse it.");
    }

    /// What an encounter moves, at each of its systems, over the pack's own layout of it.
    void check_encounter_bodies(const std::string& path,
                                const games::supply::place_encounter& met) {
        const auto& moved = met.numbers.body_place;
        if (moved.empty())
            return;
        need_body_places_format(path + " with a body's place");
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
                        add(path, "'ships', entry " + std::to_string(i + 1),
                            "at '" + system + "' this ship is inside " + body.id +
                                " where the encounter puts it. Move the ship or the body.");
                if (met.player &&
                    far_from(met.player->at, body.place) < static_cast<double>(body.radius))
                    add(path, "'player' 'place'",
                        "at '" + system + "' your ship is inside " + body.id +
                            " where the encounter puts it. Move the ship or the body.");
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
                    "no system of the pack is called '" + read->system +
                        "', so this layout does nothing. Use a system's name as the pack's "
                        "clusters spell it, for example \"" +
                        *systems.begin() + "\".");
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
                        found->second + " gives the layout of '" + read->system +
                            "' already, and the game takes only one. Put all the system's "
                            "bodies in one of the two files.");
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
                            takes.push_back(
                                ship_layout_->item_ids[static_cast<std::size_t>(item)]);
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

    void check_encounter_ships(const std::string& path,
                               const games::supply::place_encounter& met) {
        if (species_named_.empty())
            return;
        const auto where = [](std::size_t i) { return "'ships', entry " + std::to_string(i + 1); };
        std::map<std::pair<std::string, std::string>, int> count;
        std::set<std::string> said;
        for (std::size_t i = 0; i < met.ships.size(); ++i) {
            const auto& one = met.ships[i];
            if (!species_named_.contains(one.species)) {
                add(path, where(i),
                    "the game has no species called '" + one.species +
                        "'. Use the name of a species the pack declares, for example "
                        "\"vellid\".");
                continue;
            }
            const auto kinds = species_kinds_.find(one.species);
            if (kinds == species_kinds_.end() || kinds->second.empty()) {
                if (said.insert(one.species).second)
                    add(path, where(i),
                        "the script of the species '" + one.species +
                            "' places no ships, so it cannot be in an encounter. Give its "
                            "ss.species or ss.species_maker table 'kinds' and 'placed', for "
                            "example kinds = { kite = { size = 788 } }.");
                continue;
            }
            const auto kind = std::ranges::find(kinds->second, one.ship.kind,
                                                &games::combat::fleet_kind::name);
            if (kind == kinds->second.end()) {
                std::string known;
                for (const auto& k : kinds->second)
                    known += (known.empty() ? "" : ", ") + k.name;
                add(path, where(i),
                    "the species '" + one.species + "' has no kind of ship called '" +
                        one.ship.kind + "'. Its kinds are: " + known + ".");
                continue;
            }
            if (kind->most > 0 && ++count[{one.species, one.ship.kind}] == kind->most + 1)
                add(path, where(i),
                    "the species '" + one.species + "' can lead only " +
                        std::to_string(kind->most) + " of the kind '" + one.ship.kind +
                        "' in one fight. Take the others out, or make them another kind.");
        }
        check_encounter_room(path, met);
        check_encounter_colours(path, met);
    }

    /// Ships over each other or over the player's are refused; close ones and far ones are told.
    void check_encounter_room(const std::string& path,
                              const games::supply::place_encounter& met) {
        struct stand {
            std::string what;
            std::array<int, 3> at;
            long long size;
        };
        std::vector<stand> stands{{"your ship",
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
            const auto name = "'ships', entry " + std::to_string(i);
            if (apart(stands[0], stands[i]) > static_cast<double>(far_off))
                add_warning(path, name,
                            "this ship is more than 60000 units from yours, so it needs a long "
                            "time to arrive. Place it nearer unless that is meant.");
            for (std::size_t j = 0; j < i; ++j) {
                if (stands[i].size <= 0 || stands[j].size <= 0)
                    continue;
                const double between = apart(stands[i], stands[j]);
                const auto sizes = static_cast<double>(stands[i].size + stands[j].size);
                if (between < sizes)
                    add(path, name,
                        "this ship overlaps " + stands[j].what + ". Move it at least " +
                            std::to_string(stands[i].size + stands[j].size) +
                            " units from it, and better twice that.");
                else if (between < 2 * sizes)
                    add_warning(path, name,
                                "this ship is close to " + stands[j].what + ". " +
                                    std::to_string(2 * (stands[i].size + stands[j].size)) +
                                    " units or more between them gives them room.");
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
                    "the fleets of '" + there[0] + "' and '" + there[i] +
                        "' have colours of their own that differ, and one fight is drawn with one "
                        "set. Give both the same colours, or keep to one of them.");
    }

    /// What an encounter changes of the ship and the bodies can be given: the bays and items are
    /// the ship's, and the game has what each number changes.
    void check_encounter_numbers(const std::string& path,
                                 const games::supply::encounter_numbers& numbers) {
        if (!fight_world_)
            return; // (the game's data did not read; that is told of already)
        for (const auto& [name, ids] : numbers.fitted) {
            const std::string where = "'player' 'fitted' '" + name + "'";
            const games::combat::ship_layout::bay* bay = nullptr;
            if (ship_layout_)
                for (const auto& one : ship_layout_->bays)
                    if (one.name == name)
                        bay = &one;
            if (!bay) {
                add(path, where,
                    "the ship has no bay called '" + name +
                        "'. Use the name of a bay in rules/ship.json, for example \"power\".");
                continue;
            }
            if (ids.size() > bay->sockets.size()) {
                add(path, where,
                    "this lists " + std::to_string(ids.size()) + " sockets, but the bay has " +
                        std::to_string(bay->sockets.size()) +
                        ". Give at most one entry for each socket of the bay.");
                continue;
            }
            for (std::size_t i = 0; i < ids.size(); ++i)
                if (!ids[i].empty() && std::ranges::none_of(bay->sockets[i].takes, [&](int item) {
                        return static_cast<std::size_t>(item) < ship_layout_->item_ids.size() &&
                               ship_layout_->item_ids[static_cast<std::size_t>(item)] == ids[i];
                    }))
                    add(path, where,
                        "socket " + std::to_string(i + 1) + " does not take '" + ids[i] +
                            "'. Give an item that rules/ship.json lists under 'takes' for that "
                            "socket, or null to leave it empty.");
        }
        if ((numbers.hull || numbers.hull_strength_percent != 100) &&
            !(ship_layout_ && ship_layout_->hull))
            add(path, "'player'",
                "the ship has no hull, so 'hull' and 'hull_strength_percent' would change "
                "nothing. Remove them, or give the ship a 'hull' in rules/ship.json.");
        if (numbers.thrust_percent != 100 && fight_world_->thrust_accel <= 0)
            add(path, "'player' 'thrust_percent'",
                "the ship of this game does not fly by thrust, so this would change nothing. "
                "Remove it, or give thrust_accel in rules/fight_world.json.");
        if (!numbers.body_mass_percent.empty() && fight_world_->gravity_constant <= 0)
            add(path, "'bodies'",
                "this game has no gravity, so the mass of a body would change nothing. Remove "
                "'bodies', or give gravity_constant in rules/fight_world.json.");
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
            add("cues.json", "cue '" + cue + "'", "there is no file '" + file + "'");
    }

    /// A MIDI file a cue plays on the MT-32: it is read as the game reads it, and what the MT-32
    /// cannot play as the file means is told. (Each file once, whatever the cues that name it.)
    void check_mt32_song(const std::string& cue, const std::string& file, bool loop) {
        need_sound_file(cue, file);
        if (!has(file) || lfs_.contains(vfs::normalise_path(file)))
            return;
        const std::string place = "cue '" + cue + "'";
        const std::uint64_t shortest = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(audio::shortest_mt32_loop).count());
        if (const auto told = songs_told_.find(file); told != songs_told_.end()) {
            // (Its other findings were told with the first cue that named it.)
            if (loop && told->second && *told->second < shortest)
                add("cues.json", place, short_loop_words(file));
            return;
        }
        songs_told_[file] = std::nullopt;
        const auto bytes = files_.read(file);
        if (!bytes) {
            add(file, "(file)", "cannot be read: " + bytes.error().message);
            return;
        }
        if (bytes->size() > audio::cue_player::largest_file) {
            add(file, "(file)", "is larger than the game reads");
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
                        "strikes notes on " + std::to_string(f.melodic.size()) +
                            " channels besides the tenth, and an MT-32 has 8 melodic parts, on "
                            "channels 2 to 9 unless a system message says otherwise: the rest is "
                            "not heard");
        else if (!f.sets_part_channels && f.melodic.size() == 1 && f.melodic.front() == 1)
            add_warning(file, place,
                        "strikes notes on channel 1 and on no other melodic channel, and an "
                        "MT-32 does not use channel 1 unless a system message gives a part it (its "
                        "parts listen on channels 2 to 9 and its rhythm part on 10), so it is not "
                        "heard");
        if (f.peak_messages > audio::most_mt32_messages_a_second)
            add_warning(file, place,
                        "sends up to " + std::to_string(f.peak_messages) +
                            " messages a second (counted over a quarter of a second), and a real "
                            "MT-32 takes about " +
                            std::to_string(audio::most_mt32_messages_a_second) +
                            " at the speed of MIDI, with a queue of 1024: it would play late or "
                            "lose some (the emulator keeps up)");
        if (f.longest_system > audio::longest_mt32_hardware_message)
            add_warning(file, place,
                        "has a system-exclusive message of " + std::to_string(f.longest_system) +
                            " bytes, and a real MT-32 takes " +
                            std::to_string(audio::longest_mt32_hardware_message) +
                            " at most (the emulator takes more)");
        if (f.foreign_system > 0)
            add_warning(file, place,
                        std::to_string(f.foreign_system) +
                            " system-exclusive message(s) are not for an MT-32 (Roland, model 16) "
                            "and do nothing");
        if (f.seconds <= 0)
            add_warning(file, place, "has no length, so it plays nothing");
    }

    /// What is wrong with a looping MIDI file that lasts less than the game's smallest loop.
    static std::string short_loop_words(const std::string& file) {
        return "'" + file + "' loops but plays for less than " +
               std::to_string(audio::shortest_mt32_loop.count()) +
               " ms, and the game does not play a loop that short";
    }

    /// `cues.json`: it reads, and the files it names are there.
    void check_cues() {
        const std::string path(gp::cues_file);
        if (!has(path) || lfs_.contains(path))
            return;
        const auto text = read_text(dir_ / path);
        if (!text) {
            add(path, "(file)", "cannot be read");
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
            add(path, "soundfont", "there is no file '" + cues->soundfont() + "'");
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
                "the words '" + words + "' are " + std::to_string(w) +
                    " units wide in the 'body' font and stand out of the page (" +
                    std::to_string(space) + " units across)");
    }

    /// A picture the menus or a sequence show is there.
    void need_picture(const std::string& file, const std::string& where, const std::string& name) {
        if (!has("pictures/" + name + ".png"))
            add(file, where, "there is no picture '" + name + "' (pictures/" + name + ".png)");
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
        std::optional<picture_facts> out;
        if (const auto image = decode_picture(path))
            out = picture_facts{kind_of(*image), image->width, image->height, image->pal,
                                toolkit_entries_used(*image)};
        return facts_.emplace(path, std::move(out)).first->second;
    }

    /// `path` (a picture of the pack) decoded, for a check that needs its pixels: none if it is not
    /// there, is an LFS pointer or does not decode. The picture is not kept (a check works out what
    /// it needs from it and lets it go, so that no picture of the pack stays in memory).
    std::optional<content::image> decode_picture(const std::string& path) const {
        if (!has(path) || lfs_.contains(vfs::normalise_path(path)))
            return std::nullopt;
        const auto bytes = files_.read(path);
        if (!bytes)
            return std::nullopt;
        auto image = formats::decode_png(*bytes);
        if (!image)
            return std::nullopt;
        return std::move(*image);
    }

    /// The picture the pack's palette is taken from: the one behind the menus, if it is a palette
    /// picture. Its path in the pack, and what its palette is.
    const std::pair<std::string, content::palette>* reference() {
        if (!reference_read_) {
            reference_read_ = true;
            if (const auto background = menu_background_of(dir_))
                if (const auto f = facts_of(background->path); f && f->pal)
                    reference_ = std::make_pair(background->path, *f->pal);
        }
        return reference_ ? &*reference_ : nullptr;
    }

    /// How a message tells of bringing a picture to the pack's palette, for the picture at `path`.
    std::string convert_words(const std::string& path, int width = 0, int height = 0) {
        const auto* const ref = reference();
        return "starspeed-pack picture <in.png> " + path + " --palette " +
               (ref ? ref->first : std::string("<a palette picture of the pack>")) +
               (width > 0 ? " --size " + std::to_string(width) + "x" + std::to_string(height)
                          : std::string());
    }

    /// Notes a picture drawn whole, at its own size in a space `space_w` by `space_h`, that is more
    /// than twice as wide or as high as the space: most of it would lie off the screen.
    void check_picture_size(const std::string& file, const std::string& place,
                            const std::string& path, int space_w, int space_h) {
        const auto f = facts_of(path);
        if (!f || (f->width <= 2 * space_w && f->height <= 2 * space_h))
            return;
        add_warning(
            file, place,
            path + " is " + std::to_string(f->width) + " by " + std::to_string(f->height) +
                ", more than twice the space it is drawn in (" + std::to_string(space_w) + " by " +
                std::to_string(space_h) +
                "): the game draws a picture at its own size in the layout's units, so most "
                "of it would lie off the screen. Scale it to the space: " +
                convert_words(path, space_w, space_h));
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
            path + " names " + (f->toolkit_pixels.size() == 1 ? "the entry " : "the entries ") +
                entries +
                ", and where the game draws a menu page or a sequence the entries 240 to 255 "
                "are the toolkit's own colours, whatever the picture's palette has there: "
                "those " +
                std::to_string(pixels) +
                " pixels are drawn in other colours than the picture's. Bring the picture onto "
                "the scenic entries only, for example with --entries 1-239 (or the pack's "
                "scenic ranges): " +
                convert_words(path, f->width, f->height) + " --entries 1-239");
    }

    /// A page's background must be a palette picture (the page's colours are entries of its
    /// palette) and not much larger than the page.
    void check_background(const std::string& file, const std::string& place,
                          const std::string& name, const core::layout_space& space) {
        const std::string path = "pictures/" + name + ".png";
        const auto f = facts_of(path);
        if (!f)
            return;
        if (f->kind != picture_kind::palette) {
            add(file, place,
                "the background '" + name + "' (" + path + ") is " + kind_words(f->kind) +
                    "; the page's colours are palette entries of its background's palette, so with "
                    "none they are drawn in whatever colours the last screen left. Make it an "
                    "8-bit "
                    "palette PNG on the game's palette: " +
                    convert_words(path, space.width, space.height));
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
            add(file, place,
                "'full_colour' names " + path + ", and there is no '" + under_key +
                    "' under it. The page takes the colours of its words from that palette "
                    "picture, and a display of 256 colours shows it instead. Name one, for "
                    "example \"" +
                    under_key + "\": \"title\".");
        if (manifest_ && !(manifest_->display && manifest_->display->truecolour))
            add_warning(file, place,
                        "'full_colour' names " + path +
                            ", and the game is not drawn in full colour, so the picture is never "
                            "shown. Say truecolour = true under [display] in game.toml, or leave "
                            "'full_colour' out.");
        if (manifest_ && manifest_->format < gp::full_colour_views_format)
            add(std::string(gp::manifest_file), "format",
                file + " names a picture in full colour ('full_colour'), which pack format " +
                    std::to_string(gp::full_colour_views_format) +
                    " brought. Say format = " + std::to_string(gp::full_colour_views_format) +
                    ", so that a starspeed from before says it is too old for the game.");
        const auto f = facts_of(path);
        if (!f)
            return;
        if (f->kind == picture_kind::palette || f->kind == picture_kind::grey) {
            add(file, place,
                "'full_colour' names " + path + ", which is " + kind_words(f->kind) +
                    ". It must be an RGB or RGBA PNG: name such a picture, or name this one as "
                    "the '" +
                    under_key + "' alone.");
            return;
        }
        if (f->width * space.height != f->height * space.width || f->width < space.width)
            add_warning(file, place,
                        path + " is " + std::to_string(f->width) + " by " +
                            std::to_string(f->height) + ", and is drawn as large as the page (" +
                            std::to_string(space.width) + " by " + std::to_string(space.height) +
                            "), so it is stretched or coarse. Make it the page's size or a whole "
                            "number of times that, for example " +
                            std::to_string(2 * space.width) + " by " +
                            std::to_string(2 * space.height) + ".");
    }

    /// The menus, the sequences, and what they name.
    void check_front_end() {
        const std::string menus_path(gp::menus_file);
        if (has(menus_path) && !lfs_.contains(menus_path)) {
            if (const auto text = read_text(dir_ / menus_path)) {
                if (auto menus = games::sequence::read_menus(*text, menus_path); !menus) {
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
            auto sequence = games::sequence::read_sequence(*text, path);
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
    /// game says nothing of it.
    void check_save_dialog() {
        if (!whole_ || !has("rules/saving.json") || gp::content_draws_window_pages(content()))
            return;
        add("rules/saving.json", "(file)",
            "the game says where it may be saved, but cannot show the save and load dialog (it is "
            "drawn in the cockpit, which its content does not have, or as "
            "layouts/window_pages.json lays it out): the save and load keys would do nothing; give "
            "layouts/window_pages.json");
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
                        "starts a game in cluster " + std::to_string(choice.cluster) +
                            ", and there is no clusters/" + std::to_string(choice.cluster) +
                            ".json");
                const int room = body_ ? page.words_room(body_->rows_in_units()) : 0;
                if (body_ && width_of(choice.label) > room)
                    add(file, line,
                        "the label '" + choice.label + "' is " +
                            std::to_string(width_of(choice.label)) +
                            " units wide in the 'body' font, and the " +
                            (page.buttons ? "button has room for " : "line is ") +
                            std::to_string(room));
            }
        }
    }

    /// The pictures, sounds and words of a sequence.
    void check_sequence(const std::string& file, const games::sequence::sequence& sequence) {
        using kind = games::sequence::step::kind;
        for (std::size_t i = 0; i < sequence.steps.size(); ++i) {
            const auto& step = sequence.steps[i];
            const std::string at = "step " + std::to_string(i + 1);
            if (step.what == kind::picture) {
                need_picture(file, at, step.name);
                check_toolkit_entries(file, at, "pictures/" + step.name + ".png");
            }
            else if (step.what == kind::text)
                check_in_space(file, at, step.name, step.x, step.place, sequence.space.width);
            else if (step.what == kind::sound && (!cues_ || !cues_->find(step.name)))
                add(file, at,
                    "the sound '" + step.name + "' is not a cue of " +
                        (cues_ ? "cues.json" : "the pack (it has no usable cues.json)"));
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
            add(file, place, "there is no font '" + name + "' (fonts/" + name + ".json)");
    }

    /// The pictures and fonts the layouts name are the pack's.
    void check_layout_names() {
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
                if (const auto pages =
                        gp::read_window_pages_layout(*text, "layouts/window_pages.json");
                    pages && !pages->full_colour.empty())
                    check_full_colour_view("layouts/window_pages.json", "'full_colour'",
                                           pages->full_colour, pages->backdrop, "backdrop",
                                           pages->space);
        }
        if (const auto in = read("layouts/ending.json"))
            if (in->contains("fonts") && in->at("fonts").is_string())
                layout_font("layouts/ending.json", "'fonts'", in->at("fonts").get<std::string>());
    }

    /// Whether a Lua file of the pack hears the button action `action`: it asks for the `trade_button`
    /// event and names the action in quotes. (Reading the scripts' text finds what they say, not what
    /// they do: a script that builds the name does not count.)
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
        return std::ranges::any_of(names_, [](const std::string& n) { return n.ends_with(".lua"); });
    }

    /// An action of a trade page's button that no script of the pack handles is a warning (the button then
    /// does nothing unless a mod handles it); the words say whether the pack has any script.
    void check_button_action(const std::string& file, const std::string& place,
                             const std::string& action) {
        if (script_handles(action))
            return;
        add_warning(file, place,
                    has_script()
                        ? "no Lua file of the pack handles the action '" + action +
                              "': a script needs starspeed.on(\"trade_button\", function(e) ... end) "
                              "that does something when e.action == \"" + action + "\""
                        : "the pack has no Lua script (game.toml `script`) to handle the action '" +
                              action + "', so the button does nothing unless a mod handles it");
    }

    /// The buttons a pack adds to the trading page: those of its own layout lie inside the page's space and
    /// clear of the page's buttons and of each other; those of the default page, and the actions of both,
    /// are handled by a script (a warning if not). The words and pages of a button are judged as the file is
    /// read.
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
                return "extra_buttons[" + std::to_string(k) + "] ('" + l.extra_buttons[k].label + "')";
            };
            for (std::size_t k = 0; k < l.extra_buttons.size(); ++k) {
                const auto a = area(k);
                if (a.x0 < 0 || a.y0 < 0 || a.x1 > l.space.width || a.y1 > l.space.height)
                    add(own, where(k),
                        "the button, " + std::to_string(a.x1 - a.x0) + " by " + std::to_string(a.y1 - a.y0) +
                            " at " + std::to_string(a.x0) + "," + std::to_string(a.y0) +
                            ", is not inside the page's space of " + std::to_string(l.space.width) + " by " +
                            std::to_string(l.space.height));
                for (std::size_t b = 0; b < l.buttons.size(); ++b)
                    if (!apart(a, l.buttons[b].area))
                        add(own, where(k),
                            "overlaps a click area of the page's own (" +
                                std::string(b < l.page_buttons() ? "button " : "scroll arrow ") +
                                std::to_string(b < l.page_buttons() ? b : b - l.page_buttons()) +
                                "): move it");
                // (The buttons are tried before the rows, so a button over a row takes that row's clicks.)
                const auto rows = [&](const std::vector<games::screens::trade_page_cut>& slots,
                                      const char* name) {
                    for (std::size_t r = 0; r < slots.size(); ++r)
                        if (!apart(a, slots[r]))
                            add_warning(own, where(k),
                                        std::string("overlaps ") + name + "[" + std::to_string(r) +
                                            "], a row of a list: a click there presses the button, "
                                            "not the row; move it");
                };
                rows(l.left_slots, "page.left_rows");
                rows(l.right_slots, "page.right_rows");
                for (std::size_t r = 0; r < l.resources.hits.size(); ++r)
                    if (!apart(a, l.resources.hits[r].area))
                        add_warning(own, where(k),
                                    "overlaps resources.hits[" + std::to_string(r) +
                                        "], a click area of the resources page: a click there presses the "
                                        "button, not the row; move it");
                for (std::size_t j = 0; j < k; ++j)
                    if (!apart(a, area(j)))
                        add(own, where(k), "overlaps extra_buttons[" + std::to_string(j) + "] ('" +
                                               l.extra_buttons[j].label + "'): move it");
                if (!l.extra_buttons[k].action.empty())
                    check_button_action(own, where(k), l.extra_buttons[k].action);
            }
        }
        const std::string plain = games::screens::trade_buttons_file;
        if (has(plain) && !lfs_.contains(plain)) {
            if (trading.page)
                add_warning(plain, "(file)",
                            "the pack lays the trading page out itself (" + own +
                                "), so the default page these buttons are for is not used: give them as "
                                "extra_buttons of that layout, with a place each");
            for (std::size_t k = 0; k < trading.default_extra_buttons.size(); ++k)
                if (!trading.default_extra_buttons[k].action.empty())
                    check_button_action(plain,
                                        "extra_buttons[" + std::to_string(k) + "] ('" +
                                            trading.default_extra_buttons[k].label + "')",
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
                "This pack has " + own + ", which needs pack format " +
                    std::to_string(gp::trade_refusals_format) +
                    ", but game.toml asks for an earlier format or for none. Set format = " +
                    std::to_string(gp::trade_refusals_format) +
                    " in game.toml. Without it an older starspeed would load the pack, ignore the "
                    "file without saying so, and trade what the pack means to refuse.");
        if (whole_ && numbers_read_) {
            const auto& page = whole_->trading().page;
            if (page && !page->page.layout.one_page)
                add_warning(own, "(file)",
                            std::string("None of the refusals in this file will happen. They "
                                        "work only on a trading page with one table, and this "
                                        "pack's ") +
                                games::screens::trade_page_record_file +
                                " has a table for each family of items. To use them, add "
                                "\"one_page\": true to that file and remove the keys of the "
                                "second page, or delete it to use the default page.");
        }
    }

    /// A page of one page draws a heading for each family of the game's list of items, in the font of
    /// its lists, from where an item's words start (or in the middle of the row): a heading wider than
    /// the room a row leaves is cut off by the next list or the page's edge, so it is a warning, with
    /// the family's name and how much too wide it is.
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
        for (const auto& [name, colour] : std::vector<std::pair<std::string, int>>{
                 {"background", l.colours.background},
                 {"panel", l.colours.panel},
                 {"mark", l.colours.mark},
                 {"mark_alternate", l.colours.mark_alternate}})
            if (colour == heading)
                add_warning(own, "colours.heading",
                            "is " + std::to_string(heading) + ", the same palette entry as colours." +
                                name + ", which the page draws " +
                                (name.starts_with("mark") ? "the blinking box round a row in"
                                                          : "its ground in") +
                                ": the headings would be lost in it; give them a colour of their own");
        // The table is one table for every kind of item, and a side of it may hold what the rules'
        // two tables would together (the parts' places and the goods'): with fewer places, a deal the
        // session allows cannot be put on it.
        const int needed = component_places_ + resource_places_;
        for (const auto& [name, slots] : std::vector<std::pair<std::string, std::size_t>>{
                 {"page.offer", l.offer_slots.size()}, {"page.request", l.request_slots.size()}})
            if (static_cast<int>(slots) < needed)
                add_warning(own, name,
                            "has " + std::to_string(slots) +
                                " places, and a page of one page has one table for every kind of "
                                "item: the rules allow " + std::to_string(needed) +
                                " on a side (component_places and resource_places of "
                                "rules/numbers.json together), so a deal of that many cannot be "
                                "put on it; give it " + std::to_string(needed) +
                                " places or more (page.offer, page.request; \"table_tile\" draws "
                                "the pictures smaller to fit them), or lower the rule numbers");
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
                add_warning(own, "words of the family '" + family + "'",
                            "the heading '" + words + "' is " + std::to_string(wide) +
                                " units wide, and a row of a list leaves " +
                                std::to_string(std::max(room, 0)) +
                                (l.one_page->centred ? " (the row's width)"
                                                     : " (from page.left_rows and list_text)") +
                                " for it: it runs past the row by " + std::to_string(wide - room) +
                                " units; give the family a shorter name in rules/items.json or "
                                "make the rows wider");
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
            {"trade", "trading page", true, {"layouts/trade.json"}},
            {"ending",
             "ending",
             false,
             {"layouts/ending.json", "scenes/2d/ending.json", "pictures/ending.png"}},
            {"engine_room", "engine room", false, {"layouts/engine_room.json"}},
            {"cockpit", "cockpit", false, {"layouts/cockpit.json"}},
            {"system_view", "system view", false, {"layouts/system_view.json"}},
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
                "the game will have no " + std::string(screen.words) + ": " + lacks +
                    "; give or fix what is missing, or " +
                    (listed ? "leave '" + owner + "' out of 'subsystems'"
                            : "give 'subsystems' and leave '" + owner + "' out of it"));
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
                    add_warning(
                        std::string(games::supply::ports_path),
                        "'ports' '" + system + "." + port.id + "'",
                        "The push away from this clamp goes " + std::to_string(pushed) +
                            " units, and the hull is solid again " + std::to_string(port.approach) +
                            " units from the mark, so a released ship may be thrown aside. Give an "
                            "'approach' of at least " +
                            std::to_string(pushed) +
                            ", or a smaller 'release_speed' or 'release_frames'.");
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
                    add_warning(std::string(games::supply::ports_path),
                                "'ports' '" + system + "." + port.id + "'",
                                "The ship may dock here at a speed of " +
                                    std::to_string(port.speed) + ", and the hull strikes it from " +
                                    std::to_string(rules->bump_speed) +
                                    ", so a good docking can do damage. Give a 'speed' under "
                                    "'bump_speed', for example " +
                                    std::to_string(rules->bump_speed / 2) + ".");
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
                        "A port holds the ship, and the action 'flight.undock' has no key, so a "
                        "docked ship cannot leave. Give the action a key, for example 'key:u', "
                        "or give the port \"capture\": \"none\".");
    }

    /// A game that shows the docking readout and gives it no words shows it in English.
    void check_readout_words() {
        const auto layout = whole_->cockpit_layout();
        const auto views = whole_->cinematic_layout();
        const bool shown = (layout && layout->dock_readout) || (views && views->port_readout);
        if (shown && whole_->fight().port_readout == games::supply::port_readout_words{})
            add_warning("content/fight_words.json", "'port_readout'",
                        "The game shows the docking readout and gives it no words, so it is in "
                        "English. Give 'port_readout', for example {\"distance\": \"DIST\", "
                        "\"position_lamp\": \"POS\"}.");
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
                add(path, "(file)",
                    "Docking ports work only where the fights are flown in the wide world. Give "
                    "rules/fight_world.json \"world\": \"wide\", or remove this file.");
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
                why = "'scenery' of content/cockpit.json has no 'bodies'.";
            else if (solid > scenery_allowed_)
                why = "the system has " + std::to_string(solid) +
                      " bodies of scenery, and 'scenery_bodies' of rules/fight_world.json allows " +
                      std::to_string(scenery_allowed_) + ".";
            else if (skied > sky_allowed_)
                why = "the system has " + std::to_string(skied) +
                      " bodies of the sky, and 'sky_bodies' of rules/fight_world.json allows " +
                      std::to_string(sky_allowed_) + ".";
            if (!why.empty())
                add_warning("content/cockpit.json", "scenery.second.places." + system,
                            "This body has a docking port but is never placed, so no ship can "
                            "dock at it, because " +
                                why);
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
                                    "its page shows the same picture, " + reads + ", as system " +
                                        std::to_string(at->second) + " ('" +
                                        (*cluster)->systems[at->second].name +
                                        "'): the two names come to one file name");
                }
                if (found) {
                    // (The page draws only an 8-bit picture: any other it leaves out, with no
                    // word.)
                    if (const auto f = facts_of(*found);
                        !lfs_.contains(vfs::normalise_path(*found)) && f && !is_8_bit(f->kind) &&
                        told_.insert(*found).second)
                        add(*found, "(file)",
                            "is " + kind_words(f->kind) +
                                "; the system page draws only palette "
                                "pictures, so the page of " +
                                system_name +
                                " would show none. Make it an 8-bit palette PNG on the game's "
                                "palette: " +
                                convert_words(*found));
                    continue;
                }
                if (!readable) {
                    // (No file is read for it: its name has no letter or digit of ASCII, or its
                    // file name would be longer than a pack's paths may be.)
                    add(file, place,
                        "the system page can show no picture for it: its name has no file name "
                        "the game can read (a plain file name is made of its letters and digits "
                        "of ASCII, '.', '-' and '_', at most 64 of them; see "
                        "layouts-system_view.md); give the system a name with some, or leave "
                        "'picture' out of the layout");
                    continue;
                }
                add(file, place,
                    "the system page looks for the picture " + wanted +
                        " (the 'picture' of layouts/system_view.json) and the pack has none" +
                        (not_plain ? "; " + *not_plain +
                                         " is not read, its name not being a plain file name "
                                         "(letters, digits, '.', '-' and '_'): rename it " +
                                         wanted
                                   : std::string()) +
                        ": add that picture, or leave 'picture' out of the layout");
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
            const auto runs = differing_entries(*f->pal, ref->second);
            if (!runs.empty())
                add_warning(
                    path, "(file)",
                    "its palette differs from the pack's (that of " + ref->first +
                        ", behind the menus) in entries " + runs_text(runs) +
                        "; layouts and menus.json name colours by entry number, so what they "
                        "draw in those entries on the screen that shows this picture changes "
                        "colour. Bring it onto the pack's palette: " +
                        convert_words(path));
        }
    }

    /// A layout's pictures and cuts are drawn at their own size in the layout's units: one more
    /// than twice as wide or as high as the space it is drawn in is a warning (a picture made by an
    /// image generator at its own size, not scaled to the space).
    void check_sizes() {
        if (!whole_ || !numbers_read_)
            return;
        if (const auto& room = content().engine_room();
            room && !room->layout.pictures.backdrop.empty())
            check_picture_size("layouts/engine_room.json", "pictures backdrop",
                               "pictures/" + room->layout.pictures.backdrop + ".png",
                               room->layout.space.width, room->layout.space.height);
        if (const auto& trade = content().trading().page;
            trade && !trade->page.layout.backdrop.empty())
            check_picture_size("layouts/trade.json", "pictures backdrop",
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
                    add_warning(
                        "layouts/talk.json", std::string("sprites '") + name + "'",
                        "is cut " + std::to_string(r.w) + " by " + std::to_string(r.h) +
                            " from the buttons' picture, more than twice the page's space (" +
                            std::to_string(talk->space.width) + " by " +
                            std::to_string(talk->space.height) +
                            "): the game draws a cut at its own size in the layout's units. "
                            "Make the buttons' picture at the size the page draws it, and "
                            "cut it there");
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
        return std::to_string(std::max<long long>(
            1, static_cast<long long>(x) * y * 100 / (static_cast<long long>(w) * h)));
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

    /// How to bring the picture at `path` to `w` by `h`: the pack tool's command for a palette
    /// picture, else in words (the command writes a palette picture).
    std::string scale_words(const std::string& path, picture_kind kind, int w, int h) {
        if (kind == picture_kind::palette)
            return convert_words(path, w, h) + " (and --fit stretch when its proportions are not " +
                   std::to_string(w) + " to " + std::to_string(h) + ")";
        return "scale it to " + by(w, h) + " in a picture editor";
    }

    /// What to do when cuts reach past a picture of `sw` by `sh` (they reach `rx` by `ry`).
    /// Scaling the picture is the right fix only when it is the cuts' canvas at another scale
    /// (the same proportions, within 3%, and larger or smaller both ways); otherwise it would
    /// move the cuts that are inside it, and the cuts or the sheet's grid are what to change.
    std::string outside_fix(const std::string& path, picture_kind kind, int sw, int sh, int rx,
                            int ry) {
        const long long across = static_cast<long long>(sw) * ry,
                        down = static_cast<long long>(sh) * rx;
        const bool alike = rx > 0 && ry > 0 && (sw < rx) == (sh < ry) && sw != rx && sh != ry &&
                           std::abs(across - down) * 100 <= 3 * down;
        const std::string sizes =
            "the picture is " + by(sw, sh) + " and the cuts reach " + by(rx, ry);
        if (alike)
            return sizes +
                   ", the same proportions, so it may be the cuts' canvas at another scale: " +
                   (kind == picture_kind::palette
                        ? convert_words(path, rx, ry) + " --fit stretch"
                        : "scale it to " + by(rx, ry) + " in a picture editor");
        return sizes +
               ": change the layout's cuts to the picture's own size, or redraw the sheet to the "
               "layout's grid (scaling it would move the cuts that lie inside it)";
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
            const std::string what =
                "the cut " + rectangle(r) +
                (nothing ? " is wholly outside" : " reaches past the edge of") + " the sheet " +
                path + " (" + by(f->width, f->height) + "): " +
                (nothing ? "nothing of it is drawn"
                         : "the game draws what lies outside as clear, so the piece is cut short") +
                ". " + outside_fix(path, f->kind, f->width, f->height, reach_x, reach_y);
            if (nothing)
                add(file, name, what);
            else
                add_warning(file, name, what);
        }
        if (outside > told) {
            const auto what =
                std::to_string(outside - told) + " more cuts reach past the sheet " + path;
            if (unseen > 0)
                add(file, "(cuts)", what);
            else
                add_warning(file, "(cuts)", what);
        }
        if (outside == 0 && (f->width > 2 * reach_x || f->height > 2 * reach_y))
            add_warning(
                file, "pictures.sheet",
                "the cuts reach only " + by(reach_x, reach_y) + " of the sheet " + path + " (" +
                    by(f->width, f->height) + ", " +
                    percent_of(reach_x, reach_y, f->width, f->height) +
                    "% of it): the game cuts at the sheet's own size, so a sheet made at another "
                    "scale shows other art than the cuts mean. Scale the sheet to " +
                    by(reach_x, reach_y) + ": " + scale_words(path, f->kind, reach_x, reach_y) +
                    ", or change the cuts");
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
                            "is " + by(r.w, r.h) +
                                ", and the game draws it on each button at its own size from the "
                                "button's corner, but the click areas are not that size (" +
                                unlike +
                                "; an area is x1 - x0 by y1 - y0): the picture does not fill its "
                                "button or runs past it, and a label wider than the picture runs "
                                "outside it. Cut the piece to the size of the areas, or give the "
                                "areas the piece's size");
        }
        // (The blink area is used only where the marked button's other colour is made from it.)
        if (const auto& blink = l.pieces.blink_area;
            !l.pieces.blinked_button && blink.w > 0 && blink.h > 0 &&
            !inside_picture(blink, l.pieces.marked_button.w, l.pieces.marked_button.h))
            add_warning(file, "pieces.blink_area",
                        "the area " + rectangle(blink) + " is not inside the marked button (" +
                            by(l.pieces.marked_button.w, l.pieces.marked_button.h) +
                            "), the piece it is measured in: the blink swaps the colours of what "
                            "lies inside both only");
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
            words.push_back({"words.value_buttons[" + std::to_string(i) + "]", a.value_labels[i],
                             own[std::min<std::size_t>(i, std::min<std::size_t>(2, faces - 1))]
                                 .second[0]});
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
            const int room =
                l.face.centre ? std::min(w.area_w, picture_w)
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
                        "the label '" + w.text + "' is " + std::to_string(wide) +
                            " units wide in the buttons' font ('" + l.button_font.name + "', " +
                            std::to_string(l.button_font.index) + ")" +
                            (l.face.centre ? ", centred on the picture"
                                           : ", set " + std::to_string(l.face.words.x) +
                                                 " units in from the corner") +
                            ", but its button is " + std::to_string(w.area_w) +
                            " wide (the click area) and its picture " + std::to_string(picture_w) +
                            " wide: the label runs outside the button. Shorten the label, or make "
                            "the button wider");
        }
        if (more > 0)
            add_warning(file, "(words)",
                        std::to_string(more) + " more labels are wider than their buttons");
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
        const std::string font_words = "in the labels' font ('" + l.label_font.name + "', " +
                                       std::to_string(l.label_font.index) + ")";
        // A row's words (a format filled with the widest numbers a row holds), from the row's
        // corner: a count of up to two digits, and a price that is a signed byte.
        const auto row_words = [&](const std::string& where, const std::string& format, int a_n,
                                   int b_n, int room) {
            if (format.empty() || room <= 0)
                return;
            const std::string text = games::screens::fill_trade_format(format, a_n, b_n);
            const int wide = wide_of(text);
            if (wide > room)
                add_warning(file, where,
                            "a row's words ('" + text +
                                "', with the widest numbers a row holds) are " +
                                std::to_string(wide) + " units wide " + font_words +
                                ", and the row has " + std::to_string(room) +
                                " units from where they start to its far edge: the end is drawn "
                                "out of the column. Shorten the format, or make the rows wider");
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
            resource_room = std::min(resource_room,
                                     l.resources.left_clear.x + l.resources.left_clear.w -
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
                {"nothing", &r.nothing},           {"nothing_asked", &r.nothing_asked},
                {"nothing_offered", &r.nothing_offered}, {"not_enough", &r.not_enough},
                {"too_much", &r.too_much},         {"no_use", &r.no_use}};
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
                        "'" + text + "' is " + std::to_string(wide) + " units wide " + font_words +
                            ", and the caption it is said in is " +
                            std::to_string(l.caption.width) +
                            " wide (page.caption.width): the page does not wrap or cut it, so it "
                            "runs out of the caption. Shorten it, or widen the caption");
        }
        if (more > 0)
            add_warning(file, "(words)",
                        std::to_string(more) + " more words are wider than the caption");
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
        const auto place_size = [&](int number) -> std::optional<std::array<int, 2>> {
            if (number < 1 || static_cast<std::size_t>(number) > t.places.size())
                return std::nullopt;
            const auto& p = t.places[static_cast<std::size_t>(number - 1)];
            return std::array<int, 2>{p.right - p.left, p.bottom - p.top};
        };
        struct sprite {
            std::string name;
            render::rect cut;
            int first, count; ///< the places it is drawn in (numbered from 1)
            std::string drawn; ///< where it is drawn, as the game draws it
        };
        const std::string up = "at scroll_up_at (the scroll-up place is what it should fill)";
        const std::string down = "at scroll_down_at (the scroll-down place is what it should fill)";
        const std::string up_lit = "from the corner of the scroll-up place";
        const std::string down_lit = "from the corner of the scroll-down place";
        const std::string choices = "from the corner of each of the choices' places";
        const std::string buttons = "from the corner of each of the buttons' places";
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
                    "the cut " + rectangle(s.cut) +
                    (nothing ? " is wholly outside" : " reaches past the edge of") +
                    " the buttons' picture " + path + " (" + by(sheet->width, sheet->height) +
                    "): " +
                    (nothing ? "nothing of it is drawn"
                             : "the game draws what lies outside as clear, so the button is cut "
                               "short") +
                    ". " + outside_fix(path, sheet->kind, sheet->width, sheet->height, reach_x,
                                       reach_y);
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
                            "is cut " + by(s.cut.w, s.cut.h) +
                                " from the buttons' picture and drawn at its own size " + s.drawn +
                                ", but " + unlike +
                                " (right - left by bottom - top): the picture does not fill its "
                                "place, or runs past it. Cut it the size of the places, or change "
                                "the places");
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
            // (A picture is a plain file name of the scenes' folder; the reader tells of any other.)
            const auto name = in.at("picture").get<std::string>();
            if (name.empty() || name.front() == '.' ||
                !std::ranges::all_of(name, [](char c) {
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
    read_drawn_sprite(const std::string& name) const {
        const std::string path = std::string(games::supply::sprites_folder) + name + ".ase";
        const auto bytes = files_.read(path);
        if (!bytes)
            return core::fail(core::errc::invalid, path + ": cannot be read");
        auto sprite = games::supply::read_aseprite_sprite(
            *bytes, path, sprite_palette_ ? &*sprite_palette_ : nullptr);
        if (!sprite)
            return std::unexpected(sprite.error());
        return std::make_shared<const games::animation::sprite_sheet>(std::move(*sprite));
    }

    /// The sprite `sprites/<name>.json` read as the game reads it, with the sprites its layers
    /// name where `layers`; or else, as the game does, `sprites/<name>.ase`.
    core::result<std::shared_ptr<const games::animation::sprite_sheet>>
    read_sprite_file(const std::string& name, bool layers) const {
        const std::string path = std::string(games::supply::sprites_folder) + name + ".json";
        const auto text = read_text(dir_ / path);
        if (!text) {
            if (has(std::string(games::supply::sprites_folder) + name + ".ase"))
                return read_drawn_sprite(name);
            return core::fail(core::errc::invalid,
                              path + ": there is no such file (nor sprites/" + name + ".ase)");
        }
        auto sprite = games::supply::read_sprite(
            *text, path,
            [this](const std::string& file) -> core::result<content::image> {
                if (auto image = decode_picture(std::string(games::supply::sprites_folder) + file))
                    return std::move(*image);
                return core::fail(core::errc::invalid,
                                  "sprites/" + file + " is not there or is not a picture");
            },
            layers ? games::supply::sprite_loader([this](const std::string& layer) {
                return read_sprite_file(layer, false);
            })
                   : games::supply::sprite_loader());
        if (!sprite)
            return std::unexpected(sprite.error());
        return std::make_shared<const games::animation::sprite_sheet>(std::move(*sprite));
    }

    /// The sprites of `sprites/`: each read as the game reads it (what is wrong is told in the
    /// reader's words, which name the file and the place), and a sprite that no speaker (a 2D scene
    /// of kind "sprite") or layer names is a warning: the game never shows it. An Aseprite file
    /// (`sprites/<name>.ase`) is read too; where a JSON of the same name is there, the game reads
    /// the JSON, and one that is not what the .ase imports to is a warning. A pack with sprites or
    /// a sprite speaker that does not say it needs the pack format that brought them is a fault.
    void check_sprites() {
        // (The game's palette as the game finds it: in its files as the launcher mounts them,
        // bundled mods over the pack, where they can be had. Looked for only where there is an
        // Aseprite file to hold to it.)
        if (!in_folder("sprites", ".ase").empty()) {
            const auto* const game = manifest_ ? loaded_game() : nullptr;
            sprite_palette_ = games::supply::game_palette_in(game ? game_files() : files_);
        }
        std::set<std::string> named;
        std::string first_sprite; // (the first file that needs the format of sprites)
        for (const auto& path : in_folder("scenes/2d", ".json")) {
            const auto text = read_text(dir_ / path);
            if (!text || !games::supply::is_sprite_scene(*text))
                continue;
            if (first_sprite.empty())
                first_sprite = path;
            const auto in = json::parse(*text, nullptr, false);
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
                        object.at("sprite").is_string())
                        named.insert(object.at("sprite").get<std::string>());
            // (And its actors' costumes.)
            if (in.is_object() && in.contains("actors") && in.at("actors").is_array())
                for (const auto& actor : in.at("actors"))
                    if (actor.is_object() && actor.contains("costume") &&
                        actor.at("costume").is_string())
                        named.insert(actor.at("costume").get<std::string>());
        }
        // (And the pilot page's suits, which a room's pilot wears too.)
        if (const auto text = read_text(dir_ / "pilot.json")) {
            const auto in = json::parse(*text, nullptr, false);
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
            const auto sprite = read_sprite_file(name, true);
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
            if (const auto ase = read_drawn_sprite(name)) {
                if (const auto differs = games::supply::sprite_difference(**sprite, **ase);
                    !differs.empty())
                    add_warning(path, "(file)",
                                "is not what " + drawn + " imports to (" + differs +
                                    "), and the game reads this file, not the .ase: import it "
                                    "again (starspeed-pack sprite import " +
                                    drawn + "), or take one of the two away");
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
                                "cannot be imported again (" + what + "); the game reads sprites/" +
                                    name + ".json, not this file");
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
                add_warning(path, "(file)",
                            "no speaker (a scene of scenes/2d/ of kind \"sprite\"), no sprite's "
                            "layer, no room's set file and no suit of pilot.json names it: the "
                            "game never shows it (a "
                            "room's script may, with r.object)");
        // (A starspeed from before sprites reads such a pack all the same, and shows its talks
        // without their speakers, saying nothing: the format makes it refuse the pack, saying a
        // newer starspeed is needed.)
        if (manifest_ && !first_sprite.empty() && manifest_->format < gp::sprites_format)
            add(std::string(gp::manifest_file), "format",
                "the game has sprites (" + first_sprite + "), which pack format " +
                    std::to_string(gp::sprites_format) +
                    " brought: say format = " + std::to_string(gp::sprites_format) +
                    " (a starspeed from before sprites shows the game without them, and says "
                    "nothing)");
        if (manifest_ && !first_full.empty() && manifest_->format < gp::full_colour_sprites_format)
            add(std::string(gp::manifest_file), "format",
                "The sprite " + first_full + " is in full colour, which pack format " +
                    std::to_string(gp::full_colour_sprites_format) +
                    " brought. Say format = " + std::to_string(gp::full_colour_sprites_format) +
                    ", so that a starspeed from before says it is too old for the game; without "
                    "it, that starspeed fails as the sprite is to be shown.");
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
                    "the frame " + rectangle(f) + " is not inside the picture " + picture + " (" +
                        by(image->width, image->height) +
                        "): the scene cannot be made and the game stops. " +
                        outside_fix(picture, kind_of(*image), image->width, image->height, frames_x,
                                    frames_y));
                continue;
            }
            reach_x = std::max(reach_x, f[0] + f[2]);
            reach_y = std::max(reach_y, f[1] + f[3]);
            if (image->format != content::pixel_format::indexed8)
                continue;
            const auto at = [&](int x, int y) {
                return image->pixels[static_cast<std::size_t>(y) *
                                         static_cast<std::size_t>(image->width) +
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
                        "the frames cover only " +
                            percent_of(reach_x, reach_y, image->width, image->height) +
                            "% of the picture " + picture + " (they reach " +
                            by(reach_x, reach_y) + " of its " + by(image->width, image->height) +
                            "): the game cuts the frames from the picture's own pixels, so the "
                            "rest of the sheet is never shown. Scale the sheet to " +
                            by(reach_x, reach_y) + ": " +
                            scale_words(picture, kind_of(*image), reach_x, reach_y) +
                            ", or change the frames");
        const auto list = [](const std::vector<int>& at) {
            std::string out;
            for (std::size_t i = 0; i < at.size(); ++i)
                out += (i == 0 ? "" : i + 1 == at.size() ? " and " : ", ") + std::to_string(at[i]);
            return out;
        };
        if (!clear.empty())
            add_warning(file, indexed("frames", clear),
                        std::string(clear.size() > 1 ? "frames " : "frame ") + list(clear) +
                            " of " + scene + (clear.size() > 1 ? " show nothing: they are" :
                                                                 " shows nothing: it is") +
                            " all clear (entry 0), so the sheet is blank there or the frame is "
                            "cut from the wrong place (frames count from 0)");
        if (!flat.empty()) {
            std::string entries;
            for (const int e : flat_entries)
                entries += (entries.empty() ? "" : ", ") + std::to_string(e);
            add_warning(file, indexed("frames", flat),
                        std::string(flat.size() > 1 ? "frames " : "frame ") + list(flat) + " of " +
                            scene + (flat.size() > 1 ? " are" : " is") +
                            " all one colour (entry " + entries +
                            "): nothing is drawn in " + (flat.size() > 1 ? "them" : "it") +
                            " but a flat patch, so the sheet is blank there or the frame is cut "
                            "from the wrong place (frames count from 0)");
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
        const auto note = in.contains("size") ? whole_numbers(in.at("size"), 2) : std::nullopt;
        std::string says;
        int want_w = 0, want_h = 0;
        if (note && ((*note)[0] != f->width || (*note)[1] != f->height)) {
            says = "the scene's 'size' note says " + by((*note)[0], (*note)[1]);
            want_w = (*note)[0], want_h = (*note)[1];
        }
        const auto* const talk = whole_ && numbers_read_ && content().translator().layout
                                     ? &*content().translator().layout
                                     : nullptr;
        if (talk) {
            const int room_w = talk->space.width - talk->scene.x;
            const int room_h = talk->space.height - talk->scene.y;
            if (f->width > room_w || f->height > room_h) {
                says += (says.empty() ? "" : ", and ") + std::string("the talk page's space is ") +
                        by(talk->space.width, talk->space.height) + " and the scene starts at " +
                        std::to_string(talk->scene.x) + "," + std::to_string(talk->scene.y) +
                        " (layouts/talk.json), so only " +
                        by(std::min(f->width, room_w), std::min(f->height, room_h)) +
                        " of the picture is inside the page";
                if (want_w == 0)
                    want_w = room_w, want_h = room_h;
            }
        }
        if (says.empty())
            return;
        const bool larger = f->width > want_w || f->height > want_h;
        const bool smaller = f->width < want_w || f->height < want_h;
        add_warning(file, "picture",
                    picture + " is " + by(f->width, f->height) + ", but " + says +
                        ": the game draws a terrain at its own size from the scene's corner" +
                        (larger ? ", cutting off what lies outside it, so only the top left of "
                                  "the picture shows"
                                : "") +
                        (larger && smaller ? ", and " : "") +
                        (smaller ? (larger ? "" : ", ") + std::string("leaving the rest of the "
                                                                      "scene clear")
                                 : "") +
                        ". Make the picture the size it is drawn at: " +
                        scale_words(picture, f->kind, want_w, want_h));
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
        return "is laid out at " + std::to_string(box.x.value_or(0)) + "," +
               std::to_string(box.y.value_or(0)) +
               (w > 0 || h > 0 ? " and " + std::to_string(w) + " by " + std::to_string(h)
                               : std::string()) +
               ", off the scene's space of " + std::to_string(space.width) + " by " +
               std::to_string(space.height);
    }

    /// The game's files as the launcher mounts them (the pack's with its bundled mods over them)
    /// where they could be had, else the pack's alone.
    const vfs::vfs& game_files() const { return game_ ? *game_files_ : files_; }
    /// The content read from those files.
    const games::supply::content_source& game_content() const {
        return merged_ ? *merged_ : content();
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
            [&c](std::string_view name) { return c.mesh_names(name); }});
        const auto species_known = [&](const std::string& name) {
            return !data || data->species_of(name) != games::hooks::no_species;
        };
        for (std::size_t i = 0; i < set.bodies.size(); ++i) {
            const auto& b = set.bodies[i];
            const std::string at = "bodies[" + std::to_string(i) + "] ('" + b.id + "')";
            if (!c.has_models(b.set))
                add(file, at,
                    "'model' names the set '" + b.set + "', which the game has not (models/" +
                        b.set + ".json, or a fleet of its species)");
            else if (const auto found = models.find(b.set, b.entry); !found)
                add(file, at, "'model': " + found.error().message);
            // (The game plays a body of any owner: one that is no species is of no one's side.)
            if (b.owner != "player" && b.owner != "none" && !species_known(b.owner))
                add_warning(file, at,
                            "'owner' is \"" + b.owner +
                                "\", which is not \"player\", \"none\" or a species of the game: "
                                "the body is no one's");
        }
        if (!set.palette_species.empty() && !species_known(set.palette_species))
            add(file, "palette_species",
                "names \"" + set.palette_species + "\", which is no species of the game");
        const auto cinematic = c.cinematic_layout();
        for (const auto& camera : set.cameras)
            if (!camera.cinematic.empty() && (!cinematic || !cinematic->find(camera.cinematic)))
                add(file, "cameras." + camera.id,
                    "'cinematic' names the view '" + camera.cinematic + "', which " +
                        (cinematic ? std::string("layouts/cinematic.json has not")
                                   : std::string("the game has not: it has no "
                                                 "layouts/cinematic.json")));
        using layout_kind = s3::cockpit_record::layout_kind;
        const auto layout = c.cockpit_layout();
        const std::size_t launch_kinds = data              ? data->fight_shape.launch_types.size()
                                         : cinematic_game_ ? cinematic_game_->launch_kinds
                                                           : 0;
        for (const auto& cockpit : set.cockpits) {
            const std::string at = "cockpits." + cockpit.id;
            if (cockpit.layout == layout_kind::ship) {
                if (const auto lacks = gp::content_lacks(c, "cockpit"); !lacks.empty())
                    add(file, at,
                        "'layout' \"ship\" is the game's cockpit, and the game has none: " + lacks);
            } else if (cockpit.layout == layout_kind::craft) {
                // (The craft's own panel of the cockpit layout, the size of its space, else the
                // missile's: with neither, the game refuses the cockpit.)
                const auto whole = [&](const std::string& name) {
                    if (!layout || name.empty())
                        return false;
                    const auto picture = c.picture(name);
                    return picture && picture->width == layout->space.width &&
                           picture->height == layout->space.height;
                };
                const auto* own =
                    layout && cockpit.craft >= 0 ? layout->craft_of(cockpit.craft) : nullptr;
                const bool own_panel = own && whole(own->panel);
                if (layout && !own_panel && !whole(c.cockpit().bracket_picture))
                    add(file, at,
                        "'layout' \"craft\" is a craft's panel, and the game has no missile's "
                        "panel the size of its cockpit's space (content/cockpit.json "
                        "'bracket_picture', " +
                            std::to_string(layout->space.width) + " by " +
                            std::to_string(layout->space.height) + ")" +
                            (cockpit.craft >= 0 ? " nor a panel of its own for craft " +
                                                      std::to_string(cockpit.craft) +
                                                      " (the 'crafts' of layouts/cockpit.json)"
                                                : std::string()));
                else if (cockpit.craft >= 0 &&
                         static_cast<std::size_t>(cockpit.craft) >= launch_kinds && !own_panel)
                    add_warning(file, at,
                                "'craft' is " + std::to_string(cockpit.craft) +
                                    (launch_kinds == 0
                                         ? std::string(", and the game launches no craft")
                                         : ", and the game's kinds of craft are numbered 0 to " +
                                               std::to_string(launch_kinds - 1)) +
                                    " (launch_types of rules/fight_shape.json): the missile's "
                                    "panel is shown");
            } else if (cockpit.layout == layout_kind::named) {
                const std::string named = "layouts/cockpits/" + cockpit.layout_name + ".json";
                if (!files.exists(named))
                    add(file, at, "'layout' names " + named + ", which is not there");
                if (!cockpit.picture.empty() && !c.picture(cockpit.picture))
                    add(file, at + " 'picture'",
                        "there is no picture '" + cockpit.picture + "' (pictures/" +
                            cockpit.picture + ".png)");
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
                    add(file, "system",
                        "'at' names \"" + sys.name +
                            "\", and no cluster of the game has a "
                            "system called that");
            } else if (sys.at == at_kind::place) {
                const auto cluster = c.cluster(sys.cluster);
                if (!cluster)
                    add(file, "system",
                        "'at' names the cluster " + std::to_string(sys.cluster) +
                            ", and there is no clusters/" + std::to_string(sys.cluster) + ".json");
                else if (*cluster &&
                         static_cast<std::size_t>(sys.index) >= (*cluster)->systems.size())
                    add(file, "system",
                        "'at' names the system at the place " + std::to_string(sys.index) +
                            " (from 0) of the cluster " + std::to_string(sys.cluster) +
                            ", which has " + std::to_string((*cluster)->systems.size()) +
                            " systems");
            }
        }
        // The boxes as the scene lays them: the pack's with the set's over them, in the scene's
        // space (its own, or the cockpit's). A box the set gives or changes is the set's; one of
        // the pack's alone is told as the pack's, and only where the scene would use it unasked
        // (`words`, `answers`, `menu`): a box of another name is laid only where a script names
        // it. The game draws a box off the space cut at its edge: the pack's is a warning.
        for (const auto& [name, box] : set.boxes.boxes)
            if (!box.font.empty() && !files.exists("fonts/" + box.font + ".json"))
                add(file, "boxes." + name,
                    "there is no font '" + box.font + "' (fonts/" + box.font + ".json)");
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
                add(file, "boxes." + name, "the box, as it is laid over the pack's, " + off);
            else if (name == "words" || name == "answers" || name == "menu")
                add_warning(std::string(games::supply::boxes_layout_path), "'" + name + "'",
                            "the box " + off + " (" + file + "): the game draws it cut there");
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
                add(path, "(file)", "cannot be read");
                continue;
            }
            auto set = s3::read_set(*text, path);
            if (!set) {
                add_error(path, set.error());
                continue;
            }
            // (The game's numbers as its mods leave them, where it could be loaded.)
            const bool wide =
                data ? data->fight_world.world == games::combat::fight_world::kind::wide
                     : !cinematic_game_ || cinematic_game_->wide_world;
            if (!wide && !wide_told) {
                wide_told = true;
                add(path, "(file)",
                    "3D scenes are played in the wide world, and the game's fights are not: give "
                    "rules/fight_world.json \"world\": \"wide\" (a game without 'fights' may give "
                    "it too)");
            }
            if (set->light && !files_.exists(games::supply::lighting_path))
                add(path, "light",
                    "the scene's strengths do nothing, because the pack does not ask for lighting: "
                    "give it " +
                        std::string(games::supply::lighting_path) +
                        " ({} is the usual look), or take \"light\" out");
            check_set3d(path, *set, data);
        }
        // (Without the game's scripts loaded, what they register is not known.)
        const games::hooks::scene3d_scripts* scripts = nullptr;
        if (game && game->services().has<games::hooks::scene3d_scripts>())
            scripts = &*ext::service_ref<games::hooks::scene3d_scripts>(game->services());
        if (!scripts) {
            if (game)
                for (const auto& [file, place, name] : named)
                    add(file, place,
                        "names the 3D scene '" + name +
                            "', and this program runs no scripts to register one");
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
                add(path, "(file)", "cannot be read");
                continue;
            }
            if (auto read = bm::parse_sequence(*text, stem_of(path)); !read)
                add_error(path, read.error());
        }
        // (The benchmark asks each picture at a size, which only a truecolour pack is drawn at.)
        if (manifest_ && !benchmark_sequences().empty() &&
            !(manifest_->display && manifest_->display->truecolour))
            add(std::string(gp::manifest_file), "display.truecolour",
                "the benchmark sets the size of the picture, which only a truecolour pack lets it "
                "do: its sequences (benchmarks/) cannot be measured");
        std::map<std::string, std::string> titles; // title -> the first file with it
        for (const auto& [path, s] : benchmark_sequences()) {
            const auto [first, fresh] = titles.emplace(s.title, path);
            if (!fresh)
                add_warning(path, "title",
                            "'" + s.title + "' is the title of " + first->second +
                                " too: the summary shows both under it");
            if (s.draw && s.scored && s.frames < bm::fewest_scored_frames)
                add_warning(path, "frames",
                            "under " + std::to_string(bm::fewest_scored_frames) +
                                " frames the sequence is measured but not scored (say \"scored\": "
                                "false if that is meant)");
            if (s.expect.empty())
                add_warning(path, "(file)",
                            "has no 'expect', so a run cannot tell whether it showed what it was "
                            "made to show");
            const std::uint64_t end =
                s.skip_ticks + bm::measured_ticks(s.frames, bm::run_options{}.tick_rate);
            for (std::size_t i = 0; i < s.expect.size(); ++i)
                if (s.expect[i].tick >= end)
                    add(path, "expect[" + std::to_string(i) + "].tick",
                        "names tick " + std::to_string(s.expect[i].tick) +
                            ", and the run ends before it (after tick " + std::to_string(end - 1) +
                            ")");
            if (s.kind != bm::sequence_kind::replay && !s.answers && script_may_ask(s))
                add_warning(path, "answers",
                            "is not given, and the script of '" + s.scene +
                                "' can ask the player (a choice, or a wait for a key): a run that "
                                "comes to it fails");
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
                    "species " + std::to_string(s.fight->species) + " is not one the game has");
        }
        const std::string file = "recordings/" + s.recording;
        if (!has(file)) {
            add(path, "recording", "names " + file + ", which the pack has not");
            return;
        }
        const auto text = read_text(dir_ / file);
        if (!text) {
            add(file, "(file)", "cannot be read");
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
                file + " ends at tick " + std::to_string(read->end) +
                    ", before the measured part does (tick " + std::to_string(needed) + ")");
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
            out.emplace_back("starts, place " + std::to_string(i + 1), std::move(start.places[i]));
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
                (given ? "The pack says where a new game starts (" + path + ")"
                       : std::string("The game is saved in a room by itself (\"room\" in the "
                                     "'checkpoints' of rules/saving.json)")) +
                    ", which pack format " + std::to_string(gp::new_game_format) +
                    " brought. Say format = " + std::to_string(gp::new_game_format) +
                    ", so that a starspeed from before says it is too old for the game.");
        for (const auto& [place, start] : new_game_places())
            if (start.what == games::hooks::new_game_place::kind::screen && whole_ &&
                !gp::content_makes(content(), start.name))
                add(path, place,
                    "A new game starts at the screen '" + start.name +
                        "', and the pack has not the files that screen is made of. Give them, or "
                        "start the game at another place, for example {\"screen\": \"chart\"} or "
                        "{\"room\": \"quay\"}.");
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
            "The ship of a new game starts at the system '" + game->data().new_game.system +
                "', and no cluster of the pack has a system of that name. Name one of its systems, "
                "for example \"system\": \"" +
                some + "\", or leave 'system' out for the first of the cluster.");
    }

    /// The menu lines, sequence steps and conversations' actions that name a 3D scene: the file,
    /// the place in it and the name.
    std::vector<std::tuple<std::string, std::string, std::string>> scene3d_names() const {
        std::vector<std::tuple<std::string, std::string, std::string>> named;
        const std::string menus_path(gp::menus_file);
        if (has(menus_path) && !lfs_.contains(menus_path))
            if (const auto text = read_text(dir_ / menus_path))
                if (const auto menus = games::sequence::read_menus(*text, menus_path))
                    for (const auto& [page_name, page] : menus->pages)
                        for (std::size_t i = 0; i < page.choices.size(); ++i)
                            if (page.choices[i].what ==
                                games::sequence::menu_choice::action::scene3d)
                                named.emplace_back(menus_path,
                                                   "page '" + page_name + "', choice " +
                                                       std::to_string(i + 1),
                                                   page.choices[i].target);
        for (const auto& path : in_folder("sequences", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            if (const auto sequence = games::sequence::read_sequence(*text, path))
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
                    "is not there, and the 3D scene '" + name + "' (registered by mod " +
                        scripts.mod_of(name) +
                        ") is played with it: give it, or register the scene with set = false "
                        "(or the name of another set file)");
        }
        for (const auto& [name, path] : sets)
            if (!used.contains(name))
                add_warning(path, "(file)",
                            "no script registers a 3D scene played with this set file "
                            "(starspeed.scene3d(\"" +
                                name + "\", ...), or set = \"" + name +
                                "\" in a scene's options): it is not played");
        std::string all;
        for (const auto& r : registered)
            all += (all.empty() ? "" : ", ") + r;
        for (const auto& [file, place, name] : named)
            if (std::ranges::find(registered, name) != registered.end())
                continue;
            else if (file == games::common::new_game_file)
                add(file, place,
                    "A new game starts with the 3D scene '" + name +
                        "', and no script of the game registers a scene of that name with "
                        "starspeed.scene3d. " +
                        (registered.empty()
                             ? "The scripts register no 3D scene at all: register it, for example "
                               "starspeed.scene3d(\"" +
                                   name + "\", function(s, args) end)."
                             : "The scenes registered are " + all +
                                   ": name one of them, for example {\"scene3d\": \"" +
                                   registered.front() + "\"}."));
            else
                add(file, place,
                    "names the 3D scene '" + name +
                        "', which no script of the game registers (starspeed.scene3d)" +
                        (registered.empty() ? std::string()
                                            : "; the scenes registered are: " + all));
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
                        "is a Tiled map with no set file " + set_path +
                            " beside it, and the game reads only set files: import it (" + again +
                            "), or take it away");
            return;
        }
        const auto map = read_text(dir_ / path);
        const auto set = read_text(dir_ / set_path);
        if (!map) {
            add_warning(path, "(file)",
                        "cannot be read, so it cannot be imported again; the game reads " +
                            set_path + ", not this file");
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
        if (auto pal = games::supply::game_palette_in(files_)) {
            context.palette = pal->colours;
            context.palette_from = pal->from;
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
            add_warning(path, "(file)",
                        "cannot be imported again (" + what + "); the game reads " + set_path +
                            ", not this file");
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
                    "is not what " + path + " imports to (" +
                        (where.empty() ? std::string("they differ") : "they differ at " + where) +
                        "), and the game reads this file, not the map: import it again (" + again +
                        "), or take the map away");
    }

    /// The backdrop the tiles of the map `path` are drawn into is the picture the pack has: one that
    /// is not is a warning, as the game shows the picture.
    void check_drawn_backdrop(const std::string& path, const tiled_room& made,
                              const std::string& again) {
        const std::string picture = "pictures/" + made.drawn_name + ".png";
        const auto bytes = files_.read(picture);
        if (!bytes) {
            add_warning(picture, "(file)",
                        "is not there, and is the picture the tiles of " + path +
                            " are drawn into: import the map again (" + again + ")");
            return;
        }
        const auto there = formats::decode_png(*bytes);
        if (!there)
            return; // (told as the pictures are read)
        const auto& now = *made.drawn;
        std::string how;
        if (there->width != now.width || there->height != now.height)
            how = "it is " + std::to_string(there->width) + " by " + std::to_string(there->height) +
                  " pixels, and the map " + std::to_string(now.width) + " by " +
                  std::to_string(now.height);
        else if (now.format == content::pixel_format::rgba8 && there->format != now.format)
            how = "it is " + kind_words(kind_of(*there)) + ", and the map is drawn in full colour";
        else if (now.format != content::pixel_format::rgba8 &&
                 there->format == content::pixel_format::rgba8)
            how = "it is " + kind_words(kind_of(*there)) + ", and the map is drawn on the palette";
        else if (now.format != content::pixel_format::rgba8 &&
                 (!there->pal || !now.pal ||
                  !games::supply::differing_entries(*there->pal, *now.pal).empty()))
            how = "its palette is another";
        else if (const auto at = std::ranges::mismatch(there->pixels, now.pixels).in1;
                 at != there->pixels.end()) {
            const auto index = (at - there->pixels.begin()) / now.bytes_per_pixel();
            how = "they differ first at " + std::to_string(index % now.width) + ", " +
                  std::to_string(index / now.width);
        }
        if (!how.empty())
            add_warning(picture, "(file)",
                        "is not what the tiles of " + path + " are drawn as (" + how +
                            "), and the game shows this picture, not the map: import the map again (" +
                            again + ")");
    }

    /// The looks of forms (a script's page of the interface's controls, `kind = "form"`): every
    /// file of layouts/controls/ reads as a form's look and is one a script names, and every look
    /// of layouts/control_skins/ is one a page uses. What is on a form only its function says: the
    /// walk opens each.
    void check_forms() {
        namespace sc = games::screens;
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
        bool has_form = false;
        for (const auto& n : names_)
            if (n.ends_with(".lua") && !lfs_.contains(vfs::normalise_path(n))) {
                const auto text = read_text(dir_ / n).value_or(std::string());
                static const std::regex form(R"(kind\s*=\s*["']form["'])");
                has_form = has_form || std::regex_search(text, form);
                scripts += text + "\n";
            }
        if (files.empty() && skins.empty() && !has_form)
            return;
        if (manifest_ && has_form && manifest_->format < gp::forms_format)
            add(std::string(gp::manifest_file), "format",
                "a script of the game has a page of the kind \"form\", which pack format " +
                    std::to_string(gp::forms_format) +
                    " brought: say format = " + std::to_string(gp::forms_format) +
                    " (a starspeed from before it switches the game's script off as the page "
                    "opens)");
        auto* const game = loaded_game();
        if (!game)
            return;
        const auto named = [](const std::string& text, const std::string& path) {
            const auto name = stem_of(path);
            return text.find('"' + name + '"') != std::string::npos ||
                   text.find('\'' + name + '\'') != std::string::npos;
        };
        sc::form_sources sources;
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
        for (const auto& path : files) {
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            sc::form_look_asked asked;
            asked.keys = json::parse(*text, nullptr, false);
            asked.what = "the look of a form";
            if (asked.keys.is_discarded())
                continue; // (told as every file that is not JSON is)
            if (const auto read = sc::read_form_look(asked, sources); !read)
                add(path, "(file)", read.error().message);
            if (!named(scripts, path))
                add_warning(
                    path, "(file)",
                    "no script names this look (layout = \"" + stem_of(path) +
                        "\" in the table of a page of the kind \"form\"): it is never used");
        }
        for (const auto& path : skins) {
            const auto asked = [&](const std::string& file) {
                return named(read_text(dir_ / file).value_or(std::string()), path);
            };
            // (A skin a look's file names was read with it; any other is read here, named by a
            // script or by none.)
            if (const auto text = read_text(dir_ / path);
                text && !json::parse(*text, nullptr, false).is_discarded() &&
                std::ranges::none_of(files, asked)) {
                sc::form_look_asked look;
                look.keys = json::object({{"skin", stem_of(path)}});
                look.what = "the look of a form";
                if (const auto read = sc::read_form_look(look, sources); !read)
                    add(path, "(file)", read.error().message);
            }
            if (!named(scripts, path) && std::ranges::none_of(files, asked) &&
                !(has("layouts/controls_test.json") && asked("layouts/controls_test.json")))
                add_warning(path, "(file)",
                            "no page has this look (\"skin\": \"" + stem_of(path) +
                                "\" in a file of layouts/controls/, or skin = \"" + stem_of(path) +
                                "\" in a form's table): it is never used");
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
                    if (const auto menus = games::sequence::read_menus(*text, menus_path))
                        for (const auto& [page_name, page] : menus->pages)
                            for (std::size_t i = 0; i < page.choices.size(); ++i)
                                if (page.choices[i].what ==
                                    games::sequence::menu_choice::action::room) {
                                    named.emplace_back(menus_path,
                                                       "page '" + page_name + "', choice " +
                                                           std::to_string(i + 1),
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
                if (const auto sequence = games::sequence::read_sequence(*text, path))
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
                add(path, "(file)", "cannot be read");
                continue;
            }
            auto set = rm::read_set(*text, path);
            if (!set) {
                add_error(path, set.error());
                continue;
            }
            check_room_set(path, *set);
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
                        std::string("a room lays its ") +
                            (kind == games::ui::box_kind::words ? "words" : "choices") +
                            " over this box, which must be of the kind \"" + word +
                            "\": the game leaves it out");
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
                        "the room's set file " + rm::set_path(name) +
                            " has walking (its format 2: walkable areas, walk-behinds, a scale "
                            "line or actors), which pack format " +
                            std::to_string(gp::walking_format) +
                            " brought: say format = " + std::to_string(gp::walking_format) +
                            " (a starspeed from before walking refuses the set file as the room "
                            "is entered)");
        // (And one from before windows a set file of format 4.)
        if (manifest_ && manifest_->format < gp::room_windows_format)
            for (const auto& [name, set] : read_sets)
                if (set.format >= 4)
                    add(std::string(gp::manifest_file), "format",
                        "the room's set file " + rm::set_path(name) +
                            " has windows (its format 4), which pack format " +
                            std::to_string(gp::room_windows_format) +
                            " brought: say format = " + std::to_string(gp::room_windows_format) +
                            " (a starspeed from before windows refuses the set file as the room "
                            "is entered)");
        // (And one from before emitters a set file of format 5.)
        if (manifest_ && manifest_->format < gp::room_emitters_format)
            for (const auto& [name, set] : read_sets)
                if (set.format >= 5)
                    add(std::string(gp::manifest_file), "format",
                        "The room's set file " + rm::set_path(name) +
                            " has emitters (its format 5), which pack format " +
                            std::to_string(gp::room_emitters_format) +
                            " brought. Set format = " + std::to_string(gp::room_emitters_format) +
                            " in game.toml: an earlier starspeed refuses the set file as the room "
                            "is entered.");
        // (A starspeed from before entries and exits refuses a set file of format 3 as its room is
        // entered, and a menu or a sequence that enters a room, or a room inside a checkpoint, as
        // the game starts.)
        if (manifest_ && manifest_->format < gp::room_exits_format) {
            const auto needs = [&](const std::string& file, const std::string& what) {
                add(std::string(gp::manifest_file), "format",
                    file + " has " + what + ", which pack format " +
                        std::to_string(gp::room_exits_format) +
                        " brought: say format = " + std::to_string(gp::room_exits_format));
            };
            for (const auto& [name, set] : read_sets)
                if (set.format >= 3)
                    needs(rm::set_path(name), "entries or exits (its format 3)");
            if (front_end_rooms)
                needs("the menus or a sequence", "a line or a step that enters a room");
            if (room_state_used)
                needs("a conversation", "the action room_state:");
            for (const auto& [file, place, name] : named)
                // (A sequence's entry asks for nothing the set file that gives it does not.)
                if (name.find(':') != std::string::npos && !file.starts_with("benchmarks/")) {
                    needs(file, "an action that enters a room by an entry (room:<name>:<entry>)");
                    break;
                }
            if (game && game->data().saving.allows("room") && game->data().saving.declared)
                needs("rules/saving.json", "a room inside a checkpoint (saving in rooms)");
        }
        if (manifest_ && has_rooms && manifest_->format < gp::rooms_format)
            add(std::string(gp::manifest_file), "format",
                "the game has rooms (" +
                    (set_files.empty() ? "registered by its scripts" : set_files.front()) +
                    "), which pack format " + std::to_string(gp::rooms_format) +
                    " brought: say format = " + std::to_string(gp::rooms_format) +
                    " (a starspeed from before rooms switches the game's script off at "
                    "starspeed.room, and leaves its rooms out)");
        if (!scripts) {
            if (game)
                for (const auto& [file, place, name] : named)
                    add(file, place,
                        "names the room '" + name +
                            "', and this program runs no scripts to register one");
            return;
        }
        if (const auto* const ports = whole_ ? whole_->ports() : nullptr)
            for (const auto& [name, rule] : ports->ports)
                if (!rule.board_room.empty())
                    named.emplace_back(
                        std::string(games::supply::ports_path), "'ports' '" + name + "' 'board'",
                        rule.board_room +
                            (rule.board_entry.empty() ? std::string() : ":" + rule.board_entry));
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
                    "is not there, and the room '" + name + "' (registered by mod " +
                        scripts->mod_of(name) +
                        ") is entered with it: give it, or register the room with set = false "
                        "(or the name of another set file)");
        }
        for (const auto& [name, path] : sets)
            if (!used.contains(name))
                add_warning(path, "(file)",
                            "no script registers a room entered with this set file "
                            "(starspeed.room(\"" +
                                name + "\", ...), or set = \"" + name +
                                "\" in a room's options): it is never entered");
        // The talks the rooms show (`talks`): each said by an object of the room's set file (a
        // warning: its script may make it), of a species the game has a conversation with.
        std::optional<std::set<int>> talking;
        for (const auto& name : registered) {
            const auto options = scripts->options(name);
            if (!options || options->talks.empty())
                continue;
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
                                    if (entry.is_object() && entry.contains("species") &&
                                        entry["species"].is_number_integer())
                                        talking->insert(entry["species"].get<int>());
                        }
                }
            }
            const std::string file =
                options->set ? rm::set_path(*options->set)
                             : "the room '" + name + "' (mod " + scripts->mod_of(name) + ")";
            const auto set = options->set ? read_sets.find(*options->set) : read_sets.end();
            for (const auto& [talk, said] : options->talks) {
                const std::string place = "talks." + talk;
                if (!talking->contains(said.species))
                    add(file, place,
                        "the room '" + name + "' shows the talk of the species " +
                            std::to_string(said.species) +
                            ", and the game has no conversation with it (" +
                            (conversation_index_path().empty() ? std::string("it lists none")
                                                               : conversation_index_path()) +
                            ")");
                const auto is_it = [&](const rm::object_record& o) { return o.id == said.by; };
                if (set != read_sets.end() && std::ranges::none_of(set->second.objects, is_it) &&
                    std::ranges::none_of(set->second.actors, is_it))
                    add_warning(file, place,
                                "the talk is said by '" + said.by +
                                    "', which the set file has not: the room's script must make "
                                    "it (r.object) before it asks for the talk");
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
                    what + " the room '" + name +
                        "', which no script of the game registers (starspeed.room)" +
                        (registered.empty() ? std::string()
                                            : "; the rooms registered are: " + all));
                return;
            }
            if (entry.empty())
                return;
            const auto options = scripts->options(name);
            const auto* const set = set_of(name);
            if (!options || !options->set)
                add(file, place,
                    what + " the room '" + name + "' by the entry '" + entry +
                        "', and the room has no set file to give entries");
            else if (set && !set->entry(entry))
                add(file, place,
                    what + " the room '" + name + "' by the entry '" + entry + "', which " +
                        rm::set_path(*options->set) + " has not (its 'entries')");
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
                            "objects[" + std::to_string(i) + "] (" + set.objects[i].id + ").exit",
                            exit->room + (exit->entry.empty() ? std::string() : ":" + exit->entry),
                            "goes to");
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
                "A new game starts in the room '" + name +
                    "', and no script of the game registers a room of that name with "
                    "starspeed.room. " +
                    (registered.empty()
                         ? std::string("The scripts register no room at all: register it, for "
                                       "example starspeed.room(\"") +
                               name + "\", function(r, args) end)."
                         : "The rooms registered are " + all +
                               ": name one of them, for example "
                               "{\"room\": \"" +
                               registered.front() + "\"}."));
            return;
        }
        if (entry.empty() || (set && set->entry(entry)))
            return;
        std::string some;
        if (set)
            for (const auto& e : set->entries)
                some += (some.empty() ? "" : ", ") + e.id;
        add(file, place,
            "A new game starts in the room '" + name + "' by the entry '" + entry +
                "', and the room's set file has no entry of that name. " +
                (some.empty() ? "It has no entries: leave 'entry' out, for example {\"room\": \"" +
                                    name + "\"}."
                              : "It has " + some + ": name one of them, for example {\"room\": \"" +
                                    name + "\", \"entry\": \"" + set->entries.front().id + "\"}."));
    }

    /// A room's set file judged against the pack: its backdrop is a picture of the pack's (and,
    /// with a space, of its size: a warning), and each object's sprite is one of the pack's
    /// with the tags its states play, and is on the room's space (a warning).
    void check_room_set(const std::string& file, const games::room::room_set& set) {
        namespace rm = games::room;
        core::layout_space space = set.space;
        if (!set.backdrop.empty()) {
            const std::string picture = "pictures/" + set.backdrop + ".png";
            const auto image = has(picture) ? decode_picture(picture) : std::nullopt;
            if (!image || !image->valid()) {
                add(file, "backdrop",
                    "names the picture " + picture +
                        ", which the pack has not (or cannot be read)");
            } else if (!set.space_given) {
                space.width = image->width;
                space.height = image->height;
            } else if (image->width != set.space.width || image->height != set.space.height) {
                add_warning(file, "backdrop",
                            picture + " is " + std::to_string(image->width) + " by " +
                                std::to_string(image->height) + ", and the room's space " +
                                std::to_string(set.space.width) + " by " +
                                std::to_string(set.space.height) +
                                ": it is drawn at its own size from the top left corner");
            }
        }
        for (std::size_t i = 0; i < set.objects.size(); ++i) {
            const auto& o = set.objects[i];
            const std::string place = "objects[" + std::to_string(i) + "] (" + o.id + ")";
            std::optional<render::rect> box;
            if (!o.sprite.empty()) {
                const auto sprite = read_sprite_file(o.sprite, true);
                if (!sprite) {
                    add(file, place + ".sprite",
                        "names the sprite '" + o.sprite +
                            "', which cannot be had: " + sprite.error().message);
                    continue;
                }
                for (const auto& [name, state] : o.states)
                    if ((*sprite)->tag_index(state.tag) < 0) {
                        std::string tags;
                        for (const auto& t : (*sprite)->tags)
                            tags += (tags.empty() ? "" : ", ") + t.name;
                        add(file, place + ".states." + name,
                            "plays the tag '" + state.tag + "', which the sprite '" + o.sprite +
                                "' has not (it has: " + tags + ")");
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
                            "is wholly off the room's space (" + std::to_string(space.width) +
                                " by " + std::to_string(space.height) +
                                "): it is never seen, nor pointed at");
        }
        check_room_windows(file, set, space);
        check_room_emitters(file, set, space);
        check_room_walking(file, set);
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
        return (kind == kinds.end() ? file + " has no kind of particles '" + effect + "'."
                                    : "the kind of particles '" + effect + "' has no 'rate' in " +
                                          file + ", so an emitter gives none of it off.") +
               (known.empty() ? " Add one there with a 'rate', for example 16."
                              : " The kinds an emitter can give off are: " + known + ".");
    }

    /// A room's emitters: each gives off a kind of particles the pack has, from a place in the room
    /// (a warning), in a pack that asks for lighting (a warning).
    void check_room_emitters(const std::string& file, const games::room::room_set& set,
                             const core::layout_space& space) {
        if (set.emitters.empty())
            return;
        if (!files_.exists(std::string(games::supply::lighting_path)))
            add_warning(file, "emitters",
                        "The pack has no " + std::string(games::supply::lighting_path) +
                            ", so no particles are drawn. Add the file: {} is enough.");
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
                            "None of its particles come into the room, whose space is " +
                                std::to_string(space.width) + " by " +
                                std::to_string(space.height) +
                                " units. Give it an 'at' nearer to the room.");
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
            add_warning(file, "windows",
                        "the room has no backdrop, so nothing is drawn about the windows' panes, "
                        "and nothing is seen in them where the game cannot look out. Give the "
                        "room a 'backdrop'.");
        if (game_ && game_->data().fight_world.world != games::combat::fight_world::kind::wide)
            add_warning(file, "windows",
                        "the game's flights are not in the wide world (rules/fight_world.json), "
                        "so a window has nothing to look out on, and shows what the backdrop has "
                        "painted there.");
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
                            "is wholly off the room's space (" + std::to_string(space.width) +
                                " by " + std::to_string(space.height) + "): it is never seen");
            const std::string picture = "pictures/" + w.glass + ".png";
            if (!w.glass.empty() && !lfs_.contains(vfs::normalise_path(picture))) {
                const auto mask = has(picture) ? decode_picture(picture) : std::nullopt;
                if (!mask || !mask->valid())
                    add(file, place + ".glass",
                        "names the picture " + picture +
                            ", which the pack has not (or cannot be read)");
                else if (const auto wrong = rm::mask_fault(w, *mask); !wrong.empty())
                    add(file, place + ".glass", picture + ": " + wrong);
            }
            if (w.system.empty()) {
                if (w.on != "ship" && !spelled.empty() && !somewhere(w.on))
                    add_warning(file, place + ".on",
                                "no system of the pack has a body called '" + w.on +
                                    "', so the window shows what the backdrop has painted there. "
                                    "Use \"ship\", or a body that 'scenery' of "
                                    "content/cockpit.json gives a system, for example "
                                    "\"sys.second\".");
                continue;
            }
            if (!systems.empty() && !systems.contains(small_letters(w.system))) {
                add(file, place + ".system",
                    "no system of the pack is called '" + w.system +
                        "'. Use a system's name as the pack's clusters spell it, for example "
                        "\"Harbour\", or leave 'system' out for the one the ship is at.");
            } else if (w.on == "ship") {
                add_warning(file, place + ".system",
                            "the window is on the player's ship, which is at whatever system the "
                            "game has it, so elsewhere than at '" +
                                w.system +
                                "' the window shows what the backdrop has painted there. Leave "
                                "'system' out.");
            } else {
                const auto there = bodies_of(w.system, layout_of(w.system));
                if (std::ranges::find(there, w.on, &body_fact::id) == there.end())
                    add(file, place + ".on",
                        "the system '" + w.system + "' has no " + w.on +
                            ", so there is nothing to look out from. Its bodies are those of "
                            "'scenery' of content/cockpit.json.");
            }
        }
    }

    /// A room's walking: each actor's costume is a sprite of the pack's with the tags an actor
    /// stands and walks by; an actor stands in a walkable area, and a place an object walks the
    /// player's actor to is in one and can be reached from where that actor stands (warnings);
    /// walk-behinds need a backdrop, and a player's actor walkable areas (warnings).
    void check_room_walking(const std::string& file, const games::room::room_set& set) {
        namespace rm = games::room;
        const rm::walk_map* walks = set.walks.get();
        int player = -1;
        for (std::size_t i = 0; i < set.actors.size(); ++i) {
            const auto& a = set.actors[i];
            const std::string place = "actors[" + std::to_string(i) + "] (" + a.id + ")";
            if (a.actor && a.actor->player)
                player = static_cast<int>(i);
            const auto sprite = read_sprite_file(a.sprite, true);
            if (!sprite) {
                add(file, place + ".costume",
                    "names the sprite '" + a.sprite +
                        "', which cannot be had: " + sprite.error().message);
            } else if (const auto missing = rm::costume_fault(**sprite); !missing.empty()) {
                add(file, place + ".costume", "the sprite '" + a.sprite + "' " + missing);
            }
            if (!walks) {
                if (a.actor && a.actor->player)
                    add_warning(file, place,
                                "is the player's actor, and the room has no 'walkable' areas: "
                                "a click on the floor walks it nowhere");
            } else if (walks->area_of({a.x, a.y}) < 0) {
                add_warning(file, place,
                            "stands outside every walkable area: its first walk goes straight to "
                            "the nearest point of the nearest one");
            }
        }
        if (!set.walk_behinds.empty() && set.backdrop.empty())
            add_warning(file, "walk_behinds",
                        "the room has no backdrop, whose pixels a walk-behind is drawn with: "
                        "they are drawn as nothing");
        for (std::size_t i = 0; i < set.objects.size(); ++i) {
            const auto& o = set.objects[i];
            if (!o.walk_to)
                continue;
            const std::string place = "objects[" + std::to_string(i) + "] (" + o.id + ").walk_to";
            if (player < 0) {
                add_warning(file, place,
                            "the room has no player's actor (an actor with \"player\": true) to "
                            "walk there: the object is acted on where it is");
                continue;
            }
            if (!walks)
                continue;
            const rm::walk_point to{o.walk_to->first, o.walk_to->second};
            const auto& p = set.actors[static_cast<std::size_t>(player)];
            if (walks->area_of(to) < 0) {
                add_warning(file, place,
                            "is outside every walkable area: the player's actor walks to the "
                            "nearest point it can reach");
                continue;
            }
            // (As the game walks it: from outside every area, first to the nearest one.)
            if (!walks->find({p.x, p.y}, to).reaches)
                add_warning(file, place,
                            "cannot be reached from where the player's actor '" + p.id +
                                "' stands (another walkable area, or holes in the way): it walks "
                                "to the nearest point it can reach");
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
                    add(index_path, "(file)",
                        "there is no such file; [program] conversations in game.toml (or "
                        "game.json) names it: give the list of the game's conversations there, "
                        "or remove the name");
            }
        }
        for (const auto& path : in_folder("dialog", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            const auto in = json::parse(*text, nullptr, false);
            if (path == index_path && (in.is_discarded() || !in.is_array())) {
                if (in.is_discarded()) {
                    add(path, "(file)", "is not JSON" + core::json_fault_note(*text));
                    continue;
                }
                const char* is = in.is_object()    ? "an object"
                                 : in.is_string()  ? "text"
                                 : in.is_number()  ? "a number"
                                 : in.is_boolean() ? "true or false"
                                                   : "null";
                add(path, "(file)",
                    std::string("must be a list of conversations, one object for each "
                                "({\"cluster\": 1, \"species\": 2, \"graph\": \"<a file of "
                                "dialog/>\", \"bin\": \"<its words file>\"}); it is ") +
                        is);
                continue;
            }
            if (!in.is_discarded() && in.is_array()) {
                check_conversation_index(path, in);
                continue;
            }
            if (in.is_discarded()) {
                add(path, "(file)", "is not JSON" + core::json_fault_note(*text));
                continue;
            }
            if (!in.is_object()) {
                add(path, "(file)", "is not a JSON object");
                continue;
            }
            if (in.contains("states"))
                check_conversation(path, in);
            else
                check_graph(path, in);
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
                kinds.try_emplace(use.variable, known{false, "the program keeps it as a number"});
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
                    what = "copies '" + use.other + "', which holds " +
                           (from->second.text ? "text" : "a number") + " (" + from->second.why +
                           "), to '" + use.variable + "', which holds " +
                           (text ? "text" : "a number") + " (" + why +
                           "): a variable holds a number or a text, one or the other";
            } else if (text && use.kind == as::number) {
                what = "'" + use.variable + "' holds text (" + why + "), and here " + use.how +
                       ": a text is compared only with a text (== or !=), and set to a text or "
                       "copied from one";
            } else if (!text && use.kind == as::text) {
                what = "'" + use.variable + "' holds a number (" + why + "), and here " + use.how +
                       ": a variable holds a number or a text, one or the other";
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
            if (!lfs_.contains(vfs::normalise_path(path)) && !content().picture(name))
                add(file, place,
                    "names " + path +
                        ", which is not there or cannot be read. Add that palette picture to the "
                        "pack, or correct the name: it is the file's path under pictures/ without "
                        "'.png', for example \"systems/harbour\".");
        });
        each("terrains", lists.terrains, [&](const std::string& place, const std::string& name) {
            const std::string scene = std::string(gp::scenes_2d) + name + ".json";
            if (!has(scene) && !lfs_.contains(vfs::normalise_path(scene)))
                add(file, place,
                    "names " + scene +
                        ", which is not there. Add that terrain scene to the pack, or give the "
                        "name "
                        "of one it has, without the folder and '.json', for example \"bridge\".");
            else
                check_scene(file, place, "of", name, true);
        });
        const auto& set = content().cockpit().scenery.models.set;
        const auto meshes = content().mesh_names(set);
        each("models", lists.models, [&](const std::string& place, const std::string& name) {
            if (std::ranges::find(meshes, name, &std::pair<std::string, int>::first) ==
                meshes.end())
                add(file, place,
                    "names the model '" + name + "', which the scenery's set '" + set +
                        "' does not have. Add it to models/" + set +
                        ".json, or name a model that list has" +
                        (meshes.empty() ? std::string()
                                        : ", for example \"" + meshes.front().first + "\"") +
                        ".");
        });
    }

    /// A scene a conversation names (`pan`: the speaker's flip-book; `terrain` and `ship_terrain`:
    /// the picture behind it) reads as the game reads it. Told in the reader's own words, which
    /// name the scene's file (and say when its picture is not a palette picture), once for each
    /// scene.
    void check_scene(const std::string& file, const std::string& place, const std::string& key,
                     const std::string& name, bool terrain) {
        const std::string scene = std::string(gp::scenes_2d) + name + ".json";
        if (lfs_.contains(vfs::normalise_path(scene)) || !told_.insert(scene).second)
            return;
        if (!has(scene)) {
            add(file, place, "'" + key + "' names " + scene + ", which is not there");
            return;
        }
        // (A speaker may be a sprite: it is read as the game reads one.)
        if (const auto text = read_text(dir_ / scene);
            !terrain && text && games::supply::is_sprite_scene(*text)) {
            if (lazy_->sprite_speaker(name))
                return;
            const auto fault = lazy_->sprite_speaker_fault(name);
            add_error(scene,
                      core::error{core::errc::invalid,
                                  fault.empty() ? "cannot be read as a sprite speaker" : fault});
            return;
        }
        if (terrain ? static_cast<bool>(lazy_->terrain(name))
                    : static_cast<bool>(lazy_->animation(name)))
            return;
        const auto fault = terrain ? lazy_->terrain_fault(name) : lazy_->animation_fault(name);
        if (frames_told_.contains(scene) && fault.find("is not wholly inside the picture") !=
                                                std::string::npos)
            return; // (told, with the fix, by the check of the scene's frames)
        add_error(scene, core::error{core::errc::invalid,
                                     fault.empty() ? "cannot be read as a scene" : fault});
    }

    /// The index of the conversations a game's `[program] conversations` names: a list of entries,
    /// each an object whose `graph` is a conversation of this folder.
    void check_conversation_index(const std::string& path, const json& in) {
        for (std::size_t i = 0; i < in.size(); ++i) {
            const std::string place = "entry " + std::to_string(i);
            if (!in[i].is_object()) {
                add(path, place, "is not an object");
                continue;
            }
            const auto graph = in[i].find("graph");
            if (graph == in[i].end() || !graph->is_string()) {
                add(path, place, "'graph' must be the name of a conversation of this folder");
                continue;
            }
            if (!std::filesystem::exists(dir_ / "dialog" / (graph->get<std::string>() + ".json")))
                add(path, place,
                    "'graph' names dialog/" + graph->get<std::string>() +
                        ".json, which is not there");
            for (const char* key : {"pan", "terrain", "ship_terrain"})
                if (const auto name = in[i].find(key);
                    name != in[i].end() && name->is_string() && !name->get<std::string>().empty())
                    check_scene(path, place, key, name->get<std::string>(),
                                std::string(key) != "pan");
        }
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
                    "cannot be reached from the start node '" + parsed->start + "'");
            for (std::size_t i = 0; i < node.choices.size(); ++i)
                if (node.choices[i].target.empty())
                    add(path, "node '" + id + "', choice " + std::to_string(i + 1),
                        "has no target (a choice leads to a node; a node with no choices ends the "
                        "talk)");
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
        for (const auto& [id, state] : conversation.states) {
            if (!reached.contains(id))
                add(path, "state '" + id + "'", "cannot be reached from the start rules");
            const auto check = [&](const std::string& target, const std::string& at) {
                if (is_state(target) && !conversation.find(target))
                    add(path, "state '" + id + "'",
                        at + " leads to '" + target + "', which is not a state");
            };
            for (std::size_t i = 0; i < state.choices.size(); ++i)
                check(state.choices[i].target, "choice " + std::to_string(i + 1));
        }
    }

    /// The star map in three dimensions: the format that brought it, and the keys of the flat map
    /// that it does not read.
    void check_star_map(const std::string& file, const json& in) {
        if (manifest_->format < gp::star_map_format)
            add(std::string(gp::manifest_file), "format",
                "This pack's " + file + " has \"mode\": \"space\", which needs pack format " +
                    std::to_string(gp::star_map_format) +
                    ", but game.toml asks for an earlier format or for none. Set format = " +
                    std::to_string(gp::star_map_format) +
                    ", so that an earlier starspeed says that it needs a newer one.");
        for (const char* key : {"eye", "steps"})
            if (in.contains(key))
                add_warning(file, key,
                            "The star map in three dimensions (\"mode\": \"space\") does not read "
                            "this key: it finds its own distance and turns by itself. Leave the "
                            "key out, or use \"mode\": \"map\" for a flat map.");
        if (in.contains("map") && in.at("map").is_object() && in.at("map").contains("dim"))
            add_warning(file, "map.dim",
                        "The star map in three dimensions (\"mode\": \"space\") does not draw this "
                        "picture. Leave the key out, or use \"mode\": \"map\" for a flat map.");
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
                add_warning(path, "systems",
                            "All the systems have the same height (the third number of "
                            "'position'), so the star map in three dimensions is a flat disc. "
                            "Give them different heights, for example [60, 120, 20] and "
                            "[150, 50, 80].");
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
            add_warning(file, "(file)",
                        "The file is not used: it says how the star map in three dimensions "
                        "looks, and layouts/chart.json does not have \"mode\": \"space\". Set that "
                        "mode, or take the file out of the pack.");
            return;
        }
        if (layout.map && layout.map->dots && layout.map->dots->colour)
            add_warning("layouts/chart.json", "map.dots.colour",
                        "The colour is not used, because " + file +
                            " says how the systems look. Leave the key out.");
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
            add(file, place,
                "The pack has no system called '" + name + "'. Its systems are: " + all +
                    ". A system with an id is called by it.");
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
                    "The line between '" + line.from + "' and '" + line.to +
                        "' is given already, by lines.list[" + std::to_string(first->second) +
                        "]. Leave one of the two out: which way round a line is given does not "
                        "matter.");
        }
        check_star_map_room(file, *look, layout);
        check_star_map_picture(file, "dots.picture", look->dots.picture);
        for (const auto& [name, system] : look->systems)
            check_star_map_picture(file, "systems." + name + ".picture", system.picture);
        for (const auto& [name, system] : look->systems)
            if (system.colour &&
                look->shape_of(&system) == games::supply::star_map_look::shape::picture)
                add_warning(file, "systems." + name + ".colour",
                            "The colour is not used, because the system is drawn as the picture " +
                                (system.picture.empty()
                                     ? "'" + look->dots.picture + "' that 'dots' gives all systems"
                                     : "'" + system.picture + "'") +
                                ". Leave the colour out, or give the system a shape too, for "
                                "example \"shape\": \"ball\".");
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
            "The room left free at the edges leaves too little of the view for the map: " +
                told(v.width - 2 * room->sides) + " units across and " +
                told(v.height - room->above - room->below) + " down, of " +
                std::to_string(v.width) + " by " + std::to_string(v.height) +
                ". Leave at least a quarter of the view each way, with the map's middle ('centre' "
                "of layouts/chart.json) inside it, for example {\"sides\": " +
                told(v.width / 16.0) + ", \"above\": " + told(v.height / 10.0) +
                ", \"below\": " + told(v.height / 18.0) + "}.");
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
                add_warning(file, "lines.which",
                            "\"near\" draws " + std::to_string(lines) + " lines in " + name +
                                ", which hide the systems and are slow to draw. Give the lines "
                                "that matter in 'list', with \"which\": \"listed\".");
        }
    }

    void check_star_map_picture(const std::string& file, const std::string& place,
                                const std::string& name) {
        const std::string path = "pictures/" + name + ".png";
        if (name.empty() || lfs_.contains(vfs::normalise_path(path)))
            return;
        if (!has(path)) {
            add(file, place,
                "The pack has no picture " + path +
                    ". Add it, or leave the key out for a shaded ball.");
            return;
        }
        constexpr int most = 1024;
        const auto facts = facts_of(path);
        if (!facts)
            add(file, place,
                "The picture " + path +
                    " cannot be read, so a shaded ball is drawn. Save it again as a PNG.");
        else if (facts->width > most || facts->height > most)
            add_warning(file, place,
                        "The picture " + path + " is " + std::to_string(facts->width) + " by " +
                            std::to_string(facts->height) +
                            " pixels, much larger than it is drawn. A picture of 128 by 128 is "
                            "enough.");
    }

    /// The colours that are drawn in palette entries (the names' always, the others in a pack that
    /// is not in true colour): each has one near it.
    void check_star_map_colours(const std::string& file, const games::supply::star_map_look& look,
                                const games::screens::chart_layout& layout) {
        const auto picture =
            layout.map ? facts_of("pictures/" + layout.map->picture + ".png") : std::nullopt;
        if (!picture || !picture->pal)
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
                add_warning(file, place,
                            "The colour " + told(*wanted) + " is drawn as " + told(got) +
                                ", the nearest of the 256 colours of the chart's picture, which "
                                "looks different. Give a colour nearer to one of them.");
        };
        near("names.colour", look.names.colour);
        near("names.chosen_colour", look.names.chosen_colour);
        if (manifest_->display && manifest_->display->truecolour)
            return;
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

    /// Which chart draws: the layout's `mode`, or without one the first the game allows (a map whose
    /// picture is there, the cockpit's chart, the list). Said when the mode asked for can never draw, and
    /// when the chart that draws is not the one the layout's keys suggest.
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
        if (gives_map && in.at("map").contains("picture") && in.at("map").at("picture").is_string())
            map_picture = in.at("map").at("picture").get<std::string>();
        const std::string map_path = "pictures/" + map_picture + ".png";
        const bool map_exists = gives_map && !map_picture.empty() && has(map_path);
        // (The map is drawn only on an 8-bit picture: with any other the chart is the list.)
        const auto map_facts = map_exists ? facts_of(map_path) : std::nullopt;
        const bool map_wrong_kind = map_facts && !is_8_bit(map_facts->kind);
        const bool map_there = map_exists && !map_wrong_kind;
        const bool has_cockpit = !content().cockpit().picture.empty();
        const std::size_t labels = content().screens().chart.labels.size();
        const bool cockpit_chart = has_cockpit && labels >= 4;
        // Why the cockpit's chart cannot draw, or nothing.
        const std::string no_cockpit =
            !has_cockpit ? "the game has no cockpit (content/cockpit.json gives no 'picture')"
            : labels < 4 ? "chart.labels of content/screen_words.json has " +
                               std::to_string(labels) + " words, and the cockpit's chart needs four"
                         : std::string();
        // Why the map cannot draw, or nothing.
        const std::string no_map =
            !gives_map       ? "the layout has no 'map'"
            : map_wrong_kind ? "the picture '" + map_picture + "' (" + map_path + ") is " +
                                   kind_words(map_facts->kind) +
                                   ", and the map is drawn only on a palette picture (an 8-bit PNG "
                                   "on the game's "
                                   "palette: " +
                                   convert_words(map_path, 0, 0) + ")"
            : !map_exists
                ? "there is no picture '" + map_picture + "' (pictures/" + map_picture + ".png)"
                : std::string();
        if (map_there)
            check_picture_size(file, "map", map_path, content().chart_layout().space.width,
                               content().chart_layout().space.height);
        if (in.contains("mode") && in.at("mode").is_string()) {
            const auto mode = in.at("mode").get<std::string>();
            if (mode == "space")
                check_star_map(file, in);
            if ((mode == "map" || mode == "space") && !no_map.empty())
                add(file, "mode",
                    "\"" + mode + "\" can never draw: " + no_map + "; the list is drawn");
            else if (mode == "cockpit" && !no_cockpit.empty())
                add(file, "mode",
                    "\"cockpit\" can never draw: " + no_cockpit + "; the list is drawn");
            else if (mode == "plain" && !in.contains("plain") && in.contains("space") &&
                     in.at("space") != json::parse("[320, 200]"))
                add(file, "mode",
                    "\"plain\" draws the list, and the layout has no 'plain': the title, the list "
                    "and the help take the places of the original games' chart, which are for a "
                    "space 320 by 200");
            return;
        }
        // No mode: the chart is the first of the map, the cockpit's and the list that the game can draw.
        const std::string drawn = map_there ? "map" : cockpit_chart ? "cockpit's chart" : "list";
        // (A map writes the list's title and help and its journey lines, so its 'plain' is used.)
        if (in.contains("plain") && !map_there && cockpit_chart)
            add(file, "plain",
                "is never drawn: the cockpit's chart draws (the game has a cockpit and " +
                    std::to_string(labels) + " chart.labels); give \"mode\": \"plain\" for the list");
        if (gives_map && !map_there)
            add(file, "map",
                "cannot be drawn: " + no_map + "; the " + drawn + " draws instead (" +
                    (map_wrong_kind ? "convert the picture" : "give the picture") +
                    ", or leave 'map' out)");
        if (in.contains("cockpit") && !cockpit_chart && !gives_map)
            add(file, "cockpit",
                "places the cockpit's picture, and the cockpit's chart cannot draw: " + no_cockpit +
                    "; the list draws");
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
                lines.push_back(text.substr(from, cut == std::string::npos ? std::string::npos
                                                                           : cut - from));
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
                    if (!entry.is_object() || !entry.contains("bin") || !entry.at("bin").is_string())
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
                        warn(at + " prose line " + std::to_string(i + 1),
                             "'" + lines[i] + "' is " + std::to_string(wide) +
                                 " units wide in the 'talk' font: it starts at x " +
                                 std::to_string(layout->text_x) + " and ends at " +
                                 std::to_string(layout->text_x + wide) +
                                 ", past the window's right edge, " + std::to_string(right) +
                                 ", by " + std::to_string(layout->text_x + wide - right) +
                                 " units, and the end of the line is cut off; the game does not "
                                 "wrap a line, so break it into shorter lines of the 'prose' list");
                }
                // (The translator draws lines from the top of the window and stops after the one
                // whose end is lower than `text_depth`: that many lines are shown, the rest are
                // reached by scrolling. A talk shown with captions has no such window: it wraps the
                // words itself and turns through all of them, two lines at a time.)
                const int shown = depth / pitch + 1;
                if (!layout->captions && static_cast<int>(lines.size()) > shown)
                    warn(at + " prose",
                         std::to_string(lines.size()) + " lines of " + std::to_string(pitch) +
                             " units in the 'talk' font, and the window shows " +
                             std::to_string(shown) + " ('text_depth' is " + std::to_string(depth) +
                             "): the last " + std::to_string(static_cast<int>(lines.size()) - shown) +
                             " can only be read by scrolling; say less, or give the window more "
                             "'text_depth'");
                // The choices' labels against their buttons.
                if (!body || body->empty())
                    continue;
                const auto& label_font = (*body)[layout->label_font == 1
                                                     ? std::min<std::size_t>(1, body->size() - 1)
                                                     : 0];
                for (const bool is_left : {true, false}) {
                    const auto side = node.find(is_left ? "left" : "right");
                    if (side == node.end() || !side->is_array())
                        continue;
                    for (std::size_t e = 0; e < side->size(); ++e) {
                        const int number = (is_left ? layout->first_choice() : layout->first_button()) +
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
                        const int cut_w = is_left ? layout->button_cut.w
                                                  : layout->right_button_cut.value_or(
                                                                              layout->button_cut)
                                                        .w;
                        const bool by_picture = place.corner.x + cut_w < place.right;
                        const int edge = by_picture ? place.corner.x + cut_w : place.right;
                        if (x + wide > edge)
                            warn(at + (is_left ? " left " : " right ") + std::to_string(e + 1),
                                 "the label '" + label + "' is " + std::to_string(wide) +
                                     " units wide: it starts at x " + std::to_string(x) +
                                     " and ends at " + std::to_string(x + wide) +
                                     ", past its button's " +
                                     (by_picture ? "picture's right edge, " : "right edge, ") +
                                     std::to_string(edge) + ", by " +
                                     std::to_string(x + wide - edge) +
                                     " units; shorten the label");
                    }
                }
            }
            if (more > 0)
                add_warning(path, "(file)",
                            std::to_string(more) +
                                " more places of this file are too much for the window or a button");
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
                            "kind " + std::to_string(i) + " ('" + kinds[i] +
                                "') of rules/systems.json has no name here, so the system page "
                                "shows it as 'TYPE " +
                                std::to_string(i) +
                                "'; give 'deposit_kinds' a name for each of the " +
                                std::to_string(kinds.size()) + " kinds, in the order of 'kinds'");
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
        int cell_wide = render::raster::text_width(*font, "TYPE 00");
        for (const auto& word : said)
            cell_wide = std::max(cell_wide, render::raster::text_width(*font, word));
        cell_wide += render::raster::text_width(
            *font, page.mined_mark.empty() ? " (MINED)" : page.mined_mark);
        const int columns = std::max(1, view.deposits.columns);
        const int count = places > 0 ? places : 11;
        for (int i = 0; i < count; ++i) {
            const std::array<int, 4> cell{view.deposits.first.x + (i % columns) * view.deposits.across,
                                          view.deposits.first.y + (i / columns) * view.deposits.down,
                                          cell_wide, high};
            if (!overlap(status, cell))
                continue;
            add_warning("layouts/system_view.json", "status",
                        "the status line " + rectangle(status) +
                            " (x, y, width, height in units) overlaps place " +
                            std::to_string(i + 1) + " of the deposit list, " + rectangle(cell) +
                            ", where the page writes a deposit; move 'status' or 'deposits' (the "
                            "list has " +
                            std::to_string(count) + " places, " + std::to_string(columns) +
                            " to a row)");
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
        // (A Tiled map a room's set file is imported from: the game reads the set file.)
        // (The files its tilesets name are left out by `check_unused`.)
        if (path.ends_with(".tmj") &&
            (path.starts_with("rooms/") || path.find("/rooms/") != std::string::npos))
            return true;
        std::string lower = path;
        std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        for (const std::string_view name :
             {"readme.md", "license", "licence", "assets.toml", "notices.md", "changelog.md"})
            if (lower == name)
                return true;
        // (A licence beside a font or a picture, in any folder: LICENSE-DejaVu.txt, licence.md.)
        const auto base = lower.substr(lower.rfind('/') == std::string::npos ? 0 : lower.rfind('/') + 1);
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
                add(trace.generic_string(), "(file)", "the trace of a run cannot be read");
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
        for (const auto& name : names_) {
            if (is_workfile(name) || lfs_.contains(vfs::normalise_path(name)) ||
                read.contains(vfs::normalise_path(name)))
                continue;
            add_warning(name, "(file)",
                        "no run read this file (" + std::to_string(options_.traces.size()) +
                            (options_.traces.size() > 1 ? " traces" : " trace") +
                            " given): leave it out of the pack, or play what reads it");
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

encounter_checker::encounter_checker(const fs::path& dir)
    : held_(new held{checker(dir, {}), {}}) {
    held_->facts = held_->rules.prepare_encounters();
}

encounter_checker::~encounter_checker() = default;

const encounter_facts& encounter_checker::facts() const { return held_->facts; }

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
