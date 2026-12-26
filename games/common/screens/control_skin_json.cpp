#include "games/common/screens/control_skin_json.h"

#include "core/json_fault.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/control_schemes.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <map>
#include <nlohmann/json.hpp>
#include <utility>

namespace starspeed::games::screens {

using nlohmann::json;

std::string_view entry_number(std::string_view key) {
    if (key.size() < 2 || key[0] != '#' ||
        !std::ranges::all_of(key.substr(1), [](char c) { return c >= '0' && c <= '9'; }))
        return {};
    return key.substr(1);
}

namespace {

/// That there is nothing called `key` here: a script's table gives an entry with no name one of
/// its number, which is told as such.
std::string not_here(std::string_view key) {
    const auto number = entry_number(key);
    return number.empty()
               ? "there is nothing called '" + std::string(key) + "' here"
               : "there is a value without a name here, the entry " + std::string(number);
}

} // namespace

bool known_keys(sequence::json_reader& reader, const json& in,
                std::initializer_list<std::string_view> known, const std::string& where) {
    std::string all;
    for (const auto key : known)
        all += (all.empty() ? "'" : ", '") + std::string(key) + "'";
    if (!in.is_object())
        return reader.fail(where, "this must be an object, which may have " + all + ".");
    for (const auto& [key, value] : in.items())
        if (std::ranges::find(known, std::string_view(key)) == known.end())
            return reader.fail(where, not_here(key) + ". What there may be is " + all +
                                          ", for example {" + std::string(*known.begin()) +
                                          " = ...}.");
    return true;
}

bool read_control_picture(sequence::json_reader& in, const sequence::picture_source& from,
                          const json& at, std::string_view key,
                          std::shared_ptr<const content::image>& out, const std::string& where) {
    std::string name;
    if (!in.words(at, key, name, where, false, true))
        return false;
    if (name.empty())
        return true;
    out = from(name);
    if (!out || out->format != content::pixel_format::indexed8 || !out->pal)
        return in.fail(where, "'" + std::string(key) + "' names pictures/" + name +
                                  ".png, which is not there or is not a picture with a palette. "
                                  "Give the name of an indexed PNG file of pictures/ without its "
                                  "ending, for example \"frame\".");
    return true;
}

bool read_control_cut(sequence::json_reader& in, const json& at, render::rect& out,
                      const std::string& where) {
    const auto found = at.find("cut");
    if (found == at.end() || !found->is_array() || found->size() != 4)
        return in.fail(where,
                       "'cut' must be a list of four numbers, the x, y, width and height of a "
                       "part of the picture, for example [0, 0, 16, 16].");
    for (const auto& v : *found)
        if (!sequence::whole_between(v, 0, 4096))
            return in.fail(where,
                           "each of the four numbers of 'cut' must be a whole number from 0 to "
                           "4096, for example [0, 0, 16, 16].");
    out = {(*found)[0].get<int>(), (*found)[1].get<int>(), (*found)[2].get<int>(),
           (*found)[3].get<int>()};
    return true;
}

std::shared_ptr<const content::image> cut_out(const content::image& sheet,
                                              const render::rect& cut) {
    if (cut.w < 1 || cut.h < 1 || cut.x < 0 || cut.y < 0 || cut.x > sheet.width - cut.w ||
        cut.y > sheet.height - cut.h)
        return nullptr;
    auto part = std::make_shared<content::image>();
    part->width = cut.w, part->height = cut.h;
    for (int y = cut.y; y < cut.y + cut.h; ++y) {
        const auto* row = sheet.pixels.data() + static_cast<std::size_t>(y) * sheet.width + cut.x;
        part->pixels.insert(part->pixels.end(), row, row + cut.w);
    }
    return part;
}

sequence::picture_source once_each(sequence::picture_source from) {
    using held = std::map<std::string, std::shared_ptr<const content::image>, std::less<>>;
    return [from = std::move(from), read = std::make_shared<held>()](
               std::string_view name) -> std::shared_ptr<const content::image> {
        if (const auto at = read->find(name); at != read->end())
            return at->second;
        return read->emplace(std::string(name), from(name)).first->second;
    };
}

std::string control_skin_path(std::string_view name) {
    return "layouts/control_skins/" + std::string(name) + ".json";
}

core::result<json> read_control_skin_file(const control_files& files, std::string_view name) {
    if (!sequence::plain_name(name))
        return core::fail(
            core::errc::invalid,
            "a skin file's name has 1 to 64 letters, digits, '-' and '_', for example "
            "\"pictures\" for the file layouts/control_skins/pictures.json.");
    const std::string path = control_skin_path(name);
    const auto bytes = files(path);
    if (!bytes)
        return core::fail(core::errc::not_found, "the game has no skin file " + path + ".");
    const std::string text(bytes->begin(), bytes->end());
    auto doc = json::parse(text, nullptr, false);
    if (doc.is_discarded())
        return core::fail(core::errc::bad_format,
                          path + ": is not JSON" + core::json_fault_note(text));
    return doc;
}

namespace {

/// What each palette entry of a picture is drawn as.
using tint_map = std::array<std::uint8_t, 256>;

bool no_such_colour(sequence::json_reader& in, const std::string& name, const std::string& where) {
    return in.fail(where,
                   (entry_number(name).empty() ? "'" + name + "' is not a colour of the theme"
                                               : not_here(name)) +
                       ". A colour is a palette entry from 0 "
                       "to 255, -1 for one that is not drawn, or a name such as "
                       "\"button\", \"panel_edge\" or \"text\".");
}

/// A colour: an entry of the palette, -1 for none, or the name of one of the theme's.
bool read_colour(sequence::json_reader& in, const json& at, std::string_view key,
                 const ui::control_theme& theme, int& out, const std::string& where) {
    const auto found = at.find(key);
    if (found == at.end() || !found->is_string())
        return in.number(at, key, -1, 255, out, where);
    const auto name = found->get<std::string>();
    const auto named = theme.find(name);
    if (named == theme.end())
        return no_such_colour(in, name, where);
    out = named->second;
    return true;
}

/// A `theme`, over what `out` holds.
bool read_theme(sequence::json_reader& in, const json& at, ui::control_theme& out,
                const std::string& where) {
    const auto theme = at.find("theme");
    if (theme == at.end())
        return true;
    if (!theme->is_object())
        return in.fail(where, "'theme' must be an object of colours by their names, for example "
                              "{\"button\": 236, \"focus_edge\": 233}.");
    const std::string inside = where.empty() ? "theme" : where + ".theme";
    for (const auto& [name, value] : theme->items()) {
        const auto named = out.find(name);
        if (named == out.end())
            return no_such_colour(in, name, inside);
        if (!in.number(*theme, name, -1, 255, named->second, inside))
            return false;
        if (named->second < 0 && ui::always_drawn(name))
            return in.fail(inside, "'" + name +
                                       "' cannot be -1, as it is always drawn: give a palette "
                                       "entry from 0 to 255, for example \"" +
                                       name + "\": 224.");
    }
    return true;
}

/// A `tint`: which colour of the theme each colour of a picture is drawn in.
bool read_tint(sequence::json_reader& in, const json& at, const ui::control_theme& theme,
               tint_map& out, const std::string& where) {
    for (int i = 0; i < 256; ++i)
        out[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    const auto tint = at.find("tint");
    if (tint == at.end())
        return true;
    if (!tint->is_object())
        return in.fail(where, "'tint' must be an object that gives, for a palette entry of the "
                              "picture, the colour it is drawn in, for example {\"216\": "
                              "\"panel\"}.");
    for (const auto& [entry, value] : tint->items()) {
        int from = 0, to = 0;
        const auto [end, error] = std::from_chars(entry.data(), entry.data() + entry.size(), from);
        if (error != std::errc{} || end != entry.data() + entry.size() || from < 1 || from > 255)
            return in.fail(where + ".tint", "'" + entry +
                                                "' is not a palette entry: a 'tint' is by whole "
                                                "numbers from 1 to 255, for example {\"216\": "
                                                "\"panel\"}.");
        if (!read_colour(in, *tint, entry, theme, to, where + ".tint"))
            return false;
        out[static_cast<std::size_t>(from)] = static_cast<std::uint8_t>(std::max(to, 0));
    }
    return true;
}

void put_tint(content::image& picture, const tint_map& tint) {
    for (auto& p : picture.pixels)
        p = tint[p];
}

bool read_state(sequence::json_reader& in, const sequence::picture_source& from, const json& at,
                const ui::control_theme& theme, ui::state_look& out, const std::string& where) {
    if (!known_keys(in, at, {"text", "fill", "frame", "mark", "picture", "cut", "border", "tint"},
                    where))
        return false;
    for (const auto& [key, to] : {std::pair{"text", &out.text}, std::pair{"fill", &out.fill},
                                  std::pair{"frame", &out.frame}, std::pair{"mark", &out.mark}}) {
        if (!at.contains(key))
            continue;
        int colour = 0;
        if (!read_colour(in, at, key, theme, colour, where))
            return false;
        if (colour < 0 && std::string_view(key) == "text")
            return in.fail(where, "'text' cannot be -1, as words are always drawn: give a palette "
                                  "entry from 0 to 255, or the name of a colour of the theme.");
        *to = colour;
    }
    std::shared_ptr<const content::image> sheet;
    if (!read_control_picture(in, from, at, "picture", sheet, where))
        return false;
    if (sheet) {
        render::rect cut{};
        int border = 1;
        tint_map tint{};
        if (!read_control_cut(in, at, cut, where) ||
            !in.number(at, "border", 1, 64, border, where) ||
            !read_tint(in, at, theme, tint, where))
            return false;
        const auto parts = ui::cut_stretched(*sheet, cut, border);
        if (!parts)
            return in.fail(
                where, "the 'cut' does not fit: it must lie inside the picture, and be wider and "
                       "higher than twice the 'border'.");
        // (The parts alone are tinted: a sheet is far larger than what is cut of it.)
        auto drawn = std::make_shared<ui::stretched_picture>(*parts);
        for (auto& part : drawn->parts)
            put_tint(part, tint);
        out.picture = std::move(drawn);
    }
    return true;
}

} // namespace

bool read_controls_look(sequence::json_reader& in, const sequence::picture_source& from,
                        const json& at, const look_colours& colours, controls_look& out,
                        const std::string& where, bool named) {
    if (!known_keys(in, at,
                    {"name", "row", "pad", "gap", "clear", "backdrop", "tint", "theme", "scheme",
                     "toggles", "looks"},
                    where))
        return false;
    std::string scheme;
    if (!in.words(at, "scheme", scheme, where))
        return false;
    if (!colours.scheme.empty())
        scheme = colours.scheme;
    if (scheme.empty())
        scheme = ui::default_scheme;
    if (ui::scheme_index(scheme) < 0)
        return in.fail(where, "'scheme': " + ui::no_such_scheme(scheme));
    out.scheme = scheme;
    const bool own = scheme == ui::default_scheme; // (which leaves a skin the colours it has)
    if (!own && !colours.palette)
        return in.fail(where, "a colour scheme is found in the page's palette: give 'palette' the "
                              "name of a picture of pictures/, for example \"frame\".");
    auto theme = colours.find_default && colours.palette
                     ? ui::scheme_theme(ui::default_scheme, *colours.palette)
                     : ui::default_theme();
    if (!read_theme(in, at, theme, where))
        return false;
    if (!own)
        theme = ui::scheme_theme(scheme, *colours.palette);
    // (The file's over all: the one place a pack changes every skin.)
    if (colours.over && !read_theme(in, *colours.over, theme, colours.over_name))
        return false;
    out.looks = ui::themed_skin(theme);
    // (The skin's own style, and over it that of the page, as with the colours.)
    const auto style = [&](const json& of, const std::string& of_where) {
        std::string name;
        if (!in.words(of, "toggles", name, of_where))
            return false;
        if (name.empty() && !of.contains("toggles"))
            return true;
        const auto found = ui::toggle_style_of(name);
        if (!found)
            return in.fail(of_where, "'toggles': " + ui::no_such_toggle_style(name));
        out.looks.toggles = *found;
        return true;
    };
    if (!style(at, where) || (colours.over && !style(*colours.over, colours.over_name)))
        return false;
    out.clear = theme.at("background");
    tint_map tint{};
    if (!in.words(at, "name", out.name, where, named) ||
        !in.number(at, "row", 8, 100, out.looks.row, where) ||
        !in.number(at, "pad", 0, 32, out.looks.pad, where) ||
        !in.number(at, "gap", 0, 32, out.looks.gap, where) ||
        (at.contains("clear") && !read_colour(in, at, "clear", theme, out.clear, where)) ||
        !read_tint(in, at, theme, tint, where) ||
        !read_control_picture(in, from, at, "backdrop", out.backdrop, where))
        return false;
    if (out.clear < 0)
        return in.fail(where, "'clear' cannot be -1, as the page always has a ground: give a "
                              "palette entry from 0 to 255, or the name of a colour of the theme.");
    if (out.backdrop) {
        auto drawn = std::make_shared<content::image>(*out.backdrop);
        put_tint(*drawn, tint);
        out.backdrop = std::move(drawn);
    }
    const auto looks = at.find("looks");
    if (looks == at.end())
        return true;
    if (!looks->is_object())
        return in.fail(where, "'looks' must be an object of looks by the names of a control's "
                              "parts, for example {\"button\": {\"normal\": {\"fill\": 219}}}.");
    for (const auto& [name, look] : looks->items()) {
        const std::string at_look = where + ".looks." + name;
        if (std::ranges::find(ui::look_parts(), std::string_view(name)) == ui::look_parts().end()) {
            std::string all;
            for (const auto part : ui::look_parts())
                all += (all.empty() ? "" : ", ") + std::string(part);
            return in.fail(where + ".looks", (entry_number(name).empty()
                                                  ? "no control has a part called '" + name + "'"
                                                  : not_here(name)) +
                                                 ". The parts a look can be given for are " + all +
                                                 ".");
        }
        if (!known_keys(in, look, {"normal", "focused", "held", "greyed"}, at_look))
            return false;
        constexpr const char* states[] = {"normal", "focused", "held", "greyed"};
        auto& kept = out.looks.looks[name];
        for (std::size_t i = 0; i < ui::control_states; ++i)
            if (look.contains(states[i]) && !read_state(in, from, look.at(states[i]), theme,
                                                        kept[i], at_look + "." + states[i]))
                return false;
    }
    return true;
}

} // namespace starspeed::games::screens
