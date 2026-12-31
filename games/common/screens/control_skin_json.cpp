#include "games/common/screens/control_skin_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <map>
#include <nlohmann/json.hpp>
#include <span>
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
               ? core::tr("control_skin_json.there_nothing_called_here", {std::string(key)})
               : core::tr("control_skin_json.there_value_without_name_here", {std::string(number)});
}

} // namespace

bool known_keys(sequence::json_reader& reader, const json& in,
                std::initializer_list<std::string_view> known, const std::string& where) {
    std::string all;
    for (const auto key : known)
        all += (all.empty() ? "'" : ", '") + std::string(key) + "'";
    if (!in.is_object())
        return reader.fail(where, core::tr("control_skin_json.must_object_which_may_have", {all}));
    for (const auto& [key, value] : in.items())
        if (std::ranges::find(known, std::string_view(key)) == known.end())
            return reader.fail(where, core::tr("control_skin_json.what_there_may",
                                               {not_here(key), all, std::string(*known.begin())}));
    return true;
}

bool read_control_picture(sequence::json_reader& in, const sequence::picture_source& from,
                          const json& at, std::string_view key,
                          std::shared_ptr<const content::image>& out, const std::string& where,
                          picture_wanted wanted) {
    std::string name;
    if (!in.words(at, key, name, where, false, true))
        return false;
    if (name.empty())
        return true;
    out = from(name);
    const bool full = out && out->format == content::pixel_format::rgba8;
    const bool palette = out && !full && out->pal;
    if ((palette && wanted != picture_wanted::full_colour) ||
        (full && wanted != picture_wanted::palette))
        return true;
    const std::string said(key);
    return in.fail(where,
                   wanted == picture_wanted::palette
                       ? core::tr("control_skin_json.names_pictures_png_which_not", {said, name})
                   : wanted == picture_wanted::full_colour
                       ? core::tr("control_skin_json.names_picture_not_full_colour", {said, name})
                       : core::tr("control_skin_json.names_picture_cannot_shown", {said, name}),
                   picture_fault);
}

bool read_control_cut(sequence::json_reader& in, const json& at, render::rect& out,
                      const std::string& where) {
    const auto found = at.find("cut");
    if (found == at.end() || !found->is_array() || found->size() != 4)
        return in.fail(where, core::tr("control_skin_json.cut_must_list_four_numbers"));
    for (const auto& v : *found)
        if (!sequence::whole_between(v, 0, 4096))
            return in.fail(where, core::tr("control_skin_json.each_four_numbers_cut_must"));
    out = {(*found)[0].get<int>(), (*found)[1].get<int>(), (*found)[2].get<int>(),
           (*found)[3].get<int>()};
    return true;
}

bool inside(const content::image& sheet, const render::rect& cut) {
    return cut.w >= 1 && cut.h >= 1 && cut.x >= 0 && cut.y >= 0 && cut.x <= sheet.width - cut.w &&
           cut.y <= sheet.height - cut.h;
}

std::shared_ptr<const content::image> cut_out(const content::image& sheet,
                                              const render::rect& cut) {
    if (!inside(sheet, cut) || sheet.format != content::pixel_format::indexed8)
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
        return core::fail(core::errc::invalid, core::tr("control_skin_json.skin_files_name_has_1"));
    const std::string path = control_skin_path(name);
    const auto bytes = files(path);
    if (!bytes)
        return core::fail(core::errc::not_found,
                          core::tr("control_skin_json.game_has_no_skin_file", {path}));
    const std::string text(bytes->begin(), bytes->end());
    auto doc = json::parse(text, nullptr, false);
    if (doc.is_discarded())
        return core::fail(core::errc::bad_format, core::tr("control_skin_json.not_json",
                                                           {path, core::json_fault_note(text)}));
    return doc;
}

void look_places::put(const content::image& palette) {
    found.emplace(palette.pal.value_or(content::palette{}));
    for (int i = 1; i < 256; ++i)
        if (i < palette.pal_first || i > palette.pal_last)
            found->leave(i); // (the picture's palette does not put them up)
    found->keep(used);
    std::vector<int*> each;
    for (int& colour : wanted)
        each.push_back(&colour);
    found->place(each);
}

void look_places::draw_as_they_are(const content::image& palette) {
    seen = palette.pal.value_or(content::palette{});
    // (Where the picture's palette does not put them up, the toolkit's are there.)
    const auto toolkit = ui::toolkit_colours();
    for (std::size_t i = 0; i < toolkit.size(); ++i)
        if (const int entry = 240 + static_cast<int>(i);
            entry < palette.pal_first || entry > palette.pal_last)
            seen->colors[static_cast<std::size_t>(entry)] = toolkit[i];
}

int look_places::entry(int colour) {
    if (found)
        return found->entry(colour);
    if (!ui::is_own_colour(colour)) {
        if (colour > 0)
            used.set(static_cast<std::size_t>(colour));
        return colour;
    }
    wanted.push_back(colour);
    return seen ? colour : 0;
}

namespace {

/// What each palette entry of a picture is drawn as: an entry, or a colour as it is.
using tint_map = std::array<int, 256>;

bool no_such_colour(sequence::json_reader& in, const std::string& name, const std::string& where) {
    return in.fail(where, core::tr("control_skin_json.colour_palette_entry_from_0",
                                   {(entry_number(name).empty()
                                         ? core::tr("control_skin_json.not_colour_theme", {name})
                                         : not_here(name))}));
}

/// The colour the pack gives the name `key` holds, if it holds one of those.
std::optional<content::rgb> pack_colour(const sequence::json_reader& in, const json& at,
                                        std::string_view key) {
    const auto found = at.find(key);
    if (found == at.end() || !found->is_string() || !in.colour_names())
        return std::nullopt;
    const auto named = in.colour_names()->find(found->get<std::string>());
    return named == in.colour_names()->end() ? std::nullopt : std::optional(named->second);
}

/// A colour by itself, no name of the theme's: an entry of the palette, -1 for none, or a colour
/// that is put in one (red, green and blue, or a name of the pack's).
bool read_plain_colour(sequence::json_reader& in, const json& at, std::string_view key,
                       look_places* places, int& out, const std::string& where) {
    const auto found = at.find(key);
    if (found != at.end() && found->is_string()) {
        const auto named = pack_colour(in, at, key);
        if (!named)
            return no_such_colour(in, found->get<std::string>(), where);
        out = ui::own_colour(*named);
    } else if (!in.colour(at, key, out, where, -1)) {
        return false;
    }
    if (places)
        out = places->entry(out);
    else if (ui::is_own_colour(out))
        return in.fail(where,
                       core::tr("control_skin_json.colour_needs_palette", {std::string(key)}));
    return true;
}

/// A colour: one by itself, or the name of one of the theme's (which goes before the pack's).
bool read_colour(sequence::json_reader& in, const json& at, std::string_view key,
                 const ui::control_theme& theme, look_places* places, int& out,
                 const std::string& where) {
    if (const auto found = at.find(key); found != at.end() && found->is_string())
        if (const auto named = theme.find(found->get<std::string>()); named != theme.end()) {
            out = named->second;
            return true;
        }
    return read_plain_colour(in, at, key, places, out, where);
}

/// A `theme`, over what `out` holds.
bool read_theme(sequence::json_reader& in, const json& at, look_places* places,
                ui::control_theme& out, const std::string& where) {
    const auto theme = at.find("theme");
    if (theme == at.end())
        return true;
    if (!theme->is_object())
        return in.fail(where, core::tr("control_skin_json.theme_must_object_colours_their"));
    const std::string inside = where.empty() ? "theme" : where + ".theme";
    for (const auto& [name, value] : theme->items()) {
        const auto named = out.find(name);
        if (named == out.end())
            return no_such_colour(in, name, inside);
        if (!read_plain_colour(in, *theme, name, places, named->second, inside))
            return false;
        if (named->second < 0 && ui::always_drawn(name))
            return in.fail(inside,
                           core::tr("control_skin_json.cannot_1_always_drawn_give", {name}));
    }
    return true;
}

/// A `tint`: which colour of the theme each colour of a picture is drawn in.
bool read_tint(sequence::json_reader& in, const json& at, const ui::control_theme& theme,
               look_places* places, tint_map& out, const std::string& where) {
    for (int i = 0; i < 256; ++i)
        out[static_cast<std::size_t>(i)] = i;
    const auto tint = at.find("tint");
    if (tint == at.end())
        return true;
    if (!tint->is_object())
        return in.fail(where, core::tr("control_skin_json.tint_must_object_gives_palette"));
    for (const auto& [entry, value] : tint->items()) {
        int from = 0, to = 0;
        const auto [end, error] = std::from_chars(entry.data(), entry.data() + entry.size(), from);
        if (error != std::errc{} || end != entry.data() + entry.size() || from < 1 || from > 255)
            return in.fail(where + ".tint",
                           core::tr("control_skin_json.not_palette_entry_tint_whole", {entry}));
        if (!read_colour(in, *tint, entry, theme, places, to, where + ".tint"))
            return false;
        out[static_cast<std::size_t>(from)] = std::max(to, 0);
    }
    return true;
}

/// Tints `pictures`, all of them palette pictures. Where one is then drawn in a colour that is no
/// entry they are all made full colour, their entries as they are seen in `places`.
void put_tint(std::span<content::image> pictures, const tint_map& tint, const look_places* places) {
    const bool full = places && places->seen &&
                      std::ranges::any_of(pictures, [&tint](const content::image& picture) {
                          return std::ranges::any_of(picture.pixels, [&tint](std::uint8_t p) {
                              return ui::is_own_colour(tint[p]);
                          });
                      });
    for (auto& picture : pictures) {
        if (!full) {
            for (auto& p : picture.pixels)
                p = static_cast<std::uint8_t>(tint[p]);
            continue;
        }
        content::image made;
        made.width = picture.width, made.height = picture.height;
        made.format = content::pixel_format::rgba8;
        made.pixels.reserve(picture.pixels.size() * 4);
        for (const auto p : picture.pixels) {
            const int colour = tint[p]; // (entry 0 is clear)
            const auto c = colour ? ui::rgb_in(*places->seen, colour) : content::rgb{};
            const std::uint8_t alpha = colour ? 255 : 0;
            made.pixels.insert(made.pixels.end(), {c.r, c.g, c.b, alpha});
        }
        picture = std::move(made);
    }
}

/// The `tint` of a picture in full colour: what each pixel's red, green, blue and alpha is
/// multiplied by, in 255ths. It is one colour: `[red, green, blue]`, an entry of the page's palette
/// (`palette`), a name of the theme's or one of the pack's; -1 leaves the picture clear, as it
/// leaves a palette picture's entry.
bool read_shade(sequence::json_reader& in, const json& at, const ui::control_theme& theme,
                look_places* places, const content::palette* palette,
                std::array<std::uint8_t, 4>& out, const std::string& where) {
    out.fill(255);
    const auto tint = at.find("tint");
    if (tint == at.end())
        return true;
    if (tint->is_array()) {
        if (tint->size() != 3 || !std::ranges::all_of(*tint, [](const json& part) {
                return sequence::whole_between(part, 0, 255);
            }))
            return in.fail(where, core::tr("control_skin_json.tint_full_colour_one"));
        for (std::size_t i = 0; i < 3; ++i)
            out[i] = (*tint)[i].get<std::uint8_t>();
        return true;
    }
    if (!tint->is_string() && !sequence::whole_between(*tint, -1, 255))
        return in.fail(where, core::tr("control_skin_json.tint_full_colour_one"));
    if (tint->is_string() && !theme.contains(tint->get<std::string>()))
        if (const auto named = pack_colour(in, at, "tint")) {
            out = {named->r, named->g, named->b, 255};
            return true;
        }
    int entry = 0;
    if (!read_colour(in, at, "tint", theme, places, entry, where))
        return false;
    if (entry < 0) {
        out.fill(0);
        return true;
    }
    if (!palette)
        return in.fail(where, core::tr("control_skin_json.tint_needs_palette"));
    if (places && places->found)
        palette = &places->found->palette();
    else if (places && places->seen)
        palette = &*places->seen;
    const auto c = ui::rgb_in(*palette, entry);
    out = {c.r, c.g, c.b, 255};
    return true;
}

void put_shade(content::image& picture, const std::array<std::uint8_t, 4>& shade) {
    for (std::size_t i = 0; i < picture.pixels.size(); ++i)
        picture.pixels[i] =
            static_cast<std::uint8_t>((picture.pixels[i] * shade[i % 4] + 127) / 255);
}

bool read_state(sequence::json_reader& in, const sequence::picture_source& from, const json& at,
                const ui::control_theme& theme, look_places* places,
                const content::palette* palette, ui::state_look& out, const std::string& where) {
    if (!known_keys(in, at, {"text", "fill", "frame", "mark", "picture", "cut", "border", "tint"},
                    where))
        return false;
    for (const auto& [key, to] : {std::pair{"text", &out.text}, std::pair{"fill", &out.fill},
                                  std::pair{"frame", &out.frame}, std::pair{"mark", &out.mark}}) {
        if (!at.contains(key))
            continue;
        int colour = 0;
        if (!read_colour(in, at, key, theme, places, colour, where))
            return false;
        if (colour < 0 && std::string_view(key) == "text")
            return in.fail(where, core::tr("control_skin_json.text_cannot_1_words_always"));
        *to = colour;
    }
    std::shared_ptr<const content::image> sheet;
    if (!read_control_picture(in, from, at, "picture", sheet, where, picture_wanted::any))
        return false;
    if (sheet) {
        const bool full = sheet->format == content::pixel_format::rgba8;
        render::rect cut{};
        int border = 1;
        tint_map tint{};
        std::array<std::uint8_t, 4> shade{};
        if (!read_control_cut(in, at, cut, where) ||
            !in.number(at, "border", 1, 64, border, where) ||
            !(full ? read_shade(in, at, theme, places, palette, shade, where)
                   : read_tint(in, at, theme, places, tint, where)))
            return false;
        const auto parts = ui::cut_stretched(*sheet, cut, border);
        if (!parts)
            return in.fail(where, core::tr("control_skin_json.cut_does_not_fit_must"));
        // (The parts alone are tinted: a sheet is far larger than what is cut of it.)
        auto drawn = std::make_shared<ui::stretched_picture>(*parts);
        if (full)
            for (auto& part : drawn->parts)
                put_shade(part, shade);
        else
            put_tint(drawn->parts, tint, places);
        if (places && !places->found)
            for (const auto& part : drawn->parts)
                places->used |= ui::entries_used(part);
        out.picture = std::move(drawn);
    }
    return true;
}

} // namespace

bool read_controls_look(sequence::json_reader& in, const sequence::picture_source& from,
                        const json& at, const look_colours& colours, controls_look& out,
                        const std::string& where, bool named) {
    if (!known_keys(in, at,
                    {"name", "row", "pad", "gap", "clear", "backdrop", "full_colour", "tint",
                     "theme", "scheme", "toggles", "looks"},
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
        return in.fail(where, core::tr("control_skin_json.scheme", {ui::no_such_scheme(scheme)}));
    out.scheme = scheme;
    const bool own = scheme == ui::default_scheme; // (which leaves a skin the colours it has)
    if (!own && !colours.palette)
        return in.fail(where, core::tr("control_skin_json.colour_scheme_found_pages_palette"));
    const bool as_they_are = colours.places && colours.places->seen;
    const auto theme_of = [&](std::string_view of) {
        return as_they_are ? ui::theme_as_it_is({.name = std::string(of)})
                           : ui::scheme_theme(of, *colours.palette);
    };
    auto theme = colours.find_default && colours.palette ? theme_of(ui::default_scheme)
                                                         : ui::default_theme();
    if (!read_theme(in, at, colours.places, theme, where))
        return false;
    if (!own)
        theme = theme_of(scheme);
    // (The file's over all: the one place a pack changes every skin.)
    if (colours.over && !read_theme(in, *colours.over, colours.places, theme, colours.over_name))
        return false;
    if (colours.places && !colours.places->found && !as_they_are)
        for (const auto& [name, entry] : theme)
            colours.places->entry(entry);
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
            return in.fail(of_where,
                           core::tr("control_skin_json.toggles", {ui::no_such_toggle_style(name)}));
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
        (at.contains("clear") &&
         !read_colour(in, at, "clear", theme, colours.places, out.clear, where)) ||
        !read_tint(in, at, theme, colours.places, tint, where) ||
        !read_control_picture(in, from, at, "backdrop", out.backdrop, where, picture_wanted::any) ||
        !read_control_picture(in, from, at, "full_colour", out.view, where,
                              picture_wanted::full_colour))
        return false;
    // (A backdrop in full colour is seen as `full_colour` is, with no palette picture under it.)
    if (out.backdrop && out.backdrop->format == content::pixel_format::rgba8) {
        auto full = std::exchange(out.backdrop, nullptr);
        if (!out.view)
            out.view = std::move(full);
    }
    if (out.clear < 0)
        return in.fail(where, core::tr("control_skin_json.clear_cannot_1_page_always"));
    if (out.backdrop) {
        auto drawn = std::make_shared<content::image>(*out.backdrop);
        put_tint({drawn.get(), 1}, tint, colours.places);
        if (colours.places && !colours.places->found)
            colours.places->used |= ui::entries_used(*drawn);
        out.backdrop = std::move(drawn);
    }
    const auto looks = at.find("looks");
    if (looks == at.end())
        return true;
    if (!looks->is_object())
        return in.fail(where, core::tr("control_skin_json.looks_must_object_looks_names"));
    for (const auto& [name, look] : looks->items()) {
        const std::string at_look = where + ".looks." + name;
        if (std::ranges::find(ui::look_parts(), std::string_view(name)) == ui::look_parts().end()) {
            std::string all;
            for (const auto part : ui::look_parts())
                all += (all.empty() ? "" : ", ") + std::string(part);
            return in.fail(
                where + ".looks",
                core::tr("control_skin_json.parts_look_can_given",
                         {(entry_number(name).empty()
                               ? core::tr("control_skin_json.no_control_has_part_called", {name})
                               : not_here(name)),
                          all}));
        }
        if (!known_keys(in, look, {"normal", "focused", "held", "greyed"}, at_look))
            return false;
        constexpr const char* states[] = {"normal", "focused", "held", "greyed"};
        auto& kept = out.looks.looks[name];
        for (std::size_t i = 0; i < ui::control_states; ++i)
            if (look.contains(states[i]) &&
                !read_state(in, from, look.at(states[i]), theme, colours.places, colours.palette,
                            kept[i], at_look + "." + states[i]))
                return false;
    }
    return true;
}

} // namespace starspeed::games::screens
