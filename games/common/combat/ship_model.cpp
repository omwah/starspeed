#include "games/common/combat/ship_model.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::combat {

namespace {

/// Whether a place is one of the original ship's.
bool place_exists(int bay, int socket) {
    return bay >= 0 && bay < ship_systems::group_count && socket >= 0 &&
           socket < ship_systems::group_size[static_cast<std::size_t>(bay)];
}

} // namespace

std::unique_ptr<ship_model> original_ship_model::clone() const {
    return std::make_unique<original_ship_model>(ship_);
}

bool original_ship_model::assign(const ship_model& other) {
    const auto* const same = other.systems();
    if (!same)
        return false;
    ship_ = *same;
    return true;
}

std::unique_ptr<ship_model> original_ship_model::gifted() const {
    return std::make_unique<original_ship_model>(ship_systems::gifted(ship_.picks));
}

int original_ship_model::socket_count(int bay) const {
    return bay >= 0 && bay < ship_systems::group_count
               ? ship_systems::group_size[static_cast<std::size_t>(bay)]
               : 0;
}

bool original_ship_model::is_fitted(int bay, int socket) const {
    return place_exists(bay, socket) && ship_.fitted_at(bay, socket) != 0;
}

bool original_ship_model::is_working(int bay, int socket) const {
    return place_exists(bay, socket) && ship_.working_at(bay, socket) != 0;
}

bool original_ship_model::was_hit(int bay, int socket) const {
    return place_exists(bay, socket) && ship_.stamp_at(bay, socket) != 0;
}

panel_light original_ship_model::light_at(int i) const {
    // Each light is one slot of the five groups, in the order of the cockpit's table: the group's
    // fitted flags, hit marks and what the item works as are runs of bytes of the block.
    struct group {
        int count;
        std::uint16_t fitted, stamp, working;
    };
    static constexpr group groups[5] = {{13, 106, 132, 119},
                                        {13, 66, 92, 79},
                                        {10, 0, 20, 10},
                                        {7, 146, 160, 153},
                                        {12, 30, 54, 42}};
    int first = 0;
    for (const auto& g : groups) {
        if (i < first + g.count) {
            const int at = i - first;
            const auto byte = [&](std::uint16_t base) {
                return ship_.at(static_cast<std::uint16_t>(base + at));
            };
            return {(byte(g.fitted) != 0) + static_cast<std::int8_t>(byte(g.stamp)) * 2,
                    static_cast<std::int8_t>(byte(g.working))};
        }
        first += g.count;
    }
    return {};
}

std::optional<int> original_ship_model::gauge_total(int bar) const {
    // The five bars show the working items of five runs of the block (two stand upright, three lie
    // across).
    static constexpr std::uint16_t groups[5][2] = {
        {79, 13}, {153, 7}, {42, 12}, {119, 13}, {10, 10}};
    if (bar < 0 || bar >= 5)
        return std::nullopt;
    int total = 0;
    for (int c = 0; c < groups[bar][1]; ++c)
        total += static_cast<std::int8_t>(ship_.at(static_cast<std::uint16_t>(groups[bar][0] + c)));
    return total;
}

turret_barrels original_ship_model::turret() const {
    turret_barrels out;
    out.mode = ship_.at(0x4E);
    for (std::size_t k = 0; k < 4; ++k) {
        out.barrels[k].present = ship_.at(static_cast<std::uint16_t>(79 + k)) != 0;
        out.barrels[k].cooled = ship_.at(static_cast<std::uint16_t>(74 + k)) != 0;
        out.barrels[k].heavy = ship_.at(static_cast<std::uint16_t>(66 + k)) >= 2;
    }
    return out;
}

navigator_state original_ship_model::navigator() const {
    if (ship_.at(0x76) != 0)
        return navigator_state::ready;
    const bool none_spare = ship_.spares[9] == 0 && ship_.spares[20] == 0 && ship_.spares[31] == 0;
    return none_spare ? navigator_state::none_spare : navigator_state::missing;
}

std::int64_t original_ship_model::unfitted(unfitted_count which) const {
    const auto& raw = ship_.raw;
    if (which == unfitted_count::parts) {
        // How many of the ship's armour and engine parts are carried and not fitted (the original
        // counts the third table's twelve and the fifth's thirteen places, the latter running past
        // its seven).
        std::int64_t count = 0;
        for (std::size_t i = 0; i < 12; ++i)
            if (raw[66 + i] != 0 && raw[66 + 26 + i] == 0)
                ++count;
        for (std::size_t i = 0; i < 13; ++i) {
            const auto present = 146 + i < raw.size() ? raw[146 + i] : 0;
            const auto fitted = 160 + i < raw.size() ? raw[160 + i] : 0;
            if (present != 0 && fitted == 0)
                ++count;
        }
        return count;
    }
    // What the ship carries that is not fitted, with its spares: in each of five tables (of 10, 12,
    // 13, 13 and 7 items) a present byte whose fitted byte is clear, and the spares' words. Taking
    // the parts off for a refit clears the third and fifth tables and four of the spares.
    struct table {
        std::size_t at, fitted_at, count;
        bool cleared;
    };
    constexpr table tables[] = {{0, 20, 10, false},
                                {30, 24, 12, false},
                                {66, 26, 13, true},
                                {106, 26, 13, false},
                                {146, 14, 7, true}};
    const bool want_cleared = which == unfitted_count::cleared;
    std::int64_t count = 0;
    for (const auto& t : tables)
        if (t.cleared == want_cleared)
            for (std::size_t i = 0; i < t.count; ++i)
                if (raw[t.at + i] != 0 && raw[t.at + t.fitted_at + i] == 0)
                    ++count;
    for (std::size_t k = 0; k < ship_.spares.size(); ++k) {
        const bool cleared = k == 3 || k == 8 || k == 14 || k == 25;
        if (cleared == want_cleared)
            count += ship_.spares[k];
    }
    return count;
}

declared_ship_model::declared_ship_model(std::shared_ptr<const ship_layout> layout,
                                         const ship_rules& rules)
    : ship_(declared_ship::fresh(std::move(layout))), rules_(&rules) {}

std::unique_ptr<ship_model> declared_ship_model::clone() const {
    return std::make_unique<declared_ship_model>(ship_, *rules_);
}

bool declared_ship_model::assign(const ship_model& other) {
    const auto* const same = other.declared();
    if (!same || same->layout != ship_.layout)
        return false;
    ship_ = *same;
    return true;
}

std::unique_ptr<ship_model> declared_ship_model::gifted() const {
    // (A ship a species gives has every socket fitted, with the first part it takes.)
    auto made = std::make_unique<declared_ship_model>(ship_.layout, *rules_);
    for (int bay = 0; bay < made->ship_.bay_count(); ++bay)
        rules_->restore(made->ship_, bay);
    // (Nothing is carried in the hold or as plating.)
    std::fill(made->ship_.spares.begin(), made->ship_.spares.end(), 0);
    made->ship_.plating = 0;
    return made;
}

namespace {
/// What the working parts above a bonus's count add, in percent.
int added_by(const declared_ship& ship, const ship_layout::surplus& bonus) {
    return ship.working_above(bonus) * bonus.percent;
}
} // namespace

int declared_ship_model::main_gun_delay() const {
    const int delay = rules_->gun_delay(ship_);
    if (!ship_.layout)
        return delay;
    const auto& bonus = ship_.layout->above.gun_rate;
    return quicker_delay(delay, ship_.working_above(bonus), bonus.percent);
}

int declared_ship_model::drive_percent() const {
    return 100 + (ship_.layout ? added_by(ship_, ship_.layout->above.drive) : 0);
}

int declared_ship_model::turn_percent() const {
    return 100 + (ship_.layout ? added_by(ship_, ship_.layout->above.turn) : 0);
}

int declared_ship_model::shield_front_extra() const {
    return ship_.layout ? std::min(100, added_by(ship_, ship_.layout->above.shield_front)) : 0;
}

int declared_ship_model::shield_back_extra() const {
    return ship_.layout ? std::min(100, added_by(ship_, ship_.layout->above.shield_back)) : 0;
}

int declared_ship_model::socket_count(int bay) const {
    return bay >= 0 && bay < ship_.bay_count() ? ship_.layout->socket_count(bay) : 0;
}

bool declared_ship_model::is_fitted(int bay, int socket) const {
    return socket >= 0 && socket < socket_count(bay) &&
           ship_.bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)].part >= 0;
}

bool declared_ship_model::is_working(int bay, int socket) const {
    return socket >= 0 && socket < socket_count(bay) &&
           ship_.bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)].working;
}

bool declared_ship_model::was_hit(int bay, int socket) const {
    return socket >= 0 && socket < socket_count(bay) &&
           ship_.bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)].hit;
}

void declared_ship_model::take(int bay, int socket) {
    if (socket < 0 || socket >= socket_count(bay))
        return;
    auto& at = ship_.bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)];
    at.part = -1;
    at.hit = false;
    ship_.refresh();
}

void declared_ship_model::strip_bay(int bay) {
    for (int socket = 0; socket < socket_count(bay); ++socket)
        take(bay, socket);
}

void declared_ship_model::add_spare(int item, int count) {
    const auto& parts = ship_.layout->parts;
    if (std::find(parts.begin(), parts.end(), item) == parts.end())
        return;
    auto& n = ship_.spares[static_cast<std::size_t>(item)];
    n = static_cast<int>(
        std::clamp<long long>(static_cast<long long>(n) + count, 0, ship_shape::most_count));
}

ship_shape::place declared_ship_model::light_place(int i) const {
    const auto& role = ship_.layout->role;
    if (i < 0)
        return {};
    if (!role.lights.empty())
        return static_cast<std::size_t>(i) < role.lights.size()
                   ? role.lights[static_cast<std::size_t>(i)]
                   : ship_shape::place{};
    // (The sockets in order, bay by bay.)
    for (int bay = 0; bay < ship_.bay_count(); ++bay) {
        const int sockets = ship_.layout->socket_count(bay);
        if (i < sockets)
            return {bay, i};
        i -= sockets;
    }
    return {};
}

int declared_ship_model::light_count(std::size_t rects) const {
    const auto& role = ship_.layout->role;
    const std::size_t driven = role.lights.empty()
                                   ? static_cast<std::size_t>(ship_.layout->total_sockets())
                                   : role.lights.size();
    return static_cast<int>(std::min(rects, driven));
}

panel_light declared_ship_model::light_at(int i) const {
    const auto at = light_place(i);
    if (at.bay < 0)
        return {};
    const auto& socket =
        ship_.bays[static_cast<std::size_t>(at.bay)][static_cast<std::size_t>(at.socket)];
    return {(socket.part >= 0 ? 1 : 0) + (socket.hit ? 2 : 0), socket.working ? 1 : 0};
}

std::optional<int> declared_ship_model::gauge_total(int bar) const {
    const auto& gauges = ship_.layout->role.gauges;
    const int bay = gauges.empty() ? bar
                    : static_cast<std::size_t>(bar) < gauges.size()
                        ? gauges[static_cast<std::size_t>(bar)]
                        : -1;
    if (bar < 0 || bay < 0 || bay >= ship_.bay_count())
        return std::nullopt;
    return ship_.working_in(bay);
}

turret_barrels declared_ship_model::turret() const {
    turret_barrels out;
    const auto& role = ship_.layout->role.turret;
    if (!role)
        return out;
    out.mode = role->volley;
    if (const int mind = ship_.layout->turret_mind; mind >= 0)
        for (const auto& bay : ship_.bays)
            for (const auto& socket : bay)
                out.mind = out.mind || (socket.part == mind && socket.working);
    const auto& list = ship_.bays[static_cast<std::size_t>(role->bay)];
    const auto& heavy = ship_.layout->heavy_parts;
    for (std::size_t k = 0; k < 4; ++k) {
        // (A barrel is the socket the shape names for it, or the one of its own number.)
        const std::size_t at = role->sockets.empty() ? k
                               : k < role->sockets.size()
                                   ? static_cast<std::size_t>(role->sockets[k])
                                   : list.size();
        if (at >= list.size())
            continue;
        out.barrels[k].present = list[at].working;
        out.barrels[k].cooled = role->cooled;
        out.barrels[k].heavy = list[at].part >= 0 &&
                               std::find(heavy.begin(), heavy.end(), list[at].part) != heavy.end();
    }
    return out;
}

int declared_ship_model::weapon_lock() const {
    const auto& jam = ship_.layout->role.weapon_jam;
    if (!jam)
        return 0;
    const int part =
        ship_.bays[static_cast<std::size_t>(jam->at.bay)][static_cast<std::size_t>(jam->at.socket)]
            .part;
    return part < 0 ? 0 : part == ship_.layout->jam_part ? 2 : 1;
}

bool declared_ship_model::flies_craft() const {
    const int mind = ship_.layout->fighter_mind;
    if (mind < 0)
        return false;
    for (const auto& bay : ship_.bays)
        for (const auto& socket : bay)
            if (socket.part == mind && socket.working)
                return true;
    return false;
}

navigator_state declared_ship_model::navigator() const {
    const auto& at = ship_.layout->role.navigator;
    if (!at)
        return navigator_state::ready;
    const auto& socket =
        ship_.bays[static_cast<std::size_t>(at->bay)][static_cast<std::size_t>(at->socket)];
    if (socket.working)
        return navigator_state::ready;
    // (Missing: with none of what the socket takes in the hold, there is nothing to fit.)
    for (const int part : ship_.layout->bays[static_cast<std::size_t>(at->bay)]
                              .sockets[static_cast<std::size_t>(at->socket)]
                              .takes)
        if (ship_.spares[static_cast<std::size_t>(part)] > 0)
            return navigator_state::missing;
    return navigator_state::none_spare;
}

std::int64_t declared_ship_model::unfitted(unfitted_count which) const {
    const auto& refit = ship_.layout->role.refit;
    const bool want_cleared = which == unfitted_count::cleared;
    std::int64_t count = 0;
    // Parts that are fitted and do not work: those of the refit's bays are what a refit clears.
    for (int bay = 0; bay < ship_.bay_count(); ++bay) {
        const bool cleared =
            std::find(refit.bays.begin(), refit.bays.end(), bay) != refit.bays.end();
        if (which == unfitted_count::parts && !cleared)
            continue;
        if (which != unfitted_count::parts && cleared != want_cleared)
            continue;
        for (const auto& socket : ship_.bays[static_cast<std::size_t>(bay)])
            if (socket.part >= 0 && !socket.working)
                ++count;
    }
    if (which == unfitted_count::parts)
        return count;
    for (const int part : ship_.layout->parts) {
        const bool cleared =
            std::find(ship_.layout->refit_spares.begin(), ship_.layout->refit_spares.end(), part) !=
            ship_.layout->refit_spares.end();
        if (cleared == want_cleared)
            count += ship_.spares[static_cast<std::size_t>(part)];
    }
    // (The plating is carried and never cleared.)
    if (!want_cleared)
        count += ship_.plating;
    return count;
}

} // namespace starspeed::games::combat
