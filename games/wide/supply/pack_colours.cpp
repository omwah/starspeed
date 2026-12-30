#include "games/wide/supply/pack_colours.h"

#include "core/json_fault.h"
#include "core/words.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

namespace starspeed::games::supply {

namespace {

using json = nlohmann::ordered_json; // (colours keep the file's order)

/// A name begins with a letter, so that it is never taken for a number.
bool colour_name(std::string_view name) {
    const auto plain = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-';
    };
    return !name.empty() && std::isalpha(static_cast<unsigned char>(name.front())) != 0 &&
           std::ranges::all_of(name, plain);
}

bool whole(const json& v, int low, int high) {
    return v.is_number_integer() && v >= low && v <= high;
}

std::optional<content::rgb> rgb_of(const json& v) {
    if (!v.is_array() || v.size() != 3 ||
        !std::ranges::all_of(v, [](const json& n) { return whole(n, 0, 255); }))
        return std::nullopt;
    return content::rgb{v[0].get<std::uint8_t>(), v[1].get<std::uint8_t>(),
                        v[2].get<std::uint8_t>()};
}

} // namespace

const pack_colour* pack_colours::find(std::string_view name) const {
    const auto found = std::ranges::find(colours, name, &pack_colour::name);
    return found == colours.end() ? nullptr : &*found;
}

core::result<pack_colours> read_pack_colours(std::string_view text, const std::string& where) {
    const auto bad = [&where](const std::string& place, const std::string& what) {
        return core::fail(core::errc::invalid,
                          where + (place.empty() ? "" : " '" + place + "'") + ": " + what);
    };
    // (A name given twice would silently be the last one.)
    std::set<std::string> names;
    std::string twice;
    const auto in = json::parse(
        text,
        [&](int depth, json::parse_event_t event, json& parsed) {
            if (event == json::parse_event_t::key && depth == 2)
                if (const auto name = parsed.get<std::string>();
                    !names.insert(name).second && twice.empty())
                    twice = name;
            return true;
        },
        false);
    if (in.is_discarded())
        return bad("", core::tr("pack_colours.not_json", {core::json_fault_note(text)}));
    if (!in.is_object() || in.size() != 1 || !in.contains("named_colours") ||
        !in.at("named_colours").is_object())
        return bad("", core::tr("pack_colours.must_hold_colours"));
    if (!twice.empty())
        return bad(twice, core::tr("pack_colours.name_twice"));
    pack_colours out;
    std::array<const pack_colour*, 256> taken_by{};
    for (const auto& [name, given] : in.at("named_colours").items()) {
        if (!colour_name(name))
            return bad(name, core::tr("pack_colours.name_must"));
        pack_colour one;
        one.name = name;
        const bool with_entry = given.is_object();
        if (with_entry)
            for (const auto& [key, value] : given.items())
                if (key != "rgb" && key != "entry")
                    return bad(name, core::tr("pack_colours.not_key", {key}));
        const auto rgb = with_entry
                             ? (given.contains("rgb") ? rgb_of(given.at("rgb")) : std::nullopt)
                             : rgb_of(given);
        if (!rgb)
            return bad(name, core::tr("pack_colours.colour_must"));
        one.colour = *rgb;
        if (with_entry && given.contains("entry")) {
            if (!whole(given.at("entry"), 1, 255))
                return bad(name, core::tr("pack_colours.entry_must"));
            one.entry = given.at("entry").get<int>();
        }
        out.colours.push_back(std::move(one));
    }
    // (Two names may share an entry only as two names of one colour.)
    for (const auto& one : out.colours) {
        if (!one.entry)
            continue;
        auto& holder = taken_by[static_cast<std::size_t>(*one.entry)];
        if (holder && holder->colour != one.colour)
            return bad(one.name, core::tr("pack_colours.entry_taken",
                                          {std::to_string(*one.entry), holder->name}));
        holder = &one;
    }
    return out;
}

core::result<std::optional<pack_colours>> pack_colours_in(const vfs::vfs& files) {
    if (!files.exists(colours_file))
        return std::nullopt;
    const auto bytes = files.read(colours_file);
    if (!bytes)
        return std::unexpected(bytes.error());
    auto read = read_pack_colours(
        std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()),
        colours_file);
    if (!read)
        return std::unexpected(read.error());
    return std::move(*read);
}

core::result<ui::colour_names> colour_names_in(const vfs::vfs& files) {
    const auto colours = pack_colours_in(files);
    if (!colours)
        return std::unexpected(colours.error());
    ui::colour_names out;
    if (*colours)
        for (const auto& one : (*colours)->colours)
            out.emplace(one.name, one.colour);
    return out;
}

} // namespace starspeed::games::supply
