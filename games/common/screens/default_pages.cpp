#include "games/common/screens/default_pages.h"

#include <algorithm>
#include <cmath>

namespace starspeed::games::screens {

namespace {

/// Between the edge of the replies' menu and its buttons.
int default_answers_inset(const default_metrics& m) {
    return std::max(2, m.pad / 2);
}

} // namespace

default_metrics default_metrics_for(const default_page_frame& frame, const content::font& body) {
    default_metrics m;
    m.text = std::max(1, body.rows_in_units());
    m.glyph = std::max(1, body.units(body.has('M') ? body.advance('M') : 8));
    // As many pixels to a unit as set about thirty lines of the font to the frame's height; a
    // finer font is drawn at least as fine as it is cut (a divisor of the frame, so that the
    // space fills it).
    int pixels = static_cast<int>(std::lround(frame.height / (30.0 * m.text)));
    pixels = std::clamp(std::max(pixels, body.detail), 1, 16);
    while (pixels > 1 && (frame.width % pixels != 0 || frame.height % pixels != 0))
        --pixels;
    m.space.width = std::max(1, frame.width / pixels);
    m.space.height = std::max(1, frame.height / pixels);
    m.space.shape = frame.square ? core::layout_space::pixel_shape::square
                                 : core::layout_space::pixel_shape::tall;
    const int gap = m.space.height >= 300 ? std::max(2, m.text / 4) : 1;
    m.row = m.text + gap;
    m.margin = std::max(6, m.space.height / 40);
    m.pad = std::max(3, m.row / 3);
    return m;
}

system_view_layout default_system_view_layout(const default_metrics& m, bool descriptions,
                                              bool picture, bool fuel) {
    system_view_layout l;
    const int W = m.space.width, H = m.space.height, row = m.row, text = m.text;
    const int mg = m.margin, pd = m.pad;
    l.space = m.space;
    l.title = {0, W, mg};
    const int top = mg + text + mg;

    // How much the page can hold: the facts take some lines (the owner, the status, the position, the
    // heading of the deposits, the deposits, a description, what mining said), the menu six.
    struct plan {
        bool merged = false, hint = true;
        int deposits = 1, description = 0;
    };
    const auto facts_rows = [fuel](const plan& p) {
        return (p.merged ? 2 : 3) + (fuel ? 1 : 0) + 1 + p.deposits + p.description + 1;
    };
    const auto facts_height = [&](const plan& p) { return 2 * pd + facts_rows(p) * row; };
    const int menu_height = 2 * pd + 6 * row;
    const auto fits = [&](const plan& p) {
        const int below = p.hint ? mg + text : 0;
        const int body = facts_height(p) + mg + menu_height;
        return top + body + mg + below + mg <= H;
    };
    plan chosen{true, false, 1, 0};
    bool found = false;
    for (const bool merged : {false, true}) {
        for (const bool hint : {true, false}) {
            for (const int description : {descriptions ? 2 : 0, 0}) {
                for (int deposits = 4; deposits >= 1 && !found; --deposits) {
                    const plan p{merged, hint, deposits, description};
                    if (fits(p))
                        chosen = p, found = true;
                }
                if (found)
                    break;
            }
            if (found)
                break;
        }
        if (found)
            break;
    }
    const plan& p = chosen;

    // The frames: the facts (with the picture beside them in a wide space), and the menu under them.
    const bool beside = picture && m.wide();
    const int facts_h = facts_height(p);
    const int facts_w = beside ? (W - 3 * mg) / 2 : W - 2 * mg;
    l.frame = {mg, top, facts_w, facts_h};
    if (beside) {
        const int x = mg + facts_w + mg;
        l.picture = system_view_layout::picture_area{{x, top, W - mg - x, facts_h}, "systems", true};
    }
    const int menu_x = mg, menu_w = W - 2 * mg, menu_y = top + facts_h + mg, menu_h = menu_height;
    l.menu_frame = render::rect{menu_x, menu_y, menu_w, menu_h};

    const int ix = mg + pd + 1, inner = facts_w - 2 * pd - 2;
    int y = top + pd;
    l.owner = {ix, y};
    if (p.merged)
        l.status = {ix + inner / 2, y};
    else
        l.status = {ix, y += row};
    l.position = {ix, y += row};
    if (fuel)
        l.fuel = system_view_layout::place{ix, y += row};
    l.deposits_heading = {ix, y += row};
    const int columns = inner >= 40 * m.glyph ? 2 : 1;
    l.deposits = {{ix + 2 * m.glyph, y + row}, columns, inner / columns, row};
    l.nothing = l.deposits.first;
    y += row * p.deposits;
    if (p.description > 0)
        l.description = system_view_layout::description_lines{{ix, y + row}, inner, p.description,
                                                              row};
    y += row * p.description;
    l.message = {ix, y + row};

    // (The menu's room: the page draws it as wide as its lines' words need.)
    l.menu = {{menu_x + pd + 2, menu_y + pd}, menu_w - 2 * pd, row};
    l.pointer = pointer_places_of(l.menu);
    if (p.hint) {
        l.hint = system_hint;
        l.hint_at = {mg, H - mg - text};
    }
    l.hide_closed = true;
    l.panels = true;
    return l;
}

chart_layout default_chart_layout(const default_metrics& m) {
    chart_layout l = original_chart_layout();
    l.space = m.space;
    auto& plain = l.plain;
    const int H = m.space.height;
    plain.title = {m.margin, m.margin};
    plain.help = {m.margin, H - m.margin - m.text};
    plain.list = {m.margin, m.margin + m.text + m.margin};
    plain.list_bottom = plain.help.y - m.margin;
    plain.list_step = m.row;
    plain.title_words = "STAR CHART";
    plain.help_words = chart_hint;
    plain.chosen_mark = "> ";
    plain.other_mark = "  ";
    // The chosen system's journey is told in the right half beside the list, from its top (a
    // narrow page has less room, but the names are short).
    const int right = m.space.width / 2;
    plain.fuel_required = {right, plain.list.y};
    plain.fuel_onboard = {right, plain.list.y + m.row};
    plain.distance = {right, plain.list.y + 2 * m.row};
    l.menu_keys = true;
    return l;
}

default_talk_geometry default_talk_geometry_for(const default_metrics& m, int count,
                                                int choices_h) {
    default_talk_geometry g;
    const int W = m.space.width, mg = m.margin, pd = m.pad;
    g.wide = m.wide();
    g.top = g.wide ? mg : mg + m.text + mg;
    g.hint_y = m.space.height - mg - m.text;
    g.button_h = m.row + 4;
    g.step = g.button_h + 2;
    const int room = g.hint_y - mg - g.top; // for the words, the buttons and the gap between them
    const int edges = 2 * default_answers_inset(m), between = g.step - g.button_h;
    const int most_choices = std::max(1, ((room - mg) / 2 - edges + between) / g.step);
    const auto tall = [&](int rows) { return rows * g.step - between + edges; };
    g.choice_rows = std::clamp(count, 1, most_choices);
    g.choices_h = choices_h > 0 ? std::min(choices_h, tall(most_choices)) : tall(g.choice_rows);
    g.words_h = std::max(2 * pd + m.row, room - mg - g.choices_h);
    g.choices_y = g.top + g.words_h + mg;
    if (g.wide) {
        const int scene_w = (W - 3 * mg) / 2;
        g.scene = {mg, g.top, scene_w, g.words_h};
        g.words = {mg + scene_w + mg, g.top, W - mg - (mg + scene_w + mg), g.words_h};
    } else {
        g.words = {mg, g.top, W - 2 * mg, g.words_h};
    }
    return g;
}

ui::words_box_look default_talk_geometry::words_look(const default_metrics& m,
                                                     const ui::theme& colours) const {
    ui::words_box_look look;
    look.area = words;
    look.pad = m.pad, look.row = m.row, look.text = m.text;
    look.colour = colours.text, look.speaker_colour = colours.highlight;
    look.pages_colour = colours.dim;
    look.panel = colours.panel, look.frame = colours.frame;
    look.speaker = wide;
    return look;
}

ui::answer_list_look default_talk_geometry::answers_look(const default_metrics& m) const {
    ui::answer_list_look look;
    // (In the middle, two thirds of a wide page at the widest: a longer reply goes on in a second
    // line.)
    const int room = m.space.width - 2 * m.margin;
    look.w = wide ? std::min(room, m.space.width * 2 / 3) : room;
    look.x = (m.space.width - look.w) / 2, look.y = choices_y;
    look.stands = ui::box_align::centre;
    look.most_h = choices_h, look.rows = choice_rows;
    look.button_h = button_h, look.step = step, look.row = m.row;
    look.pad = m.pad, look.text = m.text, look.inset = default_answers_inset(m);
    look.least_w = std::min(look.w, 10 * m.text);
    return look;
}

default_talk_page default_talk_page_for(const default_metrics& m, const render::renderer& r,
                                        const content::font& font, const ui::answer_list& list) {
    const int count = static_cast<int>(list.items().size());
    // (First with room for them all, to know how tall that is; then in the room there is.)
    auto free = default_talk_geometry_for(m, count).answers_look(m);
    free.rows = std::max(1, count), free.most_h = 0;
    default_talk_page page;
    page.places = default_talk_geometry_for(m, count, list.place(r, font, free).area.h);
    page.replies = list.place(r, font, page.places.answers_look(m));
    return page;
}

default_trade_geometry default_trade_geometry_for(const default_metrics& m, int buttons) {
    default_trade_geometry g;
    const int W = m.space.width, H = m.space.height;
    g.wide = m.wide();
    g.hint_y = H - m.margin - m.text;
    g.button_h = m.row + 2;
    const int across = std::max(buttons, 3);
    if (g.wide) {
        // From the bottom up: the keys, the message in a bar, the buttons and a rule over them; the
        // lists and the table between them take what is left under the title's bar.
        const int title_h = m.text + 2 * m.pad;
        g.title_bar = {m.margin, m.margin, W - 2 * m.margin, title_h};
        g.top = m.margin + title_h + m.margin;
        const int message_h = m.row + 2;
        g.message_bar = {m.margin, g.hint_y - 3 - message_h, W - 2 * m.margin, message_h};
        g.button_y = g.message_bar.y - m.margin - g.button_h;
        g.rule_y = g.button_y - m.margin / 2 - 1;
        g.frame_h = std::max(m.row * 3, g.rule_y - m.margin - g.top);
        g.frame_w = (W - 4 * m.margin) * 34 / 100;
        g.middle_w = W - 4 * m.margin - 2 * g.frame_w;
        g.middle = {m.margin + g.frame_w + m.margin, g.top, g.middle_w, g.frame_h};
        g.info_y = g.middle.y;
        g.button_w = std::min((W - (across + 1) * m.margin) / across, 12 * m.glyph + 2 * m.pad);
    } else {
        // From the bottom up: the keys, the buttons, five lines of what is on the table; the lists
        // take what is left.
        g.top = m.margin + m.text + m.margin;
        g.button_y = g.hint_y - m.margin - g.button_h;
        g.info_y = g.button_y - m.margin / 2 - 5 * m.row;
        g.frame_h = std::max(m.row * 3, g.info_y - m.margin - g.top);
        g.frame_w = (W - 3 * m.margin) / 2;
        g.button_w = (W - (across + 1) * m.margin) / across;
    }
    g.rows = std::max(1, (g.frame_h - 2 * m.pad - m.row) / m.row);
    return g;
}

void draw_default_panel(render::renderer& r, const ui::theme& colours, const render::rect& area,
                        bool lit) {
    r.fill_rect({}, {colours.panel, render::color_op::replace}, area);
    ui::draw_frame(r, {}, area, lit ? colours.highlight : colours.frame);
}

bool draw_default_picture(render::renderer& r, const ui::theme& colours, const render::rect& area,
                          const content::image& picture) {
    if (picture.format != content::pixel_format::indexed8 || picture.width <= 0 ||
        picture.height <= 0)
        return false;
    ui::install_image_palette(r, picture);
    ui::install_ui_palette(r);
    ui::draw_frame(r, {}, area, colours.frame);
    const int room_w = std::max(1, area.w - 2), room_h = std::max(1, area.h - 2);
    int w = room_w, h = static_cast<int>(static_cast<long long>(room_w) * picture.height / picture.width);
    if (h > room_h) {
        h = room_h;
        w = static_cast<int>(static_cast<long long>(room_h) * picture.width / picture.height);
    }
    w = std::max(1, w), h = std::max(1, h);
    r.draw_sprite_scaled({}, area.x + 1 + (room_w - w) / 2, area.y + 1 + (room_h - h) / 2, w, h,
                         picture);
    return true;
}

} // namespace starspeed::games::screens
