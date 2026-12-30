#include "games/common/screens/status_screen.h"

#include "games/common/screens/window_backdrop.h"
#include "games/common/ui/colour_places.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace starspeed::games::screens {

// The game's midpoint circle (an outline), four points at a time. (Its sums are worked in 64
// bits: a radius cubed is past 32 bits from about 1290 units.)
void outline_circle(render::renderer& r, int radius, int cx, int cy, int colour) {
    auto plot4 = [&](std::int64_t across, std::int64_t down) {
        const int x = static_cast<int>(across), y = static_cast<int>(down);
        const render::pen pen{static_cast<render::color_index>(colour), render::color_op::replace};
        r.plot({}, pen, cx + x, cy + y);
        if (x != 0)
            r.plot({}, pen, cx - x, cy + y);
        if (y != 0)
            r.plot({}, pen, cx + x, cy - y);
        if (x != 0 && y != 0)
            r.plot({}, pen, cx - x, cy - y);
    };
    const std::int64_t a = radius, b = radius;
    const std::int64_t a2 = a * a, b2 = b * b;
    const std::int64_t four_a2 = 4 * a2, four_b2 = 4 * b2, six_a2 = 6 * a2, six_b2 = 6 * b2;
    const auto root = static_cast<std::int64_t>(std::sqrt(static_cast<double>(a2 + b2)));
    if (root == 0) { // (a circle of no size: its middle)
        plot4(0, 0);
        return;
    }
    {
        std::int64_t x = 0, y = b;
        const std::int64_t limit = a2 / root;
        std::int64_t d = a2 + 2 * (b2 - b * a2);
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
        std::int64_t x = a, y = 0;
        const std::int64_t limit = b2 / root;
        std::int64_t d = b2 + 2 * (a2 - a * b2);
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

status_screen::status_screen(assets a, data d, const instrument_readings& instruments)
    : assets_(std::move(a)), data_(std::move(d)), instruments_(instruments) {
    panel_ = window_panel(assets_.layout, assets_.cockpit, assets_.palette, instruments_);
    std::bitset<256> icons;
    for (const auto& icon : assets_.icons)
        icons |= ui::entries_used(icon);
    place_window_colours(assets_.layout, assets_.palette, panel_.get(), instruments_,
                         assets_.backdrop, icons, true);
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
    draw_window_backdrop(r, window_backdrop(l, panel_.get(), instruments_, assets_.backdrop),
                         panel_.get());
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
        outline_circle(r, st.planet_radius, planet_x, planet_y, shadow);
        outline_circle(r, st.planet_radius, planet_x + st.empty_offset.x,
                       planet_y + st.empty_offset.y, fore);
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

} // namespace starspeed::games::screens
