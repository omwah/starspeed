// The translator display: the scene of the species (a terrain picture with the species' animation,
// which draws the panel too), the lines the alien says in the window, and the choices on buttons
// under it. Every place, size and colour is the layout's (the original games' own are their
// content's default).
#include "games/common/screens/drawn_entries.h"
#include "games/common/screens/picture_slice.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace starspeed::games::screens {

namespace {
constexpr int no_place = 99;

/// The part `c` of a picture; what lies outside the picture is clear (and the part is never
/// larger than the picture).
content::image crop(const content::image& from, const render::rect& c) {
    return slice_of(from, c.x, c.y, c.w, c.h);
}

/// A clear palette picture of the size of `of`, with its palette.
content::image clear_over(const content::image& of) {
    content::image out;
    out.width = of.width, out.height = of.height;
    out.pixels.assign(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height),
                      0);
    out.pal = of.pal, out.pal_first = of.pal_first, out.pal_last = of.pal_last;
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
    drawn_ = sprite_pictures(16);
    terrain_figures_.clear();
    for (const auto& s : tr_->terrain_sprites)
        terrain_figures_.emplace_back(s.sheet).show(s.tag);
    // (Actors in palette entries and a terrain in full colour cannot be put on one picture, nor can
    // actors in full colour and a terrain of either kind: their sizes change with the page's.)
    terrain_apart_ = full_colour_terrain() || !terrain_figures_.empty() ||
                     std::ranges::any_of(tr_->pan->sprites, [](const content::image& s) {
                         return s.format == content::pixel_format::rgba8;
                     });
    scene_ = std::make_unique<animated_scene>(terrain_apart_ ? clear_over(*tr_->backdrop)
                                                             : *tr_->backdrop,
                                              tr_->pan, static_cast<std::int16_t>(runner_.music()));
    if (tr_->sprite)
        speaker_view_ = std::make_unique<sprite_speaker_view>(tr_->sprite);
    auto& l = tr_->layout;
    const auto& b = *tr_->buttons;
    given_.take(talk_colours(l));
    if (given_.any_own()) {
        const auto of_buttons = ui::entries_used(b);
        // (What flashes is found in the buttons' picture by its entry.)
        if (const auto& colours = scene_->image().pal) {
            for (int* const colour :
                 {&l.choice_colour, &l.arrow_colour, &l.more_above.from, &l.more_below.from})
                *colour = ui::entry_among(*colour, *colours, of_buttons);
            given_.take(talk_colours(l));
        }
        scene_entries_ = of_buttons | ui::entries_used(*tr_->backdrop) | entries_drawn(*tr_->pan);
        if (tr_->sprite && tr_->sprite->sheet)
            scene_entries_ |= entries_drawn(*tr_->sprite->sheet);
        for (const auto& s : tr_->terrain_sprites)
            if (s.sheet)
                scene_entries_ |= entries_drawn(*s.sheet);
        turning_entries_.reset();
        if (const auto* const turning = terrain_colours(); turning && !full_colour_terrain())
            for (const auto& turn : turning->turns)
                for (int i = 0; i < turn.count; ++i)
                    turning_entries_.set(static_cast<std::size_t>((turn.first + i) & 0xFF));
    }
    sprites_ = {crop(b, l.scroll_up_cut),
                crop(b, l.scroll_down_cut),
                crop(b, l.button_cut),
                crop(b, l.scroll_up_lit_cut),
                crop(b, l.scroll_down_lit_cut),
                crop(b, l.button_lit_cut),
                crop(b, l.right_button_cut.value_or(l.button_cut)),
                crop(b, l.right_button_lit_cut.value_or(l.button_lit_cut))};
    // (A call between ships offers no trade: the offers are taken from what is shown.)
    if (tr_->ship_talk) {
        runner_.hide_actions({"trade"});
        rebuild_menu();
    } else if (runner_.asks_answers()) {
        // (The panel has places for fewer of a script's answers than the page had.)
        rebuild_menu();
    }
}

void conversation_screen::place_colours(render::renderer& r, bool over) {
    if (!given_.any_own() || r.draws_own_colours()) // (which draws them as they are)
        return;
    const auto used = over ? scene_entries_ | r.entries_shown() : scene_entries_;
    auto& places = places_.in(r.palette(), used, given_.all(), turning_entries_);
    given_.put(talk_colours(tr_->layout), places);
    if (over)
        places.show_over(r);
    else
        places.show(r);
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
    // (A terrain in full colour has no entries to turn.)
    if (!colours || full_colour_terrain())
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
    for (int id = 1; id <= tr_->layout.total_places(); ++id) {
        const auto& p = place_numbered(id);
        if (p.left < x && x < p.right && p.top < y && y < p.bottom)
            return place_usable(id) ? id : no_place;
    }
    return no_place;
}

int conversation_screen::right_count_of(const node_answers& n) const {
    if (n.right_count() == 2 && vars_ && !tr_->fight_flag.empty()) {
        const auto flag = vars_->find(tr_->fight_flag);
        if (flag != vars_->end() && flag->second != 0 && panel_label(n.right[1]) == "FIGHT")
            return 1;
    }
    return n.right_count();
}

bool conversation_screen::place_usable(int place) const {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return false;
    const auto n = shown_node(static_cast<std::size_t>(node));
    const auto& l = tr_->layout;
    return place < l.first_button() ? place <= n.left_count() + talk_layout::scroll_count
                                    : place <= right_count_of(n) + l.first_button() - 1;
}

// Where the pointer starts in a node: the place the state's entry number names.
int conversation_screen::start_place() const {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size() || !runner_.current())
        return no_place;
    const auto n = shown_node(static_cast<std::size_t>(node));
    // (the place's number less one: for no left-hand choices, the entry counts from two places
    // before the buttons)
    const int index = (n.left_count() == 0 ? tr_->layout.first_button() - 2 : 1) + runner_.entry();
    if (index < 0 || index >= tr_->layout.total_places())
        return no_place;
    const auto& p = place_numbered(index + 1);
    const auto& probe = tr_->layout.probe;
    return place_at(p.corner.x + probe.x, p.corner.y + probe.y);
}

int conversation_screen::first_place() const {
    for (const int id : {tr_->layout.first_choice(), tr_->layout.first_button(), 1})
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
    const auto& l = tr_->layout;
    if (place_ < 1 || place_ > l.total_places()) {
        place_ = first_place();
        return;
    }
    const auto n = shown_node(static_cast<std::size_t>(node));
    const auto arrangement_at = l.arrangement_index(n.left_count(), right_count_of(n));
    if (arrangement_at >= l.arrangements.size())
        return;
    const auto arrangement = static_cast<std::size_t>(l.arrangements[arrangement_at]);
    if (arrangement >= l.moves.size())
        return;
    const int to = l.moves[arrangement][static_cast<std::size_t>(place_ - 1)]
                          [static_cast<std::size_t>(direction)];
    if (to < 1 || to > l.total_places())
        return;
    const auto& p = place_numbered(to);
    if (const int found = place_at(p.corner.x + l.probe.x, p.corner.y + l.probe.y);
        found != no_place)
        place_ = found;
}

int conversation_screen::choice_of(int place) const {
    const int node = runner_.node();
    const auto& l = tr_->layout;
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size() ||
        place < l.first_choice() || place > l.total_places())
        return -1;
    const auto n = shown_node(static_cast<std::size_t>(node));
    return place < l.first_button() ? place - l.first_choice()
                                    : n.left_count() + (place - l.first_button());
}

int conversation_screen::lines_of_text() const {
    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return 0;
    const auto text = panel_words(static_cast<std::size_t>(node));
    return 1 + static_cast<int>(std::count(text.begin(), text.end(), '\r'));
}

bool conversation_screen::words_below(std::size_t node, int first_line, int y) const {
    const auto text = panel_words(node);
    const int lines = 1 + static_cast<int>(std::count(text.begin(), text.end(), '\r'));
    return lines > first_line &&
           y + (lines - first_line) * tr_->text_font.rows_in_units() > tr_->layout.text_depth;
}

const content::image& conversation_screen::as_drawn(const render::renderer& r,
                                                    const content::image& p) {
    return p.format != content::pixel_format::rgba8 || r.draws_full_colour()
               ? p
               : drawn_.entries_of(p, r.palette());
}

void conversation_screen::draw_scene(render::renderer& r, const render::view& v, int x, int y,
                                     int w, int h, bool stretched) {
    const auto put = [&](const content::image& p) {
        if (stretched)
            r.draw_sprite_scaled(v, x, y, w, h, p);
        else
            r.draw_sprite(v, x, y, p);
    };
    if (terrain_apart_) {
        put(as_drawn(r, *tr_->backdrop));
        // (The sprites are cut to the terrain, and to the view.)
        const int left = std::max(0, x), top = std::max(0, y);
        render::view inside = v;
        inside.origin_x += left, inside.origin_y += top;
        inside.max_x = std::min(v.max_x, x + w - 1) - left;
        inside.max_y = std::min(v.max_y, y + h - 1) - top;
        const auto scale = stretched ? sprite_scale{w, tr_->backdrop->width} : sprite_scale{};
        for (std::size_t i = 0; i < terrain_figures_.size(); ++i)
            terrain_figures_[i].draw(r, inside, x - left, y - top, tr_->terrain_sprites[i].at_x,
                                     tr_->terrain_sprites[i].at_y, scale);
        if (tr_->pan->sprites.empty())
            return;
        // (Those in full colour are drawn one by one, and no others are then on the scene's.)
        if (tr_->pan->sprites.front().format == content::pixel_format::rgba8) {
            for (const auto& s : scene_->full_colour_shown())
                draw_full_picture(r, inside, x - left, y - top, s.x, s.y, *s.sprite, scale, drawn_);
            return;
        }
    }
    put(scene_->image());
}

speaker_stage conversation_screen::scene_stage(const render::rect& area) const {
    speaker_stage out;
    out.area = area;
    const int given = speaker_view_ ? speaker_view_->speaker().space_w : 0;
    out.across = given > 0 ? given : scene_->image().width;
    out.in_entries = !full_colour_terrain();
    if (const auto* const colours = terrain_colours(); colours && out.in_entries)
        for (const auto& turn : colours->turns)
            for (int i = 0; i < turn.count; ++i)
                out.turning.set(static_cast<std::size_t>((turn.first + i) & 0xFF));
    return out;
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
    place_colours(r, false);
    r.clear(0, render::ink(l.clear_colour));
    draw_scene(r, {}, l.scene.x, l.scene.y, scene.width, scene.height, false);
    if (speaker_view_) {
        // (A speaker that is a sprite is drawn over the scene, inside it.)
        render::view inside;
        inside.origin_x = l.scene.x, inside.origin_y = l.scene.y;
        inside.max_x = scene.width - 1, inside.max_y = scene.height - 1;
        // (A `space` says how wide a scene the sheet is drawn for: the scene here is this wide.)
        const int drawn_for = speaker_view_->speaker().space_w;
        const auto scale = drawn_for > 0 ? sprite_scale{scene.width, drawn_for} : sprite_scale{};
        const auto stage = scene_stage({0, 0, scene.width, scene.height});
        speaker_view_->draw(r, inside, 0, 0, scale, &stage);
    }
    const int elapsed = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
    const int rel = elapsed - node_tick_;
    if (elapsed < 1)
        return; // (the scene is up a tick before the words are)

    // The bar under the window is drawn afresh with the node's choices.
    const auto pen = [](int colour) {
        return render::pen{render::ink(colour), render::color_op::replace};
    };
    r.fill_rect({}, pen(l.bar.colour), l.bar.area);
    r.fill_rect({}, pen(l.button_area.colour), l.button_area.area);
    const auto draw_button = [&](const talk_layout::point& at, const content::image& picture) {
        r.draw_sprite({}, at.x, at.y, as_drawn(r, picture));
    };
    // (What `replace_color` does to entries, for the picture of a button in full colour at `at`.)
    const auto recolour_button = [&](const talk_layout::point& at, const content::image& picture,
                                     const render::rect& area, int from, int to) {
        if (picture.format != content::pixel_format::rgba8)
            return;
        auto part = recoloured_part(picture, {area.x - at.x, area.y - at.y, area.w, area.h},
                                    ui::rgb_in(r.palette(), from), ui::rgb_in(r.palette(), to));
        // (In 256 colours too: the nearest entry need not be `from`, where two are one colour.)
        if (!r.draws_full_colour())
            part = render::in_nearest_entries(part, r.palette());
        r.draw_sprite({}, at.x, at.y, part);
    };
    draw_button(l.scroll_up_at, sprites_.scroll_up);
    draw_button(l.scroll_down_at, sprites_.scroll_down);

    const int node = runner_.node();
    if (node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return;
    const auto n = shown_node(static_cast<std::size_t>(node));

    // The words, a line to each of the original's line breaks, from the line the window is scrolled
    // to.
    r.fill_rect({}, pen(l.window_colour), l.window);
    bool more_below = false;
    {
        std::string text = panel_words(static_cast<std::size_t>(node));
        render::text_style st;
        st.fg = render::ink(l.text_colour);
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
        shadow.fg = render::ink(l.label_shadow);
        lit.fg = render::ink(l.label_colour);
        r.draw_text({}, tr_->label_font, shadow, x + l.shadow.x, y + l.shadow.y, text);
        r.draw_text({}, tr_->label_font, lit, x, y, text);
    };
    for (int e = 0; e < n.left_count() && e < l.choice_count; ++e) {
        const auto& at = place_numbered(l.first_choice() + e);
        draw_button(at.corner, sprites_.button);
        label(at.corner.x + l.left_label.x, at.corner.y + l.left_label.y,
              panel_label(n.left[static_cast<std::size_t>(e)]));
    }
    for (int e = 0; e < right_count_of(n) && e < l.button_count; ++e) {
        const auto& at = place_numbered(l.first_button() + e);
        draw_button(at.corner, sprites_.right_button);
        label(l.right_label_dx ? at.corner.x + *l.right_label_dx : l.right_label_x,
              at.corner.y + l.right_label_dy, panel_label(n.right[static_cast<std::size_t>(e)]));
    }

    // The place the pointer is on is lit, and the lit part flashes (the scroll buttons only when
    // the words can be scrolled that way).
    const bool red = elapsed >= red_since_ && elapsed < red_since_ + 2;
    if (place_ >= 1 && place_ <= l.total_places() && (rel >= first_toggle_ || lit_) &&
        !(taken_ >= 0 && elapsed >= dark_from()) && scroll_dir_ == 0) {
        const auto& at = place_numbered(place_);
        const auto& lit = place_ == 1                  ? sprites_.scroll_up_lit
                          : place_ == 2                ? sprites_.scroll_down_lit
                          : place_ >= l.first_button() ? sprites_.right_button_lit
                                                       : sprites_.button_lit;
        const bool flashes =
            place_ > 2 || (place_ == 1 && more_above) || (place_ == 2 && more_below);
        const render::rect flash{at.left + l.lit_inset.x, at.top + l.lit_inset.y,
                                 at.right - at.left - l.lit_inset.x,
                                 at.bottom - at.top - l.lit_inset.y};
        const int from = place_ > 2 ? l.choice_colour : l.arrow_colour,
                  to = place_ > 2 ? l.choice_flash : l.arrow_flash;
        draw_button(at.corner, lit);
        if (flashes && red)
            recolour_button(at.corner, lit, flash, from, to);
        // (A lit picture that covers its button would blank the label: it is written again.)
        if (l.label_over_lit && place_ > l.scroll_count) {
            if (place_ >= l.first_button()) {
                const int e = place_ - l.first_button();
                if (e < right_count_of(n))
                    label(l.right_label_dx ? at.corner.x + *l.right_label_dx : l.right_label_x,
                          at.corner.y + l.right_label_dy,
                          panel_label(n.right[static_cast<std::size_t>(e)]));
            } else if (const int e = place_ - l.first_choice(); e < n.left_count())
                label(at.corner.x + l.left_label.x, at.corner.y + l.left_label.y,
                      panel_label(n.left[static_cast<std::size_t>(e)]));
        }
        if (flashes && red)
            r.replace_color({}, flash, render::ink(from), render::ink(to));
    }
    // Scrolling arrows light when there are more words that way.
    const auto light = [&](const talk_layout::swap& s, const talk_layout::point& at,
                           const content::image& button) {
        r.replace_color({}, s.area, render::ink(s.from), render::ink(s.to));
        recolour_button(at, button, s.area, s.from, s.to);
    };
    if (more_above && place_ != 1 && red)
        light(l.more_above, l.scroll_up_at, sprites_.scroll_up);
    if (more_below && place_ != 2 && red)
        light(l.more_below, l.scroll_down_at, sprites_.scroll_down);
}

} // namespace starspeed::games::screens
