#include "games/common/supply/original_content.h"

#include "games/common/campaign/ending_text.h"
#include "games/common/screens/credits_screen.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <array>
#include <cstdint>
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
    c.briefing_colours = from.text("intro.briefing_colours");
    c.closing_colours = from.text("intro.end_colours");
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

class original_content final : public content_source {
public:
    explicit original_content(const content::game_content& program)
        : cockpit_(read_cockpit(blocks(program))), fight_(read_fight_words(blocks(program))),
          names_(read_world_names(blocks(program))), screens_(read_screen_words(blocks(program))),
          opening_(read_opening(blocks(program), program)),
          ending_(read_ending(blocks(program), program)),
          ships_(read_ship_tables(blocks(program), program)) {}
    const cockpit_content& cockpit() const override { return cockpit_; }
    const fight_words& fight() const override { return fight_; }
    const world_names& names() const override { return names_; }
    const screen_words& screens() const override { return screens_; }
    const opening_content& opening() const override { return opening_; }
    const ending_content& ending() const override { return ending_; }
    const ship_tables& ships() const override { return ships_; }

private:
    cockpit_content cockpit_;
    fight_words fight_;
    world_names names_;
    screen_words screens_;
    opening_content opening_;
    ending_content ending_;
    ship_tables ships_;
};

} // namespace

std::unique_ptr<content_source> make_original_content(const content::game_content& program) {
    return std::make_unique<original_content>(program);
}

} // namespace starspeed::games::supply
