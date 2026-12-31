#include "games/common/screens/controls_test.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

namespace starspeed::games::screens {

namespace {

using nlohmann::json;

constexpr const char* file_name = "layouts/controls_test.json";

} // namespace

core::result<controls_test_setup> read_controls_test(const controls_test_files& files,
                                                     const sequence::picture_source& pictures,
                                                     const ui::colour_names* names,
                                                     const content::palette& game,
                                                     bool in_full_colour) {
    const auto from = once_each(pictures);
    const auto bytes = files(file_name);
    if (!bytes)
        return core::fail(core::errc::not_found,
                          core::tr("controls_test.game_has_no_controls_test", {file_name}));
    const std::string text(bytes->begin(), bytes->end());
    const auto doc = json::parse(text, nullptr, false);
    if (doc.is_discarded())
        return core::fail(core::errc::bad_format,
                          core::tr("controls_test.not_json",
                                   {std::string(file_name), core::json_fault_note(text)}));
    sequence::json_reader in(file_name, names);
    controls_test_setup out;
    render::rect area{};
    const auto read = [&] {
        if (!in.keys(doc, {"space", "shape", "area", "palette", "icon", "theme", "scheme", "skins"},
                     core::tr("controls_test.file")) ||
            !in.space(doc, out.space, core::tr("controls_test.file")))
            return false;
        if (!doc.contains("area") || !doc.at("area").is_object())
            return in.fail("area", core::tr("controls_test.area_needed_part_page_controls"));
        if (!read_control_cut(in, doc.at("area"), area, "area") ||
            !read_control_picture(in, from, doc, "palette", out.palette,
                                  core::tr("controls_test.file")))
            return false;
        if (out.palette && out.palette->format == content::pixel_format::rgba8) {
            auto colours = std::make_shared<content::image>();
            colours->pal = game;
            out.palette = std::move(colours);
        }
        out.area = area;
        if (const auto icon = doc.find("icon"); icon != doc.end()) {
            render::rect cut{};
            std::shared_ptr<const content::image> sheet;
            if (!read_control_picture(in, from, *icon, "picture", sheet, "icon") ||
                !read_control_cut(in, *icon, cut, "icon"))
                return false;
            out.icon = sheet ? cut_out(*sheet, cut) : nullptr;
            if (!out.icon)
                return in.fail("icon", core::tr("controls_test.cut_does_not_fit_give"));
        }
        const auto skins = doc.find("skins");
        if (skins == doc.end() || !skins->is_array() || skins->empty() || skins->size() > 8)
            return in.fail("skins", core::tr("controls_test.skins_must_list_1_8"));
        look_colours colours;
        colours.palette = out.palette ? &*out.palette->pal : nullptr;
        colours.over = &doc;
        if (!in.words(doc, "scheme", colours.scheme, core::tr("controls_test.file")))
            return false;
        if (!colours.scheme.empty() && ui::scheme_index(colours.scheme) < 0)
            return in.fail(core::tr("controls_test.file"),
                           core::tr("controls_test.scheme", {ui::no_such_scheme(colours.scheme)}));
        // (A skin is written here, or named: a file of layouts/control_skins/.)
        std::vector<json> written;
        for (std::size_t i = 0; i < skins->size(); ++i) {
            const auto& skin = (*skins)[i];
            if (!skin.is_string()) {
                written.push_back(skin);
                continue;
            }
            auto read_file = read_control_skin_file(files, skin.get<std::string>());
            if (!read_file)
                return in.fail("skins[" + std::to_string(i) + "]", read_file.error().message);
            written.push_back(std::move(*read_file));
        }
        const auto read_all = [&](std::vector<controls_test_skin>& into) {
            for (std::size_t i = 0; i < written.size(); ++i) {
                into.emplace_back();
                if (!read_controls_look(in, from, written[i], colours, into.back(),
                                        "skins[" + std::to_string(i) + "]", true))
                    return false;
            }
            return true;
        };
        // (Every skin and scheme shares the one palette: the colours that are no entries are found
        // in all of them first.)
        look_places places;
        if (colours.palette)
            colours.places = &places;
        if (out.palette && in_full_colour)
            places.draw_as_they_are(*out.palette);
        const std::string scheme_asked = colours.scheme;
        const auto read_each = [&] {
            colours.scheme = scheme_asked;
            out.skins.clear(), out.schemes.clear();
            if (!read_all(out.skins))
                return false;
            if (colours.palette)
                for (const auto& scheme : ui::control_schemes()) {
                    colours.scheme = scheme.name;
                    out.schemes.emplace_back();
                    if (!read_all(out.schemes.back()))
                        return false;
                }
            return true;
        };
        if (!read_each())
            return false;
        if (places.any() && !places.seen) {
            if (out.icon)
                places.used |= ui::entries_used(*out.icon);
            places.put(*out.palette);
            if (!read_each())
                return false;
            auto palette = std::make_shared<content::image>(*out.palette);
            palette->pal = places.found->palette();
            out.palette = std::move(palette);
        }
        out.scheme = std::max(0, ui::scheme_index(scheme_asked));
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
    page.words(core::tr("controls_test.controls_test"));
    page.choice("Skin", std::move(skins), values_.skin, {.width = 200});
    page.end();
    page.tabs("Page", {"Basics", "Lists", "Text"}, values_.tab);
    if (values_.tab == 0) {
        page.panel("Buttons");
        page.row();
        page.button("Press", {.tip = core::tr("controls_test.button_does_one_thing")});
        page.button(core::tr("controls_test.cut_loose"), {.look = "danger"});
        page.button("Dock",
                    {.enabled = false, .why = core::tr("controls_test.greyed_there_nothing_dock")});
        page.end();
        page.end();
        page.toggle("Lamps", values_.lamps, {.tip = core::tr("controls_test.box_ticked_empty")});
        page.slider("Sail", values_.sail, 0, 100, 5);
        page.choice("Course", {"Quay", "Ember", "Wick"}, values_.course);
        page.grid(3);
        for (const char* const n : {"One", "Two", "Three", "Four", "Five", "Six"})
            page.button(n);
        page.end();
        page.words(core::tr("controls_test.last", {values_.last}));
    } else if (values_.tab == 1) {
        page.row();
        page.panel("Cargo");
        page.scroll("Crates", 6);
        for (int i = 1; i <= 12; ++i) {
            const auto name = core::tr("controls_test.crate", {std::to_string(i)});
            page.line(name, {name}, {1}, {.chosen = name == values_.crate});
        }
        page.end();
        page.end();
        page.panel("Prices");
        const std::vector<int> shares{5, 2, 2};
        page.heads({"Item", "Price", "Held"}, shares);
        page.scroll("Goods", 5);
        const struct {
            const char *item, *price, *held;
        } goods[] = {{"Fuel", "4", "20"},
                     {core::tr("controls_test.lamp_oil").c_str(), "12", "3"},
                     {"Glassware", "30", "0"},
                     {core::tr("controls_test.copper_wire").c_str(), "18", "5"},
                     {core::tr("controls_test.moss_tea").c_str(), "9", "1"},
                     {core::tr("controls_test.spun_cloth").c_str(), "22", "2"}};
        for (const auto& g : goods)
            page.line(g.item, {g.item, g.price, g.held}, shares,
                      {.chosen = g.item == values_.good});
        page.end();
        page.end();
        page.end();
        page.words(core::tr("controls_test.last", {values_.last}));
    } else {
        page.text_field("Ship name", values_.ship, 16,
                        {.tip = core::tr("controls_test.choose_type_press_return_end")});
        page.row();
        page.button("Reset name", {.width = ui::fit_width});
        if (setup_.icon) {
            ui::control_options options{.width = setup_.icon->width};
            if (setup_.icon->format == content::pixel_format::rgba8)
                options.paint = [this](const ui::control_paint& p) {
                    kept_.draw(p.r, *setup_.icon, p.area, {.how = picture_look::fit::stretch});
                };
            page.picture(setup_.icon, setup_.icon->width, setup_.icon->height, std::move(options));
        }
        page.end();
        page.words(core::tr("controls_test.page_shows_controls_escape_leaves"));
    }
    // (At the foot of the page, so that nothing above it moves.)
    if (!setup_.schemes.empty()) {
        std::vector<std::string> schemes;
        for (const auto& s : ui::control_schemes())
            schemes.emplace_back(s.label);
        const auto& a = setup_.area;
        const int high = skin().looks.row;
        page.choice("Scheme", std::move(schemes), values_.scheme,
                    {.at = render::rect{a.x, a.y + a.h - high, a.w, high}});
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
            if (e.id.find("/Crates/") != std::string::npos)
                values_.crate = name;
            else if (e.id.find("/Goods/") != std::string::npos)
                values_.good = name;
            if (name == "Reset name")
                values_.ship = controls_test_values{}.ship;
            break;
        case ui::control_event::kind::changed:
            if (name == "Skin")
                values_.skin = e.value;
            else if (name == "Scheme")
                values_.scheme = e.value;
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
    r.clear(0, render::ink(skin().clear));
    if (skin().backdrop)
        r.draw_sprite({}, 0, 0, *skin().backdrop);
    // (With nothing under it, a display of 256 colours shows it too, in the nearest.)
    if (skin().view && !skin().backdrop)
        kept_.draw(r, *skin().view, {0, 0, setup_.space.width, setup_.space.height},
                   {.how = picture_look::fit::stretch});
    else
        draw_view_over(r, kept_, skin().view.get(),
                       {0, 0, setup_.space.width, setup_.space.height});
    set_.draw(r, ctx.font, skin().looks);
}

} // namespace starspeed::games::screens
