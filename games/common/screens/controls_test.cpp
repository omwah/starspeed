#include "games/common/screens/controls_test.h"

#include "core/json_fault.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <nlohmann/json.hpp>
#include <utility>

namespace starspeed::games::screens {

namespace {

using nlohmann::json;

constexpr const char* file_name = "layouts/controls_test.json";

/// What each palette entry of a picture is drawn as.
using tint_map = std::array<std::uint8_t, 256>;

bool read_picture(sequence::json_reader& in, const sequence::picture_source& from, const json& at,
                  std::string_view key, std::shared_ptr<const content::image>& out,
                  const std::string& where) {
    std::string name;
    if (!in.words(at, key, name, where, false, true))
        return false;
    if (name.empty())
        return true;
    out = from(name);
    if (!out || out->format != content::pixel_format::indexed8 || !out->pal)
        return in.fail(where,
                       "pictures/" + name + ".png is not there, or is not a palette picture");
    return true;
}

bool read_cut(sequence::json_reader& in, const json& at, render::rect& out,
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

/// A colour: an entry of the palette, -1 for none, or the name of one of the theme's.
bool read_colour(sequence::json_reader& in, const json& at, std::string_view key,
                 const ui::control_theme& theme, int& out, const std::string& where) {
    const auto found = at.find(key);
    if (found == at.end() || !found->is_string())
        return in.number(at, key, -1, 255, out, where);
    const auto name = found->get<std::string>();
    const auto named = theme.find(name);
    if (named == theme.end())
        return in.fail(where, "'" + name + "' is not a colour of the theme");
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
        return in.fail(where, "'theme' must be colours by name");
    for (const auto& [name, value] : theme->items()) {
        const auto named = out.find(name);
        if (named == out.end())
            return in.fail(where + ".theme", "'" + name + "' is not a colour of the theme");
        if (!in.number(*theme, name, -1, 255, named->second, where + ".theme"))
            return false;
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
        return in.fail(where, "'tint' must be colours by a picture's palette entry");
    for (const auto& [entry, value] : tint->items()) {
        int from = 0, to = 0;
        const auto [end, error] = std::from_chars(entry.data(), entry.data() + entry.size(), from);
        if (error != std::errc{} || end != entry.data() + entry.size() || from < 1 || from > 255)
            return in.fail(where + ".tint", "'" + entry + "' is not a palette entry from 1 to 255");
        if (!read_colour(in, *tint, entry, theme, to, where + ".tint"))
            return false;
        out[static_cast<std::size_t>(from)] = static_cast<std::uint8_t>(std::max(to, 0));
    }
    return true;
}

std::shared_ptr<const content::image> tinted(const std::shared_ptr<const content::image>& picture,
                                             const tint_map& tint) {
    auto out = std::make_shared<content::image>(*picture);
    for (auto& p : out->pixels)
        p = tint[p];
    return out;
}

bool read_state(sequence::json_reader& in, const sequence::picture_source& from, const json& at,
                const ui::control_theme& theme, ui::state_look& out, const std::string& where) {
    if (!in.keys(at, {"text", "fill", "frame", "mark", "picture", "cut", "border", "tint"}, where))
        return false;
    for (const auto& [key, to] : {std::pair{"text", &out.text}, std::pair{"fill", &out.fill},
                                  std::pair{"frame", &out.frame}, std::pair{"mark", &out.mark}}) {
        if (!at.contains(key))
            continue;
        int colour = 0;
        if (!read_colour(in, at, key, theme, colour, where))
            return false;
        *to = colour;
    }
    std::shared_ptr<const content::image> sheet;
    if (!read_picture(in, from, at, "picture", sheet, where))
        return false;
    if (sheet) {
        render::rect cut{};
        int border = 1;
        tint_map tint{};
        if (!read_cut(in, at, cut, where) || !in.number(at, "border", 1, 64, border, where) ||
            !read_tint(in, at, theme, tint, where))
            return false;
        out.picture = ui::cut_stretched(*tinted(sheet, tint), cut, border);
        if (!out.picture)
            return in.fail(
                where, "the 'cut' does not fit: it must lie inside the picture, and be wider and "
                       "higher than twice the 'border'.");
    }
    return true;
}

bool read_skin(sequence::json_reader& in, const sequence::picture_source& from, const json& at,
               const json& file, controls_test_skin& out, const std::string& where) {
    if (!in.keys(at, {"name", "row", "pad", "gap", "clear", "backdrop", "tint", "theme", "looks"},
                 where))
        return false;
    // (The skin's own colours, and the file's over them: the one place a pack changes both.)
    auto theme = ui::default_theme();
    if (!read_theme(in, at, theme, where) || !read_theme(in, file, theme, "the file"))
        return false;
    out.looks = ui::themed_skin(theme);
    out.clear = theme.at("background");
    tint_map tint{};
    if (!in.words(at, "name", out.name, where, true) ||
        !in.number(at, "row", 8, 100, out.looks.row, where) ||
        !in.number(at, "pad", 0, 32, out.looks.pad, where) ||
        !in.number(at, "gap", 0, 32, out.looks.gap, where) ||
        (at.contains("clear") && !read_colour(in, at, "clear", theme, out.clear, where)) ||
        !read_tint(in, at, theme, tint, where) ||
        !read_picture(in, from, at, "backdrop", out.backdrop, where))
        return false;
    if (out.backdrop)
        out.backdrop = tinted(out.backdrop, tint);
    const auto looks = at.find("looks");
    if (looks == at.end())
        return true;
    if (!looks->is_object())
        return in.fail(where, "'looks' must be looks by the name of a control's part");
    for (const auto& [name, look] : looks->items()) {
        const std::string at_look = where + ".looks." + name;
        if (!in.keys(look, {"normal", "focused", "held", "greyed"}, at_look))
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

} // namespace

core::result<controls_test_setup> read_controls_test(const controls_test_files& files,
                                                     const sequence::picture_source& from) {
    const auto bytes = files(file_name);
    if (!bytes)
        return core::fail(core::errc::not_found,
                          std::string("this game has no controls test page (") + file_name + ")");
    const std::string text(bytes->begin(), bytes->end());
    const auto doc = json::parse(text, nullptr, false);
    if (doc.is_discarded())
        return core::fail(core::errc::bad_format,
                          std::string(file_name) + ": is not JSON" + core::json_fault_note(text));
    sequence::json_reader in(file_name);
    controls_test_setup out;
    render::rect area{};
    const auto read = [&] {
        if (!in.keys(doc, {"space", "shape", "area", "palette", "icon", "theme", "skins"},
                     "the file") ||
            !in.space(doc, out.space, "the file"))
            return false;
        if (!doc.contains("area") || !doc.at("area").is_object())
            return in.fail("area", "'area' must be given");
        if (!read_cut(in, doc.at("area"), area, "area") ||
            !read_picture(in, from, doc, "palette", out.palette, "the file"))
            return false;
        out.area = area;
        if (const auto icon = doc.find("icon"); icon != doc.end()) {
            render::rect cut{};
            std::shared_ptr<const content::image> sheet;
            if (!read_picture(in, from, *icon, "picture", sheet, "icon") ||
                !read_cut(in, *icon, cut, "icon"))
                return false;
            if (!sheet || cut.w < 1 || cut.h < 1 || cut.x + cut.w > sheet->width ||
                cut.y + cut.h > sheet->height)
                return in.fail(
                    "icon",
                    "the 'cut' does not fit: give x, y, width and height of a part that lies "
                    "inside the picture, at least 1 wide and high.");
            content::image part;
            part.width = cut.w, part.height = cut.h;
            for (int y = cut.y; y < cut.y + cut.h; ++y) {
                const auto* row =
                    sheet->pixels.data() + static_cast<std::size_t>(y) * sheet->width + cut.x;
                part.pixels.insert(part.pixels.end(), row, row + cut.w);
            }
            out.icon = std::make_shared<const content::image>(std::move(part));
        }
        const auto skins = doc.find("skins");
        if (skins == doc.end() || !skins->is_array() || skins->empty() || skins->size() > 8)
            return in.fail("skins", "'skins' must be a list of 1 to 8");
        for (std::size_t i = 0; i < skins->size(); ++i) {
            out.skins.emplace_back();
            if (!read_skin(in, from, (*skins)[i], doc, out.skins.back(),
                           "skins[" + std::to_string(i) + "]"))
                return false;
        }
        return true;
    };
    if (!read())
        return std::unexpected(in.error());
    return out;
}

ui::control_page controls_test_screen::describe() const {
    ui::control_page page;
    std::vector<std::string> skins;
    for (const auto& s : setup_.skins)
        skins.push_back(s.name);
    page.row();
    page.words("Controls test");
    page.choice("Skin", std::move(skins), values_.skin, {.width = 200});
    page.end();
    page.tabs("Page", {"Basics", "Lists", "Text"}, values_.tab);
    if (values_.tab == 0) {
        page.panel("Buttons");
        page.row();
        page.button("Press", {.tip = "A button does one thing."});
        page.button("Cut loose", {.look = "danger"});
        page.button("Dock", {.enabled = false, .why = "Greyed: there is nothing to dock with."});
        page.end();
        page.end();
        page.toggle("Lamps", values_.lamps, {.tip = "A switch is on or off."});
        page.slider("Sail", values_.sail, 0, 100, 5);
        page.choice("Course", {"Quay", "Ember", "Wick"}, values_.course);
        page.grid(3);
        for (const char* const n : {"One", "Two", "Three", "Four", "Five", "Six"})
            page.button(n);
        page.end();
        page.words("Last: " + values_.last);
    } else if (values_.tab == 1) {
        page.row();
        page.panel("Cargo");
        page.scroll("Crates", 6);
        for (int i = 1; i <= 12; ++i) {
            const auto name = "Crate " + std::to_string(i);
            page.line(name, {name}, {1});
        }
        page.end();
        page.end();
        page.panel("Prices");
        const std::vector<int> shares{5, 2, 2};
        page.heads({"Item", "Price", "Held"}, shares);
        page.scroll("Goods", 5);
        const struct {
            const char *item, *price, *held;
        } goods[] = {{"Fuel", "4", "20"},      {"Lamp oil", "12", "3"},
                     {"Glassware", "30", "0"}, {"Copper wire", "18", "5"},
                     {"Moss tea", "9", "1"},   {"Spun cloth", "22", "2"}};
        for (const auto& g : goods)
            page.line(g.item, {g.item, g.price, g.held}, shares);
        page.end();
        page.end();
        page.end();
        page.words("Last: " + values_.last);
    } else {
        page.text_field("Ship name", values_.ship, 16,
                        {.tip = "Choose it to type, and press Return to end."});
        page.row();
        page.button("Reset name", {.width = ui::fit_width});
        if (setup_.icon)
            page.picture(setup_.icon, setup_.icon->width, setup_.icon->height,
                         {.width = setup_.icon->width});
        page.end();
        page.words("This page shows the controls. Escape leaves it. The pointer, the keys and a "
                   "pad all work them.");
    }
    return page;
}

void controls_test_screen::lay_out(ui::screen_context& ctx) {
    set_.set(describe(), ctx.renderer, ctx.font, skin().looks, setup_.area);
}

ui::screen_action controls_test_screen::update(ui::screen_context& ctx) {
    if (!set_.laid_out())
        lay_out(ctx);
    bool leave = false;
    for (const auto& e : set_.handle(ctx.input)) {
        const auto slash = e.id.rfind('/');
        const auto name = slash == std::string::npos ? e.id : e.id.substr(slash + 1);
        switch (e.what) {
        case ui::control_event::kind::back:
            leave = true;
            break;
        case ui::control_event::kind::chosen:
            values_.last = name;
            if (name == "Reset name")
                values_.ship = controls_test_values{}.ship;
            break;
        case ui::control_event::kind::changed:
            if (name == "Skin")
                values_.skin = e.value;
            else if (name == "Page")
                values_.tab = e.value;
            else if (name == "Sail")
                values_.sail = e.value;
            else if (name == "Course")
                values_.course = e.value;
            else if (name == "Lamps")
                values_.lamps = e.value != 0;
            else if (name == "Ship name")
                values_.ship = e.text;
            break;
        }
    }
    if (leave)
        return ui::screen_action::pop();
    lay_out(ctx);
    return ui::screen_action::none();
}

void controls_test_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    if (!set_.laid_out())
        lay_out(ctx);
    if (setup_.palette)
        ui::install_image_palette(r, *setup_.palette);
    r.clear(0, static_cast<render::color_index>(skin().clear));
    if (skin().backdrop)
        r.draw_sprite({}, 0, 0, *skin().backdrop);
    set_.draw(r, ctx.font, skin().looks);
}

} // namespace starspeed::games::screens
