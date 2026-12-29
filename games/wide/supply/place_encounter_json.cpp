#include "games/wide/supply/place_encounter_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"
#include "games/wide/supply/encounter_numbers_json.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::supply {

namespace {

using json = nlohmann::json;

/// The most systems an encounter names, the most often it may be said to happen, and the largest
/// priority either way.
constexpr std::size_t most_places = 64;
constexpr int most_repeats = 1000000;
constexpr int most_priority = 1000;

bool read_places(sequence::json_reader& in, const json& doc, std::vector<std::string>& out) {
    const auto found = doc.find("at");
    if (found == doc.end())
        return in.fail("", core::tr("place_encounter_json.encounter_does_not_say_where"));
    const auto one = [&](const json& value) {
        if (!value.is_string() || value.get_ref<const std::string&>().empty())
            return false;
        out.push_back(value.get<std::string>());
        return true;
    };
    if (found->is_string() ? one(*found)
                           : found->is_array() && !found->empty() && found->size() <= most_places &&
                                 std::ranges::all_of(*found, one))
        return true;
    return in.fail("'at'", core::tr("place_encounter_json.not_list_places_give_one"));
}

bool read_repeat(sequence::json_reader& in, const json& doc, int& out) {
    const auto found = doc.find("repeat");
    if (found == doc.end())
        return true;
    if (*found == "once")
        out = 1;
    else if (*found == "always")
        out = 0;
    else if (sequence::whole_between(*found, 1, most_repeats))
        out = found->get<int>();
    else
        return in.fail("'repeat'", core::tr("place_encounter_json.does_not_say_how_often"));
    return true;
}

/// The farthest from the middle of the space a ship is placed, in units.
constexpr int farthest_place = 1000000;

/// `place` ([x, y, z]), `heading` and `pitch` of a ship or of the player.
bool read_stand(sequence::json_reader& in, const json& doc, const std::string& where,
                std::array<int, 3>& at, std::uint16_t& heading, std::uint16_t& pitch) {
    const auto found = doc.find("place");
    if (found == doc.end() || !found->is_array() || found->size() != 3 ||
        !std::ranges::all_of(*found, [](const json& v) {
            return sequence::whole_between(v, -farthest_place, farthest_place);
        }))
        return in.fail(where, core::tr("place_encounter_json.place_must_say_where_three"));
    for (std::size_t i = 0; i < 3; ++i)
        at[i] = (*found)[i].get<int>();
    int turn = 0, tilt = 0;
    if (!in.number(doc, "heading", -32768, 65535, turn, where) ||
        !in.number(doc, "pitch", -16384, 16384, tilt, where))
        return false;
    heading = static_cast<std::uint16_t>(turn);
    pitch = static_cast<std::uint16_t>(tilt);
    return true;
}

bool read_ships(sequence::json_reader& in, const json& doc, std::vector<encounter_ship>& out) {
    const auto found = doc.find("ships");
    if (found == doc.end())
        return true;
    if (!found->is_array() || found->size() > combat::most_placed_ships)
        return in.fail("'ships'", core::tr("place_encounter_json.must_list_most_16_ships"));
    for (std::size_t i = 0; i < found->size(); ++i) {
        const auto& entry = (*found)[i];
        const std::string where =
            core::tr("place_encounter_json.ships_entry", {std::to_string(i + 1)});
        if (!entry.is_object())
            return in.fail(where,
                           core::tr("place_encounter_json.ship_written_between_species_vellid"));
        encounter_ship ship;
        if (!in.keys(entry, {"species", "kind", "place", "heading", "pitch"}, where) ||
            !in.words(entry, "species", ship.species, where, true, true) ||
            !in.words(entry, "kind", ship.ship.kind, where, true, true) ||
            !read_stand(in, entry, where, ship.ship.at, ship.ship.heading, ship.ship.pitch))
            return false;
        out.push_back(std::move(ship));
    }
    return true;
}

bool read_player(sequence::json_reader& in, const json& doc, std::optional<encounter_start>& out) {
    const auto found = doc.find("player");
    if (found == doc.end())
        return true;
    if (!found->is_object())
        return in.fail("'player'", core::tr("place_encounter_json.says_where_your_ship_place"));
    // (What else `player` may give is read with the changed numbers, which refuses other keys.)
    if (!found->contains("place") && !found->contains("heading") && !found->contains("pitch"))
        return true;
    encounter_start start;
    if (!read_stand(in, *found, "'player'", start.at, start.heading, start.pitch))
        return false;
    out = start;
    return true;
}

bool read_speaks(sequence::json_reader& in, const json& doc, place_encounter& out) {
    if (!in.words(doc, "speaks", out.speaks, ""))
        return false;
    const auto there = out.species();
    if (there.size() > combat::most_placed_species)
        return in.fail("'ships'", core::tr("place_encounter_json.most_4_species_may_one"));
    if (out.speaks.empty()) {
        if (!there.empty())
            out.speaks = there.front();
    } else if (std::ranges::find(there, out.speaks) == there.end())
        return in.fail(
            "'speaks'",
            core::tr("place_encounter_json.names_species_answers_hail_must",
                     {(there.empty() ? core::tr("place_encounter_json.vellid") : there.front())}));
    return true;
}

bool read_keeps(sequence::json_reader& in, const json& doc, encounter_keeps& out) {
    const auto found = doc.find("keeps");
    if (found == doc.end())
        return true;
    if (!found->is_object())
        return in.fail("'keeps'", core::tr("place_encounter_json.must_list_what_stays_after"));
    return in.keys(*found, {"damage", "cargo", "losses"}, "'keeps'") &&
           in.flag(*found, "damage", out.damage, "'keeps'") &&
           in.flag(*found, "cargo", out.cargo, "'keeps'") &&
           in.flag(*found, "losses", out.losses, "'keeps'");
}

} // namespace

core::result<place_encounter> read_place_encounter(std::string_view text, std::string name,
                                                   const std::string& path) {
    json doc;
    try {
        doc = json::parse(text.begin(), text.end());
    } catch (const json::exception&) {
        return core::fail(core::errc::invalid,
                          core::tr("place_encounter_json.file_could_not_read_json",
                                   {path, core::json_fault_note(text)}));
    }
    sequence::json_reader in(path);
    place_encounter out;
    out.name = std::move(name);
    const auto bad = [&]() -> core::result<place_encounter> { return std::unexpected(in.error()); };
    if (!sequence::plain_name(out.name)) {
        in.fail("", core::tr("place_encounter_json.files_name_encounters_name_may"));
        return bad();
    }
    if (!doc.is_object()) {
        in.fail("", core::tr("place_encounter_json.file_must_hold_one_encounter"));
        return bad();
    }
    // (A key that begins with `_` and holds text is a comment.)
    for (auto it = doc.begin(); it != doc.end();)
        it = it.key().starts_with("_") && it->is_string() ? doc.erase(it) : std::next(it);
    std::string begins = "waiting";
    if (!in.keys(doc,
                 {"at", "when", "chance", "repeat", "priority", "ships", "speaks", "player",
                  "begins", "notice", "keeps", "bodies", "improves", "base_print"},
                 "") ||
        !read_places(in, doc, out.at) || !in.number(doc, "chance", 1, 100, out.chance, "") ||
        !read_repeat(in, doc, out.repeat) ||
        !in.number(doc, "priority", -most_priority, most_priority, out.priority, "") ||
        !read_ships(in, doc, out.ships) || !read_speaks(in, doc, out) ||
        !read_player(in, doc, out.player) || !in.words(doc, "begins", begins, "") ||
        !in.words(doc, "notice", out.notice, "") || !read_keeps(in, doc, out.keeps) ||
        !in.words(doc, "improves", out.improves, "") ||
        !in.words(doc, "base_print", out.base_print, "") ||
        !read_encounter_numbers(in, doc, out.numbers))
        return bad();
    if (begins != "waiting" && begins != "fight") {
        in.fail("'begins'", core::tr("place_encounter_json.does_not_say_how_encounter"));
        return bad();
    }
    out.fight = begins == "fight";
    if (!out.improves.empty() && !sequence::plain_name(out.improves)) {
        in.fail("'improves'",
                core::tr("place_encounter_json.names_encounter_file_improved_version"));
        return bad();
    }
    if (doc.contains("when")) {
        auto when = dialog::read_conditions(doc["when"], path);
        if (!when)
            return std::unexpected(when.error());
        out.when = std::move(*when);
    }
    return out;
}

} // namespace starspeed::games::supply
