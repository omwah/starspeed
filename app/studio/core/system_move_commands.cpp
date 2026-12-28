// The studio's commands that move star systems, and that tell how far apart they are: see
// commands.h.

#include "games/common/campaign/travel.h"
#include "studio/core/system_file.h"
#include "studio/core/system_journeys.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

constexpr int farthest = 32767; ///< the largest number of a position

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string place_words(const std::array<int, 3>& at) {
    return "[" + std::to_string(at[0]) + ", " + std::to_string(at[1]) + ", " +
           std::to_string(at[2]) + "]";
}

core::result<void> put_at(data_edit& edit, const system_place& place, const held_game& game,
                          const std::array<int, 3>& to) {
    const auto was = position_of(place.in(game));
    // (Only the numbers that change are written.)
    for (std::size_t k = 0; k < 3; ++k)
        if (to[k] != was[k])
            if (auto ok =
                    edit.set(place.file, place.at() + "/position/" + std::to_string(k), to[k]);
                !ok)
                return ok;
    return {};
}

/// What a move says besides the values: the journeys, and two systems at one place.
void tell_moves(data_edit& to, const held_game& before, const held_game& after,
                const std::vector<system_place>& moved) {
    for (const auto& line : journeys_changed(before, after))
        to.say(line);
    for (const auto& line : costs_changed(before, after))
        to.say(line);
    for (const auto& one : moved)
        for (const auto& other : systems_of(after))
            if (other.cluster == one.cluster && other.index != one.index &&
                !other.in(after).retired &&
                position_of(other.in(after)) == position_of(one.in(after)))
                to.say(one.in(after).name + " and " + other.in(after).name +
                       " are at the same place now, so one hides the other on the map.");
}

result move(studio_session& on, const std::string& command, const json& args) {
    const std::string example = "for example system.move systems='[\"Harbour\", \"Margin\"]' "
                                "by='[10, 0, -5]'";
    const auto& by = args["by"];
    if (by.size() != 3 || !std::ranges::all_of(by, [](const json& v) {
            return whole_from(v, -2 * farthest, 2 * farthest);
        }))
        return refuse("'by' must be three whole numbers, how far to move across, down and up on "
                      "the chart, " +
                      example + ".");
    if (args["systems"].empty() ||
        !std::ranges::all_of(args["systems"], [](const json& v) { return v.is_string(); }))
        return refuse("'systems' must be a list of the systems' names, " + example + ".");
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto cluster =
        args.contains("cluster") ? std::optional(args["cluster"].get<long long>()) : std::nullopt;
    data_edit edit(on);
    std::vector<system_place> moved;
    for (const auto& name : args["systems"]) {
        const auto place = system_called(*game, name.get<std::string>(), cluster);
        if (!place)
            return std::unexpected(place.error());
        if (std::ranges::any_of(moved, [&](const system_place& one) {
                return one.file == place->file && one.index == place->index;
            }))
            continue; // (named twice: moved once)
        const auto was = position_of(place->in(*game));
        std::array<int, 3> to{};
        for (std::size_t k = 0; k < 3; ++k) {
            to[k] = was[k] + by[k].get<int>();
            if (to[k] < -farthest - 1 || to[k] > farthest)
                return refuse("The move would put " + place->in(*game).name + " at " +
                              std::to_string(to[k]) +
                              ", and a system's three numbers go from -32768 to 32767. Give a "
                              "smaller move. Nothing was written.");
        }
        if (auto ok = put_at(edit, *place, *game, to); !ok)
            return std::unexpected(ok.error());
        moved.push_back(*place);
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        tell_moves(to, *game, after, moved);
    });
}

json told(const journey_cost& cost) {
    return {{"distance", cost.distance},
            {"legs", cost.legs},
            {"fuel", cost.fuel},
            {"days", cost.days ? json(*cost.days) : json(nullptr)}};
}

result distances(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    std::optional<system_place> only;
    if (args.contains("system")) {
        const auto place = system_asked(*game, args);
        if (!place)
            return std::unexpected(place.error());
        only = *place;
    }
    const journey_sums sums(*game);
    json out{{"journeys", json::array()}};
    const auto places = systems_of(*game);
    for (std::size_t i = 0; i < places.size(); ++i)
        for (std::size_t j = i + 1; j < places.size(); ++j) {
            const auto *a = &places[i], *b = &places[j];
            if (a->cluster != b->cluster || a->in(*game).retired || b->in(*game).retired ||
                (args.contains("cluster") && a->cluster != args["cluster"].get<long long>()))
                continue;
            const auto is_only = [&](const system_place& one) {
                return only && one.cluster == only->cluster && one.index == only->index;
            };
            if (only && !is_only(*a) && !is_only(*b))
                continue;
            if (is_only(*b))
                std::swap(a, b);
            json one{{"from", a->in(*game).name}, {"to", b->in(*game).name}};
            one.update(told(
                sums.between(a->cluster, position_of(a->in(*game)), position_of(b->in(*game)))));
            out["journeys"].push_back(std::move(one));
        }
    json says = json::array();
    says.push_back("The distance is in units of the chart. The fuel is what the ship of a new "
                   "game burns.");
    if (const auto tank = sums.tank()) {
        out["tank"] = *tank;
        says.push_back("A full tank holds " + std::to_string(*tank) +
                       ". The game refuses a journey that takes more.");
    }
    if (const auto days = sums.days_a_leg())
        says.push_back("A leg takes " + std::to_string(*days) + (*days == 1 ? " day" : " days") +
                       ", as days_a_leg in the pack's numbers.lua says.");
    else
        says.push_back("The days are not known, because the pack has no numbers.lua with a line "
                       "such as days_a_leg = 2.");
    out["says"] = std::move(says);
    return out;
}

result set_distance(studio_session& on, const std::string& command, const json& args) {
    const std::string example =
        "for example system.set_distance system=Margin from=Harbour distance=75";
    const bool by_legs = args.contains("legs");
    if (by_legs == args.contains("distance"))
        return refuse("Give either distance or legs, " + example +
                      ", or legs=2 in place of the distance.");
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto place = system_asked(*game, args);
    if (!place)
        return std::unexpected(place.error());
    json asked{{"system", args["from"]}, {"cluster", place->cluster}};
    const auto other = system_asked(*game, asked);
    if (!other)
        return std::unexpected(other.error());
    const auto& name = place->in(*game).name;
    const auto& from = other->in(*game).name;
    if (other->index == place->index)
        return refuse("'system' and 'from' are both " + name + ". Give two systems, " + example +
                      ".");
    const auto a = position_of(place->in(*game)), b = position_of(other->in(*game));
    if (a == b)
        return refuse(name + " and " + from +
                      " are at the same place, so there is no line between them to move along. "
                      "Move " +
                      name + " a little first, for example system.move systems='[\"" + name +
                      "\"]' by='[10, 0, 0]'. Nothing was written.");
    const journey_sums sums(*game);
    const auto now = sums.between(place->cluster, a, b);
    int wanted = 0;
    if (by_legs) {
        if (!whole_from(args["legs"], 1, 1000))
            return refuse("'legs' must be a whole number from 1 to 1000, for example legs=2.");
        const auto legs = args["legs"].get<int>();
        // (The nearest distance to the present one that has so many.)
        for (int step = 0; step <= 2 * farthest && wanted == 0; ++step)
            for (const int distance : {now.distance - step, now.distance + step})
                if (wanted == 0 && distance > 0 && sums.of(place->cluster, distance).legs == legs)
                    wanted = distance;
        if (wanted == 0)
            return refuse("No journey in this game has " + std::to_string(legs) +
                          (legs == 1 ? " leg" : " legs") + ". " + name + " is " +
                          std::to_string(now.legs) + (now.legs == 1 ? " leg" : " legs") + " from " +
                          from + " now. Give another number, for example legs=2.");
    } else {
        if (!whole_from(args["distance"], 1, farthest))
            return refuse("'distance' must be a whole number from 1 to 32767, in units of the "
                          "chart, for example distance=75.");
        wanted = args["distance"].get<int>();
    }
    const auto to = moved_to_distance(a, b, wanted, [&](int distance) {
        return !by_legs || sums.of(place->cluster, distance).legs == args["legs"].get<int>();
    });
    if (!to)
        return refuse("The move would put " + name +
                      " outside the chart, where the numbers go from -32768 to 32767. Give a "
                      "smaller distance. Nothing was written.");
    data_edit edit(on);
    if (auto ok = put_at(edit, *place, *game, *to); !ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, *game, [&](data_edit& say, const held_game& after) {
        const auto is = sums.between(place->cluster, *to, b);
        say.say(name + " is at " + place_words(*to) + " now, " + std::to_string(is.distance) +
                " units and " + std::to_string(is.legs) + (is.legs == 1 ? " leg" : " legs") +
                " from " + from + ".");
        if (!by_legs && is.distance != wanted)
            say.say("The places of the chart are whole numbers, and none on the line is exactly " +
                    std::to_string(wanted) + " units away, so the nearest was taken.");
        tell_moves(say, *game, after, {*place});
    });
}

} // namespace

std::optional<std::array<int, 3>> moved_to_distance(const std::array<int, 3>& at,
                                                    const std::array<int, 3>& from, int distance,
                                                    const std::function<bool(int)>& also) {
    if (games::common::system_distance(at[0] - from[0], at[1] - from[1], at[2] - from[2]) ==
        distance)
        return at;
    std::array<double, 3> way{};
    double length = 0;
    for (std::size_t k = 0; k < 3; ++k) {
        way[k] = at[k] - from[k];
        length += way[k] * way[k];
    }
    length = std::sqrt(length);
    if (length == 0)
        return std::nullopt;
    // (The distances of the game are rounded down: half a unit more is in the middle of those that
    // come to `distance`.)
    std::array<double, 3> ideal{};
    std::array<int, 3> middle{};
    for (std::size_t k = 0; k < 3; ++k) {
        ideal[k] = from[k] + way[k] / length * (distance + .5);
        if (std::abs(ideal[k]) > farthest)
            return std::nullopt;
        middle[k] = static_cast<int>(std::lround(ideal[k]));
    }
    std::optional<std::array<int, 3>> best;
    std::pair<int, double> best_is{};
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            for (int z = -1; z <= 1; ++z) {
                const std::array<int, 3> one{middle[0] + x, middle[1] + y, middle[2] + z};
                if (std::ranges::any_of(one, [](int k) { return std::abs(k) > farthest; }))
                    continue;
                const int far = games::common::system_distance(one[0] - from[0], one[1] - from[1],
                                                               one[2] - from[2]);
                double off = 0;
                for (std::size_t k = 0; k < 3; ++k)
                    off += (one[k] - ideal[k]) * (one[k] - ideal[k]);
                const std::pair<int, double> is{std::abs(far - distance) + (also(far) ? 0 : 1000),
                                                off};
                if (!best || is < best_is)
                    best = one, best_is = is;
            }
    return best;
}

void add_system_move_commands(std::vector<command>& all) {
    static const argument cluster{"cluster", type::whole, false,
                                  "the cluster the systems are in, needed only where two clusters "
                                  "have a system of that name"};
    all.push_back(
        {"system.move", true,
         "moves one star system or several together, and says how the legs, the fuel and the days "
         "of the journeys change. It reaches new games only",
         with_data_arguments(
             {{"systems", type::list, true,
               "the names of the systems to move, as [\"Harbour\", \"Margin\"]"},
              {"by", type::list, true, "how far: across, down and up on the chart, as [10, 0, -5]"},
              cluster}),
         move});
    all.push_back({"system.distances",
                   false,
                   "every two star systems with their distance and the legs, the fuel and the days "
                   "of the journey between them",
                   {{"system", type::text, false, "only the journeys of this system"}, cluster},
                   distances});
    all.push_back(
        {"system.set_distance", true,
         "moves a star system along the line from another, until it is as far from it as asked. It "
         "reaches new games only",
         with_data_arguments(
             {{"system", type::text, true, "the system that moves"},
              {"from", type::text, true, "the system it is measured from, which stays"},
              {"distance", type::whole, false, "how far, in units of the chart, as 75"},
              {"legs", type::whole, false,
               "in place of the distance: how many legs the journey is to have, as 2"},
              cluster}),
         set_distance});
}

} // namespace starspeed::studio
