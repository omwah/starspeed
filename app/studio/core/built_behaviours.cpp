#include "studio/core/built_behaviours.h"

#include "games/common/campaign/built_behaviours_json.h"
#include "studio/core/json_edit.h"
#include "studio/core/strings.h"
#include "studio/core/value_units.h"

#include <algorithm>
#include <stdexcept>
#include <utility>
#include <variant>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
namespace combat = games::combat;

namespace {

std::string plain(std::string name) {
    std::ranges::replace(name, '_', ' ');
    return name;
}

int whole(const combat::built_phase& phase, const char* name) {
    return std::get<std::int32_t>(phase.values.at(name));
}
bool flag(const combat::built_phase& phase, const char* name) {
    return std::get<bool>(phase.values.at(name));
}

std::string frames_words(int frames) {
    const auto known = in_known_units("frames", frames);
    return std::to_string(frames) + (frames == 1 ? " frame" : " frames") +
           (known ? " (" + known_words(*known) + ")" : std::string());
}

std::string does_words(const combat::built_phase& phase) {
    const auto speed = [&] {
        return tr("built_behaviours.percent_top_speed", {std::to_string(whole(phase, "speed"))});
    };
    const auto side = [&](const std::string& before) {
        const auto& which = std::get<std::string>(phase.values.at("side"));
        return which == "either" ? std::string() : before + which;
    };
    std::string out;
    if (phase.does == "approach")
        out = tr("built_behaviours.flies_straight_players_ship", {speed()});
    else if (phase.does == "circle")
        out = tr(
            "built_behaviours.circles_players_ship_gap",
            {std::to_string(whole(phase, "gap")), speed(), side(tr("built_behaviours.turning"))});
    else if (phase.does == "dart")
        out =
            tr("built_behaviours.lines_up_on_players_ship",
               {speed(), (flag(phase, "takes_turns") ? tr("built_behaviours.one_ship_time") : "")});
    else if (phase.does == "break_away")
        out = tr("built_behaviours.breaks_away", {side(tr("built_behaviours.to_its")), speed()});
    else if (phase.does == "keep_formation")
        out = tr("built_behaviours.keeps_within_ship_goes", {std::to_string(whole(phase, "gap"))});
    else if (phase.does == "hold_off")
        out = tr("built_behaviours.holds_off_gap_from_players",
                 {std::to_string(whole(phase, "gap"))});
    else
        out = tr("built_behaviours.runs_leaves_fight");
    if (phase.values.contains("fires"))
        out += flag(phase, "fires") ? tr("built_behaviours.firing")
                                    : tr("built_behaviours.without_firing");
    return out;
}

std::string end_words(const combat::built_end& end) {
    const auto n = std::to_string(end.value);
    if (end.when == "nearer_than")
        return tr("built_behaviours.gap_players_ship_under", {n});
    if (end.when == "farther_than")
        return tr("built_behaviours.gap_players_ship_over", {n});
    if (end.when == "after")
        return tr("built_behaviours.have_gone", {frames_words(end.value)});
    if (end.when == "has_fired")
        return end.value == 1 ? tr("built_behaviours.has_fired")
                              : tr("built_behaviours.has_fired_times", {n});
    if (end.when == "hull_under")
        return tr("built_behaviours.less_than_percent_hull_left", {n});
    if (end.when == "ships_lost")
        return end.value == 1 ? tr("built_behaviours.ship_people_gone")
                              : tr("built_behaviours.ships_people_gone", {n});
    if (end.when == "rammed")
        return tr("built_behaviours.has_been_rammed");
    return tr("built_behaviours.nobody_left_go");
}

} // namespace

core::result<combat::built_behaviour> read_built(const std::string& name, const json& behaviour) {
    try {
        const nlohmann::json all{{name, nlohmann::json::parse(behaviour.dump())}};
        return games::common::read_built_behaviours(all).at(name);
    } catch (const std::exception& why) {
        std::string words = why.what();
        if (!words.empty() && words.front() >= 'a' && words.front() <= 'z')
            words.front() = static_cast<char>(words.front() - 'a' + 'A');
        return core::fail(core::errc::invalid, words + ".");
    }
}

std::vector<std::string> built_in_words(const combat::built_behaviour& behaviour) {
    std::vector<std::string> out;
    const auto& phases = behaviour.phases;
    for (std::size_t i = 0; i < phases.size(); ++i) {
        const auto& phase = phases[i];
        const auto& next = phases[(i + 1) % phases.size()].name;
        std::string words =
            std::to_string(i + 1) + ". " + plain(phase.name) + ": " + does_words(phase) + ".";
        for (const auto& end : phase.ends)
            words += tr("built_behaviours.when_goes_on",
                        {end_words(end), plain(end.go.empty() ? next : end.go)});
        if (phase.does == "keep_formation" && phases.size() > 1 &&
            std::ranges::find(phase.ends, "leader_gone", &combat::built_end::when) ==
                phase.ends.end())
            words += tr("built_behaviours.when_nobody_left_go_goes", {plain(next)});
        out.push_back(std::move(words));
    }
    for (const auto& end : behaviour.always)
        out.push_back(
            tr("built_behaviours.whatever_doing_when_goes_on", {end_words(end), plain(end.go)}));
    return out;
}

json new_phase(const std::string& does, const json& phases) {
    const auto taken = [&](const std::string& name) {
        return std::ranges::any_of(phases, [&](const json& one) { return one["name"] == name; });
    };
    std::string name = does;
    for (int n = 2; taken(name); ++n)
        name = does + "_" + std::to_string(n);
    json ends = json::array();
    const auto end = [&](const char* when, int value) {
        ends.push_back({{"when", when}, {"value", value}});
    };
    if (does == "approach")
        end("nearer_than", 1800);
    else if (does == "circle" || does == "hold_off")
        end("after", 90);
    else if (does == "break_away")
        end("after", 45);
    else if (does == "dart") {
        end("nearer_than", 1400);
        end("after", 110);
    }
    json out{{"name", name}, {"do", does}};
    if (!ends.empty())
        out["ends"] = std::move(ends);
    return out;
}

json first_phases(const combat::fleet_ship_kind* ship) {
    json out = json::array();
    const bool armed = !ship || !ship->weapons.empty();
    const auto add = [&](const char* does, const char* name) -> json& {
        auto one = new_phase(does, out);
        one["name"] = name;
        out.push_back(std::move(one));
        return out.back();
    };
    if (ship && ship->top_speed == 0) {
        auto& hold = add("hold_off", "hold_off");
        hold.erase("ends");
        if (!armed)
            hold["values"] = {{"fires", false}};
        return out;
    }
    auto& near = add("approach", "close_in");
    if (!armed)
        near["values"] = {{"fires", false}};
    auto& hold = add("hold_off", "hold_off");
    if (!armed)
        hold["values"] = {{"fires", false}};
    add("break_away", "break_away");
    if (ship && armed) {
        // (Within the reach of the one that reaches least, so that it fires whichever it uses.)
        const int reach = std::ranges::min_element(ship->weapons, {}, [](const auto& one) {
                              return one.second.reach;
                          })->second.reach;
        if (reach <= 1800 || reach > 4000) {
            out[0]["ends"][0]["value"] = std::max(1, reach * 3 / 4);
            out[1]["values"] = {{"gap", std::min(20000, reach * 5 / 8)}};
        }
    }
    return out;
}

std::string phases_text(const json& phases, const std::string& indent) {
    std::string out = "[";
    for (std::size_t i = 0; i < phases.size(); ++i)
        out += (i ? ",\n" : "\n") + indent + "  " + one_line(phases[i]);
    return out + "\n" + indent + "]";
}

std::string built_text(const json& behaviour, const std::string& indent) {
    std::string out = "{";
    bool first = true;
    for (const auto& [key, value] : behaviour.items()) {
        out += std::string(first ? "\n" : ",\n") + indent + "  " + json(key).dump() + ": " +
               (key == "phases" ? phases_text(value, indent + "  ") : one_line(value));
        first = false;
    }
    return out + "\n" + indent + "}";
}

std::string built_name(std::string name) {
    if (name.starts_with(combat::built_prefix))
        name.erase(0, combat::built_prefix.size());
    return name;
}

std::string name_from_title(const std::string& title) {
    std::string out;
    for (char c : title) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        const bool letter = c >= 'a' && c <= 'z', digit = c >= '0' && c <= '9';
        if (letter || (digit && !out.empty()))
            out += c;
        else if (!out.empty() && out.back() != '_')
            out += '_';
    }
    if (out.size() > 28)
        out.resize(28);
    while (!out.empty() && out.back() == '_')
        out.pop_back();
    return out.empty() ? "behaviour" : out;
}

} // namespace starspeed::studio
