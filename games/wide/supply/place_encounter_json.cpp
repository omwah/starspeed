#include "games/wide/supply/place_encounter_json.h"

#include "core/json_fault.h"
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
        return in.fail(
            "", "the encounter does not say where it happens. Give 'at' a system's name, or a "
                "list of names, for example \"at\": \"Margin\".");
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
    return in.fail("'at'",
                   "this is not a list of places. Give one system's name, or a list of 1 to 64 "
                   "names, for example [\"Margin\", \"Lectern\"].");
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
        return in.fail("'repeat'", "this does not say how often the encounter happens. Use "
                                   "\"once\", \"always\", or a whole number of times such as 3.");
    return true;
}

bool read_keeps(sequence::json_reader& in, const json& doc, encounter_keeps& out) {
    const auto found = doc.find("keeps");
    if (found == doc.end())
        return true;
    if (!found->is_object())
        return in.fail("'keeps'", "this must list what stays after the encounter, for example "
                                  "{\"damage\": false, \"cargo\": true, \"losses\": false}.");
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
                          path +
                              ": the file could not be read as JSON. Check for a missing "
                              "comma, quote or bracket" +
                              core::json_fault_note(text));
    }
    sequence::json_reader in(path);
    place_encounter out;
    out.name = std::move(name);
    const auto bad = [&]() -> core::result<place_encounter> { return std::unexpected(in.error()); };
    if (!sequence::plain_name(out.name)) {
        in.fail("", "the file's name is the encounter's name, so it may only hold letters, "
                    "digits, '.', '-' and '_', for example last_copies.json.");
        return bad();
    }
    if (!doc.is_object()) {
        in.fail("", "the file must hold one encounter, written between { and }, for example "
                    "{\"at\": \"Margin\", \"species\": \"vellid\"}.");
        return bad();
    }
    std::string begins = "waiting";
    if (!in.keys(doc,
                 {"at", "when", "chance", "repeat", "priority", "species", "level", "begins",
                  "notice", "keeps", "player", "bodies"},
                 "") ||
        !read_places(in, doc, out.at) || !in.number(doc, "chance", 1, 100, out.chance, "") ||
        !read_repeat(in, doc, out.repeat) ||
        !in.number(doc, "priority", -most_priority, most_priority, out.priority, "") ||
        !in.words(doc, "species", out.species, "", true, true) ||
        !in.number(doc, "level", 0, 3, out.level, "") || !in.words(doc, "begins", begins, "") ||
        !in.words(doc, "notice", out.notice, "") || !read_keeps(in, doc, out.keeps) ||
        !read_encounter_numbers(in, doc, out.numbers))
        return bad();
    if (begins != "waiting" && begins != "fight") {
        in.fail("'begins'", "this does not say how the encounter starts. Use \"waiting\" (the "
                            "ships wait to be hailed) or \"fight\" (they attack at once).");
        return bad();
    }
    out.fight = begins == "fight";
    if (doc.contains("when")) {
        auto when = dialog::read_conditions(doc["when"], path);
        if (!when)
            return std::unexpected(when.error());
        out.when = std::move(*when);
    }
    return out;
}

} // namespace starspeed::games::supply
