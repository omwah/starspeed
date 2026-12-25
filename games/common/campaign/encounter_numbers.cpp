#include "games/common/campaign/encounter_numbers.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::common {

namespace {

/// The most a percent may make of a number of the fight's (as the file that gives it may).
constexpr std::int64_t most_number = 1000000;
/// The most a body of the sky may weigh, before its `mass_shift` (what the pull's sums take).
constexpr std::uint64_t most_sky_mass = std::uint64_t{1} << 48;
constexpr int most_mass_shift = 24;

/// `value` at `percent`; a number above 0 stays above 0, as 0 turns what it gives off.
void scale(int& value, int percent) {
    if (percent == 100 || value <= 0)
        return;
    value = static_cast<int>(std::clamp<std::int64_t>(std::int64_t{value} * percent / 100, 1,
                                                      std::max<std::int64_t>(most_number, value)));
}

/// The bay of `ship`'s layout called `name`, or -1.
int bay_called(const combat::declared_ship& ship, const std::string& name) {
    const auto& bays = ship.layout->bays;
    for (std::size_t i = 0; i < bays.size() && i < ship.bays.size(); ++i)
        if (bays[i].name == name)
            return static_cast<int>(i);
    return -1;
}

/// The item of each socket of `bay` as the encounter fits it (-1: none).
std::vector<int> lent_parts(const combat::declared_ship& ship, int bay,
                            const std::vector<std::string>& ids) {
    const auto& layout = *ship.layout;
    const auto b = static_cast<std::size_t>(bay);
    std::vector<int> out(ship.bays[b].size(), -1);
    for (std::size_t i = 0; i < out.size() && i < ids.size(); ++i)
        for (const int item : layout.bays[b].sockets[i].takes)
            if (static_cast<std::size_t>(item) < layout.item_ids.size() &&
                layout.item_ids[static_cast<std::size_t>(item)] == ids[i])
                out[i] = item;
    return out;
}

} // namespace

void number_encounter_world(const supply::encounter_numbers& numbers, combat::fight_world& world) {
    scale(world.player_speed_percent, numbers.top_speed_percent);
    scale(world.thrust_accel, numbers.thrust_percent);
    scale(world.throttle_catch_up, numbers.thrust_percent);
}

void weigh_encounter_bodies(const supply::encounter_numbers& numbers,
                            screens::wide_scenery_bodies& bodies, screens::wide_sky_bodies& sky) {
    for (const auto& [id, percent] : numbers.body_mass_percent) {
        const auto p = static_cast<std::uint64_t>(std::max(percent, 0));
        for (auto& item : bodies.items)
            if (item.id == id && item.mass > 0)
                item.mass = static_cast<decltype(item.mass)>(
                    std::min<std::uint64_t>(static_cast<std::uint64_t>(item.mass) * p / 100,
                                            std::numeric_limits<std::int32_t>::max()));
        for (auto& item : sky.items)
            if (item.id == id) {
                const auto mass = std::min<std::uint64_t>(item.mass, most_sky_mass);
                // (In two steps: the product of the two may pass 64 bits.)
                auto heavier = mass / 100 * p + mass % 100 * p / 100;
                // (A world is near the most its `mass` holds: what is past it goes to the
                // power of two it is taken times.)
                while (heavier > most_sky_mass && item.mass_shift < most_mass_shift) {
                    heavier /= 2;
                    ++item.mass_shift;
                }
                item.mass = std::min(heavier, most_sky_mass);
            }
    }
}

void lend_encounter_ship(const supply::encounter_numbers& numbers, combat::declared_ship& ship) {
    if (!ship.layout)
        return;
    for (const auto& [name, ids] : numbers.fitted) {
        const int bay = bay_called(ship, name);
        if (bay < 0)
            continue;
        const auto parts = lent_parts(ship, bay, ids);
        auto& sockets = ship.bays[static_cast<std::size_t>(bay)];
        for (std::size_t i = 0; i < sockets.size(); ++i)
            sockets[i] = {.part = parts[i], .working = parts[i] >= 0, .hit = false, .lost = -1};
    }
    if (!ship.layout->hull)
        return;
    if (numbers.hull)
        ship.hull = *numbers.hull;
    if (numbers.hull_strength_percent != 100) {
        // (The layout is shared: this ship has one of its own for as long as the loan lasts.)
        auto own = std::make_shared<combat::ship_layout>(*ship.layout);
        scale(own->hull->points_per_percent, numbers.hull_strength_percent);
        ship.layout = std::move(own);
    }
}

void return_encounter_ship(const supply::encounter_numbers& numbers, combat::declared_ship& ship,
                           const combat::declared_ship& own) {
    if (!ship.layout || !own.layout)
        return;
    // How many more of each item the bays named hold now than were lent: what is missing was taken
    // out of them (and comes out of the spares), what is extra is the ship's own.
    std::vector<int> back(ship.spares.size(), 0);
    const auto count = [&back](int item, int by) {
        if (item >= 0 && static_cast<std::size_t>(item) < back.size())
            back[static_cast<std::size_t>(item)] += by;
    };
    for (const auto& [name, ids] : numbers.fitted) {
        const int bay = bay_called(ship, name);
        const auto b = static_cast<std::size_t>(bay);
        if (bay < 0 || b >= own.bays.size())
            continue;
        const auto parts = lent_parts(ship, bay, ids);
        for (std::size_t i = 0; i < ship.bays[b].size(); ++i) {
            const auto& socket = ship.bays[b][i];
            // (A part a hit knocked out is still there, broken: it costs the ship nothing.)
            count(socket.part >= 0 ? socket.part
                  : socket.hit     ? (socket.lost >= 0 ? socket.lost : parts[i])
                                   : -1,
                  1);
            count(parts[i], -1);
        }
        ship.bays[b] = own.bays[b];
    }
    for (std::size_t item = 0; item < back.size(); ++item)
        ship.spares[item] =
            std::clamp(ship.spares[item] + back[item], 0, combat::ship_shape::most_count);
    if (numbers.hull && own.layout->hull && ship.hull > 0)
        ship.hull =
            std::clamp(own.hull + ship.hull - *numbers.hull, 1, combat::ship_shape::full_hull);
    ship.layout = own.layout;
    ship.refresh();
}

} // namespace starspeed::games::common
