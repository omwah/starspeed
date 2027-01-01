#include "games/wide/pack/pack_content.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/screen_parts.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/trade_page_record.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/supply/words_json.h"
#include "games/common/trade/trade.h"
#include "games/wide/pack/font_atlas.h"
#include "games/wide/pack/json_kinds.h"
#include "games/wide/pack/pilot_json.h"
#include "games/wide/pack/window_layout_json.h"
#include "games/wide/room/live_speaker.h"
#include "games/wide/screens/cockpit_layout_json.h"
#include "games/wide/supply/body_layout_json.h"
#include "games/wide/supply/boxes_layout_json.h"
#include "games/wide/supply/chart_layout_json.h"
#include "games/wide/supply/cinematic_layout_json.h"
#include "games/wide/supply/cockpit_content_json.h"
#include "games/wide/supply/dialogue_json.h"
#include "games/wide/supply/encounter_base.h"
#include "games/wide/supply/flipbook_scene.h"
#include "games/wide/supply/hit_boxes_json.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/mesh_content.h"
#include "games/wide/supply/pack_colours.h"
#include "games/wide/supply/pack_palette.h"
#include "games/wide/supply/place_encounter_json.h"
#include "games/wide/supply/ports_json.h"
#include "games/wide/supply/sprite_ase.h"
#include "games/wide/supply/sprite_json.h"
#include "games/wide/supply/stand_ins_json.h"
#include "games/wide/supply/star_map_json.h"
#include "games/wide/supply/starting_goods_json.h"
#include "games/wide/supply/system_view_layout_json.h"
#include "games/wide/supply/talk_layout_json.h"
#include "games/wide/supply/textures_json.h"
#include "games/wide/supply/trade_refusals_json.h"
#include "games/wide/supply/viewer_json.h"
#include "wide/formats/gltf_read.h"
#include "wide/formats/png_read.h"
#include "wide/formats/png_rows.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::pack {

namespace {

using nlohmann::json;

core::error bad(const std::string& path, const std::string& why) {
    return core::error{core::errc::invalid, path + ": " + why};
}

std::string text_of(const core::byte_vector& bytes) {
    return {bytes.begin(), bytes.end()};
}

/// Whether `v` is a whole number from `low` to `high` (one past what a signed 64-bit field holds
/// is read unsigned, and is too large rather than wrapped round).
bool whole(const json& v, long long low, long long high) {
    if (v.is_number_unsigned())
        return v.get<unsigned long long>() <=
                   static_cast<unsigned long long>(std::max(high, 0LL)) &&
               (low <= 0 || v.get<unsigned long long>() >= static_cast<unsigned long long>(low));
    return v.is_number_integer() && v.get<long long>() >= low && v.get<long long>() <= high;
}

} // namespace

core::result<system_layout> read_pack_system_layout(const vfs::vfs& files) {
    // (The pack is the lowest mount that has a game.toml; what mods mount over it is theirs.)
    const auto manifests = files.read_layers("game.toml");
    if (!manifests || manifests->empty())
        return system_layout::original();
    const auto& pack = manifests->front().origin;
    if (const auto layers = files.read_layers(common::systems_file); layers)
        for (const auto& layer : *layers)
            if (layer.origin == pack) {
                system_layout out;
                std::string why;
                if (!read_system_layout(std::string(layer.data.begin(), layer.data.end()), out,
                                        why))
                    return std::unexpected(bad(std::string(common::systems_file), why));
                return out;
            }
    return system_layout::original();
}

namespace {

/// A system of a cluster from its JSON.
core::result<content::star_system> read_system(const json& in, const std::string& where,
                                               const system_layout& layout) {
    static const char* const known[] = {"name",     "position", "species", "kind",
                                        "surveyed", "visited",  "taken",   "deposits",
                                        "fields",   "id",       "retired", "formerly"};
    if (!in.is_object())
        return std::unexpected(bad(where, core::tr("pack_content.system_must_object")));
    for (const auto& [key, value] : in.items()) {
        if (std::ranges::none_of(known, [&](const char* k) { return key == k; }) ||
            (key == "fields" && layout.fields.empty()))
            return std::unexpected(
                bad(where, core::tr("pack_content.there_nothing_called", {key})));
    }
    content::star_system system;
    if (!in.contains("name") || !in.at("name").is_string() ||
        in.at("name").get<std::string>().empty())
        return std::unexpected(bad(where, core::tr("pack_content.system_needs_name")));
    system.name = in.at("name").get<std::string>();
    // (What other files find it by, where that is not the name.)
    if (in.contains("id")) {
        if (!in.at("id").is_string() || in.at("id").get<std::string>().empty())
            return std::unexpected(bad(where, core::tr("pack_content.id_must_name_other_files")));
        system.id = in.at("id").get<std::string>();
    }
    if (in.contains("formerly")) {
        const auto& names = in.at("formerly");
        if (!names.is_array() || std::ranges::any_of(names, [](const json& one) {
                return !one.is_string() || one.get<std::string>().empty();
            }))
            return std::unexpected(
                bad(where, core::tr("pack_content.formerly_must_list_names_system")));
        system.formerly = names.get<std::vector<std::string>>();
    }
    if (in.contains("retired")) {
        if (!in.at("retired").is_boolean())
            return std::unexpected(bad(where, core::tr("pack_content.retired_must_true_false")));
        system.retired = in.at("retired").get<bool>();
    }
    if (!in.contains("position") || !in.at("position").is_array() || in.at("position").size() != 3)
        return std::unexpected(bad(where, core::tr("pack_content.position_must_three_numbers")));
    std::array<std::int16_t*, 3> into{&system.x, &system.y, &system.z};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto& v = in.at("position")[i];
        if (!whole(v, -32768, 32767))
            return std::unexpected(
                bad(where, core::tr("pack_content.position_must_three_whole_numbers")));
        *into[i] = static_cast<std::int16_t>(v.get<int>());
    }
    if (in.contains("species")) {
        const auto& v = in.at("species");
        if (!whole(v, 0, 255))
            return std::unexpected(
                bad(where, core::tr("pack_content.species_must_whole_number_from")));
        system.species = static_cast<std::uint8_t>(v.get<int>());
    }
    system.trailer[5] = 0xFF;
    if (in.contains("kind")) {
        const auto& v = in.at("kind");
        const std::string kind = v.is_string() ? v.get<std::string>() : "";
        if (kind == "home")
            system.trailer[5] = 2;
        else if (kind == "colony")
            system.trailer[5] = 1;
        else if (kind != "empty")
            return std::unexpected(
                bad(where, core::tr("pack_content.kind_must_home_colony_empty")));
    }
    for (const auto& [key, at] :
         {std::pair{"visited", 1}, std::pair{"surveyed", 2}, std::pair{"taken", 3}}) {
        if (!in.contains(key))
            continue;
        if (!in.at(key).is_boolean())
            return std::unexpected(bad(where, core::tr("pack_content.must_true_false", {key})));
        system.trailer[static_cast<std::size_t>(at)] = in.at(key).get<bool>() ? 1 : 0;
    }
    // The originals' form: eleven places, each null or a deposit of a kind by number 0 to 4. A
    // game's own: as many deposits as its layout allows, each of a kind by name.
    system.deposits.assign(layout.declared ? 0 : layout.places, 0xFF);
    if (layout.declared && in.contains("deposits")) {
        const auto& list = in.at("deposits");
        if (!list.is_array() || list.size() > layout.places)
            return std::unexpected(
                bad(where, core::tr("pack_content.deposits_must_list_most_deposits",
                                    {std::to_string(layout.places)})));
        for (const auto& d : list) {
            if (!d.is_object())
                return std::unexpected(bad(where, core::tr("pack_content.deposit_must_object")));
            for (const auto& [key, value] : d.items())
                if (key != "type" && !(key == "mined" && value.is_boolean()))
                    return std::unexpected(
                        bad(where, core::tr("pack_content.deposit_has_only_type_mined")));
            const int kind = d.contains("type") && d.at("type").is_string()
                                 ? layout.kind_named(d.at("type").get<std::string>())
                                 : -1;
            if (kind < 0)
                return std::unexpected(
                    bad(where, core::tr("pack_content.deposit_needs_type_names_one")));
            const bool mined =
                d.contains("mined") && d.at("mined").is_boolean() && d.at("mined").get<bool>();
            system.deposits.push_back(static_cast<std::uint8_t>(kind + (mined ? 0x10 : 0)));
        }
    } else if (in.contains("deposits")) {
        const auto& list = in.at("deposits");
        if (!list.is_array() || list.size() != system.deposits.size())
            return std::unexpected(
                bad(where, core::tr("pack_content.deposits_must_have_11_items")));
        for (std::size_t i = 0; i < list.size(); ++i) {
            if (list[i].is_null())
                continue;
            const auto& d = list[i];
            if (d.is_object())
                for (const auto& [key, value] : d.items())
                    if (key != "type" && !(key == "mined" && value.is_boolean()))
                        return std::unexpected(
                            bad(where, core::tr("pack_content.deposit_has_only_type_mined")));
            if (!d.is_object() || !d.contains("type") || !whole(d.at("type"), 0, 4))
                return std::unexpected(
                    bad(where, core::tr("pack_content.deposit_needs_type_from_0")));
            const bool mined =
                d.contains("mined") && d.at("mined").is_boolean() && d.at("mined").get<bool>();
            system.deposits[i] =
                static_cast<std::uint8_t>(d.at("type").get<int>() + (mined ? 0x10 : 0));
        }
    }
    // What the game declares of its systems: each field named, in its range; one left out is 0 (or
    // the nearest the range has).
    for (const auto& f : layout.fields)
        system.fields[f.name] = std::clamp(0, f.least, f.most);
    if (in.contains("fields")) {
        const auto& given = in.at("fields");
        if (!given.is_object())
            return std::unexpected(bad(where, core::tr("pack_content.fields_must_object")));
        for (const auto& [name, value] : given.items()) {
            const auto* f = layout.field(name);
            if (!f)
                return std::unexpected(
                    bad(where, core::tr("pack_content.games_systems_have_no_field", {name})));
            if (!whole(value, f->least, f->most))
                return std::unexpected(bad(
                    where, core::tr("pack_content.must_whole_number_from",
                                    {name, std::to_string(f->least), std::to_string(f->most)})));
            system.fields[name] = value.get<int>();
        }
    }
    return system;
}

/// Whether each `id` of a cluster is one system's alone. (Two systems of one name and no ids are
/// told apart by nothing, as ever.)
core::result<void> check_ids(const content::cluster& cluster, const std::string& path) {
    const auto& all = cluster.systems;
    for (std::size_t i = 0; i < all.size(); ++i)
        for (std::size_t j = 0; j < all.size() && !all[i].id.empty(); ++j)
            if (i != j && trade::system_key(all[i].id) == trade::system_key(all[j].key()))
                return std::unexpected(
                    bad(path, core::tr("pack_content.system_has_id_other_files",
                                       {std::to_string(i), all[i].name, all[i].id,
                                        std::to_string(j), all[j].name})));
    return {};
}

/// The rows of a PNG file (null: they are not to be had one at a time, or the file is no longer
/// the picture `was`).
std::unique_ptr<supply::picture_rows> rows_of_png(std::shared_ptr<const core::byte_vector> file,
                                                  const content::image& was) {
    class file_rows final : public supply::picture_rows {
    public:
        file_rows(std::shared_ptr<const core::byte_vector> held,
                  std::unique_ptr<formats::png_rows> rows)
            : held_(std::move(held)), rows_(std::move(rows)) {}
        const std::uint8_t* next() override { return rows_->next(); }

    private:
        std::shared_ptr<const core::byte_vector> held_;
        std::unique_ptr<formats::png_rows> rows_;
    };
    auto rows = formats::png_rows::open(*file);
    if (!rows || rows->width() != was.width || rows->height() < was.height ||
        rows->format() != was.format)
        return nullptr;
    return std::make_unique<file_rows>(std::move(file), std::move(rows));
}

/// A content source that answers from the files of a pack.
class pack_content final : public supply::content_source {
public:
    explicit pack_content(const vfs::vfs& files,
                          std::size_t items = trade::item_table::original()->size())
        : files_(files), items_(items) {
        // (Given only how many items there are, the list is the original games' if that is how
        // many it has; of no other list is anything known.)
        if (items == trade::item_table::original()->size())
            table_ = trade::item_table::original();
    }
    /// A pack whose game has the list of items `table`.
    pack_content(const vfs::vfs& files, std::shared_ptr<const trade::item_table> table,
                 std::shared_ptr<const combat::ship_layout> ship = nullptr,
                 std::size_t launch_kinds = 0)
        : files_(files), items_(table->size()), table_(std::move(table)), ship_(std::move(ship)),
          launch_kinds_(launch_kinds) {}

    /// Reads the words of the game the pack changes.
    core::result<void> read_words() {
        if (auto ok = supply::apply_word_changes(files_, fight_); !ok)
            return ok;
        if (auto ok = supply::apply_word_changes(files_, names_); !ok)
            return ok;
        if (auto ok = supply::apply_word_changes(files_, screens_); !ok)
            return ok;
        // (The save and load dialog's words that are not given are the program's own: without them
        // Save game and Load game would do nothing.)
        const std::vector<std::string> own{core::tr("file_dialog.name"),
                                           "",
                                           core::tr("file_dialog.no_such_game"),
                                           core::tr("file_dialog.not_with_a_fleet_near"),
                                           core::tr("file_dialog.save_game"),
                                           "",
                                           core::tr("file_dialog.load_game"),
                                           "",
                                           core::tr("file_dialog.not_a_saved_game"),
                                           "",
                                           core::tr("file_dialog.not_saved")};
        static_assert(supply::file_dialog_words == 11);
        for (auto n = screens_.file_dialog.size(); n < own.size(); ++n)
            screens_.file_dialog.push_back(own[n]);
        // (The screens ask for a species' name as `species.name.<number - 2>`.)
        for (std::size_t i = 0; i < screens_.species_names.size(); ++i)
            strings_.set("species.name." + std::to_string(i), screens_.species_names[i]);
        return {};
    }
    /// Reads the colours the pack names, before the layouts that name them. (What needs them in the
    /// game's palette reads them with it, `game_palette_in`.)
    core::result<void> read_colours() {
        auto colours = supply::colour_names_in(files_);
        if (!colours)
            return std::unexpected(colours.error());
        colour_names_ = std::move(*colours);
        return {};
    }
    /// How the cockpit's files give a colour that is no entry.
    ui::own_colours read_with() const {
        return {&colour_names_, [this](int own) { return fight_entry(own); }};
    }
    static bool is_rgb(const json& value) {
        return value.is_array() && value.size() == 3 &&
               std::ranges::all_of(value, [](const json& n) { return n.is_number_integer(); });
    }
    /// The entries `value` draws in, of a file of the cockpit, the fights or the pages in the
    /// cockpit's window: the numbers under keys of colours (`colour`), and what its pictures are
    /// drawn in.
    void note_entries(const json& value, bool colour, std::bitset<256>& used) const {
        static constexpr std::string_view colours[] = {"glow_shades", "dark_bar", "ring", "back",
                                                       "frame",       "off",      "on",   "edge",
                                                       "lit",         "shadow",   "blink"};
        // (Colours where they are a number, and words or places where they are not.)
        static constexpr std::string_view numbers[] = {
            "outline",   "text",           "text_below", "fill",  "dim",
            "highlight", "highlight_text", "button",     "panel", "mark",
            "point",     "warn",           "arrow",      "glyph", "clear"};
        // (The first of 32 shades that a world or a sun of the chart is drawn in.)
        static constexpr std::string_view shades[] = {"star_colours", "colours", "upper"};
        static constexpr std::string_view pictures[] = {"picture", "panel",    "frame",
                                                        "sheet",   "backdrop", "bracket_picture"};
        if (value.is_number_integer()) {
            if (const auto n = value.get<long long>(); colour && n >= 0 && n < 256)
                used.set(static_cast<std::size_t>(n));
        } else if (value.is_array()) {
            // (Three numbers in a list are one colour by its red, green and blue, not entries.)
            for (const auto& one : value)
                if (!is_rgb(one))
                    note_entries(one, colour, used);
        } else if (value.is_object()) {
            for (const auto& [key, one] : value.items()) {
                // (So are those of a key that takes one colour.)
                if (is_rgb(one) && !key.ends_with("colours") && key != "glow_shades")
                    continue;
                if (one.is_string() && std::ranges::find(pictures, key) != std::end(pictures)) {
                    if (const auto shown = picture(one.get<std::string>()))
                        used |= ui::entries_used(*shown);
                    continue;
                }
                const auto among = [&key](const auto& names) {
                    return std::ranges::find(names, key) != std::end(names);
                };
                if (one.is_number_integer() && among(shades)) {
                    const auto first = one.get<long long>();
                    for (long long n = std::max(first, 0LL); n < 256 && n - first < 32; ++n)
                        used.set(static_cast<std::size_t>(n));
                }
                // (`marks` and `theme` name colours and nothing else.)
                note_entries(one,
                             colour || key.find("colour") != std::string::npos || key == "marks" ||
                                 key == "theme" || among(colours) ||
                                 (one.is_number_integer() && among(numbers)),
                             used);
            }
        }
    }
    /// Finds which entries are free for the pack's own colours where the cockpit is shown: those
    /// that no picture, number or model of the cockpit, the fights and the pages in its window is
    /// drawn in, below the entries the ships of a fight bring their own colours for.
    void find_fight_places() const {
        std::bitset<256> used;
        std::string cockpit;
        for (const auto& path : files_.list()) {
            if (!path.ends_with(".json") ||
                !(path.starts_with("layouts/") || path.starts_with("content/") ||
                  path == "rules/fight_effects.json"))
                continue;
            const auto text = text_at(path);
            const auto parsed = text && *text ? json::parse(**text, nullptr, false) : json();
            if (!parsed.is_object())
                continue;
            note_entries(parsed, false, used);
            if (path == "content/cockpit.json") {
                // (The stars of a ramp are drawn in the greys from entry 36.)
                if (const auto stars = parsed.find("stars");
                    stars != parsed.end() && stars->is_object() && stars->contains("vga_ramp") &&
                    stars->at("vga_ramp") == true)
                    for (std::size_t entry = 36; entry < 72; ++entry)
                        used.set(entry);
                for (const char* key : {"full_colour", "picture"})
                    if (const auto at = parsed.find(key); at != parsed.end() && at->is_string())
                        cockpit = at->get<std::string>();
            }
        }
        const auto shown = colours_of(cockpit);
        auto& places = fight_places_.emplace(shown ? shown->colors : supply::built_in_palette());
        places.keep(used);
        // (The numbers the instruments draw in where a record says nothing, the radar's among
        // them, are the original layout's.)
        for (int entry = 1; entry <= 16; ++entry)
            places.keep(entry);
        // (And those of the lights and of the glow's shades, where the pack gives none.)
        const screens::cockpit_panel::assets unsaid;
        for (const int entry : unsaid.light_colours)
            places.keep(entry);
        for (const int entry : unsaid.glow_shades)
            places.keep(entry);
        for (int entry = 192; entry < 256; ++entry)
            places.leave(entry);
        const auto keep_changing = [&](const screens::cockpit_layout& layout) {
            const auto changing = screens::changing_entries(layout);
            for (int entry = 1; entry < 256; ++entry)
                if (changing.test(static_cast<std::size_t>(entry)))
                    places.leave(entry);
            for (const int entry :
                 {int{layout.missile.name_colour}, int{layout.missile.name_shadow},
                  int{layout.missile.filler_colour}, int{layout.fuel.line_colour}})
                places.keep(entry);
        };
        keep_changing(screens::original_cockpit_layout());
        // (Read over with no entries for the own colours: those it gives are what is wanted.)
        const std::string path = "layouts/cockpit.json";
        if (const auto text = text_at(path); text && *text)
            if (const auto layout =
                    screens::read_cockpit_layout(**text, path, {&colour_names_, {}}))
                keep_changing(*layout);
    }
    /// Takes the entries of the own colours of the 3D scenes' cockpits, before anything is
    /// coloured by the palette. (A record that is wrong is told of by its scene.)
    core::result<void> read_scene_cockpits() {
        for (const auto& path : files_.list())
            if (path.starts_with("layouts/cockpits/") && path.ends_with(".json"))
                if (const auto text = text_at(path); text && *text)
                    (void)screens::read_cockpit_layout(**text, path, read_with());
        return {};
    }
    /// Reads what the pack gives of the ship tables: the boxes shots are tested against,
    /// `content/hit_boxes.json`, as lists.
    core::result<void> read_ship_tables() {
        // (A game with no original to read them from has the angle arithmetic worked out in code.)
        const auto tables = space3d::computed_trig_tables();
        ships_.angles.emplace().trig = std::make_shared<const space3d::trig>(
            core::byte_view(tables.tables.data(), tables.tables.size()), tables.octants);
        ships_.flight_math =
            std::make_shared<const flight::flight_math>(space3d::computed_sine_table());
        // The sets of meshes the game starts with are read now, so that a bad list stops it.
        for (const char* set : {"ships", "title"})
            if (const auto list = mesh_list_of(set); !list)
                return std::unexpected(list.error());
        // The cockpit's pictures' names and tables.
        const std::string cockpit_path = "content/cockpit.json";
        auto cockpit = text_at(cockpit_path);
        if (!cockpit)
            return std::unexpected(cockpit.error());
        if (*cockpit) {
            auto read = supply::read_cockpit_content_json(**cockpit, cockpit_path, read_with());
            if (!read)
                return std::unexpected(read.error());
            cockpit_ = std::move(*read);
        }
        // What a new game's ship carries, by the ids of the game's items.
        const std::string goods_path = "content/starting_goods.json";
        auto goods = text_at(goods_path);
        if (!goods)
            return std::unexpected(goods.error());
        if (*goods) {
            if (!table_)
                return core::fail(
                    core::errc::invalid,
                    core::tr("pack_content.games_list_items_not_known", {goods_path}));
            auto read = supply::read_starting_goods_json(**goods, goods_path, table_);
            if (!read)
                return std::unexpected(read.error());
            trade_.starting_goods = std::move(*read);
        }
        // What the species will not trade while something else is on the table.
        const std::string refusals_path = supply::trade_refusals_file;
        auto refusals = text_at(refusals_path);
        if (!refusals)
            return std::unexpected(refusals.error());
        if (*refusals) {
            if (!table_)
                return core::fail(
                    core::errc::invalid,
                    core::tr("pack_content.file_cannot_checked_because_games", {refusals_path}));
            auto read = supply::read_trade_refusals_json(**refusals, refusals_path, *table_);
            if (!read)
                return std::unexpected(read.error());
            trade_.refusals = std::move(*read);
        }
        // The book of the species' ships (the numbers their makers read).
        const std::string stats_path = "content/ship_stats.json";
        auto stats = text_at(stats_path);
        if (!stats)
            return std::unexpected(stats.error());
        if (*stats) {
            if (const auto book = combat::stats_book::from_text(**stats); !book)
                return core::fail(book.error().code, stats_path + ": " + book.error().message);
            ships_.ship_stats = **stats;
        }
        // The ships the ship viewer shows.
        const std::string viewer_path = "content/viewer.json";
        auto viewer = text_at(viewer_path);
        if (!viewer)
            return std::unexpected(viewer.error());
        if (*viewer) {
            auto read = supply::read_viewer_json(**viewer, viewer_path);
            if (!read)
                return std::unexpected(read.error());
            ships_.viewer = std::move(*read);
        }
        // What is shown in place of its pictures, terrains and models as the game goes on.
        const std::string stand_ins_path = "content/stand_ins.json";
        auto stood = text_at(stand_ins_path);
        if (!stood)
            return std::unexpected(stood.error());
        if (*stood) {
            auto read = supply::read_stand_ins_json(**stood, stand_ins_path);
            if (!read)
                return std::unexpected(read.error());
            stand_ins_ = std::move(*read);
        }
        const std::string path = "content/hit_boxes.json";
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto boxes = supply::read_hit_boxes_json(**text, path);
        if (!boxes)
            return std::unexpected(boxes.error());
        ships_.hit_boxes.emplace().listed = std::move(*boxes);
        // (A pack that lists the boxes shots are tested against has fights: its species' ships are
        // its scripts'.)
        ships_.species.fights = true;
        return {};
    }
    /// Reads the star chart's layout record, `layouts/chart.json`, if the pack gives one (the
    /// original's otherwise).
    core::result<void> read_chart_layout() {
        const std::string path = "layouts/chart.json";
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto layout = supply::read_chart_layout(**text, path, &colour_names_);
        if (!layout)
            return std::unexpected(layout.error());
        chart_layout_ = std::move(*layout);
        return {};
    }
    /// Reads the cockpit's layout record, `layouts/cockpit.json`, if the pack gives one.
    core::result<void> read_cockpit_layout() {
        const std::string path = "layouts/cockpit.json";
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto read = screens::read_cockpit_layout(**text, path, read_with());
        if (!read)
            return std::unexpected(read.error());
        // (A bar that reads an item the game does not have would read nothing for ever: with the
        // game's list of items, or its ship, known, the names are checked here.)
        for (int i = 0; i < read->bar_count; ++i) {
            const auto& bar = read->bars[static_cast<std::size_t>(i)];
            if (bar.from != screens::bar_source::item)
                continue;
            const std::string id(bar.item_id());
            const bool known = ship_
                                   ? std::ranges::find(ship_->item_ids, id) != ship_->item_ids.end()
                                   : !table_ || table_->find(id) >= 0;
            if (!known)
                return core::fail(core::errc::invalid, core::tr("pack_content.bars_not_item_game",
                                                                {path, std::to_string(i), id}));
        }
        // (A craft's place is for a kind of craft the game launches.)
        const std::size_t kinds =
            launch_kinds_ != 0 ? launch_kinds_
                               : static_cast<std::size_t>(combat::fight_shape::most_launch_types);
        for (std::size_t i = 0; i < read->crafts.size(); ++i)
            if (static_cast<std::size_t>(read->crafts[i].craft) >= kinds)
                return core::fail(
                    core::errc::invalid,
                    core::tr("pack_content.crafts_craft_not_one_games",
                             {path, std::to_string(i), std::to_string(read->crafts[i].craft),
                              std::to_string(kinds)}));
        // (And so is a compass's item.)
        for (int i = 0; i < read->dial_count; ++i) {
            const std::string id(read->dials[static_cast<std::size_t>(i)].item_id());
            if (id.empty())
                continue;
            const bool known = ship_
                                   ? std::ranges::find(ship_->item_ids, id) != ship_->item_ids.end()
                                   : !table_ || table_->find(id) >= 0;
            if (!known)
                return core::fail(core::errc::invalid, core::tr("pack_content.dials_not_item_game",
                                                                {path, std::to_string(i), id}));
        }
        cockpit_layout_ = *read;
        return {};
    }
    /// The engine room's layout record, `layouts/engine_room.json`, when the pack has one: the
    /// pictures and the font it names must be the pack's.
    core::result<void> read_engine_room_layout() {
        const std::string path = "layouts/engine_room.json";
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        // (A game with a ship of its own shape has a room laid out for it.)
        auto layout =
            screens::read_engine_room_layout(**text, path, ship_ != nullptr, &colour_names_);
        if (!layout)
            return std::unexpected(layout.error());
        if (ship_)
            if (const auto problem = layout->fits(*ship_); !problem.empty())
                return std::unexpected(bad(path, problem));
        if (ship_ && table_)
            if (const auto problem = layout->take_items(*table_, *ship_); !problem.empty())
                return std::unexpected(bad(path, problem));
        const auto& names = layout->pictures;
        for (const auto* name : {&names.backdrop, &names.sheet_a, &names.sheet_b, &names.fans})
            if (!name->empty() && !files_.exists("pictures/" + *name + ".png"))
                return std::unexpected(
                    bad(path, core::tr("pack_content.there_no_picture_pictures_png", {*name})));
        if (!files_.exists("fonts/" + layout->text_font.name + ".json"))
            return std::unexpected(bad(
                path, core::tr("pack_content.there_no_font_fonts_json", {layout->text_font.name})));
        // (A keepsake is an item of the game's list, where that is known.)
        if (table_)
            for (std::size_t i = 0; i < layout->keepsakes.slots.size(); ++i)
                if (table_->find(layout->keepsakes.slots[i].item) < 0)
                    return std::unexpected(
                        bad(path, core::tr("pack_content.keepsakes_slots_not_item_game",
                                           {std::to_string(i), layout->keepsakes.slots[i].item})));
        room_ = supply::engine_room_content{std::move(*layout)};
        // (What the room is made from must load as well as be there: a picture that does not
        // decode, a backdrop without colours or a font index past the font's end stop the pack.)
        if (auto parts = common::engine_room_parts(*this); !parts) {
            room_.reset();
            return std::unexpected(bad(path, parts.error().message));
        }
        return {};
    }
    /// Reads the ending's layout record, `layouts/ending.json`, if the pack has one.
    core::result<void> read_ending_layout() {
        const std::string path = "layouts/ending.json";
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto layout = common::read_ending_layout(**text, path, &colour_names_);
        if (!layout)
            return std::unexpected(layout.error());
        ending_.layout = std::move(*layout);
        ending_.picture = "ending"; // (the planet is cut from `pictures/ending.png`)
        if (files_.exists("pictures/ending_glow.png"))
            ending_.glow = "ending_glow";
        return {};
    }
    /// Reads the encounters met on arriving at a place, `encounters/<name>.json`, by name.
    core::result<void> read_place_encounters() {
        constexpr std::string_view folder = "encounters/", ending = ".json";
        for (const auto& path : files_.list()) {
            if (!path.starts_with(folder) || !path.ends_with(ending))
                continue;
            auto name = path.substr(folder.size(), path.size() - folder.size() - ending.size());
            if (name.empty() || name.find('/') != std::string::npos)
                continue;
            auto text = text_at(path);
            if (!text || !*text)
                return text ? core::result<void>{} : std::unexpected(text.error());
            auto read = supply::read_place_encounter(**text, std::move(name), path);
            if (!read)
                return std::unexpected(read.error());
            encounters_.push_back(std::move(*read));
        }
        // (An improved version stands in for its original, under the original's name.)
        return supply::replace_improved(encounters_);
    }
    /// Reads where the pack puts the bodies of its systems, `bodies/<name>.json`.
    core::result<void> read_body_layouts() {
        constexpr std::string_view folder = "bodies/", ending = ".json";
        for (const auto& path : files_.list()) {
            if (!path.starts_with(folder) || !path.ends_with(ending) ||
                path.find('/', folder.size()) != std::string::npos)
                continue;
            auto text = text_at(path);
            if (!text || !*text)
                return text ? core::result<void>{} : std::unexpected(text.error());
            auto read = supply::read_body_layout(**text, path);
            if (!read)
                return std::unexpected(read.error());
            body_layouts_.push_back(std::move(*read));
        }
        return {};
    }
    /// Reads the boxes of the pack's 3D scenes, `layouts/boxes.json`, if the pack gives them.
    core::result<void> read_boxes_layout() {
        const std::string path(supply::boxes_layout_path);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto read = supply::read_boxes_layout(**text, path, &colour_names_);
        if (!read)
            return std::unexpected(read.error());
        // (A font a box names is one of the pack's, and it loads.)
        for (const auto& [name, box] : read->boxes) {
            if (box.font.empty())
                continue;
            if (!files_.exists("fonts/" + box.font + ".json"))
                return std::unexpected(bad(
                    path, core::tr("pack_content.there_no_font_fonts_json_2", {name, box.font})));
            if (auto fonts = this->fonts(box.font); !fonts || fonts->empty())
                return std::unexpected(
                    bad(path, core::tr("pack_content.font_cannot_had",
                                       {name, box.font,
                                        (fonts ? core::tr("pack_content.file_lists_none")
                                               : ": " + fonts.error().message)})));
        }
        boxes_ = std::move(*read);
        return {};
    }
    /// Reads the system view's layout record, `layouts/system_view.json`, if the pack gives one.
    core::result<void> read_system_view_layout() {
        const std::string path(supply::system_view_layout_path);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto read = supply::read_system_view_layout(**text, path, &colour_names_);
        if (!read)
            return std::unexpected(read.error());
        system_view_ = std::move(*read);
        return {};
    }
    /// Reads the cinematic views, `layouts/cinematic.json`, if the pack gives them. (That the game
    /// has a wide world to draw them in, and craft for the views of craft, is judged where the
    /// game's rules are known: see `check_cinematic_game`.)
    core::result<void> read_cinematic_layout() {
        const std::string path(supply::cinematic_layout_path);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto read = supply::read_cinematic_layout(**text, path);
        if (!read)
            return std::unexpected(read.error());
        cinematic_ = std::move(*read);
        return {};
    }
    /// Reads the lighting, `content/lighting.json`, if the pack asks for any.
    core::result<void> read_lighting() {
        const std::string path(supply::lighting_path);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto read = supply::read_lighting_json(**text, path);
        if (!read)
            return std::unexpected(read.error());
        lighting_ = *read;
        return {};
    }
    /// Reads the models' looks, `content/model_looks.json`, if the pack gives any (read and judged
    /// also where the pack asks for no lighting, which alone draws by them), and keeps the lamps.
    /// (What shines is put on the models as they are loaded: pack_game.cpp.)
    core::result<void> read_model_looks() {
        const std::string path(supply::looks_path);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto read = supply::read_model_looks_json(**text, path);
        if (!read)
            return std::unexpected(read.error());
        for (const auto& [model, parts] : read->parts)
            for (const auto& [part, look] : parts)
                glazed_ = glazed_ || look.glass > 0;
        if (lighting_)
            lighting_->looks = std::move(read->lamps),
            lighting_->emitters = std::move(read->emitters);
        return {};
    }
    /// Reads the list of textures, `textures/textures.json`, if the pack has any. (The pictures are
    /// read, and put on the models, as those are loaded: pack_game.cpp.)
    core::result<void> read_textures() {
        const std::string path(supply::textures_path);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        const auto read = supply::read_textures_json(**text, path);
        if (!read)
            return std::unexpected(read.error());
        textured_ = !read->empty();
        return {};
    }
    /// Reads how the star map in three dimensions looks, `content/star_map.json`, if the pack says
    /// (judged also where the chart is another).
    core::result<void> read_star_map() {
        const std::string path(supply::star_map_path);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto read = supply::read_star_map_json(**text, path);
        if (!read)
            return std::unexpected(read.error());
        star_map_ = std::make_shared<const supply::star_map_look>(std::move(*read));
        return {};
    }
    /// Reads the kinds of particles, `content/particles.json`, if the pack gives any (judged also
    /// where the pack asks for no lighting, as the looks are).
    core::result<void> read_particles() {
        const std::string path(supply::particles_path);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto read = supply::read_particles_json(**text, path);
        if (!read)
            return std::unexpected(read.error());
        if (lighting_)
            lighting_->effects = std::move(*read);
        return {};
    }
    /// Reads the docking ports' rules, `rules/ports.json`, if the pack gives them, and matches
    /// them against the bodies and the cinematic views (read before this).
    core::result<void> read_ports() {
        const std::string path(supply::ports_path);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto read = supply::read_ports_json(**text, path);
        if (!read)
            return std::unexpected(read.error());
        auto fitted = supply::fit_ports(*read, cockpit_, cinematic_ ? &*cinematic_ : nullptr, path);
        if (!fitted)
            return std::unexpected(fitted.error());
        ports_ = std::move(*fitted);
        return {};
    }
    /// Reads the translator's layout record, `layouts/talk.json`, if the pack gives one.
    core::result<void> read_talk_layout() {
        auto talk = supply::read_talk_layout(files_, &colour_names_);
        if (!talk)
            return std::unexpected(talk.error());
        translator_.layout = std::move(*talk);
        return {};
    }
    /// Reads the trading page's record, `layouts/trade.json` (its layout and its words), if the
    /// pack lays the page out. (Not read when the game's number of items is not known: 0.)
    core::result<void> read_trade_layout() {
        if (items_ == 0)
            return {};
        const std::string path = screens::trade_page_record_file;
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto page = screens::read_trade_page_record(**text, path, items_, &colour_names_);
        if (!page)
            return std::unexpected(page.error());
        if (table_)
            if (const auto problem = screens::take_trade_outlines(page->layout, *table_);
                !problem.empty())
                return std::unexpected(bad(path, problem));
        trade_.page = supply::trade_page_content{std::move(*page)};
        // (A pack's species trade at the rows its `prices.json` gives, which the campaign lays
        // over this one and extends to the species of the game; this one says only that the page
        // can be had.)
        if (trade_.prices.empty())
            trade_.prices.emplace_back(items_);
        return {};
    }
    /// Reads the buttons the pack adds to the default trading page, `layouts/trade_buttons.json`,
    /// if it gives them.
    core::result<void> read_trade_buttons() {
        const std::string path = screens::trade_buttons_file;
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto buttons = screens::read_trade_buttons_record(**text, path);
        if (!buttons)
            return std::unexpected(buttons.error());
        trade_.default_extra_buttons = std::move(*buttons);
        return {};
    }
    /// Reads the layout of the window pages, `layouts/window_pages.json`, if the pack gives one.
    core::result<void> read_window_pages_layout() {
        const std::string path(window_pages_file);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto layout = pack::read_window_pages_layout(**text, path, &colour_names_);
        if (!layout)
            return std::unexpected(layout.error());
        window_pages_ = std::move(*layout);
        return {};
    }

    /// Reads what a new game asks of its pilot, `pilot.json`, if the pack asks.
    core::result<void> read_pilot() {
        const std::string path(pilot_file);
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<void>{} : std::unexpected(text.error());
        auto page = read_pilot_page(
            **text, path, files_,
            [this](const std::string& name) {
                return read_sprite(name, true, screens::pilot_standing_tag);
            },
            &colour_names_);
        if (!page)
            return std::unexpected(page.error());
        for (auto& suit : page->suits)
            suit.sheet = screens::standing_only(*suit.sheet);
        pilot_ = std::make_shared<const screens::pilot_page>(std::move(*page));
        return {};
    }

    const content::string_table& strings() const override { return strings_; }
    const supply::cockpit_content& cockpit() const override { return cockpit_; }
    const supply::fight_words& fight() const override { return fight_; }
    const supply::world_names& names() const override { return names_; }
    const supply::screen_words& screens() const override { return screens_; }
    const supply::opening_content& opening() const override { return opening_; }
    const supply::ending_content& ending() const override { return ending_; }
    const supply::ship_tables& ships() const override { return ships_; }
    const supply::stand_ins& stood_in() const override { return stand_ins_; }
    const supply::trade_content& trading() const override { return trade_; }
    const std::optional<supply::engine_room_content>& engine_room() const override { return room_; }
    const supply::translator_content& translator() const override { return translator_; }
    const screens::chart_layout& chart_layout() const override {
        return chart_layout_ ? *chart_layout_ : screens::original_chart_layout();
    }
    /// The cockpit's layout record (none: the pack has no cockpit of its own).
    std::optional<screens::cockpit_layout> cockpit_layout() const override {
        auto out = cockpit_layout_;
        if (out)
            out->own = fight_colours();
        return out;
    }
    std::vector<screens::cockpit_layout::own_entry> fight_colours() const override {
        std::vector<screens::cockpit_layout::own_entry> out;
        if (fight_places_)
            for (const auto& [entry, c] : fight_places_->placed())
                out.push_back({entry, {c.r, c.g, c.b}});
        return out;
    }
    int fight_entry(int own) const override {
        if (!ui::is_own_colour(own))
            return own;
        if (!fight_places_)
            find_fight_places();
        return fight_places_->entry(own);
    }
    std::vector<content::rgb> fight_colours_left_out() const override {
        return fight_places_ ? fight_places_->left_out() : std::vector<content::rgb>{};
    }
    std::optional<screens::cinematic_layout> cinematic_layout() const override {
        return cinematic_;
    }
    std::optional<supply::pack_lighting> lighting() const override { return lighting_; }
    std::shared_ptr<const supply::star_map_look> star_map() const override { return star_map_; }
    bool textured() const override { return textured_; }
    bool glazed() const override { return glazed_; }
    const supply::port_rules* ports() const override { return ports_ ? &*ports_ : nullptr; }
    bool gives_chart_layout() const override { return chart_layout_.has_value(); }
    bool gives_system_view() const override { return system_view_.has_value(); }
    const std::vector<supply::system_body_layout>& body_layouts() const override {
        return body_layouts_;
    }
    const std::vector<supply::place_encounter>& place_encounters() const override {
        return encounters_;
    }
    const ui::colour_names* colour_names() const override { return &colour_names_; }
    const ui::boxes_layout* boxes() const override { return boxes_ ? &*boxes_ : nullptr; }
    const screens::system_view_layout& system_view() const override {
        return system_view_ ? *system_view_ : content_source::system_view();
    }
    screens::window_pages_layout window_pages() const override { return window_pages_; }
    std::shared_ptr<const screens::pilot_page> pilot() const override { return pilot_; }

    std::shared_ptr<const content::image> picture(std::string_view name) const override {
        if (!safe_path(name))
            return nullptr;
        const auto file = files_.read("pictures/" + std::string(name) + ".png");
        if (!file)
            return nullptr;
        auto image = formats::decode_png(*file);
        if (!image)
            return nullptr;
        return std::make_shared<const content::image>(std::move(*image));
    }
    std::optional<std::string> picture_cuts(std::string_view name) const override {
        if (!safe_path(name))
            return std::nullopt;
        const auto file = files_.read("pictures/" + std::string(name) + ".cuts.json");
        if (!file)
            return std::nullopt;
        return text_of(*file);
    }
    /// A scene of the pack: a flip-book in `scenes/2d/<name>.json` with the picture it names beside
    /// it (see `read_flipbook_scene`); null if there is none or it is bad.
    std::shared_ptr<const formats::pan_file> animation(std::string_view name) const override {
        auto scene = read_animation(name);
        return scene ? std::make_shared<const formats::pan_file>(std::move(*scene)) : nullptr;
    }
    std::string animation_fault(std::string_view name) const override {
        const auto scene = read_animation(name);
        return scene || scene.error().code == core::errc::not_found ? std::string()
                                                                    : scene.error().message;
    }
    core::result<std::optional<content::palette>> game_colours() const override {
        const auto pal = supply::game_palette_in(files_);
        if (!pal)
            return std::unexpected(pal.error());
        return *pal ? (*pal)->colours : supply::built_in_palette();
    }
    /// A talk's speaker that is a sprite: `scenes/2d/<name>.json` of kind "sprite", with the
    /// sprite of `sprites/` it names (see `read_sprite_speaker`); null if there is none or it is
    /// bad.
    std::shared_ptr<const animation::sprite_speaker>
    sprite_speaker(std::string_view name) const override {
        // (A talk asks for it for each of its pages: it is read once while one of them has it.)
        auto& shown = speakers_shown_[std::string(name)];
        if (auto held = shown.lock())
            return held;
        auto speaker = read_sprite_speaker(name);
        if (!speaker)
            return nullptr;
        auto made = std::make_shared<const animation::sprite_speaker>(std::move(*speaker));
        shown = made;
        return made;
    }
    core::result<std::shared_ptr<const animation::sprite_sheet>>
    sprite(std::string_view name) const override {
        // (One that is still shown is not read again: a figure that walks from room to room takes
        // its unpacked pictures along.)
        auto& shown = sprites_shown_[std::string(name)];
        if (auto held = shown.lock())
            return held;
        auto sprite = read_sprite(std::string(name), true);
        if (sprite)
            shown = *sprite;
        return sprite;
    }
    std::string sprite_speaker_fault(std::string_view name) const override {
        const auto speaker = read_sprite_speaker(name);
        return speaker || speaker.error().code == core::errc::not_found ? std::string()
                                                                        : speaker.error().message;
    }
    /// A conversation's terrain: `scenes/2d/<name>.json` of kind "terrain" with the picture it
    /// names beside it (see `read_terrain_scene`); null if there is none or it is bad. One in full
    /// colour carries the game's palette, which the talk's words and buttons are drawn in.
    std::shared_ptr<const content::image> terrain(std::string_view name) const override {
        auto scene = read_terrain(name);
        return scene ? std::make_shared<const content::image>(std::move(*scene)) : nullptr;
    }
    std::vector<animation::placed_sprite> terrain_sprites(std::string_view name) const override {
        const auto text = terrain_text(name);
        auto sprites = text ? read_terrain_sprites(*text, terrain_path(name))
                            : core::result<std::vector<animation::placed_sprite>>{};
        return sprites ? std::move(*sprites) : std::vector<animation::placed_sprite>{};
    }
    std::string terrain_fault(std::string_view name) const override {
        const auto scene = read_terrain(name);
        return scene || scene.error().code == core::errc::not_found ? std::string()
                                                                    : scene.error().message;
    }
    /// The stand-in catalogue of the meshes the pack lists for the set (`models/<set>.json`); null
    /// if it lists none or the list is bad.
    std::shared_ptr<const formats::model_catalog> model_set(std::string_view name) const override {
        const auto list = mesh_list_of(name);
        return list && *list ? supply::stand_in_catalog(**list, std::string(name)) : nullptr;
    }
    bool has_models(std::string_view name) const override {
        return safe(name) && files_.exists("models/" + std::string(name) + ".json");
    }
    std::string model_set_fault(std::string_view name) const override {
        const auto list = mesh_list_of(name);
        return list ? std::string() : list.error().message;
    }
    core::result<std::shared_ptr<const supply::model_moves>>
    moves_of_model(std::string_view set, std::string_view mesh) const override {
        const auto list = mesh_list_of(set);
        if (!list)
            return std::unexpected(list.error());
        const auto* const entry = *list ? supply::mesh_called(**list, mesh) : nullptr;
        if (!entry)
            return std::make_shared<const supply::model_moves>();
        auto moves = supply::moves_of_mesh(**list, *entry, [this](const std::string& file) {
            return files_.read("models/" + file);
        });
        if (!moves)
            return std::unexpected(moves.error());
        return std::make_shared<const supply::model_moves>(std::move(*moves));
    }
    core::result<std::shared_ptr<const supply::mesh_alone>>
    mesh_of(std::string_view set, std::string_view mesh) const override {
        const auto list = mesh_list_of(set);
        if (!list)
            return std::unexpected(list.error());
        const auto* const entry = *list ? supply::mesh_called(**list, mesh) : nullptr;
        if (!entry)
            return std::shared_ptr<const supply::mesh_alone>();
        return supply::read_mesh_alone(
            *entry, [this](const std::string& file) { return files_.read("models/" + file); });
    }
    bool moves_in_flight(std::string_view set, std::string_view mesh) const override {
        const auto list = mesh_list_of(set);
        const auto* const entry = list && *list ? supply::mesh_called(**list, mesh) : nullptr;
        return entry && !entry->moves.empty();
    }
    /// The meshes the pack lists for the set, decoded from the glTF files beside the list.
    core::result<std::shared_ptr<const supply::mesh_set>>
    meshes(std::string_view name) const override {
        const auto list = mesh_list_of(name);
        if (!list)
            return std::unexpected(list.error());
        if (!*list)
            return std::shared_ptr<const supply::mesh_set>{};
        auto set = std::make_shared<supply::mesh_set>();
        for (const auto& entry : (*list)->entries) {
            const std::string path = "models/" + entry.file;
            const auto file = files_.read(path);
            if (!file)
                return core::fail(file.error().code, path + ": " + file.error().message);
            auto model = supply::read_mesh_file(*file, entry.scale);
            if (!model)
                return core::fail(model.error().code, path + ": " + model.error().message);
            set->models.push_back({entry.name, std::move(*model), entry.scale, entry.radius});
        }
        return std::shared_ptr<const supply::mesh_set>(std::move(set));
    }
    /// The names and radii of the meshes the pack lists for the set.
    std::vector<std::pair<std::string, int>> mesh_names(std::string_view name) const override {
        std::vector<std::pair<std::string, int>> out;
        if (const auto list = mesh_list_of(name); list && *list)
            for (const auto& entry : (*list)->entries)
                out.emplace_back(entry.name, entry.radius);
        return out;
    }
    /// The colours of a pack's models: the palette its cockpit's picture carries (a pack's pictures
    /// share one palette, and its meshes are coloured by entries of it).
    std::optional<formats::palette_range> colours(std::string_view) const override {
        auto out = colours_of(cockpit_.picture);
        // (What is coloured by the nearest entry must know which are other colours now.)
        if (out && fight_places_)
            for (const auto& [entry, colour] : fight_places_->placed())
                out->colors.colors[static_cast<std::size_t>(entry)] = colour;
        return out;
    }
    /// The colours of the cockpit whose picture is `name`.
    std::optional<formats::palette_range> colours_of(const std::string& name) const {
        if (name.empty())
            return std::nullopt;
        const auto shown = picture(name);
        if (!shown)
            return std::nullopt;
        formats::palette_range range;
        if (shown->format == content::pixel_format::rgba8) {
            // (One in full colour has none: the numbers mean the game's own.)
            const auto own = game_colours();
            if (!own || !*own)
                return std::nullopt;
            range.first = 0, range.last = 255;
            range.colors = **own;
            return range;
        }
        if (!shown->pal)
            return std::nullopt;
        range.first = shown->pal_first;
        range.last = shown->pal_last;
        range.colors = *shown->pal;
        return range;
    }

    core::result<std::vector<content::font>> fonts(std::string_view name) const override {
        const std::string path = "fonts/" + std::string(name) + ".json";
        if (!safe(name))
            return core::fail(core::errc::invalid, core::tr("pack_content.fonts_name_must_plain"));
        const auto file = files_.read(path);
        if (!file)
            return std::unexpected(file.error());
        const auto list = json::parse(text_of(*file), nullptr, false);
        if (list.is_discarded())
            return core::fail(
                core::errc::invalid,
                core::tr("pack_content.not_json", {path, core::json_fault_note(text_of(*file))}));
        if (!list.is_array() || list.empty())
            return core::fail(core::errc::invalid,
                              core::tr("pack_content.must_list_fonts", {path}));
        std::vector<content::font> out;
        // The finer finishes of fonts of the file (`fine_of`): the font each finishes, and the
        // record's place in the file.
        std::vector<std::pair<int, content::font>> finer;
        std::vector<std::size_t> finer_places;
        std::size_t place = 0;
        for (const auto& measures : list) {
            ++place;
            const std::string atlas = measures.is_object() && measures.contains("atlas") &&
                                              measures.at("atlas").is_string()
                                          ? measures.at("atlas").get<std::string>()
                                          : "";
            if (!safe(atlas))
                return core::fail(core::errc::invalid,
                                  core::tr("pack_content.font_needs_plain_name_atlas", {path}));
            // (the measures are numbers and a flat list of them: nothing nested)
            for (const auto& [key, value] : measures.items())
                for (const auto& item : value)
                    if (item.is_structured())
                        return core::fail(
                            core::errc::invalid,
                            core::tr("pack_content.nested_more_than_fonts_measures", {path, key}));
            const auto bytes = files_.read("fonts/" + atlas);
            if (!bytes)
                return std::unexpected(bytes.error());
            const auto image = formats::decode_png(*bytes);
            if (!image)
                return core::fail(image.error().code,
                                  core::tr("pack_content.fonts", {atlas, image.error().message}));
            auto font = read_font_atlas(*image, measures.dump());
            if (!font)
                return core::fail(font.error().code, path + ": " + font.error().message);
            const auto fine_of = measures.find("fine_of");
            if (fine_of == measures.end()) {
                if (!finer.empty())
                    return core::fail(core::errc::invalid,
                                      core::tr("pack_content.fonts_have_fine_come_after", {path}));
                out.push_back(std::move(*font));
                continue;
            }
            if (!fine_of->is_number_integer() || fine_of->get<long long>() < 0 ||
                fine_of->get<long long>() >= static_cast<long long>(out.size()))
                return core::fail(
                    core::errc::invalid,
                    core::tr("pack_content.fine_must_place_font_file", {path, atlas}));
            finer.emplace_back(fine_of->get<int>(), std::move(*font));
            finer_places.push_back(place - 1);
        }
        for (std::size_t i = 0; i < finer.size(); ++i) {
            auto& [target_at, fine] = finer[i];
            auto& target = out[static_cast<std::size_t>(target_at)];
            const std::string said =
                core::tr("pack_content.font_place_fine",
                         {path, std::to_string(finer_places[i]), std::to_string(target_at)});
            if (target.detail != 1 || target.fine)
                return core::fail(core::errc::invalid,
                                  core::tr("pack_content.finishes_font_has_detail_above", {said}));
            if (fine.detail < 2)
                return core::fail(core::errc::invalid,
                                  core::tr("pack_content.needs_detail_2_more", {said}));
            const int d = fine.detail;
            bool alike = fine.first_char == target.first_char &&
                         fine.glyph_count == target.glyph_count && fine.soft() == target.soft() &&
                         fine.rows() == target.rows() * d && fine.spacing == target.spacing * d &&
                         fine.fixed_width == target.fixed_width * d &&
                         fine.widths.size() == target.widths.size();
            for (std::size_t w = 0; alike && w < fine.widths.size(); ++w)
                alike = fine.widths[w] == target.widths[w] * d;
            if (!alike)
                return core::fail(
                    core::errc::invalid,
                    core::tr("pack_content.does_not_measure_font_does", {said, std::to_string(d)}));
            target.fine = std::make_shared<const content::font>(std::move(fine));
        }
        return out;
    }

    std::optional<core::result<content::cluster>> cluster(int number) const override {
        const std::string path = "clusters/" + std::to_string(number) + ".json";
        if (!files_.exists(path))
            return std::nullopt;
        return read_cluster(path);
    }
    /// The cluster in the pack's file `path`, which is there.
    core::result<content::cluster> read_cluster(const std::string& path) const {
        const auto file = files_.read(path);
        if (!file)
            return core::result<content::cluster>(std::unexpected(file.error()));
        const auto in = json::parse(text_of(*file), nullptr, false);
        if (in.is_discarded())
            return core::result<content::cluster>(
                std::unexpected(bad(path, core::tr("pack_content.not_json_2",
                                                   {core::json_fault_note(text_of(*file))}))));
        if (!in.is_object() || !in.contains("systems") || !in.at("systems").is_array() ||
            in.size() != 1)
            return core::result<content::cluster>(
                std::unexpected(bad(path, core::tr("pack_content.must_systems"))));
        if (in.at("systems").size() > 256)
            return core::result<content::cluster>(
                std::unexpected(bad(path, core::tr("pack_content.has_more_than_256_systems"))));
        const auto layout = read_pack_system_layout(files_);
        if (!layout)
            return core::result<content::cluster>(std::unexpected(layout.error()));
        content::cluster made;
        for (std::size_t i = 0; i < in.at("systems").size(); ++i) {
            auto system =
                read_system(in.at("systems")[i], path + " system " + std::to_string(i), *layout);
            if (!system)
                return core::result<content::cluster>(std::unexpected(system.error()));
            made.systems.push_back(std::move(*system));
        }
        if (!made.systems.empty() && made.systems.front().retired)
            return core::result<content::cluster>(
                std::unexpected(bad(path, core::tr("pack_content.system_0_where_game_cluster",
                                                   {made.systems.front().name}))));
        if (auto one = check_ids(made, path); !one)
            return core::result<content::cluster>(std::unexpected(one.error()));
        return core::result<content::cluster>(std::move(made));
    }
    bool has_cluster(int number) const override {
        return files_.exists("clusters/" + std::to_string(number) + ".json");
    }
    /// What a speaker says, from the pack's JSON file of that name (`words/<speaker>.json`, see
    /// `read_dialogue_json`): nothing if the pack has no such file.
    std::optional<core::result<formats::dialog_bin>>
    dialogue(std::string_view name) const override {
        const std::string path(name);
        if (!safe_path(path) || !path.starts_with("words/") || !path.ends_with(".json") ||
            !files_.exists(path))
            return std::nullopt;
        const auto file = files_.read(path);
        if (!file)
            return core::result<formats::dialog_bin>(
                core::fail(file.error().code, path + ": " + file.error().message));
        return supply::read_dialogue_json(text_of(*file), path);
    }
    std::optional<std::vector<std::string>> text_pages(std::string_view) const override {
        return std::nullopt;
    }
    std::optional<std::vector<std::string>> ending_words() const override { return std::nullopt; }

private:
    /// The text of the file at `path`: none if the pack has no such file, a failure naming it if
    /// it is there but cannot be read.
    core::result<std::optional<std::string>> text_at(const std::string& path) const {
        if (!files_.exists(path))
            return std::optional<std::string>{};
        const auto file = files_.read(path);
        if (!file)
            return core::fail(file.error().code, path + ": " + file.error().message);
        return std::optional<std::string>(text_of(*file));
    }
    /// The flip-book scene `scenes/2d/<name>.json` with the picture it names: not_found if the pack
    /// has none, the reader's failure (it names the file) if it is bad.
    core::result<formats::pan_file> read_animation(std::string_view name) const {
        if (!safe(name))
            return core::fail(core::errc::not_found, core::tr("pack_content.not_plain_name"));
        const std::string path = std::string(scenes_2d) + std::string(name) + ".json";
        const auto text = text_at(path);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            return core::fail(core::errc::not_found,
                              core::tr("pack_content.there_no_such_file", {path}));
        return supply::read_flipbook_scene(
            **text, path, [this](const std::string& file) -> core::result<content::image> {
                const auto bytes = files_.read(std::string(scenes_2d) + file);
                if (!bytes)
                    return std::unexpected(bytes.error());
                return formats::decode_png(*bytes);
            });
    }
    /// The sprite `sprites/<name>.json` with its sheet beside it, or else `sprites/<name>.ase`;
    /// with `layers`, the sprites its layers name (which may have none of their own); with
    /// `standing`, the picture of that tag's first frame alone.
    core::result<std::shared_ptr<const animation::sprite_sheet>>
    read_sprite(const std::string& name, bool layers, std::string_view standing = {}) const {
        if (!safe(name))
            return core::fail(core::errc::invalid,
                              core::tr("pack_content.not_plain_name_2", {name}));
        const std::string path = std::string(supply::sprites_folder) + name + ".json";
        const auto text = text_at(path);
        if (!text)
            return std::unexpected(text.error());
        if (!*text) {
            const std::string drawn = std::string(supply::sprites_folder) + name + ".ase";
            if (!files_.exists(drawn))
                return core::fail(core::errc::invalid,
                                  core::tr("pack_content.there_no_such_file_nor", {path, drawn}));
            const auto bytes = files_.read(drawn);
            if (!bytes)
                return core::fail(bytes.error().code, drawn + ": " + bytes.error().message);
            const auto palette = supply::game_palette_in(files_);
            if (!palette)
                return std::unexpected(palette.error());
            auto sprite =
                supply::read_aseprite_sprite(*bytes, drawn, *palette ? &**palette : nullptr);
            if (!sprite)
                return std::unexpected(sprite.error());
            return std::make_shared<const animation::sprite_sheet>(std::move(*sprite));
        }
        auto sprite = supply::read_sprite_late(
            **text, path, standing,
            [this](const std::string& file, int rows) -> core::result<supply::opened_sheet> {
                auto bytes = files_.read(std::string(supply::sprites_folder) + file);
                if (!bytes)
                    return std::unexpected(bytes.error());
                auto about = formats::describe_png(*bytes);
                if (!about)
                    return std::unexpected(about.error());
                if (rows > 0)
                    about->height = std::min(about->height, rows);
                // (One frame alone, as the pilot's page shows, may not be asked for in the whole
                // game: its file is read again then, and not held until it is.)
                const auto held =
                    rows > 0 ? nullptr
                             : std::make_shared<const core::byte_vector>(std::move(*bytes));
                const auto file_bytes = [&files = files_, held, file] {
                    if (held)
                        return held;
                    auto again = files.read(std::string(supply::sprites_folder) + file);
                    return std::make_shared<const core::byte_vector>(again ? std::move(*again)
                                                                           : core::byte_vector{});
                };
                auto by_rows = [file_bytes, was = *about] {
                    return rows_of_png(file_bytes(), was);
                };
                return supply::opened_sheet{
                    std::move(*about),
                    [file_bytes, rows] {
                        return rows > 0 ? formats::decode_png_top(*file_bytes(), rows)
                                        : formats::decode_png(*file_bytes());
                    },
                    std::move(by_rows)};
            },
            layers ? supply::sprite_loader(
                         [this](const std::string& layer) { return read_sprite(layer, false); })
                   : supply::sprite_loader());
        if (!sprite)
            return std::unexpected(sprite.error());
        return std::make_shared<const animation::sprite_sheet>(std::move(*sprite));
    }
    /// The sprite speaker `scenes/2d/<name>.json`: not_found if the pack has no such scene or it is
    /// not of kind "sprite", the reader's failure (it names the file) if it is bad.
    core::result<animation::sprite_speaker> read_sprite_speaker(std::string_view name) const {
        if (!safe(name))
            return core::fail(core::errc::not_found, core::tr("pack_content.not_plain_name"));
        const std::string path = std::string(scenes_2d) + std::string(name) + ".json";
        const auto text = text_at(path);
        if (!text)
            return std::unexpected(text.error());
        if (!*text || !supply::is_sprite_scene(**text))
            return core::fail(core::errc::not_found,
                              core::tr("pack_content.there_no_sprite_speaker", {path}));
        if (room::is_model_speaker(**text)) {
            room::figure_store models(*this);
            return room::read_model_speaker(**text, path, models);
        }
        if (const auto key = room::key_of_a_model(**text); !key.empty())
            return core::fail(core::errc::invalid,
                              path + ": " + core::tr("room_set.key_of_a_model_alone", {key}));
        return supply::read_sprite_speaker(
            **text, path, [this](const std::string& sprite) { return read_sprite(sprite, true); });
    }
    static std::string terrain_path(std::string_view name) {
        return std::string(scenes_2d) + std::string(name) + ".json";
    }
    /// The text of the terrain scene `scenes/2d/<name>.json`, as `read_animation` tells of a
    /// flip-book.
    core::result<std::string> terrain_text(std::string_view name) const {
        if (!safe(name))
            return core::fail(core::errc::not_found, core::tr("pack_content.not_plain_name"));
        const auto path = terrain_path(name);
        auto text = text_at(path);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            return core::fail(core::errc::not_found,
                              core::tr("pack_content.there_no_such_file", {path}));
        return std::move(**text);
    }
    core::result<std::vector<animation::placed_sprite>>
    read_terrain_sprites(const std::string& text, const std::string& path) const {
        return supply::read_terrain_sprites(
            text, path, [this](const std::string& name) { return sprite(name); });
    }
    /// The colours of what is drawn over a terrain in full colour, which has none: the game's
    /// palette, or without one the built-in set. The entries the game states nothing of are those
    /// of the first of the terrain's `sprites` that has a palette (but for the interface's own,
    /// from 240), as in a room.
    content::palette colours_over_full(const std::vector<animation::placed_sprite>& sprites) const {
        // (A colours file that cannot be read has stopped the game already.)
        const auto game = supply::game_palette_in(files_);
        const bool known = game && *game;
        auto out = known ? (*game)->colours : supply::built_in_palette();
        const auto own = std::ranges::find_if(
            sprites, [](const auto& s) { return s.sheet->palette.has_value(); });
        if (own == sprites.end())
            return out;
        const auto& sheet = *own->sheet;
        for (int i = std::max(0, sheet.pal_first); i <= std::min(239, sheet.pal_last); ++i)
            if (const auto at = static_cast<std::size_t>(i); !known || !(*game)->stated.test(at))
                out.colors[at] = sheet.palette->colors[at];
        return out;
    }
    /// The picture of the terrain scene `scenes/2d/<name>.json`, whose sprites can be read too.
    core::result<content::image> read_terrain(std::string_view name) const {
        const auto text = terrain_text(name);
        if (!text)
            return std::unexpected(text.error());
        const auto path = terrain_path(name);
        const auto sprites = read_terrain_sprites(*text, path);
        if (!sprites)
            return std::unexpected(sprites.error());
        auto terrain = supply::read_terrain_scene(
            *text, path, [this](const std::string& file) -> core::result<content::image> {
                const auto bytes = files_.read(std::string(scenes_2d) + file);
                if (!bytes)
                    return std::unexpected(bytes.error());
                return formats::decode_png(*bytes);
            });
        if (terrain && terrain->format == content::pixel_format::rgba8)
            terrain->pal = colours_over_full(*sprites);
        return terrain;
    }
    /// The list of meshes of the set `name` (`models/<name>.json`): a null pointer if the pack
    /// has none, an error naming the file if it is bad.
    core::result<std::optional<supply::mesh_list>> mesh_list_of(std::string_view name) const {
        if (!safe(name))
            return std::optional<supply::mesh_list>{};
        const std::string path = "models/" + std::string(name) + ".json";
        auto text = text_at(path);
        if (!text || !*text)
            return text ? core::result<std::optional<supply::mesh_list>>{std::nullopt}
                        : std::unexpected(text.error());
        auto list = supply::read_mesh_list_json(**text, path);
        if (!list)
            return std::unexpected(list.error());
        return std::optional<supply::mesh_list>(std::move(*list));
    }
    /// A name that is one plain path part: letters, digits, '.', '-' and '_'.
    static bool safe(std::string_view name) { return plain_pack_name(name); }

    /// A path of plain parts under the pack: parts of letters, digits, '.', '-' and '_', none
    /// beginning with '.', joined by '/'.
    static bool safe_path(std::string_view path) { return plain_pack_path(path); }

    const vfs::vfs& files_;
    content::string_table strings_;
    supply::cockpit_content cockpit_;
    supply::fight_words fight_;
    supply::world_names names_;
    supply::screen_words screens_;
    supply::opening_content opening_;
    supply::ending_content ending_;
    supply::ship_tables ships_;
    supply::stand_ins stand_ins_;
    supply::trade_content trade_;
    std::optional<supply::engine_room_content> room_;
    supply::translator_content translator_;
    std::optional<screens::chart_layout> chart_layout_;
    std::optional<screens::cockpit_layout> cockpit_layout_;
    std::optional<screens::system_view_layout> system_view_;
    ui::colour_names colour_names_;
    mutable std::optional<ui::colour_places> fight_places_; ///< (none: no own colour yet)
    std::optional<ui::boxes_layout> boxes_;
    std::vector<supply::place_encounter> encounters_;
    std::vector<supply::system_body_layout> body_layouts_;
    std::optional<screens::cinematic_layout> cinematic_;
    std::optional<supply::pack_lighting> lighting_;
    std::shared_ptr<const supply::star_map_look> star_map_;
    bool textured_ = false, glazed_ = false;
    std::optional<supply::port_rules> ports_;
    screens::window_pages_layout window_pages_;
    std::shared_ptr<const screens::pilot_page> pilot_;
    mutable std::map<std::string, std::weak_ptr<const animation::sprite_sheet>> sprites_shown_;
    mutable std::map<std::string, std::weak_ptr<const animation::sprite_speaker>> speakers_shown_;
    std::size_t items_; ///< how many items the game has (the trading page's record gives a picture
                        ///< and a name for each)
    std::shared_ptr<const trade::item_table> table_;  ///< its list, where that is known
    std::shared_ptr<const combat::ship_layout> ship_; ///< its ship, if it has one of its own shape
    std::size_t launch_kinds_ = 0; ///< how many kinds of craft it launches (0: not known)
};

/// Reads what `content` is made of: the words, then each screen's layout record by its file's name.
core::result<std::unique_ptr<supply::content_source>>
read_all(std::unique_ptr<pack_content> content) {
    for (const auto read : {&pack_content::read_words,
                            &pack_content::read_colours,
                            &pack_content::read_ship_tables,
                            &pack_content::read_chart_layout,
                            &pack_content::read_cockpit_layout,
                            &pack_content::read_scene_cockpits,
                            &pack_content::read_engine_room_layout,
                            &pack_content::read_ending_layout,
                            &pack_content::read_system_view_layout,
                            &pack_content::read_cinematic_layout,
                            &pack_content::read_ports,
                            &pack_content::read_lighting,
                            &pack_content::read_model_looks,
                            &pack_content::read_textures,
                            &pack_content::read_particles,
                            &pack_content::read_star_map,
                            &pack_content::read_talk_layout,
                            &pack_content::read_trade_layout,
                            &pack_content::read_trade_buttons,
                            &pack_content::read_window_pages_layout,
                            &pack_content::read_boxes_layout,
                            &pack_content::read_pilot,
                            &pack_content::read_place_encounters,
                            &pack_content::read_body_layouts})
        if (auto ok = ((*content).*read)(); !ok)
            return std::unexpected(ok.error());
    return content;
}

} // namespace

std::unique_ptr<supply::content_source> open_pack_content(const vfs::vfs& files,
                                                          std::size_t items) {
    return std::make_unique<pack_content>(files, items);
}

std::unique_ptr<supply::content_source>
open_pack_content(const vfs::vfs& files, std::shared_ptr<const trade::item_table> items) {
    return std::make_unique<pack_content>(files, std::move(items));
}

core::result<std::unique_ptr<supply::content_source>> read_pack_content(const vfs::vfs& files,
                                                                        std::size_t items) {
    return read_all(std::make_unique<pack_content>(files, items));
}

core::result<std::unique_ptr<supply::content_source>>
read_pack_content(const vfs::vfs& files, std::shared_ptr<const trade::item_table> items,
                  std::shared_ptr<const combat::ship_layout> ship, std::size_t launch_kinds) {
    return read_all(
        std::make_unique<pack_content>(files, std::move(items), std::move(ship), launch_kinds));
}

bool plain_pack_name(std::string_view name) {
    return !name.empty() && name.size() <= 64 && name.front() != '.' &&
           std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

bool plain_pack_path(std::string_view path) {
    if (path.empty() || path.size() > 128)
        return false;
    std::size_t from = 0;
    while (true) {
        const auto to = path.find('/', from);
        const auto part = path.substr(from, to == std::string_view::npos ? to : to - from);
        if (!plain_pack_name(part))
            return false;
        if (to == std::string_view::npos)
            return true;
        from = to + 1;
    }
}

} // namespace starspeed::games::pack
