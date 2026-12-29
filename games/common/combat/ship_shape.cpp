#include "games/common/combat/ship_shape.h"

#include "core/words.h"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <numeric>
#include <set>
#include <utility>

namespace starspeed::games::combat {

namespace {

using json = nlohmann::json;

/// The number of the fitted item of this id, or why there is none.
core::result<int> fitted_item(const trade::item_table& items, const std::string& id,
                              const std::string& where) {
    const int number = items.find(id);
    if (number < 0)
        return core::fail(core::errc::invalid, core::tr("ship_shape.not_item_game", {where, id}));
    if (items.at(number).kind != trade::item_kind::fitted)
        return core::fail(core::errc::invalid,
                          core::tr("ship_shape.not_item_ship_fits", {where, id}));
    // (The money is a store of the hold, not a part.)
    if (items.at(number).currency)
        return core::fail(core::errc::invalid,
                          core::tr("ship_shape.currency_which_ship_does_not", {where, id}));
    return number;
}

} // namespace

core::result<ship_layout> ship_layout::make(const ship_shape& shape,
                                            const trade::item_table& items) {
    ship_layout out;
    if (shape.bays.empty())
        return core::fail(core::errc::invalid, core::tr("ship_shape.ship_needs_least_one_bay"));
    for (const auto& item : items.items())
        out.item_ids.push_back(item.id);
    for (std::size_t i = 0; i < items.size(); ++i)
        if (items.at(static_cast<int>(i)).kind == trade::item_kind::fitted &&
            !items.at(static_cast<int>(i)).currency)
            out.parts.push_back(static_cast<int>(i));
    for (std::size_t b = 0; b < shape.bays.size(); ++b) {
        bay made;
        made.name = shape.bays[b].name;
        for (std::size_t s = 0; s < shape.bays[b].sockets.size(); ++s) {
            socket sock;
            for (const auto& id : shape.bays[b].sockets[s].takes) {
                auto number = fitted_item(
                    items, id, core::tr("ship_shape.bay_socket", {made.name, std::to_string(s)}));
                if (!number)
                    return core::fail(number.error().code, number.error().message);
                sock.takes.push_back(*number);
            }
            made.sockets.push_back(std::move(sock));
        }
        out.bays.push_back(std::move(made));
    }
    if (shape.fitted.size() > shape.bays.size())
        return core::fail(core::errc::invalid, core::tr("ship_shape.new_ship_fitted_more_bays"));
    out.new_fitted.resize(out.bays.size());
    for (std::size_t b = 0; b < out.bays.size(); ++b) {
        const auto& list = b < shape.fitted.size() ? shape.fitted[b] : std::vector<std::string>{};
        if (list.size() > out.bays[b].sockets.size())
            return core::fail(
                core::errc::invalid,
                core::tr("ship_shape.new_ship_fitted_more_sockets", {out.bays[b].name}));
        out.new_fitted[b].assign(out.bays[b].sockets.size(), -1);
        for (std::size_t s = 0; s < list.size(); ++s) {
            if (list[s].empty())
                continue;
            const std::string where =
                core::tr("ship_shape.bay_socket", {out.bays[b].name, std::to_string(s)});
            auto number = fitted_item(items, list[s], where);
            if (!number)
                return core::fail(number.error().code, number.error().message);
            const auto& takes = out.bays[b].sockets[s].takes;
            if (std::find(takes.begin(), takes.end(), *number) == takes.end())
                return core::fail(core::errc::invalid,
                                  core::tr("ship_shape.does_not_take", {where, list[s]}));
            out.new_fitted[b][s] = *number;
        }
    }
    out.new_spares.assign(items.size(), 0);
    for (const auto& [id, count] : shape.spares) {
        auto number = fitted_item(items, id, core::tr("ship_shape.spares"));
        if (!number)
            return core::fail(number.error().code, number.error().message);
        out.new_spares[static_cast<std::size_t>(*number)] = count;
    }
    out.plating = shape.plating;
    out.refit_saved = shape.refit_saved;
    out.numbers = shape.numbers;
    if (shape.hull) {
        auto number = fitted_item(items, shape.hull->plating, core::tr("ship_shape.hulls_plating"));
        if (!number)
            return core::fail(number.error().code, number.error().message);
        if (shape.hull->points_per_percent < 1 || shape.hull->plating_percent < 1)
            return core::fail(core::errc::invalid,
                              core::tr("ship_shape.hulls_points_what_piece_mends"));
        out.hull = ship_layout::hull_rules{shape.hull->points_per_percent, shape.hull->low, *number,
                                           shape.hull->plating_percent};
    }
    for (const int bay : shape.hit_table)
        if (!(bay == ship_shape::bare_hull && shape.hull) &&
            (bay < 0 || bay >= static_cast<int>(out.bays.size())))
            return core::fail(core::errc::invalid, core::tr("ship_shape.table_hits_names_bay_which",
                                                            {std::to_string(bay)}));
    out.hit_table = shape.hit_table;
    // The roles name places and parts the ship has.
    out.role = shape.role;
    const auto& role = shape.role;
    const auto place_ok = [&](const ship_shape::place& at,
                              const std::string& what) -> core::result<void> {
        if (at.bay < 0 || at.bay >= static_cast<int>(out.bays.size()) || at.socket < 0 ||
            at.socket >= out.socket_count(at.bay))
            return core::fail(core::errc::invalid,
                              core::tr("ship_shape.names_socket_ship_does_not", {what}));
        return {};
    };
    const auto bay_ok = [&](int bay, const std::string& what) -> core::result<void> {
        if (bay < 0 || bay >= static_cast<int>(out.bays.size()))
            return core::fail(core::errc::invalid,
                              core::tr("ship_shape.names_bay_ship_does_not", {what}));
        return {};
    };
    if (role.navigator)
        if (auto ok = place_ok(*role.navigator, core::tr("ship_shape.navigator")); !ok)
            return std::unexpected(ok.error());
    for (const int bay : role.gauges)
        if (bay != -1)
            if (auto ok = bay_ok(bay, "a gauge"); !ok)
                return std::unexpected(ok.error());
    for (const auto& at : role.lights)
        if (auto ok = place_ok(at, "a light"); !ok)
            return std::unexpected(ok.error());
    if (role.turret) {
        if (auto ok = bay_ok(role.turret->bay, core::tr("ship_shape.turret")); !ok)
            return std::unexpected(ok.error());
        for (const int socket : role.turret->sockets)
            if (auto ok =
                    place_ok({role.turret->bay, socket}, core::tr("ship_shape.barrel_turret"));
                !ok)
                return std::unexpected(ok.error());
        for (const auto& id : role.turret->heavy) {
            auto number = fitted_item(items, id, core::tr("ship_shape.turrets_heavy_parts"));
            if (!number)
                return core::fail(number.error().code, number.error().message);
            // (The heavy bolt is fired by a part a barrel holds: one of the barrels' sockets.)
            const auto& sockets = out.bays[static_cast<std::size_t>(role.turret->bay)].sockets;
            const auto& named = role.turret->sockets;
            bool takes = false;
            for (std::size_t s = 0; s < sockets.size(); ++s) {
                const bool barrel =
                    named.empty() ? s < 4
                                  : std::ranges::find(named, static_cast<int>(s)) != named.end();
                takes = takes || (barrel && std::ranges::find(sockets[s].takes, *number) !=
                                                sockets[s].takes.end());
            }
            if (!takes)
                return core::fail(
                    core::errc::invalid,
                    core::tr("ship_shape.turrets_heavy_part_taken_no",
                             {id, out.bays[static_cast<std::size_t>(role.turret->bay)].name}));
            out.heavy_parts.push_back(*number);
        }
        if (!role.turret->mind.empty()) {
            auto number =
                fitted_item(items, role.turret->mind, core::tr("ship_shape.turrets_mind"));
            if (!number)
                return core::fail(number.error().code, number.error().message);
            out.turret_mind = *number;
        }
    }
    if (!role.fighter_mind.empty()) {
        auto number = fitted_item(items, role.fighter_mind, core::tr("ship_shape.fighters_mind"));
        if (!number)
            return core::fail(number.error().code, number.error().message);
        out.fighter_mind = *number;
    }
    if (role.weapon_jam) {
        if (auto ok = place_ok(role.weapon_jam->at, core::tr("ship_shape.jamming_weapons")); !ok)
            return std::unexpected(ok.error());
        auto number =
            fitted_item(items, role.weapon_jam->part, core::tr("ship_shape.jamming_weapons"));
        if (!number)
            return core::fail(number.error().code, number.error().message);
        const auto& takes = out.bays[static_cast<std::size_t>(role.weapon_jam->at.bay)]
                                .sockets[static_cast<std::size_t>(role.weapon_jam->at.socket)]
                                .takes;
        if (std::find(takes.begin(), takes.end(), *number) == takes.end())
            return core::fail(
                core::errc::invalid,
                core::tr("ship_shape.jamming_weapons_which_socket_bay",
                         {role.weapon_jam->part, std::to_string(role.weapon_jam->at.socket),
                          out.bays[static_cast<std::size_t>(role.weapon_jam->at.bay)].name}));
        out.jam_part = *number;
    }
    for (const int bay : role.refit.bays)
        if (auto ok = bay_ok(bay, core::tr("ship_shape.refit")); !ok)
            return std::unexpected(ok.error());
    for (const auto& id : role.refit.spares) {
        auto number = fitted_item(items, id, core::tr("ship_shape.refits_spares"));
        if (!number)
            return core::fail(number.error().code, number.error().message);
        out.refit_spares.push_back(*number);
    }
    const std::pair<const ship_shape::surplus*, ship_layout::surplus*> bonuses[] = {
        {&shape.above.gun_rate, &out.above.gun_rate},
        {&shape.above.drive, &out.above.drive},
        {&shape.above.turn, &out.above.turn},
        {&shape.above.shield_front, &out.above.shield_front},
        {&shape.above.shield_back, &out.above.shield_back}};
    for (const auto& [given, made] : bonuses) {
        if (given->part.empty())
            continue;
        auto number = fitted_item(items, given->part, core::tr("ship_shape.parts_above_count"));
        if (!number)
            return core::fail(number.error().code, number.error().message);
        *made = {*number, given->above, given->percent};
    }
    if (shape.practice) {
        ship_layout::practice_stock stock;
        stock.craft = shape.practice->craft;
        for (const auto& [id, count] : shape.practice->stores) {
            auto number = fitted_item(items, id, core::tr("ship_shape.practice_stores"));
            if (!number)
                return core::fail(number.error().code, number.error().message);
            stock.stores.emplace_back(*number, count);
        }
        for (const auto& id : shape.practice->without) {
            auto number =
                fitted_item(items, id, core::tr("ship_shape.what_practice_stock_leaves_out"));
            if (!number)
                return core::fail(number.error().code, number.error().message);
            stock.without.push_back(*number);
        }
        out.practice = std::move(stock);
    }
    return out;
}

int ship_layout::total_sockets() const {
    int n = 0;
    for (const auto& b : bays)
        n += static_cast<int>(b.sockets.size());
    return n;
}

declared_ship declared_ship::fresh(std::shared_ptr<const ship_layout> layout) {
    declared_ship s;
    s.bays.resize(layout->bays.size());
    for (std::size_t b = 0; b < layout->bays.size(); ++b) {
        s.bays[b].resize(layout->bays[b].sockets.size());
        for (std::size_t i = 0; i < s.bays[b].size(); ++i)
            s.bays[b][i].part = layout->new_fitted[b][i];
    }
    s.spares = layout->new_spares;
    s.plating = layout->plating;
    s.last_hit = static_cast<int>(layout->bays.size());
    s.layout = std::move(layout);
    s.refresh();
    return s;
}

void declared_ship::refresh() {
    for (auto& bay : bays)
        for (auto& socket : bay)
            socket.working = socket.part >= 0;
}

int declared_ship::working_in(int bay) const {
    if (bay < 0 || bay >= bay_count())
        return 0;
    const auto& list = bays[static_cast<std::size_t>(bay)];
    return static_cast<int>(
        std::count_if(list.begin(), list.end(), [](const socket_state& s) { return s.working; }));
}

int declared_ship::fitted_count() const {
    int n = 0;
    for (const auto& bay : bays)
        n += static_cast<int>(std::count_if(bay.begin(), bay.end(),
                                            [](const socket_state& s) { return s.part >= 0; }));
    return n;
}

int declared_ship::reserves() const {
    return plating + std::accumulate(spares.begin(), spares.end(), 0);
}

int declared_ship::working_above(const ship_layout::surplus& bonus) const {
    if (bonus.part < 0)
        return 0;
    int working = 0;
    for (const auto& bay : bays)
        for (const auto& socket : bay)
            working += socket.working && socket.part == bonus.part;
    return std::max(0, working - bonus.above);
}

int quicker_delay(int delay, int extra, int percent) {
    if (percent <= 0 || delay <= 1)
        return delay;
    int now = delay;
    for (int k = 1; k <= extra; ++k) {
        const long long rate = 100 + static_cast<long long>(k) * percent;
        const auto nearest = static_cast<int>((delay * 100LL + rate / 2) / rate);
        now = std::max(1, std::min(nearest, now - 1));
    }
    return now;
}

namespace {

/// For each item, how many sockets of the layout take it.
std::vector<int> places_for(const ship_layout& layout) {
    std::vector<int> places(layout.item_ids.size(), 0);
    for (const auto& bay : layout.bays)
        for (const auto& socket : bay.sockets)
            for (const int item : socket.takes)
                ++places[static_cast<std::size_t>(item)];
    return places;
}

} // namespace

void stock_for_practice(declared_ship& ship, const std::vector<int>& craft) {
    if (!ship.layout || !ship.layout->practice)
        return;
    const auto& stock = *ship.layout->practice;
    const auto at_least = [&](int item, int count) {
        if (item >= 0 && static_cast<std::size_t>(item) < ship.spares.size())
            ship.spares[static_cast<std::size_t>(item)] =
                std::max(ship.spares[static_cast<std::size_t>(item)], count);
    };
    const auto places = places_for(*ship.layout);
    for (std::size_t item = 0; item < places.size() && item < ship.spares.size(); ++item)
        if (std::ranges::find(stock.without, static_cast<int>(item)) == stock.without.end())
            ship.spares[item] = std::min(ship.spares[item] + places[item], ship_shape::most_count);
    for (const int item : craft)
        at_least(item, stock.craft);
    for (const auto& [item, count] : stock.stores)
        at_least(item, count);
}

void leave_spare_parts_behind(declared_ship& ship) {
    lend_spare_parts(ship, {});
}

std::vector<int> spare_parts_of(const declared_ship& ship) {
    std::vector<int> parts(ship.spares.size(), 0);
    if (!ship.layout)
        return parts;
    const auto places = places_for(*ship.layout);
    for (std::size_t item = 0; item < places.size() && item < ship.spares.size(); ++item)
        if (places[item] > 0)
            parts[item] = ship.spares[item];
    return parts;
}

void lend_spare_parts(declared_ship& ship, const std::vector<int>& parts) {
    if (!ship.layout)
        return;
    const auto places = places_for(*ship.layout);
    for (std::size_t item = 0; item < places.size() && item < ship.spares.size(); ++item)
        if (places[item] > 0)
            ship.spares[item] = item < parts.size() ? parts[item] : 0;
}

void refit_as_new(declared_ship& ship) {
    if (!ship.layout)
        return;
    const auto fresh = declared_ship::fresh(ship.layout);
    if (fresh.bays.size() != ship.bays.size())
        return;
    const auto held = [&ship](int part) {
        return part >= 0 && static_cast<std::size_t>(part) < ship.spares.size();
    };
    for (auto& bay : ship.bays)
        for (auto& socket : bay) {
            if (held(socket.part)) {
                auto& count = ship.spares[static_cast<std::size_t>(socket.part)];
                count = std::min(count + 1, ship_shape::most_count);
            }
            socket.part = -1;
        }
    for (std::size_t b = 0; b < ship.bays.size(); ++b)
        for (std::size_t s = 0; s < ship.bays[b].size() && s < fresh.bays[b].size(); ++s) {
            auto& socket = ship.bays[b][s];
            const int wanted = fresh.bays[b][s].part;
            if (held(wanted) && ship.spares[static_cast<std::size_t>(wanted)] > 0) {
                --ship.spares[static_cast<std::size_t>(wanted)];
                socket.part = wanted;
                socket.hit = false;
            } else if (wanted < 0) {
                socket.hit = false;
            }
        }
    ship.refresh();
}

void keep_refit(declared_ship& kept, const declared_ship& before, const declared_ship& after) {
    if (!kept.layout || before.bays.size() != kept.bays.size() ||
        after.bays.size() != kept.bays.size())
        return;
    const auto fitted = [&kept] {
        std::vector<int> count(kept.spares.size(), 0);
        for (const auto& bay : kept.bays)
            for (const auto& socket : bay)
                if (socket.part >= 0 && static_cast<std::size_t>(socket.part) < count.size())
                    ++count[static_cast<std::size_t>(socket.part)];
        return count;
    };
    // What is owned of each item: what is fitted and what is spare.
    auto owned = fitted();
    for (std::size_t item = 0; item < owned.size(); ++item)
        owned[item] += kept.spares[item];
    for (std::size_t b = 0; b < kept.bays.size(); ++b)
        for (std::size_t s = 0; s < kept.bays[b].size(); ++s) {
            const auto& was = before.bays[b].at(s);
            const auto& is = after.bays[b].at(s);
            if (was.part != is.part) {
                kept.bays[b][s] = is;
                kept.bays[b][s].hit = false;
            }
        }
    const auto now = fitted();
    const auto places = places_for(*kept.layout);
    for (std::size_t item = 0; item < places.size() && item < kept.spares.size(); ++item)
        if (places[item] > 0)
            kept.spares[item] = std::max(0, owned[item] - now[item]);
    kept.refresh();
}

namespace standard_ship {

namespace {

/// Takes the part out of a socket; `marked` says whether it counts as hit.
void knock_out(declared_ship::socket_state& socket, bool marked) {
    socket.lost = marked ? socket.part : -1;
    socket.part = -1;
    socket.working = false;
    socket.hit = marked;
}

/// Spends up to `budget` of the plating, then the spares, one point each, the spare picked at
/// random among the kinds there are. Returns what is left of the budget.
int spend_reserves(declared_ship& ship, int budget, core::rng& rng) {
    while (budget > 0 && ship.plating > 0) {
        --ship.plating;
        --budget;
    }
    while (budget > 0) {
        std::vector<std::size_t> kinds;
        for (std::size_t i = 0; i < ship.spares.size(); ++i)
            if (ship.spares[i] > 0)
                kinds.push_back(i);
        if (kinds.empty())
            break;
        --ship.spares[kinds[rng.below(static_cast<std::int16_t>(kinds.size()))]];
        --budget;
    }
    return budget;
}

/// Knocks out up to `budget` working parts of a bay, in the order of its sockets.
void break_parts(declared_ship& ship, int bay, int& budget, bool marked) {
    for (auto& socket : ship.bays[static_cast<std::size_t>(bay)]) {
        if (budget <= 0)
            return;
        if (socket.working) {
            knock_out(socket, marked);
            --budget;
        }
    }
}

/// The bay whose parts the drive, the gun and the shields are read from: the fourth, or the last
/// one if the ship has fewer.
int fourth_bay(const declared_ship& ship) {
    return std::min(3, ship.bay_count() - 1);
}

} // namespace

int pick_bay(const declared_ship& ship, core::rng& rng) {
    const auto& table = ship.layout->hit_table;
    if (table.empty())
        return rng.below(static_cast<std::int16_t>(ship.bay_count()));
    return table[rng.next15() % table.size()];
}

namespace {

/// Turns a socket over, as an `upsets` hit does: a part there is knocked out and marked, and a
/// socket marked as hit is given back the first part it takes.
void turn_over(declared_ship& ship, int bay, std::size_t at) {
    auto& socket = ship.bays[static_cast<std::size_t>(bay)][at];
    if (!socket.hit) {
        if (socket.part >= 0) {
            socket.lost = socket.part;
            socket.part = -1;
            socket.hit = true;
        }
    } else {
        // (A part marked hit is put back: the first one the socket takes.)
        const auto& takes = ship.layout->bays[static_cast<std::size_t>(bay)].sockets[at].takes;
        if (!takes.empty())
            socket.part = takes.front();
        socket.hit = false;
    }
}

} // namespace

int hit_with_hull(declared_ship& ship, hit_effect effect, int points, int points_per_part,
                  core::rng& rng) {
    if (!ship.layout || !ship.layout->hull || points <= 0 || points_per_part <= 0)
        return points;
    const int per_percent = ship.layout->hull->points_per_percent;
    const auto wear_of = [per_percent](int left) {
        return static_cast<int>((static_cast<std::int64_t>(left) + per_percent / 2) / per_percent);
    };
    const int parts = points / points_per_part;
    if (parts <= 0 && wear_of(points) <= 0)
        return points;
    // (A hit short of a whole part can break none, wherever it lands: it is the hull's.)
    const int bay = parts > 0 ? pick_bay(ship, rng) : ship_shape::bare_hull;
    int found = 0;
    if (bay >= 0) {
        auto& list = ship.bays[static_cast<std::size_t>(bay)];
        std::vector<std::size_t> open;
        for (std::size_t s = 0; s < list.size(); ++s)
            if (list[s].working ||
                (effect == hit_effect::upsets && list[s].hit && list[s].part < 0))
                open.push_back(s);
        for (; found < parts && !open.empty(); ++found) {
            const auto at = rng.below(static_cast<std::int16_t>(open.size()));
            if (effect == hit_effect::upsets)
                turn_over(ship, bay, open[at]);
            else
                knock_out(list[open[at]], true);
            open.erase(open.begin() + at);
        }
        ship.refresh();
    }
    // (A hit that found no part in its bay is the hull's, and is told as one.)
    ship.last_hit = found > 0 ? bay : ship.bay_count();
    const int left = points - found * points_per_part;
    ship.hull = std::max(0, ship.hull - wear_of(left));
    return effect == hit_effect::upsets ? points : left;
}

bool can_mend_hull(const declared_ship& ship) {
    if (!ship.layout || !ship.layout->hull)
        return false;
    const auto item = static_cast<std::size_t>(ship.layout->hull->plating);
    return ship.hull > 0 && ship.hull < ship_shape::full_hull && item < ship.spares.size() &&
           ship.spares[item] > 0;
}

bool mend_hull(declared_ship& ship) {
    if (!can_mend_hull(ship))
        return false;
    --ship.spares[static_cast<std::size_t>(ship.layout->hull->plating)];
    ship.hull = std::min(ship_shape::full_hull, ship.hull + ship.layout->hull->plating_percent);
    return true;
}

int hit(declared_ship& ship, hit_effect effect, int amount, core::rng& rng) {
    if (ship.layout->hull)
        return hit_with_hull(ship, effect, amount, 1, rng);
    const int bay = pick_bay(ship, rng);
    ship.last_hit = bay;
    auto& list = ship.bays[static_cast<std::size_t>(bay)];
    if (effect == hit_effect::upsets) {
        // (Parts are turned over one by one: the sockets are drawn without repeating one.)
        std::vector<std::size_t> open(list.size());
        std::iota(open.begin(), open.end(), std::size_t{0});
        for (int i = 0; i < amount && !open.empty(); ++i) {
            const auto at = rng.below(static_cast<std::int16_t>(open.size()));
            turn_over(ship, bay, open[at]);
            open.erase(open.begin() + at);
        }
        ship.refresh();
        return amount;
    }
    int left = amount;
    break_parts(ship, bay, left, true);
    ship.refresh();
    if (left > 0) {
        const int before = left;
        left = spend_reserves(ship, left, rng);
        if (left != before)
            ship.last_hit = ship.bay_count();
    }
    return left;
}

int demand(declared_ship& ship, int count, core::rng& rng) {
    int left = spend_reserves(ship, count, rng);
    if (left > 0) {
        const int bay = rng.below(static_cast<std::int16_t>(ship.bay_count()));
        break_parts(ship, bay, left, false);
        ship.refresh();
    }
    return left;
}

void strip(declared_ship& ship, core::rng& rng) {
    spend_reserves(ship, 200, rng);
    int left = 200;
    for (int round = 0; round < 4; ++round)
        for (int bay = 0; bay < ship.bay_count(); ++bay)
            break_parts(ship, bay, left, false);
    ship.refresh();
}

void surrender(declared_ship& ship) {
    const int bay = std::min(2, ship.bay_count() - 1);
    int left = 4;
    break_parts(ship, bay, left, true);
    ship.refresh();
}

void restore(declared_ship& ship, int bay) {
    if (bay < 0 || bay >= ship.bay_count())
        return;
    auto& list = ship.bays[static_cast<std::size_t>(bay)];
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& takes = ship.layout->bays[static_cast<std::size_t>(bay)].sockets[i].takes;
        list[i].part = takes.empty() ? -1 : takes.front();
        list[i].hit = false;
    }
    ship.refresh();
}

int gun_delay(const declared_ship& ship) {
    return 780 - 120 * std::min(5, ship.working_in(ship.bay_count() - 1));
}

int gun_damage(const declared_ship& ship) {
    return 150 + 50 * ship.working_in(fourth_bay(ship));
}

int power(const declared_ship& ship) {
    int total = 0;
    for (int bay = 0; bay < ship.bay_count(); ++bay)
        total += 5 * ship.working_in(bay);
    return total;
}

int shield_front(const declared_ship& ship) {
    if (ship.bay_count() < 2)
        return 0;
    int n = 0;
    const auto& list = ship.bays[1];
    for (std::size_t i = 0; i < list.size(); i += 2)
        n += list[i].working ? 1 : 0;
    return std::min(n, 8);
}

int shield_back(const declared_ship& ship) {
    if (ship.bay_count() < 2)
        return 0;
    int n = 0;
    const auto& list = ship.bays[1];
    for (std::size_t i = 1; i < list.size(); i += 2)
        n += list[i].working ? 1 : 0;
    return std::min(n, 8);
}

int drive_working(const declared_ship& ship) {
    return std::min(8, ship.working_in(fourth_bay(ship)));
}

} // namespace standard_ship

std::string write_ship(const declared_ship& ship) {
    json out;
    json fitted = json::array(), hit = json::array(), lost = json::array();
    bool any_lost = false; // (whether a hit took a part that is not the first its socket takes)
    for (std::size_t b = 0; b < ship.bays.size(); ++b) {
        json ids = json::array(), marks = json::array(), gone = json::array();
        for (std::size_t s = 0; s < ship.bays[b].size(); ++s) {
            const auto& socket = ship.bays[b][s];
            ids.push_back(socket.part >= 0
                              ? json(ship.layout->item_ids[static_cast<std::size_t>(socket.part)])
                              : json(nullptr));
            marks.push_back(socket.hit ? 1 : 0);
            const auto& takes = ship.layout->bays[b].sockets[s].takes;
            const bool known = socket.hit && socket.part < 0 &&
                               std::find(takes.begin(), takes.end(), socket.lost) != takes.end();
            gone.push_back(known
                               ? json(ship.layout->item_ids[static_cast<std::size_t>(socket.lost)])
                               : json(nullptr));
            any_lost = any_lost || (known && socket.lost != takes.front());
        }
        fitted.push_back(std::move(ids));
        hit.push_back(std::move(marks));
        lost.push_back(std::move(gone));
    }
    out["fitted"] = std::move(fitted);
    out["hit"] = std::move(hit);
    if (any_lost)
        out["lost"] = std::move(lost);
    json spares = json::object();
    for (std::size_t i = 0; i < ship.spares.size(); ++i)
        if (std::clamp(ship.spares[i], 0, ship_shape::most_count) != 0)
            spares[ship.layout->item_ids[i]] =
                std::clamp(ship.spares[i], 0, ship_shape::most_count);
    out["spares"] = std::move(spares);
    out["plating"] = std::clamp(ship.plating, 0, ship_shape::most_count);
    out["last_hit"] = ship.last_hit;
    if (ship.layout->hull && ship.hull < ship_shape::full_hull)
        out["hull"] = std::max(ship.hull, 0);
    return out.dump();
}

core::result<declared_ship> read_ship(std::shared_ptr<const ship_layout> layout,
                                      std::string_view text, std::vector<int>* loose) {
    const auto bad = [](const std::string& why) {
        return core::fail(core::errc::invalid, core::tr("ship_shape.saved_ship", {why}));
    };
    try {
        const auto in = json::parse(text);
        if (!in.is_object() || !in.contains("fitted") || !in.contains("hit") ||
            !in.contains("spares") || !in.contains("plating") || !in.contains("last_hit") ||
            in.size() != 5u + (in.contains("lost") ? 1u : 0u) +
                             (layout->hull && in.contains("hull") ? 1u : 0u))
            return bad(layout->hull ? core::tr("ship_shape.must_hold_fitted_hit_spares")
                                    : core::tr("ship_shape.must_hold_fitted_hit_spares_plating"));
        declared_ship ship = declared_ship::fresh(layout);
        const auto& fitted = in.at("fitted");
        const auto& hit = in.at("hit");
        const auto lost = in.find("lost");
        if (!fitted.is_array() || fitted.size() != layout->bays.size() || !hit.is_array() ||
            hit.size() != layout->bays.size() ||
            (lost != in.end() && (!lost->is_array() || lost->size() != layout->bays.size())))
            return bad(core::tr("ship_shape.does_not_have_ships_bays"));
        // (What is held by a socket that does not take it: the bay and the part.)
        std::vector<std::pair<std::size_t, int>> displaced;
        for (std::size_t b = 0; b < layout->bays.size(); ++b) {
            const auto& ids = fitted[b];
            const auto& marks = hit[b];
            if (!ids.is_array() || ids.size() != layout->bays[b].sockets.size() ||
                !marks.is_array() || marks.size() != ids.size())
                return bad(core::tr("ship_shape.bay_does_not_have_ships", {layout->bays[b].name}));
            for (std::size_t s = 0; s < ids.size(); ++s) {
                auto& socket = ship.bays[b][s];
                socket.part = -1;
                if (!ids[s].is_null()) {
                    if (!ids[s].is_string())
                        return bad(core::tr("ship_shape.socket_holds_something_not_id"));
                    const auto found = std::find(layout->item_ids.begin(), layout->item_ids.end(),
                                                 ids[s].get<std::string>());
                    const int number = static_cast<int>(found - layout->item_ids.begin());
                    const auto& takes = layout->bays[b].sockets[s].takes;
                    const bool taken = found != layout->item_ids.end() &&
                                       std::ranges::find(takes, number) != takes.end();
                    if (!taken &&
                        !(layout->refit_saved &&
                          std::ranges::find(layout->parts, number) != layout->parts.end()))
                        return bad(core::tr("ship_shape.socket_bay_holds_part_does",
                                            {layout->bays[b].name}));
                    if (taken)
                        socket.part = number;
                    else
                        displaced.emplace_back(b, number);
                }
                if (!marks[s].is_number_integer() || marks[s].get<long long>() < 0 ||
                    marks[s].get<long long>() > 1)
                    return bad(core::tr("ship_shape.mark_hit_not_0_1"));
                socket.hit = marks[s].get<long long>() == 1;
                if (socket.hit && !ids[s].is_null())
                    return bad(core::tr("ship_shape.socket_bay_holds_part_marked",
                                        {layout->bays[b].name}));
                socket.lost = -1;
                if (lost == in.end())
                    continue;
                const auto& gone = (*lost)[b];
                if (!gone.is_array() || gone.size() != ids.size())
                    return bad(
                        core::tr("ship_shape.bay_does_not_have_ships", {layout->bays[b].name}));
                if (gone[s].is_null())
                    continue;
                const auto& takes = layout->bays[b].sockets[s].takes;
                const auto found = gone[s].is_string()
                                       ? std::find(layout->item_ids.begin(), layout->item_ids.end(),
                                                   gone[s].get<std::string>())
                                       : layout->item_ids.end();
                const int number = static_cast<int>(found - layout->item_ids.begin());
                const bool taken = found != layout->item_ids.end() &&
                                   std::ranges::find(takes, number) != takes.end();
                if (!socket.hit || found == layout->item_ids.end() ||
                    (!taken && !layout->refit_saved))
                    return bad(
                        core::tr("ship_shape.socket_bay_lost_part_does", {layout->bays[b].name}));
                if (taken)
                    socket.lost = number;
                else
                    socket.hit = false; // (another socket's part: the mark has nothing to say)
            }
        }
        std::fill(ship.spares.begin(), ship.spares.end(), 0);
        if (!in.at("spares").is_object())
            return bad(core::tr("ship_shape.spares_must_object"));
        for (const auto& [id, count] : in.at("spares").items()) {
            const auto found = std::find(layout->item_ids.begin(), layout->item_ids.end(), id);
            const int number = static_cast<int>(found - layout->item_ids.begin());
            if (found == layout->item_ids.end() ||
                std::find(layout->parts.begin(), layout->parts.end(), number) ==
                    layout->parts.end() ||
                !count.is_number_integer() || count.get<long long>() < 0 ||
                count.get<long long>() > ship_shape::most_count)
                return bad(core::tr("ship_shape.spares_not_count_item", {id}));
            ship.spares[static_cast<std::size_t>(number)] = count.get<int>();
        }
        for (const auto& [b, part] : displaced) {
            const auto& sockets = layout->bays[b].sockets;
            std::size_t to = sockets.size();
            for (const bool hit_too : {false, true})
                for (std::size_t s = 0; s < sockets.size() && to == sockets.size(); ++s)
                    if (ship.bays[b][s].part < 0 && ship.bays[b][s].hit == hit_too &&
                        std::ranges::find(sockets[s].takes, part) != sockets[s].takes.end())
                        to = s;
            if (to < sockets.size()) {
                ship.bays[b][to] = {};
                ship.bays[b][to].part = part;
                continue;
            }
            auto& count = ship.spares[static_cast<std::size_t>(part)];
            count = std::min(count + 1, ship_shape::most_count);
            if (loose)
                loose->push_back(part);
        }
        const auto& plating = in.at("plating");
        if (!plating.is_number_integer() || plating.get<long long>() < 0 ||
            plating.get<long long>() > ship_shape::most_count)
            return bad(core::tr("ship_shape.plating_not_count"));
        ship.plating = plating.get<int>();
        const auto& last = in.at("last_hit");
        if (!last.is_number_integer() || last.get<long long>() < 0 ||
            last.get<long long>() > static_cast<long long>(layout->bays.size()))
            return bad(core::tr("ship_shape.last_hit_not_bay"));
        ship.last_hit = last.get<int>();
        if (const auto hull = in.find("hull"); hull != in.end()) {
            // (A destroyed ship is never saved, so none is read.)
            if (!hull->is_number_integer() || hull->get<long long>() < 1 ||
                hull->get<long long>() > ship_shape::full_hull)
                return bad(core::tr("ship_shape.hull_not_percent_from_1"));
            ship.hull = hull->get<int>();
        }
        ship.refresh();
        return ship;
    } catch (const std::exception& e) {
        return bad(e.what());
    }
}

} // namespace starspeed::games::combat
