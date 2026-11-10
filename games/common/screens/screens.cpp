#include "games/common/screens/screens.h"

#include <algorithm>
#include <cmath>

#include "games/common/world/components.h"

namespace starspeed::games::screens {

namespace {

/// A palette index for a race's marker, from the toolkit's range.
render::color_index race_color(int race) {
    static const render::color_index colors[] = {247, 252, 253, 254, 255, 249, 248, 251, 245, 244, 243, 242};
    return colors[static_cast<std::size_t>(race) % std::size(colors)];
}

void draw_text(screen_context& ctx, int x, int y, std::string_view text, render::color_index color) {
    render::text_style st;
    st.fg = color;
    ctx.renderer.draw_text({}, ctx.font, st, x, y, text);
}

void draw_centered(screen_context& ctx, int y, std::string_view text, render::color_index color) {
    const int w = ctx.renderer.text_width(ctx.font, text);
    draw_text(ctx, std::max(0, (320 - w) / 2), y, text, color);
}

const char* kind_label(std::uint8_t kind) {
    switch (kind) {
    case 2: return "HOME";
    case 1: return "COLONY";
    default: return "UNINHABITED";
    }
}

}  // namespace

std::string race_name(const content::string_table& strings, int race) {
    if (race == 0) return "NONE";
    if (race == 1) return "HUMAN";
    if (const auto* s = strings.find("race.name." + std::to_string(race - 2))) return *s;
    return "RACE " + std::to_string(race);
}

// ------------------------------------------------------------------- title

title_screen::title_screen(std::string heading, std::vector<entry> entries, std::shared_ptr<const content::image> backdrop)
    : heading_(std::move(heading)), entries_(std::move(entries)), backdrop_(std::move(backdrop)) {
    std::vector<ui::menu::item> items;
    for (const auto& e : entries_) items.push_back({e.label, e.enabled});
    menu_.set_items(std::move(items));
}

screen_action title_screen::update(screen_context& ctx) {
    switch (menu_.handle(ctx.input)) {
    case ui::menu::result::chosen:
        if (const auto& e = entries_[static_cast<std::size_t>(menu_.selected())]; e.action) return e.action();
        break;
    case ui::menu::result::back: return screen_action::quit();
    case ui::menu::result::none: break;
    }
    return screen_action::none();
}

void title_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    if (backdrop_) {
        ui::install_image_palette(r, *backdrop_);
        ui::install_ui_palette(r);
        r.draw_sprite({}, 0, 0, *backdrop_);
    }
    // A panel behind the menu keeps it readable over any backdrop.
    const int panel_w = 220, panel_h = 22 + static_cast<int>(entries_.size()) * ctx.line_height + 8;
    const render::rect panel{(320 - panel_w) / 2, 200 - panel_h - 14, panel_w, panel_h};
    r.fill_rect({}, {ctx.colors.background, render::color_op::replace}, panel);
    ui::draw_frame(r, {}, panel, ctx.colors.frame);
    draw_centered(ctx, panel.y + 5, heading_, ctx.colors.highlight);
    menu_.draw(r, {}, ctx.font, ctx.colors, panel.x + 14, panel.y + 18, panel.w - 28, ctx.line_height);
}

// ----------------------------------------------------------------- starmap

starmap_screen::starmap_screen(environment env, std::vector<entt::entity> systems, open_system open, std::function<void()> on_save)
    : env_(env), systems_(std::move(systems)), open_(std::move(open)), on_save_(std::move(on_save)) {
    bool first = true;
    for (auto e : systems_) {
        const auto& s = env_.world.get<star_system_info>(e);
        if (first) min_x_ = max_x_ = s.x, min_y_ = max_y_ = s.y, first = false;
        min_x_ = std::min<int>(min_x_, s.x), max_x_ = std::max<int>(max_x_, s.x);
        min_y_ = std::min<int>(min_y_, s.y), max_y_ = std::max<int>(max_y_, s.y);
    }
    if (max_x_ == min_x_) ++max_x_;
    if (max_y_ == min_y_) ++max_y_;
    // Start on the player's current system if there is one.
    for (auto p : env_.world.view<player_tag, location>()) {
        const auto here = env_.world.get<location>(p).system;
        for (std::size_t i = 0; i < systems_.size(); ++i) {
            if (systems_[i] == here) selected_ = i;
        }
    }
}

std::pair<int, int> starmap_screen::project(const star_system_info& s) const {
    // The chart area, leaving room for the heading above and the readout below.
    constexpr int left = 24, right = 296, top = 22, bottom = 150;
    const double fx = static_cast<double>(s.x - min_x_) / (max_x_ - min_x_);
    const double fy = static_cast<double>(s.y - min_y_) / (max_y_ - min_y_);
    return {left + static_cast<int>(fx * (right - left)), bottom - static_cast<int>(fy * (bottom - top))};
}

void starmap_screen::move_cursor(int dx, int dy) {
    if (systems_.empty()) return;
    const auto [hx, hy] = project(env_.world.get<star_system_info>(systems_[selected_]));
    double best = 1e18;
    std::size_t best_index = selected_;
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        if (i == selected_) continue;
        const auto [px, py] = project(env_.world.get<star_system_info>(systems_[i]));
        const int ox = px - hx, oy = py - hy;  // screen y grows downward
        const double along = ox * dx + oy * dy;
        if (along <= 0) continue;
        const double across = std::abs(ox * dy - oy * dx);
        const double score = along + 2.0 * across;  // prefer neighbours in line with the direction
        if (score < best) best = score, best_index = i;
    }
    selected_ = best_index;
}

screen_action starmap_screen::update(screen_context& ctx) {
    status_.clear();
    if (ctx.input.pressed("ui.left")) move_cursor(-1, 0);
    if (ctx.input.pressed("ui.right")) move_cursor(1, 0);
    if (ctx.input.pressed("ui.up")) move_cursor(0, -1);
    if (ctx.input.pressed("ui.down")) move_cursor(0, 1);
    if (ctx.input.pressed("game.save") && on_save_) {
        on_save_();
        status_ = "GAME SAVED";
    }
    if (ctx.input.pressed("ui.back")) return screen_action::pop();
    if (ctx.input.pressed("ui.select") && !systems_.empty() && open_) {
        if (auto next = open_(systems_[selected_])) return screen_action::push(std::move(next));
    }
    return screen_action::none();
}

void starmap_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    draw_centered(ctx, 6, "STAR CHART", ctx.colors.highlight);
    ui::draw_frame(r, {}, {12, 16, 296, 142}, ctx.colors.frame);

    entt::entity here = entt::null;  // the player's position, if known, gets a ring
    for (auto p : env_.world.view<player_tag, location>()) here = env_.world.get<location>(p).system;

    for (std::size_t i = 0; i < systems_.size(); ++i) {
        const auto& s = env_.world.get<star_system_info>(systems_[i]);
        const auto [x, y] = project(s);
        const int size = s.z >= 0 ? 3 : 2;  // nearer systems are drawn larger
        r.fill_rect({}, {race_color(s.race), render::color_op::replace}, {x - size / 2, y - size / 2, size, size});
        if (systems_[i] == here) ui::draw_frame(r, {}, {x - 4, y - 4, 9, 9}, ctx.colors.dim);
        if (i == selected_) ui::draw_frame(r, {}, {x - 6, y - 6, 13, 13}, ctx.colors.highlight);
    }

    if (!systems_.empty()) {
        const auto& s = env_.world.get<star_system_info>(systems_[selected_]);
        draw_text(ctx, 14, 164, s.name, ctx.colors.highlight);
        draw_text(ctx, 14, 175, race_name(env_.strings, s.race) + "  " + kind_label(s.kind), ctx.colors.text);
    }
    draw_text(ctx, 14, 188, status_.empty() ? "ARROWS MOVE   ENTER OPEN   F5 SAVE   ESC BACK" : status_, ctx.colors.dim);
}

// ------------------------------------------------------------------ system

system_screen::system_screen(environment env, entt::entity system, talk_factory talk)
    : env_(env), system_(system), talk_(std::move(talk)) {
    const auto& s = env_.world.get<star_system_info>(system_);
    owner_ = s.race;
    can_talk_ = owner_ >= 2 && talk_ && talk_(owner_) != nullptr;
    menu_.set_items({{"TALK TO " + race_name(env_.strings, owner_), can_talk_}, {"LEAVE", true}});
    menu_.select(can_talk_ ? 0 : 1);
}

screen_action system_screen::update(screen_context& ctx) {
    switch (menu_.handle(ctx.input)) {
    case ui::menu::result::back: return screen_action::pop();
    case ui::menu::result::chosen:
        if (menu_.selected() == 0 && can_talk_) {
            if (auto next = talk_(owner_)) return screen_action::push(std::move(next));
        }
        return screen_action::pop();
    case ui::menu::result::none: break;
    }
    return screen_action::none();
}

void system_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& s = env_.world.get<star_system_info>(system_);
    const auto& occ = env_.world.get<system_occupants>(system_);
    r.clear(0, ctx.colors.background);
    draw_centered(ctx, 8, s.name, ctx.colors.highlight);
    ui::draw_frame(r, {}, {12, 20, 296, 120}, ctx.colors.frame);
    draw_text(ctx, 20, 28, "OWNER: " + race_name(env_.strings, s.race), ctx.colors.text);
    draw_text(ctx, 20, 38, std::string("STATUS: ") + kind_label(s.kind), ctx.colors.text);
    draw_text(ctx, 20, 48, "POSITION: " + std::to_string(s.x) + ", " + std::to_string(s.y) + ", " + std::to_string(s.z), ctx.colors.dim);
    draw_text(ctx, 20, 62, "IN ORBIT:", ctx.colors.text);
    int row = 0;
    for (std::size_t i = 0; i < occ.slots.size(); ++i) {
        if (occ.slots[i] == 0xFF) continue;
        draw_text(ctx, 26 + (row % 2) * 140, 72 + (row / 2) * 9, race_name(env_.strings, occ.slots[i]), race_color(occ.slots[i]));
        ++row;
    }
    if (row == 0) draw_text(ctx, 26, 72, "NOTHING", ctx.colors.dim);
    menu_.draw(r, {}, ctx.font, ctx.colors, 30, 150, 120, ctx.line_height);
}

// ------------------------------------------------------------------ dialog

dialog_screen::dialog_screen(std::shared_ptr<const dialog::graph> graph, std::map<std::string, std::int64_t>& variables,
                             const content::string_table& strings, std::string speaker)
    : graph_(std::move(graph)), runner_(*graph_, variables), strings_(strings), speaker_(std::move(speaker)) {
    rebuild_menu();
}

void dialog_screen::rebuild_menu() {
    std::vector<ui::menu::item> items;
    has_choices_ = false;
    if (!runner_.finished()) {
        for (const auto index : runner_.offered()) {
            items.push_back({strings_.get(runner_.current()->choices[index].text), true});
            has_choices_ = true;
        }
        if (!has_choices_) items.push_back({"CONTINUE", true});
    }
    menu_.set_items(std::move(items));
}

screen_action dialog_screen::update(screen_context& ctx) {
    if (runner_.finished()) return screen_action::pop();
    if (menu_.handle(ctx.input) == ui::menu::result::chosen) {
        if (has_choices_) runner_.choose(static_cast<std::size_t>(menu_.selected()));
        else runner_.advance();
        if (runner_.finished()) return screen_action::pop();
        rebuild_menu();
    }
    return screen_action::none();
}

void dialog_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    draw_centered(ctx, 6, speaker_, ctx.colors.highlight);
    ui::draw_frame(r, {}, {12, 16, 296, 90}, ctx.colors.frame);
    if (const auto* node = runner_.current()) {
        const auto lines = ui::wrap_text(r, ctx.font, strings_.get(node->text), 280);
        int y = 22;
        for (const auto& line : lines) {
            draw_text(ctx, 20, y, line, ctx.colors.text);
            y += ctx.line_height;
            if (y > 100) break;
        }
    }
    ui::draw_frame(r, {}, {12, 112, 296, 80}, ctx.colors.frame);
    menu_.draw(r, {}, ctx.font, ctx.colors, 20, 118, 276, ctx.line_height);
}

}  // namespace starspeed::games::screens
