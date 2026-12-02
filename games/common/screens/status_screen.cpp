#include "games/common/screens/status_screen.h"

#include "games/common/screens/window_backdrop.h"
#include "render/indexed_renderer.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {
// (Temporary: the values the page had before its layout.)
constexpr int old_shadow = 0x82, old_fore = 0x9C; // (the text's two colours)
constexpr int old_panel_x = cockpit_panel::window_x, old_panel_y = cockpit_panel::window_y;
constexpr int old_panel_w = cockpit_panel::window_w, old_panel_h = cockpit_panel::window_h;

// The game's midpoint circle (an outline), four points at a time.
void circle(render::renderer& r, int radius, int cx, int cy, int colour) {
    auto plot4 = [&](int x, int y) {
        const render::pen pen{static_cast<render::color_index>(colour), render::color_op::replace};
        r.plot({}, pen, cx + x, cy + y);
        if (x != 0)
            r.plot({}, pen, cx - x, cy + y);
        if (y != 0)
            r.plot({}, pen, cx + x, cy - y);
        if (x != 0 && y != 0)
            r.plot({}, pen, cx - x, cy - y);
    };
    const std::int32_t a = radius, b = radius;
    const std::int32_t a2 = a * a, b2 = b * b;
    const std::int32_t four_a2 = 4 * a2, four_b2 = 4 * b2, six_a2 = 6 * a2, six_b2 = 6 * b2;
    const auto root = static_cast<std::int32_t>(std::sqrt(static_cast<double>(a2 + b2)));
    {
        std::int32_t x = 0, y = b;
        const std::int32_t limit = a2 / root;
        std::int32_t d = a2 + 2 * (b2 - b * a2);
        while (x <= limit) {
            plot4(x, y);
            if (d < 0) {
                d += x * four_b2 + six_b2;
                ++x;
            } else {
                d += x * four_b2 - y * four_a2 + six_b2 + four_a2;
                ++x;
                --y;
            }
        }
    }
    {
        std::int32_t x = a, y = 0;
        const std::int32_t limit = b2 / root;
        std::int32_t d = b2 + 2 * (a2 - a * b2);
        while (y <= limit) {
            plot4(x, y);
            if (d < 0) {
                d += y * four_a2 + six_a2;
                ++y;
            } else {
                d += y * four_a2 - x * four_b2 + six_a2 + four_b2;
                ++y;
                --x;
            }
        }
    }
}
} // namespace

status_screen::status_screen(assets a, data d, const instrument_readings& instruments)
    : assets_(std::move(a)), data_(std::move(d)), instruments_(instruments) {
    panel_ = window_panel(assets_.layout, assets_.cockpit, assets_.palette, instruments_);
}

void status_screen::draw_from(core::shared_rng chance) {
    shade_.clear();
    if (data_.colonies == 0 || !assets_.math)
        return;
    // (The original shades the planet once, as it draws the page: a drawing no one sees counts the numbers.)
    render::indexed_renderer unseen;
    const auto& l = assets_.layout;
    chart::draw_sphere(unseen, {}, l.window.x + l.status.planet.x, l.window.y + l.status.planet.y,
                       l.status.planet_radius, *assets_.math, l.status.planet_light,
                       l.status.planet_colour, [&] {
                           shade_.push_back(chance.next15());
                           return shade_.back();
                       });
}

std::string status_screen::word(std::size_t i) const {
    return i < assets_.words.size() ? assets_.words[i] : std::string();
}

screen_action status_screen::update(screen_context& ctx) {
    if (panel_)
        panel_->tick();
    ++ticks_;
    if (ctx.input.any_pressed() && ticks_ > 1) {
        if (!data_.congratulation.empty() && !congratulating_) {
            congratulating_ = true;
            return screen_action::none();
        }
        if (congratulating_ && data_.congratulated)
            data_.congratulated();
        return screen_action::pop();
    }
    return screen_action::none();
}

void status_screen::draw(screen_context& ctx) {
    if (old_path)
        return old_draw(ctx);
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    const auto& st = l.status;
    const auto& win = l.window;
    auto colours = assets_.palette;
    // The planet's colours: a green going to white.
    const auto byte = [](int v) { return static_cast<std::uint8_t>(v); };
    const auto ramp = chart::gradient_colours(
        {byte(st.ramp_from[0]), byte(st.ramp_from[1]), byte(st.ramp_from[2])},
        {byte(st.ramp_to[0]), byte(st.ramp_to[1]), byte(st.ramp_to[2])});
    for (std::size_t i = 0; i < ramp.size(); ++i)
        if (const auto at = static_cast<std::size_t>(st.planet_colour) + i;
            at < colours.colors.size())
            colours.colors[at] = content::palette::from_vga6(ramp[i][0], ramp[i][1], ramp[i][2]);
    r.set_palette(0, colours.colors);
    if (panel_)
        panel_->apply_colours(r);
    r.clear(0, 0);
    r.draw_sprite({}, 0, 0, window_backdrop(l, panel_.get(), instruments_, assets_.backdrop));
    r.fill_rect({}, {static_cast<render::color_index>(st.fill), render::color_op::replace}, win);

    const auto shadow = static_cast<render::color_index>(st.shadow);
    const auto fore = static_cast<render::color_index>(st.fore);
    const int sx = st.shadow_offset.x, sy = st.shadow_offset.y;
    auto say = [&](layout_point at, const std::string& words) {
        render::text_style style;
        style.fg = shadow;
        r.draw_text({}, assets_.font, style, at.x + sx, at.y + sy, words);
        style.fg = fore;
        r.draw_text({}, assets_.font, style, at.x, at.y, words);
    };
    auto centred = [&](int x, int y, const std::string& words, int width) {
        say({x + (width - (r.text_width(assets_.font, words) + 1)) / 2, y}, words);
    };
    auto underline = [&](layout_rule rule) {
        r.line({}, {shadow, render::color_op::replace}, rule.x0 + sx, rule.y + sy, rule.x1 + sx,
               rule.y + sy);
        r.line({}, {fore, render::color_op::replace}, rule.x0, rule.y, rule.x1, rule.y);
    };

    // The planets settled: a lit sphere, or an empty circle.
    const int planet_x = win.x + st.planet.x, planet_y = win.y + st.planet.y;
    if (data_.colonies == 0) {
        circle(r, st.planet_radius, planet_x, planet_y, shadow);
        circle(r, st.planet_radius, planet_x + st.empty_offset.x, planet_y + st.empty_offset.y,
               fore);
        for (std::size_t i = 0; i < st.empty_words.size(); ++i)
            say(st.empty_words[i], word(2 + i));
    } else {
        // (The numbers drawn for the page serve each redraw; a page given none is shaded without
        // them.)
        std::size_t at = 0;
        auto random = [this, &at] { return at < shade_.size() ? shade_[at++] : 0; };
        chart::draw_sphere(r, {}, planet_x, planet_y, st.planet_radius, *assets_.math,
                           st.planet_light, st.planet_colour, random);
        say(st.colonies_words, std::to_string(data_.colonies) + word(0) +
                                   (data_.colonies > 1 ? word(1) : std::string()));
    }

    // What has been found of each resource.
    for (std::size_t i = 0; i < 4; ++i) {
        const int count = data_.found[i];
        if (count == 0)
            continue;
        const auto icon = st.icons[i];
        for (int k = std::min(count, st.icons_most) - 1; k >= 0; --k)
            r.draw_sprite({}, win.x + icon.x + k * st.icon_step.x,
                          win.y + icon.y + k * st.icon_step.y, assets_.icons[i]);
        say(st.found_words[i],
            word(5 + i) + std::to_string(count) + word(19) + std::to_string(data_.goal));
    }

    // The species the player has treaties with, and the species gone.
    if (!data_.treaties.empty()) {
        say(st.treaties, word(9));
        underline(st.treaties_rule);
        for (std::size_t n = 0; n < data_.treaties.size(); ++n)
            centred(st.treaties_x, st.names_y + static_cast<int>(n) * st.names_step,
                    data_.treaties[n], st.treaties_w);
    }
    if (!data_.eliminated.empty()) {
        say(st.eliminated, word(10));
        underline(st.eliminated_rule);
        const bool columns =
            data_.two_columns &&
            data_.eliminated.size() > static_cast<std::size_t>(std::max(0, st.column_rows));
        for (std::size_t n = 0; n < data_.eliminated.size(); ++n) {
            const int row = static_cast<int>(n);
            if (!columns) {
                centred(st.eliminated_x, st.names_y + row * st.names_step, data_.eliminated[n],
                        st.eliminated_w);
                continue;
            }
            const bool first = row < st.column_rows;
            centred(first ? st.eliminated_x : st.second_column_x,
                    st.names_y + (first ? row : row - st.column_rows) * st.names_step,
                    data_.eliminated[n].substr(0, 5), st.column_w);
        }
    }

    // The time, the cargo and the rating.
    say(st.time, word(11));
    underline(st.time_rule);
    std::string months = std::to_string(data_.time / 12);
    months.insert(months.size() - 1, ".");
    say({data_.time / 12 < 1000 ? st.months.x : st.months_long_x, st.months.y}, months + word(12));
    say(st.cargo, word(13));
    underline(st.cargo_rule);
    say(st.pods,
        std::to_string(data_.pods) + word(14) + (data_.pods != 1 ? word(15) : std::string()));
    for (std::size_t n = 0; n < data_.carried.size(); ++n)
        say({st.carried.x, st.carried.y + static_cast<int>(n) * st.carried_step}, data_.carried[n]);
    say(st.rating, word(17));
    say(st.rating_value, std::to_string(std::max(0, data_.rating)) + word(18));

    // The congratulation: the window cleared and five lines centred in it.
    if (congratulating_) {
        r.fill_rect({}, {static_cast<render::color_index>(st.fill), render::color_op::replace},
                    win);
        for (std::size_t n = 0; n < data_.congratulation.size() && n < st.congratulation_y.size();
             ++n)
            centred(win.x, st.congratulation_y[n], data_.congratulation[n], win.w);
    }
}

void status_screen::old_draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    auto colours = assets_.palette;
    // The planet's colours: a green going to white.
    const auto ramp = chart::gradient_colours({0, 0x48, 0}, {0xFA, 0xFF, 0xFF});
    for (std::size_t i = 0; i < ramp.size(); ++i)
        colours.colors[0x60 + i] = content::palette::from_vga6(ramp[i][0], ramp[i][1], ramp[i][2]);
    r.set_palette(0, colours.colors);
    panel_->apply_colours(r);
    r.clear(0, 0);
    content::image picture;
    picture.width = cockpit_panel::width, picture.height = cockpit_panel::height;
    picture.pixels = panel_->compose(instruments_);
    r.draw_sprite({}, 0, 0, picture);
    r.fill_rect({}, {8, render::color_op::replace},
                {old_panel_x, old_panel_y, old_panel_w, old_panel_h});

    auto say = [&](int x, int y, const std::string& words) {
        render::text_style style;
        style.fg = old_shadow;
        r.draw_text({}, assets_.font, style, x + 1, y + 1, words);
        style.fg = old_fore;
        r.draw_text({}, assets_.font, style, x, y, words);
    };
    auto centred = [&](int x, int y, const std::string& words, int width) {
        say(x + (width - (r.text_width(assets_.font, words) + 1)) / 2, y, words);
    };
    auto underline = [&](int x0, int x1, int y) {
        r.line({}, {old_shadow, render::color_op::replace}, x0 + 1, y + 1, x1 + 1, y + 1);
        r.line({}, {old_fore, render::color_op::replace}, x0, y, x1, y);
    };

    // The planets settled: a lit sphere, or an empty circle.
    if (data_.colonies == 0) {
        circle(r, 0x1D, old_panel_x + 0x7F, old_panel_y + 0x3C, old_shadow);
        circle(r, 0x1D, old_panel_x + 0x7E, old_panel_y + 0x3B, old_fore);
        say(0x9C, 0x32, word(2));
        say(0x94, 0x38, word(3));
        say(0x94, 0x3E, word(4));
    } else {
        // (The numbers drawn for the page serve each redraw; a page given none is shaded without them.)
        std::size_t at = 0;
        auto random = [this, &at] { return at < shade_.size() ? shade_[at++] : 0; };
        chart::draw_sphere(r, {}, old_panel_x + 0x7F, old_panel_y + 0x3C, 0x1D, *assets_.math,
                           0x4F00, 0x60, random);
        say(0x90, 0x5D, std::to_string(data_.colonies) + word(0) + (data_.colonies > 1 ? word(1) : std::string()));
    }

    // What has been found of each resource.
    struct quadrant { int x, y; };
    const std::array<quadrant, 4> places{{{0x9F, 0x51}, {0x32, 0x51}, {0x9F, 0x20}, {0x32, 0x20}}};
    for (std::size_t i = 0; i < 4; ++i) {
        const int count = data_.found[i];
        if (count == 0)
            continue;
        const auto [x, y] = places[i];
        for (int k = std::min(count, 10) - 1; k >= 0; --k)
            r.draw_sprite({}, old_panel_x + x + k * 2, old_panel_y + y - k * 2, assets_.icons[i]);
        say(x + 0x20, y + 0x14,
            word(5 + i) + std::to_string(count) + word(19) + std::to_string(data_.goal));
    }

    // The species the player has treaties with, and the species gone.
    if (!data_.treaties.empty()) {
        say(0x2A, 9, word(9));
        underline(0x2A, 0x46, 0xF);
        for (std::size_t n = 0; n < data_.treaties.size(); ++n)
            centred(0x21, 0x11 + static_cast<int>(n) * 6, data_.treaties[n], 0x30);
    }
    if (!data_.eliminated.empty()) {
        say(0xF7, 9, word(10));
        underline(0xF7, 0x119, 0xF);
        const bool columns = data_.two_columns && data_.eliminated.size() >= 9;
        for (std::size_t n = 0; n < data_.eliminated.size(); ++n) {
            const int row = static_cast<int>(n);
            if (!columns)
                centred(0xF3, 0x11 + row * 6, data_.eliminated[n], 0x2C);
            else
                centred(row < 8 ? 0xF3 : 0x109, row * 6 + (row < 8 ? 0x11 : -0x1F),
                        data_.eliminated[n].substr(0, 5), 0x14);
        }
    }

    // The time, the cargo and the rating.
    say(0x102, 0x41, word(11));
    underline(0x102, 0x110, 0x47);
    std::string months = std::to_string(data_.time / 12);
    months.insert(months.size() - 1, ".");
    say(data_.time / 12 < 1000 ? 0xF5 : 0xF0, 0x49, months + word(12));
    say(0x2E, 0x41, word(13));
    underline(0x2E, 0x40, 0x47);
    say(0x22, 0x49, std::to_string(data_.pods) + word(14) + (data_.pods != 1 ? word(15) : std::string()));
    for (std::size_t n = 0; n < data_.carried.size(); ++n)
        say(0x22, 0x4F + static_cast<int>(n) * 6, data_.carried[n]);
    say(0x7D, 8, word(17));
    say(0x99, 0xE, std::to_string(std::max(0, data_.rating)) + word(18));

    // The congratulation: the window cleared and five lines centred in it.
    if (congratulating_) {
        r.fill_rect({}, {8, render::color_op::replace},
                    {old_panel_x, old_panel_y, old_panel_w, old_panel_h});
        constexpr int rows[] = {0x1A, 0x26, 0x2E, 0x36, 0x3E};
        for (std::size_t n = 0; n < data_.congratulation.size() && n < 5; ++n)
            centred(old_panel_x, rows[n], data_.congratulation[n], old_panel_w);
    }
}

} // namespace starspeed::games::screens
