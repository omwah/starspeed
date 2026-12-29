#include "games/wide/supply/encounter_numbers_json.h"

#include "core/words.h"
#include "games/wide/supply/body_layout_json.h"

#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::games::supply {

namespace {

using json = nlohmann::json;
using limits = encounter_numbers;

bool percent(sequence::json_reader& in, const json& doc, const char* key, int low, int high,
             int& out, const std::string& where) {
    const auto found = doc.find(key);
    if (found == doc.end())
        return true;
    if (!sequence::whole_between(*found, low, high))
        return in.fail(where + " '" + key + "'",
                       core::tr("encounter_numbers_json.not_percent_can_used_here",
                                {std::to_string(low), std::to_string(high)}));
    out = found->get<int>();
    return true;
}

bool read_fitted(sequence::json_reader& in, const json& player, encounter_numbers& out) {
    const auto found = player.find("fitted");
    if (found == player.end())
        return true;
    const auto wrong = [&] {
        return in.fail(core::tr("encounter_numbers_json.player_fitted"),
                       core::tr("encounter_numbers_json.does_not_say_what_each"));
    };
    if (!found->is_object() || found->size() > limits::most_bays)
        return wrong();
    for (const auto& [bay, list] : found->items()) {
        if (!list.is_array() || list.size() > limits::most_sockets)
            return wrong();
        auto& ids = out.fitted[bay];
        for (const auto& id : list) {
            if (id.is_null())
                ids.emplace_back();
            else if (id.is_string() && !id.get_ref<const std::string&>().empty())
                ids.push_back(id.get<std::string>());
            else
                return wrong();
        }
    }
    return true;
}

bool read_player(sequence::json_reader& in, const json& doc, encounter_numbers& out) {
    const auto found = doc.find("player");
    if (found == doc.end())
        return true;
    if (!found->is_object())
        return in.fail("'player'", core::tr("encounter_numbers_json.must_list_what_changed_about"));
    if (!in.keys(*found,
                 {"place", "heading", "pitch", "fitted", "top_speed_percent", "thrust_percent",
                  "turning_percent", "hull", "hull_strength_percent"},
                 "'player'"))
        return false;
    int hull = 0;
    const std::string where = "'player'";
    if (!read_fitted(in, *found, out) ||
        !percent(in, *found, "top_speed_percent", limits::least_percent, limits::most_percent,
                 out.top_speed_percent, where) ||
        !percent(in, *found, "thrust_percent", limits::least_percent, limits::most_percent,
                 out.thrust_percent, where) ||
        !percent(in, *found, "turning_percent", limits::least_percent, limits::most_percent,
                 out.turning_percent, where) ||
        !percent(in, *found, "hull", 1, 100, hull, where) ||
        !percent(in, *found, "hull_strength_percent", limits::least_percent, limits::most_percent,
                 out.hull_strength_percent, where))
        return false;
    if (found->contains("hull"))
        out.hull = hull;
    return true;
}

bool read_bodies(sequence::json_reader& in, const json& doc, encounter_numbers& out) {
    const auto found = doc.find("bodies");
    if (found == doc.end())
        return true;
    const auto wrong = [&](const std::string& where) {
        return in.fail(where, core::tr("encounter_numbers_json.does_not_say_what_changed"));
    };
    if (!found->is_object())
        return wrong("'bodies'");
    for (const auto& [id, body] : found->items()) {
        const std::string where = "'bodies' '" + id + "'";
        if (!is_body_id(id) || !body.is_object() ||
            (!body.contains("mass_percent") && !body.contains("place")))
            return wrong(where);
        if (!in.keys(body, {"mass_percent", "place"}, where))
            return false;
        if (body.contains("mass_percent")) {
            int mass = 100;
            if (!percent(in, body, "mass_percent", 0, limits::most_mass_percent, mass, where))
                return false;
            out.body_mass_percent[id] = mass;
        }
        if (body.contains("place") &&
            !read_body_place(in, body.at("place"), where + " 'place'", out.body_place[id]))
            return false;
    }
    return true;
}

} // namespace

bool read_encounter_numbers(sequence::json_reader& in, const json& doc, encounter_numbers& out) {
    return read_player(in, doc, out) && read_bodies(in, doc, out);
}

} // namespace starspeed::games::supply
