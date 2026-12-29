#include "games/common/supply/words_json.h"

#include "core/json_fault.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace nlohmann {
/// A value that may be absent is null.
template <class T> struct adl_serializer<std::optional<T>> {
    static void to_json(json& j, const std::optional<T>& value) {
        if (value)
            j = *value;
        else
            j = nullptr;
    }
    static void from_json(const json& j, std::optional<T>& value) {
        if (j.is_null())
            value.reset();
        else
            value = j.get<T>();
    }
};
} // namespace nlohmann

namespace starspeed::games::supply {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(approach_lines, lines, second_refusal)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(demand_lines, refused, first_half, second_half, met)
// (A hail entry may leave lines out: the `warning` came later than the others.)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(hail_lines, closing, passing, approach, warning)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(hoist_words, name, fleet, drive, craft, call)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(port_readout_words, distance, right, up, ahead,
                                                angle, closing, metres, metres_a_second, degrees,
                                                position_lamp, angle_lamp, speed_lamp)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(fight_words, from_the_hail, from_the_warning, demand, surrender,
                                   fleet_gone, fleet_destroyed, pod_needs_home, detail_level,
                                   frame_rate, probe_launched, probe_no_reply, hail_no_reply,
                                   probe_none, fleet_near, hold_on, hold_off, assist_on, assist_off,
                                   leash, recall_on, recall_off, recall_failed, gunner, wingman,
                                   wingman_tug, docked, undock_first, undock_hint, board_hint,
                                   hoist, port_readout, hull_hit, hull_low, hull_breached,
                                   destroyed_title, destroyed_load, destroyed_menu, destroyed_quit,
                                   window_views, view_fore, view_starboard, view_aft, view_port,
                                   view_turret, hails, former_name, new_name, salvage)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(system_naming, name, mark)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(world_names, emptied, founded, gift_base, settled_colony,
                                   reclaimed_colony, given_in_talks, second_cluster, third_cluster,
                                   fourth_cluster, delivery, symbols, talk_words, cicis_words,
                                   dignee_titles, dignee_world)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(menu_words, cockpit, pages)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(status_page_words, words, congratulation, goals, divisors,
                                   icons_picture)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(chart_information, words, names, planet_pictures, picture,
                                   frames)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(chart_words, mine_refusals, labels, information)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(journey_words, lines, teleported)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(refit_words, done, doors_picture)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(system_page_words, owner, status, position, deposits, nothing,
                                   nobody, player, unheld, kinds, deposit_kinds, mined_mark, menu,
                                   messages, descriptions, unvisited, unscanned)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(trade_page_words, title, goods, aboard, aboard_short, pays, asks,
                                   trade, give, take, you_have, they_have, table, you_give,
                                   you_take, nothing, fuel, choose, fair, offer_more,
                                   offer_more_end, take_something, want_more, take_back, done,
                                   done_filled, not_bought, not_sold, none_left, table_full,
                                   tank_full, no_page, deal, clear, leave)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(screen_words, menus, file_dialog, status, chart, journey, refit,
                                   system_page, trade_page, species_names, ending, rules)

using nlohmann::json;

nlohmann::json words_to_json(const fight_words& words) {
    return words;
}
nlohmann::json words_to_json(const world_names& words) {
    return words;
}
nlohmann::json words_to_json(const screen_words& words) {
    return words;
}

namespace {

const char* kind_of(const json& value) {
    if (value.is_object())
        return "an object";
    if (value.is_array())
        return "a list";
    if (value.is_string())
        return "text";
    if (value.is_boolean())
        return "true or false";
    if (value.is_number())
        return "a number";
    return "nothing";
}

bool same_kind(const json& a, const json& b) {
    return (a.is_object() && b.is_object()) || (a.is_array() && b.is_array()) ||
           (a.is_string() && b.is_string()) || (a.is_boolean() && b.is_boolean()) ||
           (a.is_number() && b.is_number());
}

/// The numbers a name stands for are whole, and as small as the table they fill.
bool number_fits(const std::string& name, const json& value) {
    if (!value.is_number_integer())
        return false;
    const auto n = value.is_number_unsigned() ? static_cast<long double>(value.get<std::uint64_t>())
                                              : static_cast<long double>(value.get<std::int64_t>());
    if (name == "salvage" || name == "symbols" || name == "mark")
        return n >= 0 && n <= 255;
    if (name == "planet_pictures" || name == "frames")
        return n >= 0 && n <= 65535;
    return n >= -2147483648.0L && n <= 2147483647.0L;
}

core::result<void> check(const json& base, const json& patch, const std::string& where,
                         const std::string& path, const std::string& name) {
    const auto bad = [&](const std::string& why) {
        return core::fail(core::errc::invalid, where + ": '" + path + "' " + why);
    };
    if (patch.is_null())
        return bad("is null; a word is changed by giving its new value");
    if (base.is_null()) { // (absent: whatever it is may be given, and is checked when it is read)
        if (patch.is_number() && !number_fits(name, patch))
            return bad("must be a whole number in the range the game's table has");
        return {};
    }
    if (!same_kind(base, patch))
        return bad(std::string("must be ") + kind_of(base) + ", not " + kind_of(patch));
    if (patch.is_number() && !number_fits(name, patch))
        return bad("must be a whole number in the range the game's table has");
    if (patch.is_array()) {
        // A list is given whole, and may not be shorter than the game's, which the screens count
        // on.
        if (patch.size() < base.size())
            return bad("must have at least " + std::to_string(base.size()) + " items");
        for (std::size_t i = 0; i < patch.size(); ++i) {
            const auto at = path + "[" + std::to_string(i) + "]";
            if (i < base.size()) {
                if (auto ok = check(base[i], patch[i], where, at, name); !ok)
                    return ok;
            } else if (!base.empty()) {
                if (auto ok = check(base[0], patch[i], where, at, name); !ok)
                    return ok;
                // (an item past the game's list is of the kind of its first, and as long as
                // nothing)
            }
        }
    }
    if (patch.is_object())
        for (const auto& [key, value] : patch.items()) {
            const auto at = path.empty() ? key : path + "." + key;
            // (A map of the hail lines has a key for each species; each is checked as one entry.)
            if (name == "hails") {
                static const json entry = {
                    {"closing", ""}, {"passing", ""}, {"approach", ""}, {"warning", ""}};
                if (auto ok = check(entry, value, where, at, key); !ok)
                    return ok;
                continue;
            }
            if (!base.contains(key))
                return core::fail(core::errc::invalid,
                                  where + ": there is nothing called '" + at + "'");
            if (auto ok = check(base.at(key), value, where, at, key); !ok)
                return ok;
        }
    return {};
}

} // namespace

core::result<void> patch_words(json& base, const json& patch, const std::string& where) {
    if (!patch.is_object())
        return core::fail(core::errc::invalid, where + ": must be an object");
    if (auto ok = check(base, patch, where, {}, {}); !ok)
        return ok;
    base.merge_patch(patch);
    return {};
}

namespace {

template <class T>
core::result<void> apply(const vfs::vfs& files, const std::string& family, T& words) {
    const std::string path = "content/" + family + ".json";
    auto layers = files.read_layers(path);
    if (!layers)
        return std::unexpected(layers.error());
    if (layers->empty())
        return {};
    json form = words_to_json(words);
    std::string origins;
    for (const auto& layer : *layers) {
        origins += (origins.empty() ? "" : ", ") + layer.origin;
        const std::string where = layer.origin + ": " + path;
        const auto patch = json::parse(layer.data.begin(), layer.data.end(), nullptr, false);
        if (patch.is_discarded())
            return core::fail(core::errc::bad_format, where + " is not JSON" +
                                core::json_fault_note(std::string_view(
                                    reinterpret_cast<const char*>(layer.data.data()),
                                    layer.data.size())));
        if (auto ok = patch_words(form, patch, where); !ok)
            return ok;
    }
    try {
        words = form.get<T>();
    } catch (const nlohmann::json::exception& e) {
        return core::fail(core::errc::bad_format, origins + ": " + path + ": " + e.what());
    }
    return {};
}

} // namespace

core::result<void> apply_word_changes(const vfs::vfs& files, fight_words& words) {
    return apply(files, "fight_words", words);
}
core::result<void> apply_word_changes(const vfs::vfs& files, world_names& words) {
    return apply(files, "world_names", words);
}
core::result<void> apply_word_changes(const vfs::vfs& files, screen_words& words) {
    if (auto ok = apply(files, "screen_words", words); !ok)
        return ok;
    // (The system page has places for so many words, and no more.)
    const auto& page = words.system_page;
    const auto fits = [](const std::vector<std::string>& list, std::size_t most,
                         const char* name) -> core::result<void> {
        if (list.size() <= most)
            return {};
        return core::fail(core::errc::invalid, std::string("content/screen_words.json: '") + name +
                                                   "' has " + std::to_string(list.size()) +
                                                   " items, at most " + std::to_string(most) +
                                                   " have a place");
    };
    if (auto ok = fits(page.kinds, 3, "system_page.kinds"); !ok)
        return ok;
    if (auto ok = fits(page.deposit_kinds, 32, "system_page.deposit_kinds"); !ok)
        return ok;
    if (auto ok = fits(page.menu, 6, "system_page.menu"); !ok)
        return ok;
    if (auto ok = fits(page.messages, 4, "system_page.messages"); !ok)
        return ok;
    if (auto ok = fits(page.unvisited, 2, "system_page.unvisited"); !ok)
        return ok;
    if (auto ok = fits(page.unscanned, 2, "system_page.unscanned"); !ok)
        return ok;
    if (auto ok = fits(page.descriptions, 256, "system_page.descriptions"); !ok)
        return ok;
    if (auto ok = fits(words.species_names, 64, "species_names"); !ok)
        return ok;
    if (auto ok = fits(words.ending, 256, "ending"); !ok)
        return ok;
    for (std::size_t i = 0; i < words.ending.size(); ++i)
        if (words.ending[i].size() > 1000)
            return core::fail(core::errc::invalid, "content/screen_words.json: 'ending' " +
                                                       std::to_string(i) +
                                                       " is longer than 1000 bytes");
    if (auto ok = fits(words.rules, 64, "rules"); !ok)
        return ok;
    for (std::size_t i = 0; i < words.rules.size(); ++i)
        if (words.rules[i].size() > 200)
            return core::fail(core::errc::invalid, "content/screen_words.json: 'rules' " +
                                                       std::to_string(i) +
                                                       " is longer than 200 bytes");
    return {};
}

} // namespace starspeed::games::supply
