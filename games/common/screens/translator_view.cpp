// The translator display: the scene of the species (a terrain picture with the species' animation,
// which draws the panel too), the lines the alien says in the window, and the choices on buttons
// under it. Every place, size and colour is the layout's (the original games' own are their
// content's default).
#include "games/common/screens/screens.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace starspeed::games::screens {

namespace {
constexpr int no_place = 99;

/// The part `c` of a picture; what lies outside the picture is clear.
content::image crop(const content::image& from, const render::rect& c) {
    content::image out;
    out.width = std::max(c.w, 0), out.height = std::max(c.h, 0);
    out.pixels.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height));
    for (int y = 0; y < out.height; ++y)
        for (int x = 0; x < out.width; ++x) {
            const int fx = c.x + x, fy = c.y + y;
            if (fx >= 0 && fy >= 0 && fx < from.width && fy < from.height)
                out.pixels[static_cast<std::size_t>(y * out.width + x)] =
                    from.pixels[static_cast<std::size_t>(fy * from.width + fx)];
        }
    return out;
}
} // namespace

void conversation_screen::set_translator(translator t, int terrain) {
    tr_ = std::move(t);
    terrain_ = terrain;
    if (!tr_->backdrop || !tr_->pan || !tr_->buttons) {
        tr_.reset();
        return;
    }
    scene_ = std::make_unique<animated_scene>(*tr_->backdrop, tr_->pan,
                                              static_cast<std::int16_t>(runner_.music()));
    const auto& l = tr_->layout;
    const auto& b = *tr_->buttons;
    sprites_ = {crop(b, l.scroll_up_cut),       crop(b, l.scroll_down_cut),
                crop(b, l.button_cut),          crop(b, l.scroll_up_lit_cut),
                crop(b, l.scroll_down_lit_cut), crop(b, l.button_lit_cut)};
    old_set_sprites(); // TEMPORARY
}

const talk_layout::terrain_colours* conversation_screen::terrain_colours() const {
    if (!tr_)
        return nullptr;
    const auto& list = tr_->layout.terrains;
    const auto found = std::ranges::find(list, terrain_, &talk_layout::terrain_colours::terrain);
    return found == list.end() ? nullptr : &*found;
}

bool conversation_screen::flickers() const {
    const auto* const colours = terrain_colours();
    return colours != nullptr && colours->flickers;
}

const talk_layout::place& conversation_screen::place_numbered(int id) const {
    return tr_->layout.places[static_cast<std::size_t>(id - 1)];
}

// The scene's palette with the terrain's turning colours turned as far as they have got: a step at
// every other tick, or, for a flickering terrain, as far as its burst has gone.
std::array<content::rgb, 256>
conversation_screen::cycled_colours(const std::array<content::rgb, 256>& base) const {
    auto out = base;
    const auto* const colours = terrain_colours();
    if (!colours)
        return out;
    for (const auto& t : colours->turns) {
        if (t.count <= 0)
            continue;
        const int k = colours->flickers ? flicker_turns_ % t.count
                                        : ((turned_ % t.count) + t.count) % t.count;
        for (int i = 0; i < t.count; ++i) {
            const int from = ((i - t.way * k) % t.count + t.count) % t.count;
            out[static_cast<std::size_t>((t.first + i) & 0xff)] =
                base[static_cast<std::size_t>((t.first + from) & 0xff)];
        }
    }
    return out;
}

// The place of the panel a point is in (its number, 1..10), or none; as the original finds it, a
// place beyond what the node offers is none.
int conversation_screen::place_at(int x, int y) const {
    for (int id = 1; id <= talk_layout::place_count; ++id) {
        const auto& p = place_numbered(id);
        if (p.left < x && x < p.right && p.top < y && y < p.bottom)
            return place_usable(id) ? id : no_place;
    }
    return no_place;
}

int conversation_screen::right_count_of(const formats::dialog_node& n) const {
    if (n.right_count == 2 && vars_ && !tr_->fight_flag.empty()) {
        const auto flag = vars_->find(tr_->fight_flag);
        if (flag != vars_->end() && flag->second != 0 &&
            inserted(bin_->text_at(n.right[1])) == "FIGHT")
            return 1;
    }
    return n.right_count;
}

bool conversation_screen::place_usable(int place) const {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return false;
    const auto n = shown_node(static_cast<std::size_t>(node));
    return place < 9 ? place <= n.left_count + 2 : place <= right_count_of(n) + 8;
}

// Where the pointer starts in a node: the place the state's entry number names.
int conversation_screen::start_place() const {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size() || !runner_.current())
        return no_place;
    const auto n = shown_node(static_cast<std::size_t>(node));
    const int index =
        (n.left_count == 0 ? 7 : 1) + runner_.entry(); // (the place's number less one)
    if (index < 0 || index >= talk_layout::place_count)
        return no_place;
    const auto& p = place_numbered(index + 1);
    const auto& probe = tr_->layout.probe;
    return place_at(p.corner.x + probe.x, p.corner.y + probe.y);
}

int conversation_screen::first_place() const {
    for (const int id : {3, 9, 1})
        if (place_usable(id))
            return id;
    return no_place;
}

// A key moves the pointer to the place the layout's moves lead to, for the arrangement of the
// node's choices.
void conversation_screen::move_place(int direction) {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return;
    if (place_ < 1 || place_ > talk_layout::place_count) {
        place_ = first_place();
        return;
    }
    const auto& l = tr_->layout;
    const auto n = shown_node(static_cast<std::size_t>(node));
    const auto arrangement_at = static_cast<std::size_t>(right_count_of(n) + n.left_count * 3);
    if (arrangement_at >= l.arrangements.size())
        return;
    const auto arrangement = static_cast<std::size_t>(l.arrangements[arrangement_at]);
    if (arrangement >= l.moves.size())
        return;
    const int to = l.moves[arrangement][static_cast<std::size_t>(place_ - 1)]
                          [static_cast<std::size_t>(direction)];
    if (to < 1 || to > talk_layout::place_count)
        return;
    const auto& p = place_numbered(to);
    if (const int found = place_at(p.corner.x + l.probe.x, p.corner.y + l.probe.y);
        found != no_place)
        place_ = found;
}

int conversation_screen::choice_of(int place) const {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size() || place < 3 || place > 10)
        return -1;
    const auto n = shown_node(static_cast<std::size_t>(node));
    return place < 9 ? place - 3 : n.left_count + (place - 9);
}

int conversation_screen::lines_of_text() const {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return 0;
    const auto text = said(static_cast<std::size_t>(node));
    return 1 + static_cast<int>(std::count(text.begin(), text.end(), '\r'));
}

bool conversation_screen::words_below(std::size_t node, int first_line, int y) const {
    const auto text = said(node);
    const int lines = 1 + static_cast<int>(std::count(text.begin(), text.end(), '\r'));
    return lines > first_line &&
           y + (lines - first_line) * tr_->text_font.rows_in_units() > tr_->layout.text_depth;
}

void conversation_screen::draw_translator(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& l = tr_->layout;
    const auto& scene = scene_->image();
    ui::install_image_palette(r, scene);
    if (scene.pal) {
        auto colours = scene.pal->colors;
        for (const auto& run : tr_->recolour)
            for (std::size_t i = 0; i < run.count; ++i)
                colours[(run.to + i) % colours.size()] =
                    scene.pal->colors[(run.from + i) % colours.size()];
        r.set_palette(0, cycled_colours(colours));
    }
    r.clear(0, static_cast<render::color_index>(l.clear_colour));
    r.draw_sprite({}, l.scene.x, l.scene.y, scene);
    const int elapsed = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
    const int rel = elapsed - node_tick_;
    if (elapsed < 1)
        return; // (the scene is up a tick before the words are)

    // The bar under the window is drawn afresh with the node's choices.
    const auto pen = [](int colour) {
        return render::pen{static_cast<render::color_index>(colour), render::color_op::replace};
    };
    r.fill_rect({}, pen(l.bar.colour), l.bar.area);
    r.fill_rect({}, pen(l.button_area.colour), l.button_area.area);
    r.draw_sprite({}, l.scroll_up_at.x, l.scroll_up_at.y, sprites_.scroll_up);
    r.draw_sprite({}, l.scroll_down_at.x, l.scroll_down_at.y, sprites_.scroll_down);

    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return;
    const auto n = shown_node(static_cast<std::size_t>(node));

    // The words, a line to each of the original's line breaks, from the line the window is scrolled
    // to.
    r.fill_rect({}, pen(l.window_colour), l.window);
    bool more_below = false;
    {
        std::string text = said(static_cast<std::size_t>(node));
        render::text_style st;
        st.fg = static_cast<render::color_index>(l.text_colour);
        render::view window;
        window.origin_y = l.window.y;
        window.max_x = l.window.x + l.window.w - 1;
        window.max_y = l.window.h - 1;
        const int pitch = tr_->text_font.rows_in_units();
        const int k = pitch / 3;
        const int moved = elapsed - scroll_from_;
        // (a scroll down shows the old first line moving up, a scroll up the new one coming down)
        int step = 3, first_line = scrolled_, y = 0;
        if (scroll_dir_ == 2) {
            step = moved >= 7 ? 3 : moved >= 5 ? 2 : moved >= 2 ? 1 : 0;
            first_line = step == 3 ? scrolled_ + 1 : scrolled_;
            y = step == 3 ? 0 : 3 * k - pitch - step * k;
        } else if (scroll_dir_ == 1) {
            if (moved < 2) {
                first_line = scrolled_ + 1; // (the old words until the first frame)
            } else {
                step = moved >= 8 ? 3 : moved >= 7 ? 2 : moved >= 5 ? 1 : 0;
                y = -3 * k + step * k;
            }
        }
        more_below = words_below(static_cast<std::size_t>(node), first_line, y);
        int line_number = 0;
        std::size_t from = 0;
        while (from <= text.size()) {
            auto to = text.find('\r', from);
            const auto line =
                text.substr(from, to == std::string::npos ? std::string::npos : to - from);
            if (line_number++ >= first_line) {
                int x = l.text_x;
                if (tr_->centred)
                    x += (l.centred_width - r.text_width(tr_->text_font, line)) / 2;
                r.draw_text(window, tr_->text_font, st, x, y, line);
                y += pitch;
                if (y > l.text_depth)
                    break;
            }
            if (to == std::string::npos)
                break;
            from = to + 1;
        }
    }
    const bool more_above = scrolled_ > 0;

    // The choices: the left list in two columns, the right-hand buttons under each other.
    auto label = [&](int x, int y, const std::string& text) {
        render::text_style shadow, lit;
        shadow.fg = static_cast<render::color_index>(l.label_shadow);
        lit.fg = static_cast<render::color_index>(l.label_colour);
        r.draw_text({}, tr_->label_font, shadow, x + l.shadow.x, y + l.shadow.y, text);
        r.draw_text({}, tr_->label_font, lit, x, y, text);
    };
    for (int e = 0; e < n.left_count && e < 6; ++e) {
        const auto& at = place_numbered(3 + e);
        r.draw_sprite({}, at.corner.x, at.corner.y, sprites_.button);
        label(at.corner.x + l.left_label.x, at.corner.y + l.left_label.y,
              inserted(bin_->text_at(n.left[static_cast<std::size_t>(e)])));
    }
    for (int e = 0; e < right_count_of(n) && e < 2; ++e) {
        const auto& at = place_numbered(9 + e);
        r.draw_sprite({}, at.corner.x, at.corner.y, sprites_.button);
        label(l.right_label_x, at.corner.y + l.right_label_dy,
              inserted(bin_->text_at(n.right[static_cast<std::size_t>(e)])));
    }

    // The place the pointer is on is lit, and the lit part flashes (the scroll buttons only when
    // the words can be scrolled that way).
    const bool red = elapsed >= red_since_ && elapsed < red_since_ + 2;
    if (place_ >= 1 && place_ <= talk_layout::place_count && (rel >= first_toggle_ || lit_) &&
        !(taken_ >= 0 && elapsed >= dark_from()) && scroll_dir_ == 0) {
        const auto& at = place_numbered(place_);
        r.draw_sprite({}, at.corner.x, at.corner.y,
                      place_ == 1   ? sprites_.scroll_up_lit
                      : place_ == 2 ? sprites_.scroll_down_lit
                                    : sprites_.button_lit);
        const bool flashes =
            place_ > 2 || (place_ == 1 && more_above) || (place_ == 2 && more_below);
        if (flashes && red)
            r.replace_color(
                {},
                {at.left + l.lit_inset.x, at.top + l.lit_inset.y,
                 at.right - at.left - l.lit_inset.x, at.bottom - at.top - l.lit_inset.y},
                static_cast<render::color_index>(place_ > 2 ? l.choice_colour : l.arrow_colour),
                static_cast<render::color_index>(place_ > 2 ? l.choice_flash : l.arrow_flash));
    }
    // Scrolling arrows light when there are more words that way.
    const auto light = [&](const talk_layout::swap& s) {
        r.replace_color({}, s.area, static_cast<render::color_index>(s.from),
                        static_cast<render::color_index>(s.to));
    };
    if (more_above && place_ != 1 && red)
        light(l.more_above);
    if (more_below && place_ != 2 && red)
        light(l.more_below);
}

} // namespace starspeed::games::screens

// ---------------------------------------------------------------- TEMPORARY: as it was
namespace starspeed::games::screens {

namespace old_view {
// The sprites cut from the buttons' picture: (y, width, height); all are at x = 0.
struct cut {
    int y, w, h;
};
constexpr cut cuts[9] = {{0, 11, 19}, {20, 11, 19}, {40, 1, 1},   {60, 1, 1},  {80, 1, 1},
                         {100, 13, 7}, {120, 11, 19}, {140, 11, 19}, {160, 13, 7}};
constexpr int scroll_up_sprite = 0, scroll_down_sprite = 1, button_sprite = 5, picked_sprite = 8;

// Where the translator's parts are on the screen.
constexpr int window_x = 0x3f, window_y = 0x6f, window_w = 0xf8, window_h = 0x3d, text_x = 0x41;
constexpr int bar_fill = 0x16, button_area_fill = 0x15, text_colour = 10;
constexpr int label_colour = 15, label_shadow = 8, line_flash = 0x0c, button_colour = 0x1d;
constexpr int no_place = 99;

// The panel's places, from its table: seven words each (left, right, top, bottom, the corner of the
// sprite, the number).
struct region {
    int x1, x2, y1, y2, cx, cy, id;
};
region region_of(const std::vector<std::uint8_t>& table, int id) {
    auto word = [&](int at) {
        const auto i = static_cast<std::size_t>(id * 14 + at * 2);
        return i + 1 < table.size() ? static_cast<int>(static_cast<std::int16_t>(table[i] | table[i + 1] << 8)) : 0;
    };
    return {word(0), word(1), word(2), word(3), word(4), word(5), word(6)};
}

// The colours the scene's terrain turns (the original's lists, one for each kind of terrain: the first
// colour, how many, which way).
struct turning {
    int first, count, way;
};
std::vector<turning> turns_of(int terrain) {
    switch (terrain) {
    case 1: return {{0xC0, 16, 1}};
    case 3: return {{0xB0, 32, 1}};
    case 4: return {{0xD0, 16, 1}, {0xB0, 16, 1}};
    case 5: return {{0xE0, 4, 1}};
    case 6: return {{0xF0, 12, 1}};
    case 8: return {{0x80, 32, 1}};
    case 9: return {{0xD0, 32, -1}};
    case 10: return {{0xD0, 32, 1}};
    case 13: case 14: return {{0xD0, 16, 1}};
    case 15: case 16: return {{0x90, 32, 1}};
    case 19: return {{0x70, 16, 1}};
    default: return {};
    }
}

content::image old_crop(const content::image& from, const cut& c) {
    content::image out;
    out.width = c.w, out.height = c.h;
    out.pixels.resize(static_cast<std::size_t>(c.w * c.h));
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x)
            out.pixels[static_cast<std::size_t>(y * c.w + x)] =
                from.pixels[static_cast<std::size_t>((c.y + y) * from.width + x)];
    return out;
}
} // namespace old_view

std::array<int, 6> conversation_screen::old_region(int id) const {
    const auto r = old_view::region_of(tr_->regions, id);
    return {r.x1, r.x2, r.y1, r.y2, r.cx, r.cy};
}

void conversation_screen::old_set_sprites() {
    for (std::size_t i = 0; i < old_sprites_.size(); ++i)
        old_sprites_[i] = old_view::old_crop(*tr_->buttons, old_view::cuts[i]);
}

std::array<content::rgb, 256>
conversation_screen::old_cycled_colours(const std::array<content::rgb, 256>& base) const {
    auto out = base;
    auto turns = old_view::turns_of(terrain_);
    if (terrain_ == 2)
        turns = {{0xB0, 16, 1}, {0xC0, 16, 1}, {0xD0, 16, 1}};
    for (const auto& t : turns) {
        const int k = terrain_ == 2 ? flicker_turns_ % t.count : ((turned_ % t.count) + t.count) % t.count;
        for (int i = 0; i < t.count; ++i) {
            const int from = ((i - t.way * k) % t.count + t.count) % t.count;
            out[static_cast<std::size_t>(t.first + i)] = base[static_cast<std::size_t>(t.first + from)];
        }
    }
    return out;
}

int conversation_screen::old_place_at(int x, int y) const {
    for (int id = 1; id <= 10; ++id) {
        const auto r = old_view::region_of(tr_->regions, id);
        if (r.x1 < x && x < r.x2 && r.y1 < y && y < r.y2)
            return place_usable(id) ? id : no_place;
    }
    return no_place;
}

int conversation_screen::old_start_place() const {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size() || !runner_.current())
        return no_place;
    const auto n = shown_node(static_cast<std::size_t>(node));
    const int index = (n.left_count == 0 ? 7 : 1) + runner_.entry(); // (the place's number less one)
    if (index < 0 || index >= 10)
        return no_place;
    const auto r = old_view::region_of(tr_->regions, index + 1);
    return old_place_at(r.cx + 3, r.cy + 2);
}

void conversation_screen::old_move_place(int direction) {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return;
    if (place_ < 1 || place_ > 10) {
        place_ = first_place();
        return;
    }
    const auto n = shown_node(static_cast<std::size_t>(node));
    const auto layout_at = static_cast<std::size_t>(right_count_of(n) + n.left_count * 3);
    if (layout_at >= tr_->classes.size())
        return;
    const int layout = tr_->classes[layout_at];
    const auto at = static_cast<std::size_t>(direction + (layout * 10 + place_) * 4);
    if (at >= tr_->navigation.size())
        return;
    const auto to = old_view::region_of(tr_->regions, tr_->navigation[at] + 1);
    if (const int found = old_place_at(to.cx + 3, to.cy + 2); found != no_place)
        place_ = found;
}

bool conversation_screen::old_words_below(std::size_t node, int first_line, int y) const {
    const auto text = said(node);
    const int lines = 1 + static_cast<int>(std::count(text.begin(), text.end(), '\r'));
    return lines > first_line && y + (lines - first_line) * tr_->text_font.rows_in_units() > 0x3c;
}

void conversation_screen::old_draw_translator(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& scene = scene_->image();
    ui::install_image_palette(r, scene);
    if (scene.pal) {
        auto colours = scene.pal->colors;
        for (const auto& run : tr_->recolour)
            for (std::size_t i = 0; i < run.count; ++i)
                colours[(run.to + i) % colours.size()] = scene.pal->colors[(run.from + i) % colours.size()];
        r.set_palette(0, old_cycled_colours(colours));
    }
    r.clear(0, 0);
    r.draw_sprite({}, 0, 0, scene);
    const int elapsed = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
    const int rel = elapsed - node_tick_;
    if (elapsed < 1)
        return; // (the scene is up a tick before the words are)

    // The bar under the window is drawn afresh with the node's choices.
    r.fill_rect({}, {old_view::bar_fill, render::color_op::replace}, {0x3c, 0xae, 0xd0, 0x1a});
    r.fill_rect({}, {old_view::button_area_fill, render::color_op::replace},
                {0x110, 0xb0, 0x29, 0x15});
    r.draw_sprite({}, 0x31, 0x78, old_sprites_[old_view::scroll_up_sprite]);
    r.draw_sprite({}, 0x31, 0x8c, old_sprites_[old_view::scroll_down_sprite]);

    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return;
    const auto n = shown_node(static_cast<std::size_t>(node));

    // The words, a line to each of the original's line breaks, from the line the window is scrolled to.
    r.fill_rect({}, {0, render::color_op::replace},
                {old_view::window_x, old_view::window_y, old_view::window_w, old_view::window_h});
    bool more_below = false;
    {
        std::string text = said(static_cast<std::size_t>(node));
        render::text_style st;
        st.fg = old_view::text_colour;
        render::view window;
        window.origin_y = old_view::window_y;
        window.max_x = old_view::window_x + old_view::window_w - 1;
        window.max_y = old_view::window_h - 1;
        const int pitch = tr_->text_font.rows_in_units();
        const int k = pitch / 3;
        const int moved = elapsed - scroll_from_;
        // (a scroll down shows the old first line moving up, a scroll up the new one coming down)
        int step = 3, first_line = scrolled_, y = 0;
        if (scroll_dir_ == 2) {
            step = moved >= 7 ? 3 : moved >= 5 ? 2 : moved >= 2 ? 1 : 0;
            first_line = step == 3 ? scrolled_ + 1 : scrolled_;
            y = step == 3 ? 0 : 3 * k - pitch - step * k;
        } else if (scroll_dir_ == 1) {
            if (moved < 2) {
                first_line = scrolled_ + 1; // (the old words until the first frame)
            } else {
                step = moved >= 8 ? 3 : moved >= 7 ? 2 : moved >= 5 ? 1 : 0;
                y = -3 * k + step * k;
            }
        }
        more_below = old_words_below(static_cast<std::size_t>(node), first_line, y);
        int line_number = 0;
        (void)step;
        std::size_t from = 0;
        while (from <= text.size()) {
            auto to = text.find('\r', from);
            const auto line = text.substr(from, to == std::string::npos ? std::string::npos : to - from);
            if (line_number++ >= first_line) {
                int x = old_view::text_x;
                if (tr_->centred)
                    x += (0xf6 - r.text_width(tr_->text_font, line)) / 2;
                r.draw_text(window, tr_->text_font, st, x, y, line);
                y += pitch;
                if (y > 0x3c)
                    break;
            }
            if (to == std::string::npos)
                break;
            from = to + 1;
        }
    }
    const bool more_above = scrolled_ > 0;

    // The choices: the left list in two columns, the right-hand buttons under each other.
    auto label = [&](int x, int y, const std::string& text) {
        render::text_style shadow, lit;
        shadow.fg = old_view::label_shadow;
        lit.fg = old_view::label_colour;
        r.draw_text({}, tr_->label_font, shadow, x + 1, y + 1, text);
        r.draw_text({}, tr_->label_font, lit, x, y, text);
    };
    for (int e = 0; e < n.left_count && e < 6; ++e) {
        const auto at = old_view::region_of(tr_->regions, 3 + e);
        r.draw_sprite({}, at.cx, at.cy, old_sprites_[old_view::button_sprite]);
        label(at.cx + 0x11, at.cy + 1, inserted(bin_->text_at(n.left[static_cast<std::size_t>(e)])));
    }
    for (int e = 0; e < right_count_of(n) && e < 2; ++e) {
        const auto at = old_view::region_of(tr_->regions, 9 + e);
        r.draw_sprite({}, at.cx, at.cy, old_sprites_[old_view::button_sprite]);
        label(0x121, at.cy + 1, inserted(bin_->text_at(n.right[static_cast<std::size_t>(e)])));
    }

    // The place the pointer is on is lit, and the lit part flashes (the scroll buttons only when the
    // words can be scrolled that way).
    if (place_ >= 1 && place_ <= 10 && (rel >= first_toggle_ || lit_) && !(taken_ >= 0 && elapsed >= dark_from()) &&
        scroll_dir_ == 0) {
        const auto at = old_view::region_of(tr_->regions, place_);
        r.draw_sprite({}, at.cx, at.cy,
                      old_sprites_[place_ == 1   ? 6
                                   : place_ == 2 ? 7
                                                 : old_view::picked_sprite]);
        const bool flashes = place_ > 2 || (place_ == 1 && more_above) || (place_ == 2 && more_below);
        if (flashes && elapsed >= red_since_ && elapsed < red_since_ + 2)
            r.replace_color({}, {at.x1 + 2, at.y1 + 2, at.x2 - at.x1 - 2, at.y2 - at.y1 - 2},
                            place_ > 2 ? old_view::button_colour : 0x13,
                            place_ > 2 ? old_view::line_flash : 0x11);
    }
    // Scrolling arrows light when there are more words that way.
    if (more_above && place_ != 1 && elapsed >= red_since_ && elapsed < red_since_ + 2)
        r.replace_color({}, {0x32, 0x79, 9, 0x12}, 0x13, 0x11);
    if (more_below && place_ != 2 && elapsed >= red_since_ && elapsed < red_since_ + 2)
        r.replace_color({}, {0x32, 0x8d, 9, 0x12}, 0x13, 0x11);
}

} // namespace starspeed::games::screens
