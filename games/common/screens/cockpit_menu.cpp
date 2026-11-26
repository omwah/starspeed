#include "games/common/screens/cockpit_menu.h"

#include "games/common/screens/bay_doors.h"

namespace starspeed::games::screens {

namespace {
constexpr int text_x = 0x20, text_w = 0x108;  // (what lines are centred in)
constexpr int title_y = 0x18, rule_y = 0x23, first_y = 0x28, line_step = 10;
constexpr int green = 0x13, white = 0x0F;
constexpr int pointer_left = 0x58, pointer_right = 0xE4; // (where the pointer picks a line, both included)
} // namespace

cockpit_menu_screen::cockpit_menu_screen(assets a, std::string title, std::vector<item> items,
                                         chosen on_choose, std::uint32_t seed)
    : assets_(std::move(a)), title_(std::move(title)), items_(std::move(items)),
      on_choose_(std::move(on_choose)) {
    panel_ = std::make_unique<cockpit_panel>(assets_.cockpit, assets_.palette);
    if (assets_.ship)
        panel_->refresh_lights(*assets_.ship);
    core::msc_lcg rng(seed);
    stars_.scatter(rng, assets_.star_tables, cockpit_panel::window_w, cockpit_panel::window_h);
}

int cockpit_menu_screen::line_at(int x, int y, int count) {
    if (x < pointer_left || x > pointer_right)
        return 0;
    const int line = y / line_step - 3;
    return line >= 1 && line <= count && y % line_step <= count ? line : 0;
}

screen_action cockpit_menu_screen::update(screen_context& ctx) {
    panel_->tick();
    const auto& in = ctx.input;
    if (in.pressed("ui.back") && has_back_)
        return std::move(back_);
    const auto count = items_.size();
    if (count == 0 || plain_)
        return screen_action::none();
    if (in.pressed("ui.up") && selected_ > 0)
        --selected_;
    if (in.pressed("ui.down") && selected_ + 1 < count)
        ++selected_;
    if (in.pointer_dx() != 0 || in.pointer_dy() != 0) {
        if (const int line = line_at(in.pointer_x(), in.pointer_y(), static_cast<int>(count)); line > 0)
            selected_ = static_cast<std::size_t>(line - 1);
    }
    if (in.pressed("ui.select") && items_[selected_].enabled) {
        ctx.play(assets_.choose_effect);
        if (on_choose_)
            return on_choose_(selected_);
    }
    return screen_action::none();
}

void cockpit_menu_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.set_palette(0, assets_.palette.colors);
    panel_->apply_colours(r);
    if (green_level_ >= 0) {
        const auto level = static_cast<std::uint8_t>(green_level_ > 63 ? 63 : green_level_);
        const content::rgb colour = content::palette::from_vga6(0, level, 0);
        r.set_palette(green, std::span<const content::rgb>(&colour, 1));
    }
    r.clear(0, 0);
    content::image picture;
    picture.width = cockpit_panel::width, picture.height = cockpit_panel::height;
    picture.pixels = panel_->compose(assets_.fuel, assets_.missiles);
    // The stars still in the dark view.
    constexpr int w = cockpit_panel::window_w, h = cockpit_panel::window_h;
    for (int i = 0; i < flight::starfield::count; ++i) {
        const auto s = stars_.at(i);
        const int x = (w - 1) / 2 + s.x, y = (h - 1) / 2 + s.y;
        if (x >= 0 && x < w && y >= 0 && y < h)
            picture.pixels[static_cast<std::size_t>(cockpit_panel::window_y + y) * picture.width +
                           static_cast<std::size_t>(cockpit_panel::window_x + x)] =
                static_cast<std::uint8_t>(s.colour);
    }
    if (doors_)
        draw_bay_doors(picture.pixels, *doors_, door_tick_);
    r.draw_sprite({}, 0, 0, picture);
    auto line = [&](int y, const std::string& words, int colour) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        const int width = r.text_width(assets_.font, words);
        r.draw_text({}, assets_.font, style, text_x + (text_w - width) / 2, y, words);
    };
    if (!title_.empty()) {
        line(title_y, title_, green);
        const int half = static_cast<int>((title_.size() * 5) >> 1) + 2;
        r.line({}, {green, render::color_op::replace}, 0xA3 - half, rule_y, 0xA3 + half, rule_y);
    }
    for (std::size_t i = 0; i < items_.size(); ++i)
        line(first_y + static_cast<int>(i) * line_step, items_[i].label, !plain_ && i == selected_ ? white : green);
}

} // namespace starspeed::games::screens
