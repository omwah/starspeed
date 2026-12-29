// Reads the docking ports' rules (see the header).
#include "games/wide/supply/ports_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/wide/supply/cinematic_layout_json.h"

#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>
#include <optional>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

core::error bad(const std::string& file, const std::string& why) {
    return {core::errc::invalid, file + ": " + why};
}

/// `port`'s value at `key` of `in`, a whole number from `low` to `high`, if the file gives one.
core::result<void> whole(const json& in, const char* key, long long low, long long high,
                         std::optional<int>& to, const std::string& file,
                         const std::string& place) {
    const auto at = in.find(key);
    if (at == in.end())
        return {};
    const bool fits = (at->is_number_unsigned() &&
                       at->get<unsigned long long>() <= static_cast<unsigned long long>(high) &&
                       static_cast<long long>(at->get<unsigned long long>()) >= low) ||
                      (at->is_number_integer() && !at->is_number_unsigned() &&
                       at->get<long long>() >= low && at->get<long long>() <= high);
    if (!fits)
        return std::unexpected(bad(
            file, core::tr("ports_json.value_not_accepted_give_whole",
                           {place, key, at->dump(), std::to_string(low), std::to_string(high)})));
    to = at->get<int>();
    return {};
}

/// Whether `name` may be a room's or an entry's: 1 to 24 lower case letters, digits and '_',
/// starting with a letter.
bool plain_name(std::string_view name) {
    const auto letter = [](char c) { return c >= 'a' && c <= 'z'; };
    return !name.empty() && name.size() <= 24 && letter(name.front()) &&
           std::ranges::all_of(
               name, [&](char c) { return letter(c) || (c >= '0' && c <= '9') || c == '_'; });
}

core::result<port_rule> read_rule(const json& in, const std::string& file,
                                  const std::string& place) {
    if (!in.is_object())
        return std::unexpected(
            bad(file, core::tr("ports_json.port_must_object_terms_tolerance", {place})));
    for (const auto& [key, value] : in.items())
        if (key != "tolerance" && key != "approach" && key != "speed" && key != "lined" &&
            key != "hold" && key != "guide" && key != "docked" && key != "camera" &&
            key != "capture" && key != "settle_frames" && key != "release_speed" &&
            key != "release_frames" && key != "board")
            return std::unexpected(
                bad(file, core::tr("ports_json.key_not_known_here_port", {place, key})));
    port_rule out;
    struct limit {
        const char* key;
        long long low, high;
        std::optional<int>& to;
    };
    for (const limit& l :
         {limit{"tolerance", 1, 65536, out.tolerance}, limit{"approach", 1, 65536, out.approach},
          limit{"speed", 0, 255, out.speed}, limit{"lined", 0, 32767, out.lined},
          limit{"hold", 1, 65535, out.hold}, limit{"guide", 1, 65536, out.guide},
          limit{"settle_frames", 0, 600, out.settle_frames},
          limit{"release_speed", 0, 255, out.release_speed},
          limit{"release_frames", 0, 600, out.release_frames}})
        if (auto ok = whole(in, l.key, l.low, l.high, l.to, file, place); !ok)
            return std::unexpected(ok.error());
    if (const auto at = in.find("capture"); at != in.end()) {
        if (!at->is_string() ||
            (at->get<std::string>() != "clamp" && at->get<std::string>() != "none"))
            return std::unexpected(bad(
                file, core::tr("ports_json.capture_value_not_accepted_give", {place, at->dump()})));
        out.clamp = at->get<std::string>() == "clamp";
    }
    if (const auto at = in.find("docked"); at != in.end()) {
        if (!at->is_string() || at->get<std::string>().size() > 80)
            return std::unexpected(
                bad(file, core::tr("ports_json.docked_give_console_line_text", {place})));
        out.docked = at->get<std::string>();
    }
    if (const auto at = in.find("camera"); at != in.end()) {
        if (!at->is_string() || at->get<std::string>().empty() ||
            at->get<std::string>().size() > 64)
            return std::unexpected(
                bad(file, core::tr("ports_json.camera_give_id_view_layouts", {place})));
        out.camera = at->get<std::string>();
    }
    if (const auto at = in.find("board"); at != in.end()) {
        const auto named = [&](const char* key, bool needed) {
            const auto found = at->find(key);
            return found == at->end() ? !needed
                                      : found->is_string() && plain_name(found->get<std::string>());
        };
        const bool known = at->is_object() && std::ranges::all_of(at->items(), [](const auto& e) {
                               return e.key() == "room" || e.key() == "entry";
                           });
        if (!known || !named("room", true) || !named("entry", false))
            return std::unexpected(
                bad(file, core::tr("ports_json.board_give_room_board_key", {place})));
        out.board_room = at->at("room").get<std::string>();
        out.board_entry = at->value("entry", std::string());
    }
    return out;
}

std::string lower_case(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

} // namespace

core::result<port_rules> read_ports_json(std::string_view text, const std::string& file) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(
            bad(file, core::tr("ports_json.file_not_json", {core::json_fault_note(text)})));
    const std::string form = core::tr("ports_json.ports_harbour_dock_tolerance_72");
    if (!in.is_object())
        return std::unexpected(bad(file, core::tr("ports_json.file_must_hold_object", {form})));
    for (const auto& [key, value] : in.items())
        if (key != "ports" && key != "bump_speed" && key != "bump_percent")
            return std::unexpected(
                bad(file, core::tr("ports_json.key_not_known_here_file", {key, form})));
    const auto ports = in.find("ports");
    if (ports == in.end())
        return std::unexpected(bad(file, core::tr("ports_json.key_ports_missing_give", {form})));
    if (!ports->is_object() || ports->size() > 512)
        return std::unexpected(
            bad(file, core::tr("ports_json.ports_give_object_most_512", {form})));
    port_rules out;
    std::optional<int> bump_speed, bump_percent;
    if (auto ok = whole(in, "bump_speed", 0, 255, bump_speed, file, core::tr("ports_json.key"));
        !ok)
        return std::unexpected(ok.error());
    if (auto ok =
            whole(in, "bump_percent", 0, 1000, bump_percent, file, core::tr("ports_json.key"));
        !ok)
        return std::unexpected(ok.error());
    out.bump_speed = bump_speed.value_or(out.bump_speed);
    out.bump_percent = bump_percent.value_or(out.bump_percent);
    for (const auto& [name, value] : ports->items()) {
        auto rule = read_rule(value, file, "'ports' '" + name + "'");
        if (!rule)
            return std::unexpected(rule.error());
        out.ports.emplace(name, std::move(*rule));
    }
    return out;
}

cockpit_content::scenery_look::second_look::place::port_look
joined_port(const cockpit_content::scenery_look::second_look::place::port_look& body,
            std::string_view system, const port_rules* rules) {
    auto out = body;
    if (!rules)
        return out;
    const auto found = rules->ports.find(std::string(system) + "." + body.id);
    if (found == rules->ports.end())
        return out;
    const auto& rule = found->second;
    out.tolerance = rule.tolerance.value_or(out.tolerance);
    out.approach = rule.approach.value_or(out.approach);
    out.speed = rule.speed.value_or(out.speed);
    out.lined = rule.lined.value_or(out.lined);
    out.hold = rule.hold.value_or(out.hold);
    out.guide = rule.guide.value_or(out.guide);
    out.clamp = rule.clamp.value_or(out.clamp);
    out.settle_frames = rule.settle_frames.value_or(out.settle_frames);
    out.release_speed = rule.release_speed.value_or(out.release_speed);
    out.release_frames = rule.release_frames.value_or(out.release_frames);
    out.docked = rule.docked.value_or(out.docked);
    return out;
}

core::result<port_rules> fit_ports(const port_rules& rules, const cockpit_content& cockpit,
                                   const screens::cinematic_layout* layout,
                                   const std::string& file) {
    const auto& places = cockpit.scenery.second.places;
    port_rules out;
    out.bump_speed = rules.bump_speed;
    out.bump_percent = rules.bump_percent;
    for (const auto& [name, rule] : rules.ports) {
        // (The system's part of a name is read in any case, as a system's name is; the port's id
        // is as the body gives it.)
        std::string canonical;
        const cockpit_content::scenery_look::second_look::place::port_look* port = nullptr;
        std::string system;
        for (const auto& [at, place] : places)
            for (const auto& p : place.ports)
                if (name.size() == at.size() + 1 + p.id.size() &&
                    lower_case(std::string_view(name).substr(0, at.size())) == at &&
                    std::string_view(name).substr(at.size()) == "." + p.id) {
                    canonical = at + "." + p.id;
                    system = at;
                    port = &p;
                }
        if (!port) {
            std::string names;
            for (const auto& [at, place] : places)
                for (const auto& p : place.ports)
                    names += (names.empty() ? "" : ", ") + at + "." + p.id;
            return std::unexpected(bad(
                file,
                core::tr("ports_json.ports_no_body_has_port",
                         {name, (names.empty() ? core::tr("ports_json.no_body_game_has_port")
                                               : core::tr("ports_json.games_ports", {names}))})));
        }
        if (!out.ports.emplace(canonical, rule).second)
            return std::unexpected(
                bad(file, core::tr("ports_json.ports_file_names_port_twice", {name})));
        const auto joined = joined_port(*port, system, &out);
        if (!rule.board_room.empty() && !joined.clamp)
            return std::unexpected(
                bad(file, core::tr("ports_json.ports_board_only_port_holds", {name})));
        if (joined.approach < joined.tolerance)
            return std::unexpected(
                bad(file, core::tr("ports_json.ports_ports_approach_under_tolerance",
                                   {name, std::to_string(joined.approach),
                                    std::to_string(joined.tolerance)})));
        if (joined.guide > 0 && joined.guide < joined.tolerance)
            return std::unexpected(bad(
                file,
                core::tr("ports_json.ports_ports_guide_under_tolerance",
                         {name, std::to_string(joined.guide), std::to_string(joined.tolerance)})));
        if (!rule.camera.empty())
            if (auto why = port_camera_problem(layout, canonical, rule.camera); !why.empty())
                return std::unexpected(core::error{core::errc::invalid, std::move(why)});
    }
    return out;
}

} // namespace starspeed::games::supply
