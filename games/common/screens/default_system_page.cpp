// The system page a pack gets when it gives no layout for it: a frame with the system's picture (or
// a planet, for a system with none), what is known of it, and the menu as buttons under them. What
// a line of the menu does is the page's own (screens.cpp), whichever way it is drawn.

#include "core/words.h"
#include "games/common/art/builtin_art.h"
#include "games/common/screens/page_draw.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/controls.h"
#include "games/common/world/components.h"

#include <algorithm>
#include <cstdlib>

namespace starspeed::games::screens {

using render::rect;

struct system_screen::pack_page {
    default_metrics metrics;
    ui::page_scheme scheme;
    ui::control_set controls;
    kept_pictures kept;
    ui::control_theme theme = ui::default_theme();
    bool laid = false;

    int text = 9, unit = 9, row = 14, gap = 4;
    rect frame{}, picture{}, facts{};
    int title_y = 0, said_y = 0;
    std::vector<std::string> title, said;

    /// A line of the panel of what is known: a fact (`quiet` what it is, and what it is here),
    /// words, or (`rule`) the line between the two.
    struct fact {
        std::string label, words;
        bool quiet = false, rule = false;
    };
    int label_w = 0;

    int u(int twelfths) const { return std::max(1, twelfths * unit / 12); }
};

void system_screen::set_default_page(const default_metrics& metrics) {
    page_ = std::make_shared<pack_page>();
    page_->metrics = metrics;
    set_layout(default_system_view_layout(metrics));
}
void system_screen::set_menu_scheme(ui::page_scheme scheme) {
    if (page_)
        page_->scheme = std::move(scheme);
}
const ui::control_set* system_screen::controls() const {
    return page_ ? &page_->controls : nullptr;
}

std::vector<std::pair<std::string, std::string>> system_screen::facts_told() const {
    const auto& s = env_.world.get<star_system_info>(system_);
    const auto given = [](const std::string& word, const char* usual) {
        return word.empty() ? std::string(usual) : word;
    };
    std::vector<std::pair<std::string, std::string>> out;
    // (Whose the place is: the player's own people only where the game has a word for them.)
    if (s.species == no_species && !words_.unheld.empty())
        out.emplace_back(std::string(), words_.unheld);
    else if (s.species != player_species || !words_.player.empty())
        out.emplace_back(given(words_.owner, core::tr("default_system_page.held").c_str()),
                         owner_name(s.species));
    const std::size_t kind = s.kind == 2 ? 0 : s.kind == 1 ? 1 : 2;
    static constexpr const char* kinds[] = {"Home", "Colony", "Uninhabited"};
    out.emplace_back(given(words_.status, "Place: "), word(words_.kinds, kind, kinds[kind]));
    out.emplace_back(given(words_.position, "Position: "),
                     std::to_string(s.x) + ", " + std::to_string(s.y) + ", " + std::to_string(s.z));
    if (fuel_aboard_)
        out.emplace_back(fuel_words_, std::to_string(fuel_aboard_()));
    if (!mining_offered_)
        return out;
    std::string deposits;
    for (const auto slot : env_.world.get<system_deposits>(system_).slots) {
        if (slot == survey::no_deposit)
            continue;
        deposits += (deposits.empty() ? "" : ", ") +
                    word(words_.deposit_kinds, static_cast<std::size_t>(slot & 0xF),
                         "type " + std::to_string(slot & 0xF)) +
                    (survey::is_mined(slot) ? given(words_.mined_mark, " (mined)") : "");
    }
    out.emplace_back(given(words_.deposits, "Deposits:"),
                     deposits.empty() ? given(words_.nothing, "None") : deposits);
    return out;
}

void system_screen::lay_out(const render::renderer& r, const content::font& font) {
    auto& p = *page_;
    const int W = p.metrics.space.width, H = p.metrics.space.height;
    const auto wide = [&](std::string_view words) { return r.text_width(font, words); };
    p.text = std::max(1, font.rows_in_units());
    const bool tight = H < 24 * p.text;
    p.unit = tight ? std::max(6, p.text * 2 / 3) : p.text;
    p.row = p.text + (tight ? 4 : std::max(4, p.text * 8 / 12));
    p.gap = tight ? 3 : p.u(5);
    const int pad = std::max(3, p.text / 3), m = tight ? p.u(4) : p.u(8);
    p.frame = {m, m, W - 2 * m, H - 2 * m};
    const int x = m + p.u(12), w = W - 2 * x;
    p.title_y = m + p.u(9);
    // (On a page of very few lines the name has one.)
    p.title = wrap_to(r, font, env_.world.get<star_system_info>(system_).name, w - 2 * pad,
                      H < 14 * p.text ? 1 : 2);
    const int top = p.title_y + static_cast<int>(p.title.size()) * p.text + p.u(8);

    // The menu: two or three buttons to a row, fewer where their words need the room, and as many
    // rows as leave the rest its place; the others scroll.
    const auto& items = menu_.items();
    const int n = static_cast<int>(items.size());
    int longest = 0;
    for (const auto& item : items)
        longest = std::max(longest, wide(item.label));
    const int icon = p.row - 1, needed = longest + p.u(10) + icon + p.u(5) + pad;
    const int bar_w = ui::scroll_bar_width(p.row - 1, w / 8) + p.gap;
    int across = n > 4 ? 3 : 2;
    const auto rows_for = [&](int c) { return (n + c - 1) / c; };
    const int most_rows = std::clamp(H * 36 / 100 / p.row, H < 14 * p.text ? 1 : 2, 5);
    while (across > 1 &&
           (w - (rows_for(across) > most_rows ? bar_w : 0) - (across - 1) * p.gap) / across <
               needed)
        --across;
    const int rows = std::min(rows_for(across), most_rows);
    const int menu_h = rows * p.row - 1, menu_y = m + p.frame.h - p.u(11) - menu_h;
    p.said = status_.empty() ? std::vector<std::string>() : wrap_to(r, font, status_, w, 3);
    p.said_y = menu_y - p.u(6) - static_cast<int>(p.said.size()) * p.text;
    const int bottom = p.said.empty() ? menu_y - p.u(7) : p.said_y - p.u(5);
    const int share = W >= 44 * std::max(1, wide("M")) ? 56 : 42;
    p.picture = {x, top, w * share / 100, std::max(1, bottom - top)};
    const int fx = p.picture.x + p.picture.w + p.u(8);
    p.facts = {fx, top, x + w - fx, p.picture.h};

    // What is known, a line at a time: it scrolls where there is more than the panel holds.
    const int step = p.text + (tight ? 1 : p.u(2)), inner_w = p.facts.w - 2 * p.u(8);
    const int lines_shown = std::max(1, (p.facts.h - 2 * p.u(6)) / step);
    std::vector<pack_page::fact> facts;
    const auto fill = [&](int width) {
        facts.clear();
        const auto told = facts_told();
        p.label_w = 0;
        for (const auto& [label, words] : told)
            if (const int own = wide(label) + p.u(6); own <= width * 6 / 10)
                p.label_w = std::max(p.label_w, own);
        for (const auto& [label, words] : told) {
            const bool alone = label.empty() || wide(label) + p.u(6) > p.label_w;
            if (alone && !label.empty())
                for (const auto& line : ui::wrap_text(r, font, label, width))
                    facts.push_back({line, {}, true});
            std::string head = alone ? std::string() : label;
            for (const auto& line :
                 ui::wrap_text(r, font, words, label.empty() ? width : width - p.label_w)) {
                facts.push_back(label.empty() ? pack_page::fact{line, {}}
                                              : pack_page::fact{head, line, true});
                head.clear();
            }
        }
        if (description_.empty())
            return;
        facts.push_back({{}, {}, false, true});
        for (const auto& line : ui::wrap_text(r, font, description_, width))
            facts.push_back({line, {}});
    };
    fill(inner_w);
    const bool scrolls = static_cast<int>(facts.size()) > lines_shown;
    if (scrolls)
        fill(inner_w - ui::scroll_bar_width(p.row - 1, inner_w / 8) - p.gap);

    ui::control_page page;
    ui::control_options list;
    list.at = rect{p.facts.x + p.u(8), p.facts.y + p.u(6), inner_w, lines_shown * step};
    list.line_height = step;
    const int first_shown = p.controls.scrolled("facts");
    page.scroll("facts", lines_shown, std::move(list));
    const auto line_name = [](int i) { return "fact:" + std::to_string(i); };
    const auto entry = [](int i) { return "menu:" + std::to_string(i); };
    for (int i = 0; i < static_cast<int>(facts.size()); ++i) {
        ui::control_options o;
        const auto& one = facts[static_cast<std::size_t>(i)];
        o.paint = [this, one](const ui::control_paint& on) {
            const auto& q = *page_;
            const page_pen pen{on.r, on.font, q.theme};
            const auto& a = on.area;
            if (one.rule) {
                pen.fill({a.x, a.y + a.h / 2, a.w, 1}, "panel_edge");
                return;
            }
            pen.text(a.x, a.y, one.label, one.quiet ? "tab_text" : "text");
            pen.text(a.x + q.label_w, a.y, one.words, "text");
        };
        if (!scrolls) {
            page.words(one.label, std::move(o));
            continue;
        }
        // (Lines the keys can walk, so that the rest is read without a mouse.)
        o.id = line_name(i);
        o.up = line_name(std::max(0, i - 1));
        o.down = i + 1 < static_cast<int>(facts.size()) ? line_name(i + 1) : entry(0);
        page.line(one.label, {}, {}, std::move(o));
    }
    page.end();

    ui::control_options menu;
    menu.at = rect{x, menu_y, w, menu_h};
    page.scroll("menu", rows, std::move(menu));
    const int all_rows = rows_for(across);
    for (int row = 0; row < all_rows; ++row) {
        page.row();
        for (int c = 0; c < across; ++c) {
            const int i = row * across + c;
            if (i >= n) {
                page.words({}); // (keeps the last row's buttons as wide as the others)
                continue;
            }
            const auto& item = items[static_cast<std::size_t>(i)];
            ui::control_options o;
            o.id = entry(i);
            o.enabled = item.enabled;
            o.left = entry((i + n - 1) % n);
            o.right = entry((i + 1) % n);
            const auto in_row = [&](int to) { return entry(std::min(n - 1, to * across + c)); };
            // (In a menu of one row Up and Down go along it, as Left and Right do.)
            o.down = all_rows == 1 ? o.right : in_row((row + 1) % all_rows);
            o.up = row > 0   ? in_row(row - 1)
                   : scrolls ? line_name(std::clamp(first_shown + lines_shown - 1, 0,
                                                    static_cast<int>(facts.size()) - 1))
                             : (all_rows == 1 ? o.left : in_row(all_rows - 1));
            if (needed > (w - (all_rows > rows ? bar_w : 0) - (across - 1) * p.gap) / across)
                o.tip = item.label;
            const int what =
                i < static_cast<int>(lines_.size()) ? lines_[static_cast<std::size_t>(i)] : -1;
            o.paint = [this, label = item.label, what](const ui::control_paint& on) {
                draw_menu_button(on, label, what);
            };
            page.button(item.label, std::move(o));
        }
        page.end();
    }
    page.end();
    p.controls.set(std::move(page), r, font, page_skin(), {0, 0, W, H});
    if (!p.laid && n > 0) {
        // (The page opens on the menu, at the line it starts on.)
        p.laid = true;
        p.controls.focus_on("menu/" + entry(menu_.selected()));
        lay_out(r, font);
    }
}

ui::control_skin system_screen::page_skin() const {
    auto skin = ui::themed_skin(page_->theme);
    skin.row = page_->row - 1;
    skin.line_gap = 1;
    skin.pad = std::max(3, page_->text / 3);
    skin.gap = page_->gap;
    return skin;
}

ui::menu::result system_screen::handle_page(screen_context& ctx) {
    auto& p = *page_;
    if (!p.laid)
        lay_out(ctx.renderer, ctx.font);
    auto out = ui::menu::result::none;
    const auto number_of = [](std::string_view id) {
        return id.starts_with("menu/menu:") ? std::atoi(std::string(id.substr(10)).c_str()) : -1;
    };
    for (const auto& e : p.controls.handle(ctx.input)) {
        if (e.what == ui::control_event::kind::back)
            out = ui::menu::result::back;
        else if (e.what == ui::control_event::kind::chosen && number_of(e.id) >= 0) {
            menu_.select(number_of(e.id));
            return ui::menu::result::chosen;
        }
    }
    if (const int at = number_of(p.controls.focus()); at >= 0)
        menu_.select(at);
    lay_out(ctx.renderer, ctx.font);
    return out;
}

void system_screen::draw_menu_button(const ui::control_paint& on, const std::string& label,
                                     int what) {
    auto& p = *page_;
    const page_pen pen{on.r, on.font, p.theme};
    static constexpr const char* marks[] = {"marks/talk", "marks/trade", "marks/mine",
                                            "marks/fly",  "marks/ship",  "marks/leave"};
    const auto& a = on.area;
    const int x = a.x + p.u(10), size = a.h - 4;
    if (const auto* mark =
            art::builtin_picture(what >= 0 && what < 6 ? marks[what] : "marks/other")) {
        picture_look look;
        look.tint = pen.colour(!on.enabled ? "text_greyed" : on.focused ? "mark" : "text");
        look.tall = p.metrics.space.shape == core::layout_space::pixel_shape::tall ? 120 : 100;
        p.kept.draw(on.r, *mark, {x, a.y + 2, size, size}, look);
    }
    const int from = x + a.h + p.u(3);
    pen.text(from, a.y + (a.h - p.text) / 2, label, on.text, a.x + a.w - p.u(4) - from);
}

void system_screen::draw_page(screen_context& ctx) {
    auto& r = ctx.renderer;
    auto& p = *page_;
    const auto& font = ctx.font;
    if (!r.draws_full_colour() && picture_ && picture_->format == content::pixel_format::indexed8) {
        // (In 256 colours the page is in the picture's, with the toolkit's over the last of them.)
        ui::install_image_palette(r, *picture_);
        ui::install_ui_palette(r);
        p.theme = ui::theme_in(p.scheme, r.palette());
    } else {
        p.theme = install_page_palette(r, p.scheme);
    }
    lay_out(r, font);
    const page_pen pen{r, font, p.theme};
    r.clear(0, static_cast<render::color_index>(std::max(0, pen.entry("background"))));
    pen.fill(p.frame, "panel");
    pen.frame(p.frame, "panel_edge");
    draw_page_frame(r, p.kept, {p.frame.x + 2, p.frame.y + 2, p.frame.w - 4, p.frame.h - 4},
                    pen.colour("mark"), p.u(12));
    int y = p.title_y, widest = 0;
    for (const auto& line : p.title) {
        pen.centre(p.frame.x, p.frame.w, y, line, "mark");
        widest = std::max(widest, pen.width(line));
        y += p.text;
    }
    draw_title_marks(r, p.kept, p.frame.x + p.frame.w / 2, p.title_y, widest, p.text,
                     p.frame.w - 2 * p.u(12), pen.colour("mark"));
    const auto& s = env_.world.get<star_system_info>(system_);
    const rect inside{p.picture.x + 1, p.picture.y + 1, p.picture.w - 2, p.picture.h - 2};
    if (picture_ && picture_->width > 0) {
        if (!r.draws_full_colour() && picture_->format == content::pixel_format::indexed8) {
            draw_default_picture(r, ctx.colors, p.picture, *picture_);
        } else {
            picture_look look;
            look.how = picture_look::fit::cover;
            p.kept.draw(r, *picture_, inside, look);
        }
    } else {
        p.kept.draw_sky(
            r, art::builtin_picture("planets/" + std::to_string(s.index % art::builtin_planets)),
            inside, s.index, pen.colour("background"), pen.colour("star"), pen.colour("star_dim"),
            p.metrics.space.shape == core::layout_space::pixel_shape::tall ? 120 : 100);
    }
    pen.frame(p.picture, "panel_edge");
    pen.fill(p.facts, "background");
    pen.frame(p.facts, "panel_edge");
    y = p.said_y;
    for (const auto& line : p.said) {
        pen.centre(p.frame.x, p.frame.w, y, line, "heading");
        y += p.text;
    }
    p.controls.draw(r, font, page_skin());
}

} // namespace starspeed::games::screens
