#include "games/wide/supply/viewer_json.h"

#include "core/json_fault.h"
#include "core/words.h"

#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

core::error bad(const std::string& where, const std::string& why) {
    return core::error{core::errc::invalid, where + ": " + why};
}

/// Whether `text` is printable ASCII, from a space to a tilde.
bool printable(const std::string& text) {
    for (const char c : text)
        if (c < ' ' || c > '~')
            return false;
    return true;
}

/// Reads the whole number at `key` of `ship` from `low` to `high` into `out` (left as it is if the
/// key is not there); the empty string if all is well, else what is wrong.
std::string number_of(const json& ship, const char* key, long long low, long long high, int& out) {
    const auto at = ship.find(key);
    if (at == ship.end())
        return {};
    if (!at->is_number_integer() || at->get<long long>() < low || at->get<long long>() > high)
        return core::tr("viewer_json.must_whole_number_from",
                        {key, std::to_string(low), std::to_string(high)});
    out = static_cast<int>(at->get<long long>());
    return {};
}

/// Reads the words at `key` of `ship`, of 1 to `longest` printable letters, into `out`.
std::string words_of(const json& ship, const char* key, std::size_t longest, std::string& out) {
    const auto at = ship.find(key);
    if (at == ship.end())
        return core::tr("viewer_json.needed", {key});
    if (!at->is_string() || at->get<std::string>().empty() ||
        at->get<std::string>().size() > longest || !printable(at->get<std::string>()))
        return core::tr("viewer_json.must_1_printable_letters", {key, std::to_string(longest)});
    out = at->get<std::string>();
    return {};
}

} // namespace

core::result<viewer_list> read_viewer_json(std::string_view text, const std::string& where) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(
            bad(where, core::tr("viewer_json.not_json", {core::json_fault_note(text)})));
    if (!in.is_object())
        return std::unexpected(bad(where, core::tr("viewer_json.must_object")));
    for (const auto& [key, value] : in.items())
        if (key != "pitch" && key != "ships" && key != "space" && key != "shape" && key != "loop" &&
            key != "hand")
            return std::unexpected(bad(where, core::tr("viewer_json.not_key_viewers_list", {key})));
    viewer_list out;
    int pitch = 0;
    if (const auto why = number_of(in, "pitch", 0, 65535, pitch); !why.empty())
        return std::unexpected(bad(where, why));
    out.pitch = static_cast<std::uint16_t>(pitch);
    if (const auto at = in.find("space"); at != in.end()) {
        const auto fits = [](const json& v) {
            return v.is_number_integer() && v.get<long long>() >= 16 && v.get<long long>() <= 4096;
        };
        if (!at->is_array() || at->size() != 2 || !fits((*at)[0]) || !fits((*at)[1]))
            return std::unexpected(
                bad(where, core::tr("viewer_json.space_must_two_whole_numbers")));
        out.space.width = (*at)[0].get<int>();
        out.space.height = (*at)[1].get<int>();
    }
    if (const auto at = in.find("shape"); at != in.end()) {
        if (!at->is_string() ||
            (at->get<std::string>() != "tall" && at->get<std::string>() != "square"))
            return std::unexpected(bad(where, core::tr("viewer_json.shape_must_tall_square")));
        out.space.shape = at->get<std::string>() == "square"
                              ? core::layout_space::pixel_shape::square
                              : core::layout_space::pixel_shape::tall;
    }
    if (const auto at = in.find("loop"); at != in.end()) {
        if (!at->is_boolean())
            return std::unexpected(bad(where, core::tr("viewer_json.loop_must_true_false")));
        out.loop = at->get<bool>();
    }
    if (const auto at = in.find("hand"); at != in.end()) {
        if (!at->is_boolean())
            return std::unexpected(bad(where, core::tr("viewer_json.hand_must_true_false")));
        out.hand = at->get<bool>();
    }
    const auto places = in.find("ships");
    if (places == in.end())
        return out;
    if (!places->is_array() || places->size() > viewer_most_places)
        return std::unexpected(bad(where, core::tr("viewer_json.ships_must_list_most_64")));
    for (std::size_t p = 0; p < places->size(); ++p) {
        const auto here = core::tr("viewer_json.ships_list", {std::to_string(p)});
        const auto& list = (*places)[p];
        if (!list.is_array() || list.size() > viewer_most_ships)
            return std::unexpected(
                bad(where, core::tr("viewer_json.must_list_most_64_ships", {here})));
        auto& shown = out.species.emplace_back();
        for (std::size_t i = 0; i < list.size(); ++i) {
            const auto ship_at = here + " ship " + std::to_string(i);
            const auto& ship = list[i];
            if (!ship.is_object())
                return std::unexpected(
                    bad(where, core::tr("viewer_json.must_object_2", {ship_at})));
            for (const auto& [key, value] : ship.items())
                if (key != "model" && key != "name" && key != "about" && key != "distance")
                    return std::unexpected(
                        bad(where, core::tr("viewer_json.not_key_ship", {ship_at, key})));
            if (!ship.contains("model"))
                return std::unexpected(bad(where, core::tr("viewer_json.model_needed", {ship_at})));
            screens::ship_view_screen::shot made;
            if (const auto why = number_of(ship, "model", 0, 127, made.model); !why.empty())
                return std::unexpected(bad(where, ship_at + ": " + why));
            if (const auto why = number_of(ship, "distance", 1, 16383, made.distance); !why.empty())
                return std::unexpected(bad(where, ship_at + ": " + why));
            if (const auto why = words_of(ship, "name", viewer_longest_name, made.name);
                !why.empty())
                return std::unexpected(bad(where, ship_at + ": " + why));
            if (const auto why = words_of(ship, "about", viewer_longest_about, made.about);
                !why.empty())
                return std::unexpected(bad(where, ship_at + ": " + why));
            shown.push_back(std::move(made));
        }
    }
    return out;
}

} // namespace starspeed::games::supply
