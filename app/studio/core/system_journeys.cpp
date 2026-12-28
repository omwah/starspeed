#include "studio/core/system_journeys.h"

#include "ext/registry.h"
#include "games/common/campaign/travel.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/hooks/travel_rules.h"
#include "studio/core/ship_facts.h"
#include "studio/core/system_file.h"

#include <algorithm>
#include <charconv>
#include <map>
#include <string_view>
#include <utility>

namespace starspeed::studio {

namespace {

/// The whole number the pack's script of numbers gives `name`, on a line `name = 2` of its own.
std::optional<int> number_in_script(const held_game& game, std::string_view name) {
    const auto bytes = game.files->read("numbers.lua");
    if (!bytes)
        return std::nullopt;
    const std::string text(bytes->begin(), bytes->end());
    for (std::size_t at = 0; at < text.size();) {
        const auto end = std::min(text.find('\n', at), text.size());
        std::string_view line(text.data() + at, end - at);
        at = end + 1;
        const auto skip = [&] {
            line.remove_prefix(std::min(line.find_first_not_of(" \t"), line.size()));
        };
        skip();
        if (!line.starts_with(name))
            continue;
        line.remove_prefix(name.size());
        skip();
        if (!line.starts_with('='))
            continue;
        line.remove_prefix(1);
        skip();
        int number = 0;
        const auto read = std::from_chars(line.data(), line.data() + line.size(), number);
        if (read.ec == std::errc() && number >= 0 && number <= 10000)
            return number;
    }
    return std::nullopt;
}

} // namespace

struct journey_sums::state {
    const held_game& game;
    std::optional<games::combat::declared_ship_model> ship;
    std::optional<int> days;
    int working = 0;
    /// What was worked out already: many journeys are as long as another.
    mutable std::map<int, int> fuel_of;
    mutable std::map<std::pair<int, int>, journey_cost> cost_of;

    int fuel(int length) const {
        const auto [found, fresh] = fuel_of.try_emplace(length, 0);
        if (fresh)
            found->second = burnt(length);
        return found->second;
    }
    int burnt(int length) const {
        if (ship)
            if (const auto own = ship->fuel_for(length))
                return *own;
        auto& services = game.host->services();
        return services.has<games::hooks::travel_rules>()
                   ? ext::service_ref<games::hooks::travel_rules>(services)->fuel_for(length,
                                                                                      working)
                   : games::common::spindrive_fuel(length, working);
    }
};

journey_sums::journey_sums(const held_game& game)
    : state_(std::make_unique<state>(
          state{game, new_ship(game), number_in_script(game, "days_a_leg"), 0, {}, {}})) {
    state_->working = state_->ship ? state_->ship->drive_working()
                                   : game.content->ships()
                                         .new_ship.value_or(games::combat::ship_systems{})
                                         .working_in_fourth_group();
}
journey_sums::~journey_sums() = default;
journey_sums::journey_sums(journey_sums&&) noexcept = default;
journey_sums& journey_sums::operator=(journey_sums&&) noexcept = default;

journey_cost journey_sums::of(int number, int distance) const {
    const auto [found, fresh] = state_->cost_of.try_emplace(std::pair{number, distance});
    auto& out = found->second;
    if (!fresh)
        return out;
    const auto lengths = state_->game.leg_lengths(number, distance);
    out.distance = distance;
    out.legs = 0;
    for (const auto& [length, count] : lengths)
        out.legs += count;
    if (state_->game.data().rules.journeys_must_be_paid)
        for (const auto& [length, count] : lengths)
            out.fuel += count * state_->fuel(length);
    else
        out.fuel = state_->fuel(distance);
    if (state_->days)
        out.days = out.legs * *state_->days;
    return out;
}

journey_cost journey_sums::between(int number, const std::array<int, 3>& a,
                                   const std::array<int, 3>& b) const {
    return of(number, games::common::system_distance(a[0] - b[0], a[1] - b[1], a[2] - b[2]));
}

std::optional<int> journey_sums::days_a_leg() const {
    return state_->days;
}

std::optional<int> journey_sums::tank() const {
    const auto& data = state_->game.data();
    return data.rules.journeys_must_be_paid ? std::optional<int>(data.numbers.tank) : std::nullopt;
}

std::array<int, 3> position_of(const content::star_system& system) {
    return {system.x, system.y, system.z};
}

std::vector<std::string> costs_changed(const held_game& before, const held_game& after) {
    const journey_sums old(before), now(after);
    std::string fuel, days;
    std::vector<std::string> out;
    const auto places = systems_of(after);
    for (std::size_t i = 0; i < places.size(); ++i)
        for (std::size_t j = i + 1; j < places.size(); ++j) {
            const auto &a = places[i], &b = places[j];
            const auto held = before.clusters.find(a.cluster);
            if (a.cluster != b.cluster || held == before.clusters.end() ||
                held->second.systems.size() <= b.index || a.in(before).retired ||
                b.in(before).retired || a.in(after).retired || b.in(after).retired)
                continue;
            const auto was =
                old.between(a.cluster, position_of(a.in(before)), position_of(b.in(before)));
            const auto is =
                now.between(a.cluster, position_of(a.in(after)), position_of(b.in(after)));
            const auto way = a.in(after).name + " to " + b.in(after).name;
            const auto add = [&](std::string& to, int from, int into) {
                to += (to.empty() ? "" : "; ") + way + " " + std::to_string(from) + ", now " +
                      std::to_string(into);
            };
            if (was.fuel != is.fuel)
                add(fuel, was.fuel, is.fuel);
            if (was.days && is.days && *was.days != *is.days)
                add(days, *was.days, *is.days);
            const auto tank = now.tank(), tank_was = old.tank();
            const bool could = !tank_was || was.fuel <= *tank_was, can = !tank || is.fuel <= *tank;
            if (could && !can)
                out.push_back(way + " takes more fuel than a full tank holds (" +
                              std::to_string(is.fuel) + " of " + std::to_string(*tank) +
                              "), so the game refuses that journey now.");
            else if (!could && can)
                out.push_back(way + " can be flown on a full tank now.");
        }
    if (!days.empty())
        out.insert(out.begin(), "The days of these journeys change: " + days + ".");
    if (!fuel.empty())
        out.insert(out.begin(), "The fuel of these journeys changes: " + fuel + ".");
    return out;
}

} // namespace starspeed::studio
