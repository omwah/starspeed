#pragma once
// A star chart made without the games' files: a small cluster with stars of every kind, planets of
// every class, deposits and a cockpit picture, to drive the chart through a session.

#include "games/common/screens/chart_screen.h"
#include "games/common/session.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/ui/ui.h"
#include "games/common/world/components.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::test {

/// A font whose letters differ, so that a word drawn a unit away shows.
inline content::font chart_font() {
    content::font f;
    f.first_char = 32;
    f.glyph_count = 95;
    f.height = 5;
    f.descender = 1;
    f.spacing = 1;
    f.fixed_width = 4;
    f.row_bytes = 1;
    for (int c = 0; c < 95; ++c) {
        std::vector<std::uint8_t> rows;
        for (int k = 0; k < 6; ++k)
            rows.push_back(static_cast<std::uint8_t>(((c * 37 + k * 11) & 0xF0) | 0x80));
        f.glyphs.push_back(std::move(rows));
    }
    return f;
}

/// The cluster, the world and the chart's assets.
struct chart_rig {
    entt::registry world;
    content::string_table strings;
    std::vector<entt::entity> systems;
    std::shared_ptr<const games::flight::flight_math> math;
    std::array<std::int16_t, 3> ship{0, 0, 10};
    entt::entity here = entt::null;
    int mined = 0; ///< how many times the mine key was answered

    chart_rig() {
        content::cluster c;
        auto add = [&](const char* name, int x, int y, int z, int species, int kind,
                       std::array<std::uint8_t, 6> trailer, int colour) {
            content::star_system s;
            s.name = name;
            s.x = static_cast<std::int16_t>(x), s.y = static_cast<std::int16_t>(y),
            s.z = static_cast<std::int16_t>(z);
            s.species = static_cast<std::uint8_t>(species);
            trailer[5] = static_cast<std::uint8_t>(kind);
            s.trailer = trailer;
            s.header_fields = {0, 0, static_cast<std::uint8_t>(colour)};
            s.deposits.assign(11, 0xFF);
            s.state.fill(0xFF);
            c.systems.push_back(s);
        };
        // The star's kind is the trailer's first byte; then visited, found out.
        add("HOME", 0, 0, 10, 1, 2, {0, 1, 1, 0, 0, 0}, 0x0F);
        add("EAST", 100, 0, 30, 5, 2, {2, 1, 0, 0, 0, 0}, 0x1F);
        add("NORTH", 0, 100, -20, 0, 0xFF, {9, 0, 0, 0, 0, 0}, 0x2F);
        add("FAR", 100, 100, 50, 3, 1, {4, 1, 1, 0, 0, 0}, 0x3F);
        add("DEEP", -300, 50, 200, 0, 0xFF, {6, 1, 1, 0, 0, 0}, 0x4F);
        add("EDGE", 2000, -1500, 0, 0, 0xFF, {5, 1, 1, 0, 0, 0}, 0x5F);
        add("NEAR", 30, -40, 0, 0, 0xFF, {1, 1, 1, 0xFF, 0, 0}, 0x6F);
        add("MID", -60, -80, 90, 0, 0xFF, {3, 1, 1, 0, 0, 0}, 0x7F);
        // HOME: planets 1, 2, 3, 5 and 10 of every class, a base.
        auto planet = [&](int system, int p, int temperature, int atmosphere, int kind) {
            auto& st = c.systems[static_cast<std::size_t>(system)].state;
            st[static_cast<std::size_t>(p)] = static_cast<std::uint8_t>(temperature);
            st[static_cast<std::size_t>(11 + p)] = static_cast<std::uint8_t>(atmosphere);
            st[static_cast<std::size_t>(22 + p)] = static_cast<std::uint8_t>(kind);
        };
        planet(0, 0, 0, 1, 2);
        planet(0, 1, 1, 0xFF, 0);
        planet(0, 2, 2, 2, 1);
        planet(0, 4, 3, 0, 3);
        planet(0, 9, 7, 1, 2);
        c.systems[0].state[34] = 1;
        c.systems[0].deposits = {4, 0x12, 0, 0xFF, 3, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0x11};
        planet(1, 0, 2, 0, 1);
        planet(1, 1, 2, 1, 0);
        planet(3, 0, 0xFF, 0xFF, 2);
        planet(3, 3, 1, 2, 4);
        c.systems[3].deposits = {0x13, 0xFF, 0xFF, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        planet(6, 5, 2, 1, 1);
        systems = games::spawn_cluster(world, c);
        // DEEP has no state.
        world.remove<games::system_state>(systems[4]);
        games::ensure_player(world, systems[0]);
        here = systems[0];
        math = std::make_shared<const games::flight::flight_math>(
            games::space3d::computed_sine_table());
    }

    games::screens::environment env() { return {world, strings}; }

    /// What the chart is drawn from: a cockpit picture of stripes and a palette of ramps.
    games::screens::starmap_screen::assets assets() const {
        games::screens::starmap_screen::assets a;
        auto picture = std::make_shared<content::image>();
        picture->width = games::screens::cockpit_panel::width;
        picture->height = games::screens::cockpit_panel::height;
        for (int y = 0; y < picture->height; ++y)
            for (int x = 0; x < picture->width; ++x)
                picture->pixels.push_back(
                    static_cast<std::uint8_t>(((x / 7) + (y / 5) * 3) % 40 + 0x30));
        a.cockpit.picture = picture;
        for (int i = 0; i < 256; ++i)
            a.palette.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                                             static_cast<std::uint8_t>(255 - i),
                                                             static_cast<std::uint8_t>(i * 7)};
        a.math = math;
        a.font = chart_font();
        a.fuel_required = "FUEL REQUIRED ";
        a.fuel_onboard = "ONBOARD ";
        a.unknown_system = "UNKNOWN";
        a.gathering = "GATHERING DATA";
        for (int p = 0; p < 5; ++p) {
            content::image piece;
            piece.width = 20 + p, piece.height = 14 + p;
            for (int i = 0; i < piece.width * piece.height; ++i)
                piece.pixels.push_back(
                    static_cast<std::uint8_t>((i * (p + 3)) % 9 == 0 ? 0 : 0x40 + p * 8 + i % 8));
            a.info.pictures.push_back(std::move(piece));
        }
        a.info.planet_picture = {0, 1, 3, 4, 2};
        for (int w = 0; w < 17; ++w)
            a.info.words.push_back("WORD" + std::to_string(w));
        for (int n = 0; n < 30; ++n)
            a.info.names.push_back("NAME" + std::to_string(n));
        return a;
    }

    /// A chart laid out by `layout`, with its assets unless `plain`.
    std::unique_ptr<games::screens::starmap_screen>
    chart(const games::screens::chart_layout& layout, bool plain = false) {
        auto map = std::make_unique<games::screens::starmap_screen>(
            env(), systems,
            [](entt::entity) -> std::unique_ptr<games::ui::screen> { return nullptr; }, layout);
        map->set_state([this] {
            games::screens::starmap_screen::state s;
            s.ship = ship;
            s.here = here;
            s.species_met = [](int species) { return species == 3; };
            s.instruments.fuel = 37;
            return s;
        });
        map->set_fuel_cost(
            [this](entt::entity to) { return static_cast<int>(to == systems[1]) * 5 + 3; });
        map->set_travel(
            [](entt::entity, std::string& refusal) -> std::unique_ptr<games::ui::screen> {
                refusal = "TOO FAR";
                return nullptr;
            });
        map->set_mine([this](entt::entity, int body) {
            return ++mined % 2 == 0 ? std::string() : "NONE AT " + std::to_string(body);
        });
        if (!plain)
            map->set_assets(assets());
        return map;
    }
};

/// Holds a key down for `ticks` ticks, then lets it go.
inline void hold(games::session& s, const std::string& code, int ticks) {
    s.feed({input::input_event::kind::button, code, true, 0, 0});
    for (int i = 0; i < ticks; ++i)
        s.tick();
    s.feed({input::input_event::kind::button, code, false, 0, 0});
}

/// Puts the pointer at (x, y) of the picture.
inline void point(games::session& s, int x, int y) {
    s.feed({input::input_event::kind::pointer, {}, false, x, y});
}

} // namespace starspeed::test
