#include "games/common/supply/original_content.h"

#include "content/tables.h"
#include "formats/original/cat.h"
#include "formats/original/cluster.h"
#include "formats/original/exe.h"
#include "formats/original/fnt.h"
#include "formats/original/packed.h"
#include "games/common/campaign/ending_text.h"
#include "games/common/screens/credits_screen.h"
#include "games/common/supply/original_engine_room.h"
#include "games/common/supply/words_json.h"
#include "games/common/world/species_ids.h"
#include "import/manifest.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace starspeed::games::supply {

namespace {

/// The blocks of bytes the program file holds, by the names its manifest gives them.
class blocks {
public:
    explicit blocks(const content::game_content& program) : program_(program) {}
    /// The first row of `id`; null when the program has none.
    const core::byte_vector* first(const char* id) const {
        const auto it = program_.blobs.find(id);
        return it == program_.blobs.end() || it->second.empty() ? nullptr : &it->second.front();
    }
    /// A NUL-ended string, such as a file's name.
    std::string text(const char* id) const {
        std::string out;
        if (const auto* bytes = first(id))
            for (const auto c : *bytes) {
                if (c == 0)
                    break;
                out.push_back(static_cast<char>(c));
            }
        return out;
    }
    /// Each row of `id` as a NUL-ended string.
    std::vector<std::string> texts(const char* id) const {
        std::vector<std::string> out;
        const auto it = program_.blobs.find(id);
        if (it == program_.blobs.end())
            return out;
        for (const auto& row : it->second)
            out.emplace_back(row.begin(), std::find(row.begin(), row.end(), std::uint8_t{0}));
        return out;
    }
    /// The first of the NUL-separated strings of `id`; empty when there is none.
    std::string first_string(const char* id) const {
        const auto* bytes = first(id);
        if (!bytes || bytes->empty())
            return {};
        const auto parts = common::split_strings(*bytes);
        return parts.empty() ? std::string() : parts.front();
    }
    /// The NUL-separated strings of `id`; empty when there is none.
    std::vector<std::string> strings(const char* id) const {
        const auto* bytes = first(id);
        return bytes ? common::split_strings(*bytes) : std::vector<std::string>();
    }
    /// The first byte of `id`.
    std::optional<std::uint8_t> byte(const char* id) const {
        const auto* bytes = first(id);
        if (!bytes || bytes->empty())
            return std::nullopt;
        return bytes->front();
    }
    /// The NUL-ended string at `at` of the block `id`; empty past its end.
    std::string text_at(const char* id, std::size_t at) const {
        std::string out;
        if (const auto* bytes = first(id))
            for (auto k = at; k < bytes->size() && (*bytes)[k] != 0; ++k)
                out.push_back(static_cast<char>((*bytes)[k]));
        return out;
    }

private:
    const content::game_content& program_;
};

/// The little-endian word at `at`; 0 past the end.
std::int16_t word_at(const core::byte_vector& bytes, std::size_t at) {
    return at + 1 < bytes.size() ? static_cast<std::int16_t>(bytes[at] | bytes[at + 1] << 8)
                                 : std::int16_t{0};
}

cockpit_content read_cockpit(const blocks& from) {
    cockpit_content c;
    c.picture = from.text("cockpit.picture");
    c.bracket_picture = from.text("cockpit.bracket_picture");
    if (const auto* bytes = from.first("cockpit.star_tables")) {
        auto& stars = c.stars.emplace();
        for (std::size_t i = 0; i < stars.colours.size(); ++i)
            stars.colours[i] = word_at(*bytes, 2 * i);
        for (std::size_t i = 0; i < stars.speeds.size(); ++i)
            stars.speeds[i] = word_at(*bytes, 8 + 2 * i);
        stars.vga_ramp = true; // (the game runs in VGA)
    }
    if (const auto* bytes = from.first("cockpit.lights"))
        for (std::size_t at = 0; at + 8 <= bytes->size(); at += 8)
            c.lights.push_back({(*bytes)[at] | (*bytes)[at + 1] << 8,
                                (*bytes)[at + 2] | (*bytes)[at + 3] << 8, (*bytes)[at + 4],
                                (*bytes)[at + 5]});
    if (const auto* bytes = from.first("cockpit.gauge_bars"))
        c.gauge_bars.assign(bytes->begin(), bytes->end());
    if (const auto* bytes = from.first("cockpit.system_names"))
        c.system_names = common::split_strings(*bytes);
    if (const auto* bytes = from.first("cockpit.glow_shades"))
        for (std::size_t at = 0; at + 1 < bytes->size(); at += 2)
            c.glow_shades.push_back((*bytes)[at] | (*bytes)[at + 1] << 8);
    if (const auto* bytes = from.first("cockpit.blink_tables")) {
        auto& blink = c.blink.emplace();
        const auto colour = [&](std::size_t at) {
            return at + 3 <= bytes->size()
                       ? flight::palette_blink::colour{(*bytes)[at], (*bytes)[at + 1],
                                                       (*bytes)[at + 2]}
                       : flight::palette_blink::colour{};
        };
        for (std::size_t i = 0; i < blink.pulse.size(); ++i)
            blink.pulse[i] = colour(3 * i);
        for (std::size_t i = 0; i < blink.amber.size(); ++i)
            blink.amber[i] = colour(12 + 3 * i);
        for (std::size_t i = 0; i < blink.blue.size(); ++i)
            blink.blue[i] = colour(60 + 3 * i);
    }
    if (const auto* bytes = from.first("cockpit.radar_tables")) {
        auto& radar = c.radar.emplace();
        for (std::size_t i = 0; i < radar.box_width.size(); ++i)
            radar.box_width[i] = word_at(*bytes, 2 * i);
        for (std::size_t i = 0; i < radar.box_height.size(); ++i)
            radar.box_height[i] = word_at(*bytes, 0x0E + 2 * i);
        for (std::size_t i = 0; i < radar.range.size(); ++i)
            radar.range[i] = word_at(*bytes, 0x1C + 2 * i);
    }
    return c;
}

fight_words read_fight_words(const blocks& from) {
    fight_words w;
    // The approach's four lines sit at fixed places in one stretch of the program, which begins at
    // the hail or, with a second refusal, at the warning.
    if (const auto* bytes = from.first("combat.messages"); bytes && !bytes->empty()) {
        const auto lines = [&](const std::array<std::size_t, 4>& at) {
            approach_lines a;
            for (std::size_t i = 0; i < at.size(); ++i)
                a.lines[i] = from.text_at("combat.messages", at[i]);
            return a;
        };
        w.from_the_hail = lines({0x42, 0x64, 0x0, 0x29});
        w.from_the_warning = lines({0x0, 0x82, 0x22, 0x4c});
        w.from_the_warning->second_refusal = from.text_at("combat.messages", 0x66);
    }
    w.demand = {from.text_at("combat.demand_text", 0x1D), from.text_at("combat.demand_text", 0x0),
                from.text_at("combat.demand_text", 0xA), from.text_at("combat.demand_text", 0x36)};
    // (The lines for a fleet gone and a fleet destroyed follow each other.)
    w.fleet_gone = from.text_at("combat.scavenge_text", 0x0);
    w.fleet_destroyed = from.text_at("combat.scavenge_text", 0x22);
    w.surrender = from.text("combat.surrender_text");
    w.pod_needs_home = from.first_string("combat.pod_needs_home");
    w.detail_level = from.first_string("combat.detail_level");
    w.frame_rate = from.first_string("combat.frame_rate");
    w.probe_launched = from.first_string("combat.probe_launched");
    w.probe_no_reply = from.first_string("combat.probe_no_reply");
    if (const auto* bytes = from.first("combat.former_text"); bytes && !bytes->empty()) {
        const auto parts = common::split_strings(*bytes);
        if (!parts.empty())
            w.former_name = parts[0];
        if (parts.size() >= 2)
            w.new_name = parts[1];
    }
    if (const auto* bytes = from.first("combat.salvage"))
        w.salvage.assign(bytes->begin(), bytes->end());
    return w;
}

world_names read_world_names(const blocks& from) {
    world_names n;
    n.emptied = {from.first_string("world.emptied_name"), from.byte("world.emptied_mark")};
    n.founded = {from.first_string("world.founded_name"), from.byte("world.founded_mark")};
    n.gift_base = {from.first_string("world.base_name"), from.byte("world.base_mark")};
    n.settled_colony = from.first_string("world.didin_colony_name");
    n.reclaimed_colony = from.first_string("species.brood_colony");
    for (const auto& [key, id] : {std::pair{"acari", "world.abandoned_name.acari"},
                                  std::pair{"zeveult", "world.abandoned_name.zeveult"},
                                  std::pair{"trajan", "world.abandoned_name.trajan"},
                                  std::pair{"collectors", "world.system_name.collectors"}})
        if (auto name = from.first_string(id); !name.empty())
            n.given_in_talks[key] = std::move(name);
    n.second_cluster = from.strings("species.second_names");
    // (One game keeps the uninhabited world's name elsewhere: it leads the list.)
    if (const auto uninhabited = from.strings("species.uninhabited"); !uninhabited.empty())
        n.second_cluster.insert(n.second_cluster.begin(), uninhabited.front());
    n.third_cluster = from.strings("species.third_names");
    n.fourth_cluster = from.strings("species.fourth_names");
    n.delivery = from.strings("species.trajan_names");
    if (const auto* bytes = from.first("species.symbols"))
        n.symbols.assign(bytes->begin(), bytes->end());
    n.talk_words = from.strings("species.talk_words");
    n.cicis_words = from.strings("species.cicis_words");
    n.dignee_titles = from.strings("species.dignee_titles");
    n.dignee_world = from.strings("species.dignee_world");
    return n;
}

screen_words read_screen_words(const blocks& from) {
    screen_words w;
    for (auto& word : from.strings("menu.cockpit"))
        if (!word.empty())
            w.menus.cockpit.push_back(std::move(word));
    if (const auto *words = from.first("menu.pages"), *table = from.first("menu.page_table");
        words && !words->empty() && table && !table->empty())
        w.menus.pages = screens::word_pages(*words, *table);
    w.file_dialog = from.strings("dialog.words");
    w.status.words = from.strings("status.words");
    w.status.congratulation = from.strings("status.congratulation");
    for (const auto& [id, out] : {std::pair{"status.goals", &w.status.goals},
                                  std::pair{"status.divisors", &w.status.divisors}})
        if (const auto* bytes = from.first(id))
            for (std::size_t at = 0; at + 1 < bytes->size(); at += 2)
                out->push_back(word_at(*bytes, at));
    w.status.icons_picture = from.first_string("status.icons_picture");
    w.chart.mine_refusals = from.strings("chart.mine_words");
    for (const char* id : {"chart.fuel", "chart.unknown", "chart.gathering"})
        for (auto& part : from.strings(id))
            w.chart.labels.push_back(std::move(part));
    auto& info = w.chart.information;
    info.words = from.strings("chart.info_words");
    info.names = from.strings("chart.info_names");
    if (const auto* bytes = from.first("chart.info_planet_pictures"))
        for (std::size_t t = 0; t < 5 && 2 * t + 1 < bytes->size(); ++t)
            info.planet_pictures.push_back(
                (*bytes)[2 * t + 1]); // (each pair's second is the VGA one)
    info.picture = from.text("chart.info_picture");
    // Six rectangles of four words.
    if (const auto* bytes = from.first("chart.info_pieces"))
        for (std::size_t i = 0; i < 6 && 8 * i + 7 < bytes->size(); ++i) {
            std::array<int, 4> frame{};
            for (std::size_t k = 0; k < frame.size(); ++k)
                frame[k] = static_cast<std::uint16_t>(word_at(*bytes, 8 * i + 2 * k));
            info.frames.push_back(frame);
        }
    w.journey.lines = from.strings("travel.text");
    w.journey.teleported = from.first_string("travel.teleported");
    w.refit.done = from.text("refit.text");
    w.refit.doors_picture = from.text("refit.doors_picture");
    return w;
}

opening_content read_opening(const blocks& from, const content::game_content& program) {
    opening_content c;
    for (const auto& [id, out] :
         {std::pair{"intro.pictures", &c.pictures}, std::pair{"intro.presents", &c.presents}})
        for (auto& name : from.texts(id))
            if (!name.empty())
                out->push_back(std::move(name));
    // The animations the opening plays: the fourth of the VGA names is the title's.
    const auto string = [&](const char* id) {
        const auto* found = program.strings.find(id);
        return found ? *found : std::string();
    };
    c.briefing_animation = string("intro.animation.0");
    c.walk_animation = string("intro.animation.1");
    c.drop_animation = string("intro.animation.2");
    c.title_animation = string("intro.animation.3");
    c.backdrop_animation = from.text("title.backdrop_animation");
    c.briefing_text = from.text("intro.text");
    c.briefing_font = from.text("intro.font");
    // (The colours are members of the catalogue of palettes, named like the files they go with.)
    const auto colours_of = [&](const std::string& file) {
        std::string name = file.substr(0, file.find('.')) + ".PAL";
        for (auto& ch : name)
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        return file.empty() ? std::string{} : name;
    };
    c.briefing_colours = colours_of(from.text("intro.briefing_colours"));
    c.closing_colours = colours_of(from.text("intro.end_colours"));
    // The ship pages. Each set names its model file, and a list of the models it shows and of
    // their distances (the lists are shared between sets, as the program's are). How many models
    // each set shows, the program's loops say.
    constexpr std::size_t counts[5] = {4, 5, 4, 3, 3};
    for (std::size_t i = 0; i < 5; ++i) {
        const auto number = std::to_string(i);
        const auto* file = from.first(("intro.ship_file." + number).c_str());
        const auto* models = from.first(i == 0 ? "intro.ship_models.0" : "intro.ship_models.1");
        const auto* distances = from.first(("intro.ship_distances." + number).c_str());
        if (!file || !models || !distances || models->size() < counts[i])
            break;
        ship_page page;
        page.file = from.text(("intro.ship_file." + number).c_str());
        // (The names end in the original's extension; the files here are .ZDT.)
        if (const auto dot = page.file.find('.'); dot != std::string::npos)
            page.file = page.file.substr(0, dot) + ".ZDT";
        for (std::size_t m = 0; m < counts[i]; ++m)
            page.models.push_back((*models)[m]);
        for (std::size_t m = 0; m + 1 < distances->size(); m += 2)
            page.distances.push_back(word_at(*distances, m));
        c.ship_pages.push_back(std::move(page));
    }
    return c;
}

ending_content read_ending(const blocks& from, const content::game_content& program) {
    ending_content c;
    if (const auto* bytes = from.first("ending.presence"))
        c.presence = *bytes;
    c.picture = from.text("ending.picture");
    c.words = from.strings("ending.words");
    if (const auto fades = program.blobs.find("ending.fades");
        fades != program.blobs.end() && fades->second.size() >= c.fades.size())
        for (std::size_t i = 0; i < c.fades.size(); ++i) {
            const auto& bytes = fades->second[i];
            if (bytes.size() < 16)
                continue;
            auto& group = c.fades[i];
            group.from = {word_at(bytes, 0), word_at(bytes, 2), word_at(bytes, 4)};
            group.to = {word_at(bytes, 6), word_at(bytes, 8), word_at(bytes, 10)};
            group.first = word_at(bytes, 12), group.last = word_at(bytes, 14);
        }
    return c;
}

ship_tables read_ship_tables(const blocks& from, const content::game_content& program) {
    ship_tables t;
    const auto angles = program.blobs.find("math.tables");
    const auto* octants = from.first("math.octants");
    if (angles != program.blobs.end() && octants) {
        auto& made = t.angles.emplace();
        core::byte_vector bytes;
        for (const auto& part : angles->second)
            bytes.insert(bytes.end(), part.begin(), part.end());
        if (bytes.size() >= 0x3C00 && octants->size() >= 32) {
            std::array<std::uint16_t, 16> octant_table{};
            for (std::size_t i = 0; i < 16; ++i)
                octant_table[i] = static_cast<std::uint16_t>(word_at(*octants, 2 * i));
            made.trig = std::make_shared<const space3d::trig>(core::byte_view(bytes.data(), 0x3C00),
                                                              octant_table);
        }
    }
    if (const auto* sine = from.first("flight.sine");
        sine && sine->size() >= flight::flight_math::table_bytes)
        t.flight_math = std::make_shared<const flight::flight_math>(*sine);
    if (const auto* box = from.first("fight.shield_box"))
        if (auto catalog = formats::parse_model_catalog(*box);
            catalog && !catalog->objects.empty()) {
            catalog->name = "fight.shield_box";
            t.shield_box = std::make_shared<const formats::model_catalog>(std::move(*catalog));
        }
    if (const auto* boxes = from.first("combat.hit_boxes")) {
        const auto at = program.blob_offsets.find("combat.hit_boxes");
        t.hit_boxes = {*boxes, at == program.blob_offsets.end() ? std::uint16_t{0} : at->second};
    }
    if (const auto* weapons = from.first("combat.player_weapons");
        weapons && weapons->size() >= combat::weapon_stats::bytes)
        t.weapons = std::make_shared<const combat::weapon_stats>(*weapons);
    const auto kept = [&](const char* id) -> std::optional<core::byte_vector> {
        const auto* bytes = from.first(id);
        return bytes ? std::optional(*bytes) : std::nullopt;
    };
    t.species.brood = kept("combat.brood_stats");
    t.species.drones = kept("combat.drone_species_stats");
    t.species.delivery = kept("combat.trajan_stats");
    t.species.lights = kept("combat.vitagen_lights");
    t.species.counts = kept("combat.moonchi_counts");
    if (const auto *fitting = from.first("ship.new_fitting"),
        *picks = from.first("ship.damage_picks");
        fitting && picks)
        t.new_ship = combat::ship_systems(*fitting, *picks);
    if (const auto* list = from.first("viewer.ships")) {
        // The lists of (model, distance) pairs, each ended by -1, then a table of 18 words that say
        // where each species' list starts (counted from where the lowest is), then the angle.
        const auto& bytes = *list;
        constexpr std::size_t species_count = first_game_aliens + 1, table = 2 * species_count + 2;
        const auto word = [&](std::size_t at) {
            return at + 1 < bytes.size()
                       ? static_cast<std::uint16_t>(bytes[at] | bytes[at + 1] << 8)
                       : std::uint16_t{0xFFFF};
        };
        if (bytes.size() >= table) {
            const std::size_t starts = bytes.size() - table;
            std::uint16_t base = 0xFFFF;
            for (std::size_t r = 0; r < species_count; ++r)
                base = std::min(base, word(starts + 2 * r));
            t.viewer.species.assign(species_count, {});
            for (std::size_t r = 0; r < species_count; ++r)
                for (std::size_t at = word(starts + 2 * r) - base;
                     at + 3 < starts && word(at) != 0xFFFF; at += 4)
                    t.viewer.species[r].push_back({word(at), word(at + 2)});
            t.viewer.pitch = word(bytes.size() - 2);
        }
    }
    return t;
}

trade_content read_trade(const blocks& from, const content::game_content& program,
                         std::vector<trade::price_row> prices) {
    trade_content t;
    t.prices = std::move(prices);
    if (const auto* grid = from.first("trade.start_grid")) {
        const auto& bytes = *grid;
        const auto found = program.tables.find("trade.item_slot");
        const content::data_table none;
        const auto& slots = found == program.tables.end() ? none : found->second;
        for (std::size_t item = 0;
             item < static_cast<std::size_t>(trade::component_count) && item < slots.rows.size();
             ++item) {
            const auto group = static_cast<std::size_t>(slots.integer(item, "group")),
                       slot = static_cast<std::size_t>(slots.integer(item, "slot"));
            t.spare_cells[item] = group * 11 + slot;
            const std::size_t at = group * 22 + slot * 2;
            if (at + 1 < bytes.size())
                t.starting_goods.components[item] = bytes[at] | bytes[at + 1] << 8;
        }
    }
    for (const std::string name : {"special.athdal", "special.dacian", "special.collector",
                                   "reshuffle.items", "reshuffle.prices"})
        if (const auto* table = from.first(("trade." + name).c_str()))
            t.talk_tables[name].assign(table->begin(), table->end());
    if (!from.first("trade.ui.sprites") || !from.first("trade.ui.buttons") ||
        !from.first("trade.ui.left_slots"))
        return t;
    auto blob = [&](const char* id) { return from.first(id); };
    auto words = [&](const char* id) {
        std::vector<int> out;
        if (const auto* b = blob(id))
            for (std::size_t i = 0; i + 1 < b->size(); i += 2)
                out.push_back(static_cast<std::int16_t>((*b)[i] | (*b)[i + 1] << 8));
        return out;
    };
    auto text = [&](const char* id) {
        std::string out;
        if (const auto* b = blob(id))
            for (const auto c : *b) {
                if (c == 0)
                    break;
                out.push_back(static_cast<char>(c));
            }
        return out;
    };
    auto cuts = [&](const char* id) {
        std::vector<screens::trade_page::cut> out;
        const auto w = words(id);
        for (std::size_t i = 0; i + 3 < w.size(); i += 4)
            out.push_back({w[i], w[i + 1], w[i + 2], w[i + 3]});
        return out;
    };
    auto places = [&](const char* id) {
        std::vector<screens::trade_page::place> out;
        const auto w = words(id);
        for (std::size_t i = 0; i + 1 < w.size(); i += 2)
            out.push_back({w[i], w[i + 1]});
        return out;
    };
    auto& page = t.page.emplace();
    page.sheet = text("trade.ui.sheet");
    page.backdrop = text("trade.ui.backdrop");
    auto& a = page.page;
    a.item_cuts = cuts("trade.ui.sprites");
    if (const auto* b = blob("trade.ui.item_picture"))
        for (const auto c : *b)
            a.item_picture.push_back(c);
    const auto buttons = words("trade.ui.buttons");
    for (std::size_t i = 0; i + 4 < buttons.size(); i += 5)
        a.buttons.push_back(
            {{buttons[i], buttons[i + 1], buttons[i + 2], buttons[i + 3]}, buttons[i + 4]});
    if (const auto* b = blob("trade.ui.button_moves"))
        for (const auto c : *b)
            a.button_moves.push_back(static_cast<std::uint8_t>(c));
    const auto hits = words("trade.ui.resource_hits");
    for (std::size_t i = 0; i + 4 < hits.size(); i += 5)
        a.resource_hits.push_back({{hits[i], hits[i + 1], hits[i + 2], hits[i + 3]}, hits[i + 4]});
    a.left_slots = cuts("trade.ui.left_slots");
    a.right_slots = cuts("trade.ui.right_slots");
    a.offer_slots = places("trade.ui.offer_slots");
    a.request_slots = places("trade.ui.request_slots");
    a.left_resource_slots = places("trade.ui.left_resource_slots");
    a.right_resource_slots = places("trade.ui.right_resource_slots");
    a.offer_resource_slots = places("trade.ui.offer_resource_slots");
    a.request_resource_slots = places("trade.ui.request_resource_slots");
    a.marker_places = words("trade.ui.marker_places");
    for (int i = 0; i < 12; ++i)
        if (const auto* label = program.strings.find("trade.ui.label." + std::to_string(i)))
            a.labels.push_back(*label);
    for (int i = 0; i < 4; ++i)
        if (const auto* label =
                program.strings.find("trade.ui.resource_label." + std::to_string(i)))
            a.resource_labels.push_back(*label);
    for (int i = 0; i < 4; ++i)
        if (const auto* label = program.strings.find("trade.ui.value_label." + std::to_string(i)))
            a.value_labels.push_back(*label);
    a.value_resource_slots = places("trade.ui.value_resource_slots");
    a.value_trade_words = text("trade.ui.value_trade_words");
    a.value_other = text("trade.ui.value_other");
    a.value_resource_words = text("trade.ui.value_resource_words");
    a.value_valued = text("trade.ui.value_valued");
    a.value_offered = text("trade.ui.value_offered");
    a.title = text("trade.ui.title");
    a.resource_title = text("trade.ui.resource_title");
    a.count_format = text("trade.ui.count_format");
    a.price_format = text("trade.ui.price_format");
    a.resource_count_format = text("trade.ui.resource_count_format");
    for (int i = 0; i < 23; ++i)
        if (const auto* name = program.strings.find("item.name." + std::to_string(i)))
            a.item_names.push_back(*name);
    return t;
}

std::optional<engine_room_content> old_read_engine_room(const blocks& from,
                                                        const content::game_content& program) {
    auto blob = [&](const char* id) { return from.first(id); };
    for (const auto* id : {"engine.ui.rects_a", "engine.ui.rects_b", "engine.ui.frames",
                           "engine.ui.cells", "engine.ui.places"})
        if (!blob(id))
            return std::nullopt;
    engine_room_content made;
    made.old_backdrop = from.text("engine.ui.backdrop");
    made.old_sheet_a = from.text("engine.ui.sheet_a");
    made.old_sheet_b = from.text("engine.ui.sheet_b");
    auto& a = made.old_room;
    const auto cuts = [&](const char* id) {
        std::vector<screens::old_engine_room::cut> out;
        const auto& b = *blob(id);
        for (std::size_t i = 0; i + 7 < b.size(); i += 8) {
            const auto w = [&](std::size_t k) {
                return static_cast<std::int16_t>(b[i + k] | b[i + k + 1] << 8);
            };
            out.push_back({w(0), w(2), w(4), w(6)});
        }
        return out;
    };
    a.rects_a = cuts("engine.ui.rects_a");
    a.rects_b = cuts("engine.ui.rects_b");
    a.frames.assign(blob("engine.ui.frames")->begin(), blob("engine.ui.frames")->end());
    a.cells.assign(blob("engine.ui.cells")->begin(), blob("engine.ui.cells")->end());
    a.places.assign(blob("engine.ui.places")->begin(), blob("engine.ui.places")->end());
    const std::array<const char*, 5> hit_ids{"engine.ui.hits_0", "engine.ui.hits_1",
                                             "engine.ui.hits_2", "engine.ui.hits_3",
                                             "engine.ui.hits_4"};
    for (std::size_t g = 0; g < hit_ids.size(); ++g) {
        const auto* b = blob(hit_ids[g]);
        if (!b)
            return std::nullopt;
        for (std::size_t i = 0; i + 15 < b->size(); i += 16) {
            const auto w = [&](std::size_t k) {
                return static_cast<std::int16_t>((*b)[i + k] | (*b)[i + k + 1] << 8);
            };
            a.picks[g].push_back({{w(0), w(2), w(4), w(6)}, (*b)[i + 14]});
        }
    }
    if (const auto* z = blob("engine.ui.zones"))
        for (std::size_t i = 0; i + 9 < z->size(); i += 10) {
            const auto w = [&](std::size_t k) {
                return static_cast<std::int16_t>((*z)[i + k] | (*z)[i + k + 1] << 8);
            };
            a.zones.push_back({w(0), w(2), w(4), w(6)});
        }
    for (int i = 0; i < 7; ++i)
        if (const auto* t = program.strings.find("engine.ui.zone_text." + std::to_string(i)))
            a.zone_text.push_back(*t);
    if (const auto* w = blob("engine.ui.words")) {
        std::string word;
        for (const auto c : *w) {
            if (c == 0)
                a.words.push_back(std::move(word)), word.clear();
            else
                word.push_back(static_cast<char>(c));
        }
    }
    return made;
}

/// The engine room's tables in the program, made into its layout record.
std::optional<engine_room_content> read_engine_room(const blocks& from,
                                                    const content::game_content& program) {
    original_engine_room_tables t;
    const auto blob = [&](const char* id) { return from.first(id); };
    for (auto [id, into] :
         {std::pair{"engine.ui.rects_a", &t.rects_a}, std::pair{"engine.ui.rects_b", &t.rects_b},
          std::pair{"engine.ui.frames", &t.frames}, std::pair{"engine.ui.cells", &t.cells},
          std::pair{"engine.ui.places", &t.places}, std::pair{"engine.ui.hits_0", &t.hits[0]},
          std::pair{"engine.ui.hits_1", &t.hits[1]}, std::pair{"engine.ui.hits_2", &t.hits[2]},
          std::pair{"engine.ui.hits_3", &t.hits[3]}, std::pair{"engine.ui.hits_4", &t.hits[4]}}) {
        if (!blob(id))
            return std::nullopt;
        *into = *blob(id);
    }
    t.backdrop = from.text("engine.ui.backdrop");
    t.sheet_a = from.text("engine.ui.sheet_a");
    t.sheet_b = from.text("engine.ui.sheet_b");
    if (const auto* z = blob("engine.ui.zones"))
        t.zones = *z;
    for (int i = 0; i < 7; ++i)
        if (const auto* name = program.strings.find("engine.ui.zone_text." + std::to_string(i)))
            t.zone_names.push_back(*name);
    if (const auto* w = blob("engine.ui.words")) {
        std::string word;
        for (const auto c : *w) {
            if (c == 0)
                t.words.push_back(std::move(word)), word.clear();
            else
                word.push_back(static_cast<char>(c));
        }
    }
    auto layout = original_engine_room_layout(t);
    if (!layout)
        return std::nullopt;
    auto made = old_read_engine_room(from, program);
    if (!made)
        return std::nullopt;
    made->layout = std::move(*layout);
    return made;
}

translator_content read_translator(const blocks& from) {
    const auto kept = [&](const char* id) {
        const auto* bytes = from.first(id);
        return bytes ? *bytes : core::byte_vector{};
    };
    return {kept("talk.regions"), kept("talk.places"), kept("talk.classes"),
            kept("talk.navigation")};
}

/// The files the engine asks for by what they are for, and where a game keeps them.
struct kept_file {
    std::string_view asked, file;
};
constexpr std::array picture_files{kept_file{"talk.buttons", "buttons.pic"},
                                   kept_file{"title.logo", "lspdlogo.pic"}};
constexpr std::array animation_files{
    kept_file{"title.scene", "ces7.pan"}, kept_file{"title.doors", "out1.pan"},
    kept_file{"title.credits", "out2.pan"}, kept_file{"bay", "refit.pan"},
    kept_file{"ending", "ending.pan"}};
constexpr std::array model_files{kept_file{"ships", "us3d.zdt"},
                                 kept_file{"title", "title3d1.zdt"}};
constexpr std::array colour_files{kept_file{"ships", "US3D.PAL"}, kept_file{"chart", "NAV.PAL"}};
constexpr std::array font_files{kept_file{"body", "space.fnt"}, kept_file{"talk", "aliens.fnt"}};
/// A species' own models and colours are asked for as "fleet." and the name its data gives.
constexpr std::string_view fleet_prefix = "fleet.";

/// The file behind a name: one of the table's, a fleet's, or the name itself (the game's other
/// files are named by its content).
std::string file_of(std::span<const kept_file> table, std::string_view asked,
                    std::string_view fleet_extension = {}) {
    for (const auto& entry : table)
        if (entry.asked == asked)
            return std::string(entry.file);
    if (!fleet_extension.empty() && asked.starts_with(fleet_prefix))
        return std::string(asked.substr(fleet_prefix.size())) + std::string(fleet_extension);
    return std::string(asked);
}

class original_content final : public content_source {
public:
    original_content(const vfs::vfs& files, const content::game_content& program,
                     std::vector<trade::price_row> prices)
        : files_(&files), strings_(program.strings), cockpit_(read_cockpit(blocks(program))),
          fight_(read_fight_words(blocks(program))), names_(read_world_names(blocks(program))),
          screens_(read_screen_words(blocks(program))),
          opening_(read_opening(blocks(program), program)),
          ending_(read_ending(blocks(program), program)),
          ships_(read_ship_tables(blocks(program), program)),
          trade_(read_trade(blocks(program), program, std::move(prices))),
          engine_room_(read_engine_room(blocks(program), program)),
          translator_(read_translator(blocks(program))) {}
    /// Makes the changes mods give to the game's words (`content/<family>.json`).
    core::result<void> apply_word_changes(const vfs::vfs& files) {
        if (auto ok = supply::apply_word_changes(files, fight_); !ok)
            return ok;
        if (auto ok = supply::apply_word_changes(files, names_); !ok)
            return ok;
        return supply::apply_word_changes(files, screens_);
    }
    const content::string_table& strings() const override { return strings_; }
    const cockpit_content& cockpit() const override { return cockpit_; }
    const fight_words& fight() const override { return fight_; }
    const world_names& names() const override { return names_; }
    const screen_words& screens() const override { return screens_; }
    const opening_content& opening() const override { return opening_; }
    const ending_content& ending() const override { return ending_; }
    const ship_tables& ships() const override { return ships_; }
    const trade_content& trading() const override { return trade_; }
    const std::optional<engine_room_content>& engine_room() const override { return engine_room_; }
    const translator_content& translator() const override { return translator_; }

    std::shared_ptr<const content::image> picture(std::string_view name) const override {
        const auto bytes = read(file_of(picture_files, name));
        if (!bytes)
            return nullptr;
        auto image = formats::load_pic_image(*bytes);
        return image ? std::make_shared<const content::image>(std::move(*image)) : nullptr;
    }
    std::shared_ptr<const formats::pan_file> animation(std::string_view name) const override {
        const auto bytes = read(file_of(animation_files, name));
        if (!bytes)
            return nullptr;
        auto pan = formats::parse_pan(*bytes);
        return pan ? std::make_shared<const formats::pan_file>(std::move(*pan)) : nullptr;
    }
    std::shared_ptr<const formats::model_catalog> model_set(std::string_view name) const override {
        const auto file = file_of(model_files, name, ".zdt");
        const auto bytes = read(file);
        if (!bytes)
            return nullptr;
        const auto unpacked = formats::unpack_data_file(*bytes);
        if (!unpacked)
            return nullptr;
        auto catalog = formats::parse_model_catalog(*unpacked);
        if (!catalog)
            return nullptr;
        catalog->name = file; // (what presentations know a model by)
        return std::make_shared<const formats::model_catalog>(std::move(*catalog));
    }
    bool has_models(std::string_view name) const override {
        return files_->exists(file_of(model_files, name, ".zdt"));
    }
    std::optional<formats::palette_range> colours(std::string_view name) const override {
        const auto file = read("pal3d.cat");
        if (!file)
            return std::nullopt;
        const auto members = formats::parse_cat(*file);
        if (!members)
            return std::nullopt;
        const auto upper = [](std::string_view text) {
            std::string made(text);
            for (auto& c : made)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return made;
        };
        const auto wanted = upper(file_of(colour_files, name, ".PAL"));
        for (const auto& member : *members) {
            if (upper(member.name) != wanted)
                continue;
            const auto pic = formats::parse_pic(formats::cat_member(*file, member));
            if (pic && pic->palette)
                return *pic->palette;
        }
        return std::nullopt;
    }
    core::result<std::vector<content::font>> fonts(std::string_view name) const override {
        const auto bytes = files_->read(file_of(font_files, name));
        if (!bytes)
            return std::unexpected(bytes.error());
        return formats::parse_fnt(*bytes);
    }
    std::optional<core::result<content::cluster>> cluster(int number) const override {
        const auto bytes = read(cluster_file(number));
        if (!bytes)
            return std::nullopt;
        return formats::parse_cluster(*bytes);
    }
    bool has_cluster(int number) const override { return files_->exists(cluster_file(number)); }
    std::optional<core::result<formats::dialog_bin>>
    dialogue(std::string_view name) const override {
        const auto bytes = read(name);
        if (!bytes)
            return std::nullopt;
        return formats::parse_dialog_bin(*bytes);
    }
    std::optional<std::vector<std::string>> text_pages(std::string_view name) const override {
        // A count, that many offsets, the size of the text, and the text (pages end in NUL, lines
        // in a carriage return).
        const auto text = read(name);
        if (!text || text->size() < 4)
            return std::nullopt;
        const auto word = [&](std::size_t at) {
            return static_cast<std::size_t>((*text)[at] | (*text)[at + 1] << 8);
        };
        const std::size_t count = word(0);
        if (text->size() < 2 * count + 4)
            return std::nullopt;
        const std::size_t size = word(2 + 2 * count), base = 4 + 2 * count;
        std::vector<std::string> pages;
        for (std::size_t i = 0; i < count; ++i) {
            std::size_t from = base + word(2 + 2 * i);
            std::string page;
            while (from < text->size() && from < base + size && (*text)[from] != 0)
                page.push_back(static_cast<char>((*text)[from++]));
            pages.push_back(std::move(page));
        }
        return pages;
    }
    std::optional<std::vector<std::string>> ending_words() const override {
        const auto bytes = read("ending.bin");
        if (!bytes)
            return std::nullopt;
        return common::parse_ending_strings(
            std::vector<std::uint8_t>(bytes->begin(), bytes->end()));
    }

private:
    static std::string cluster_file(int number) {
        return "clust" + std::to_string(number) + ".bin";
    }
    std::optional<core::byte_vector> read(std::string_view name) const {
        auto bytes = files_->read(std::string(name));
        return bytes ? std::optional(std::move(*bytes)) : std::nullopt;
    }

    const vfs::vfs* files_; ///< where the game's files are found (it outlives this)
    content::string_table strings_;
    cockpit_content cockpit_;
    fight_words fight_;
    world_names names_;
    screen_words screens_;
    opening_content opening_;
    ending_content ending_;
    ship_tables ships_;
    trade_content trade_;
    std::optional<engine_room_content> engine_room_;
    translator_content translator_;
};

} // namespace

core::result<std::unique_ptr<content_source>>
read_original_content(const vfs::vfs& files, const import::detection& detected) {
    auto manifest = import::shipped_manifest(detected.build->id);
    if (!manifest)
        return std::unexpected(manifest.error());
    auto exe = files.read(detected.exe_name);
    if (!exe)
        return std::unexpected(exe.error());
    auto image = formats::build_program_image(*exe);
    if (!image)
        return std::unexpected(image.error());
    auto extracted = import::extract_content(*image, *manifest);
    if (!extracted)
        return std::unexpected(extracted.error());
    const content::game_content& program = *extracted;
    std::vector<trade::price_row> prices;
    if (const auto rows = program.blobs.find("trade.price"); rows != program.blobs.end())
        for (const auto& row : rows->second) {
            auto parsed = trade::price_row::from_bytes(row);
            if (!parsed)
                return std::unexpected(parsed.error());
            prices.push_back(*parsed);
        }
    auto made = std::make_unique<original_content>(files, program, std::move(prices));
    if (auto changed = made->apply_word_changes(files); !changed)
        return std::unexpected(changed.error());
    return made;
}

} // namespace starspeed::games::supply
