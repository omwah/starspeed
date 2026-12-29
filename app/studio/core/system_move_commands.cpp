// The studio's commands that move star systems, and that tell how far apart they are: see
// commands.h.

#include "games/common/campaign/travel.h"
#include "studio/core/strings.h"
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

result move(studio_session& on, const std::string& command, const json& args) {
    const std::string example = tr("system_move.system_move_systems_harbour_margin");
    const auto& by = args["by"];
    if (by.size() != 3 || !std::ranges::all_of(by, [](const json& v) {
            return whole_from(v, -2 * farthest, 2 * farthest);
        }))
        return refuse(tr("system_move.must_three_whole_numbers_how", {example}));
    if (args["systems"].empty() ||
        !std::ranges::all_of(args["systems"], [](const json& v) { return v.is_string(); }))
        return refuse(tr("system_move.systems_must_list_systems_names", {example}));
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
                return refuse(tr("system_move.move_would_put_systems_three",
                                 {place->in(*game).name, std::to_string(to[k])}));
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
    says.push_back(tr("system_move.distance_units_chart_fuel_what"));
    if (const auto tank = sums.tank()) {
        out["tank"] = *tank;
        says.push_back(tr("system_move.full_tank_holds_game_refuses", {std::to_string(*tank)}));
    }
    if (const auto days = sums.days_a_leg())
        says.push_back(tr("system_move.leg_takes_days_leg_packs",
                          {std::to_string(*days),
                           (*days == 1 ? tr("system_move.day") : tr("system_move.days"))}));
    else
        says.push_back(tr("system_move.days_not_known_because_pack"));
    out["says"] = std::move(says);
    return out;
}

result set_distance(studio_session& on, const std::string& command, const json& args) {
    const std::string example = tr("system_move.system_set_distance_system_margin");
    const bool by_legs = args.contains("legs");
    if (by_legs == args.contains("distance"))
        return refuse(tr("system_move.give_either_distance_legs_legs", {example}));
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
        return refuse(tr("system_move.system_from_both_give_two", {name, example}));
    const auto a = position_of(place->in(*game)), b = position_of(other->in(*game));
    if (a == b)
        return refuse(tr("system_move.same_place_there_no_line", {name, from}));
    const journey_sums sums(*game);
    const auto now = sums.between(place->cluster, a, b);
    int wanted = 0;
    if (by_legs) {
        if (!whole_from(args["legs"], 1, 1000))
            return refuse(tr("system_move.legs_must_whole_number_from"));
        const auto legs = args["legs"].get<int>();
        // (The nearest distance to the present one that has so many.)
        for (int step = 0; step <= 2 * farthest && wanted == 0; ++step)
            for (const int distance : {now.distance - step, now.distance + step})
                if (wanted == 0 && distance > 0 && sums.of(place->cluster, distance).legs == legs)
                    wanted = distance;
        if (wanted == 0)
            return refuse(tr(
                "system_move.no_journey_game_has_from",
                {std::to_string(legs), (legs == 1 ? tr("system_move.leg") : tr("system_move.legs")),
                 name, std::to_string(now.legs),
                 (now.legs == 1 ? tr("system_move.leg") : tr("system_move.legs")), from}));
    } else {
        if (!whole_from(args["distance"], 1, farthest))
            return refuse(tr("system_move.distance_must_whole_number_from"));
        wanted = args["distance"].get<int>();
    }
    const auto to = moved_to_distance(a, b, wanted, [&](int distance) {
        return !by_legs || sums.of(place->cluster, distance).legs == args["legs"].get<int>();
    });
    if (!to)
        return refuse(tr("system_move.move_would_put_outside_chart", {name}));
    data_edit edit(on);
    if (auto ok = put_at(edit, *place, *game, *to); !ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, *game, [&](data_edit& say, const held_game& after) {
        const auto is = sums.between(place->cluster, *to, b);
        say.say(tr("system_move.now_from",
                   {name, place_words(*to), std::to_string(is.distance),
                    (is.distance == 1 ? tr("system_move.unit") : tr("system_move.units")),
                    std::to_string(is.legs),
                    (is.legs == 1 ? tr("system_move.leg") : tr("system_move.legs")), from}));
        if (!by_legs && is.distance != wanted)
            say.say(tr("system_move.places_chart_whole_numbers_none",
                       {std::to_string(wanted), (wanted == 1 ? tr("system_move.unit_away")
                                                             : tr("system_move.units_away"))}));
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
                                  tr("system_move.cluster_systems_needed_only_where")};
    all.push_back(
        {"system.move", true, tr("system_move.moves_one_star_system_several"),
         with_data_arguments(
             {{"systems", type::list, true, tr("system_move.names_systems_move_harbour_margin")},
              {"by", type::list, true, tr("system_move.how_far_across_down_up")},
              cluster}),
         move});
    all.push_back({"system.distances",
                   false,
                   tr("system_move.every_two_star_systems_their"),
                   {{"system", type::text, false, tr("system_move.only_journeys_system")}, cluster},
                   distances});
    all.push_back(
        {"system.set_distance", true, tr("system_move.moves_star_system_along_line"),
         with_data_arguments(
             {{"system", type::text, true, tr("system_move.system_moves")},
              {"from", type::text, true, tr("system_move.system_measured_from_which_stays")},
              {"distance", type::whole, false, tr("system_move.how_far_units_chart_75")},
              {"legs", type::whole, false, tr("system_move.place_distance_how_many_legs")},
              cluster}),
         set_distance});
}

} // namespace starspeed::studio
