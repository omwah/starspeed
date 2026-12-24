#include "games/common/screens/controls_test.h"

#include "core/json_fault.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/ui.h"

#include <nlohmann/json.hpp>
#include <utility>

namespace starspeed::games::screens {

namespace {

using nlohmann::json;

constexpr const char* file_name = "layouts/controls_test.json";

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
        return in.fail(where, "'cut' must be four numbers: x, y, width and height");
    for (const auto& v : *found)
        if (!sequence::whole_between(v, 0, 4096))
            return in.fail(where, "'cut' must be four numbers from 0 to 4096");
    out = {(*found)[0].get<int>(), (*found)[1].get<int>(), (*found)[2].get<int>(),
           (*found)[3].get<int>()};
    return true;
}

bool read_state(sequence::json_reader& in, const sequence::picture_source& from, const json& at,
                ui::state_look& out, const std::string& where) {
    if (!in.keys(at, {"text", "fill", "frame", "mark", "picture", "cut", "border"}, where))
        return false;
    for (const auto& [key, to] : {std::pair{"text", &out.text}, std::pair{"fill", &out.fill},
                                  std::pair{"frame", &out.frame}, std::pair{"mark", &out.mark}}) {
        if (!at.contains(key))
            continue;
        int colour = 0;
        if (!in.number(at, key, -1, 255, colour, where))
            return false;
        *to = colour;
    }
    std::shared_ptr<const content::image> sheet;
    if (!read_picture(in, from, at, "picture", sheet, where))
        return false;
    if (sheet) {
        render::rect cut{};
        int border = 1;
        if (!read_cut(in, at, cut, where) || !in.number(at, "border", 1, 64, border, where))
            return false;
        out.picture = ui::cut_stretched(*sheet, cut, border);
        if (!out.picture)
            return in.fail(where, "the cut is not inside the picture, or too small for its border");
    }
    return true;
}

bool read_skin(sequence::json_reader& in, const sequence::picture_source& from, const json& at,
               controls_test_skin& out, const std::string& where) {
    if (!in.keys(at, {"name", "row", "pad", "gap", "clear", "backdrop", "looks"}, where) ||
        !in.words(at, "name", out.name, where, true) ||
        !in.number(at, "row", 8, 100, out.looks.row, where) ||
        !in.number(at, "pad", 0, 32, out.looks.pad, where) ||
        !in.number(at, "gap", 0, 32, out.looks.gap, where) ||
        !in.number(at, "clear", 0, 255, out.clear, where) ||
        !read_picture(in, from, at, "backdrop", out.backdrop, where))
        return false;
    const auto looks = at.find("looks");
    if (looks == at.end() || !looks->is_object())
        return in.fail(where, "'looks' must be given");
    for (const auto& [name, look] : looks->items()) {
        const std::string at_look = where + ".looks." + name;
        if (!in.keys(look, {"normal", "focused", "held", "greyed"}, at_look))
            return false;
        constexpr const char* states[] = {"normal", "focused", "held", "greyed"};
        auto& kept = out.looks.looks[name];
        for (std::size_t i = 0; i < ui::control_states; ++i)
            if (look.contains(states[i]) &&
                !read_state(in, from, look.at(states[i]), kept[i], at_look + "." + states[i]))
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
        if (!in.keys(doc, {"space", "shape", "area", "palette", "icon", "skins"}, "the file") ||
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
                return in.fail("icon", "the cut is not inside the picture");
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
            if (!read_skin(in, from, (*skins)[i], out.skins.back(),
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
