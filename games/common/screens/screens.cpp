#include "games/common/screens/screens.h"

#include "games/common/survey/survey.h"
#include "games/common/trade/trade_components.h"
#include "games/common/world/components.h"

#include <algorithm>
#include <cmath>

namespace starspeed::games::screens {

namespace {
// A conversation scene's animation takes one step per frame. The original paces its frames in
// pairs: the scene's pause (two ticks of the PC's 18.2 Hz timer) is waited out once for every two
// frames, so the animation runs one step per timer tick (0.055 s). At the slice's 70 simulation
// ticks a second that is 3.85 ticks: counted here in hundredths.
constexpr int scene_step_hundredths = 385;

/// A palette index for a race's marker, from the toolkit's range.
render::color_index race_color(int race) {
    static const render::color_index colors[] = {247, 252, 253, 254, 255, 249,
                                                 248, 251, 245, 244, 243, 242};
    return colors[static_cast<std::size_t>(race) % std::size(colors)];
}

void draw_text(screen_context& ctx, int x, int y, std::string_view text,
               render::color_index color) {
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
    case 2:
        return "HOME";
    case 1:
        return "COLONY";
    default:
        return "UNINHABITED";
    }
}

} // namespace

std::string race_name(const content::string_table& strings, int race) {
    if (race == 0)
        return "NONE";
    if (race == 1)
        return "HUMAN";
    if (const auto* s = strings.find("race.name." + std::to_string(race - 2)))
        return *s;
    return "RACE " + std::to_string(race);
}

// ------------------------------------------------------------------- title

title_screen::title_screen(std::string heading, std::vector<entry> entries,
                           std::shared_ptr<const content::image> backdrop,
                           std::shared_ptr<animated_scene> scene)
    : heading_(std::move(heading)), entries_(std::move(entries)), backdrop_(std::move(backdrop)),
      scene_(std::move(scene)) {
    std::vector<ui::menu::item> items;
    for (const auto& e : entries_)
        items.push_back({e.label, e.enabled});
    menu_.set_items(std::move(items));
}

screen_action title_screen::update(screen_context& ctx) {
    if (pulse_period_ > 0 && --pulse_left_ <= 0) {
        pulse_left_ += pulse_period_;
        ctx.play(pulse_effect_);
    }
    if (scene_ && (ticks_ += 100) >= scene_step_hundredths) {
        ticks_ -= scene_step_hundredths;
        scene_->step();
    }
    switch (menu_.handle(ctx.input)) {
    case ui::menu::result::chosen:
        if (const auto& e = entries_[static_cast<std::size_t>(menu_.selected())]; e.action)
            return e.action();
        break;
    case ui::menu::result::back:
        return screen_action::quit();
    case ui::menu::result::none:
        break;
    }
    return screen_action::none();
}

void title_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    if (const auto* picture = scene_ ? &scene_->image() : backdrop_.get()) {
        ui::install_image_palette(r, *picture);
        ui::install_ui_palette(r);
        r.draw_sprite({}, 0, 0, *picture);
    }
    // A panel behind the menu keeps it readable over any backdrop.
    const int panel_w = 220, panel_h = 22 + static_cast<int>(entries_.size()) * ctx.line_height + 8;
    const render::rect panel{(320 - panel_w) / 2, 200 - panel_h - 14, panel_w, panel_h};
    r.fill_rect({}, {ctx.colors.background, render::color_op::replace}, panel);
    ui::draw_frame(r, {}, panel, ctx.colors.frame);
    draw_centered(ctx, panel.y + 5, heading_, ctx.colors.highlight);
    menu_.draw(r, {}, ctx.font, ctx.colors, panel.x + 14, panel.y + 18, panel.w - 28,
               ctx.line_height);
}

// ----------------------------------------------------------------- starmap

starmap_screen::starmap_screen(environment env, std::vector<entt::entity> systems, open_system open,
                               std::function<void()> on_save)
    : env_(env), systems_(std::move(systems)), open_(std::move(open)),
      on_save_(std::move(on_save)) {
    bool first = true;
    for (auto e : systems_) {
        const auto& s = env_.world.get<star_system_info>(e);
        if (first)
            min_x_ = max_x_ = s.x, min_y_ = max_y_ = s.y, first = false;
        min_x_ = std::min<int>(min_x_, s.x), max_x_ = std::max<int>(max_x_, s.x);
        min_y_ = std::min<int>(min_y_, s.y), max_y_ = std::max<int>(max_y_, s.y);
    }
    if (max_x_ == min_x_)
        ++max_x_;
    if (max_y_ == min_y_)
        ++max_y_;
    // Start on the player's current system if there is one.
    for (auto p : env_.world.view<player_tag, location>()) {
        const auto here = env_.world.get<location>(p).system;
        for (std::size_t i = 0; i < systems_.size(); ++i) {
            if (systems_[i] == here)
                selected_ = i;
        }
    }
}

std::pair<int, int> starmap_screen::project(const star_system_info& s) const {
    // The chart area, leaving room for the heading above and the readout below.
    constexpr int left = 24, right = 296, top = 22, bottom = 150;
    const double fx = static_cast<double>(s.x - min_x_) / (max_x_ - min_x_);
    const double fy = static_cast<double>(s.y - min_y_) / (max_y_ - min_y_);
    return {left + static_cast<int>(fx * (right - left)),
            bottom - static_cast<int>(fy * (bottom - top))};
}

bool starmap_screen::select(entt::entity system) {
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        if (systems_[i] == system) {
            selected_ = i;
            return true;
        }
    }
    return false;
}

void starmap_screen::move_cursor(int dx, int dy) {
    if (systems_.empty())
        return;
    const auto [hx, hy] = project(env_.world.get<star_system_info>(systems_[selected_]));
    double best = 1e18;
    std::size_t best_index = selected_;
    for (std::size_t i = 0; i < systems_.size(); ++i) {
        if (i == selected_)
            continue;
        const auto [px, py] = project(env_.world.get<star_system_info>(systems_[i]));
        const int ox = px - hx, oy = py - hy; // screen y grows downward
        const double along = ox * dx + oy * dy;
        if (along <= 0)
            continue;
        const double across = std::abs(ox * dy - oy * dx);
        const double score = along + 2.0 * across; // prefer neighbours in line with the direction
        if (score < best)
            best = score, best_index = i;
    }
    selected_ = best_index;
}

screen_action starmap_screen::update(screen_context& ctx) {
    status_.clear();
    if (ended_)
        return screen_action::pop();
    if (end_check_) {
        if (auto last = end_check_()) {
            ended_ = true;
            return screen_action::push(std::move(last));
        }
    }
    if (ctx.input.pressed("ui.left"))
        move_cursor(-1, 0);
    if (ctx.input.pressed("ui.right"))
        move_cursor(1, 0);
    if (ctx.input.pressed("ui.up"))
        move_cursor(0, -1);
    if (ctx.input.pressed("ui.down"))
        move_cursor(0, 1);
    if (ctx.input.pressed("game.save") && on_save_) {
        on_save_();
        status_ = "GAME SAVED";
    }
    if (ctx.input.pressed("game.escape_pod") && pod_)
        status_ = pod_();
    if (ctx.input.pressed("ui.back"))
        return screen_action::pop();
    if (ctx.input.pressed("ui.select") && !systems_.empty() && open_) {
        if (travel_) {
            status_.clear();
            if (auto journey = travel_(systems_[selected_], status_))
                return screen_action::push(std::move(journey));
            if (!status_.empty())
                return screen_action::none();
        }
        if (auto next = open_(systems_[selected_]))
            return screen_action::push(std::move(next));
    }
    return screen_action::none();
}

void starmap_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    draw_centered(ctx, 6, "STAR CHART", ctx.colors.highlight);
    ui::draw_frame(r, {}, {12, 16, 296, 142}, ctx.colors.frame);

    entt::entity here = entt::null; // the player's position, if known, gets a ring
    for (auto p : env_.world.view<player_tag, location>())
        here = env_.world.get<location>(p).system;

    for (std::size_t i = 0; i < systems_.size(); ++i) {
        const auto& s = env_.world.get<star_system_info>(systems_[i]);
        const auto [x, y] = project(s);
        const int size = s.z >= 0 ? 3 : 2; // nearer systems are drawn larger
        r.fill_rect({}, {race_color(s.race), render::color_op::replace},
                    {x - size / 2, y - size / 2, size, size});
        if (systems_[i] == here)
            ui::draw_frame(r, {}, {x - 4, y - 4, 9, 9}, ctx.colors.dim);
        if (i == selected_)
            ui::draw_frame(r, {}, {x - 6, y - 6, 13, 13}, ctx.colors.highlight);
    }

    if (!systems_.empty()) {
        const auto& s = env_.world.get<star_system_info>(systems_[selected_]);
        draw_text(ctx, 14, 164, s.name, ctx.colors.highlight);
        draw_text(ctx, 14, 175, race_name(env_.strings, s.race) + "  " + kind_label(s.kind),
                  ctx.colors.text);
        if (info_)
            draw_text(ctx, 170, 164, info_(systems_[selected_]), ctx.colors.text);
    }
    draw_text(ctx, 14, 188,
              status_.empty() ? "ARROWS MOVE   ENTER OPEN   F5 SAVE   ESC BACK" : status_,
              ctx.colors.dim);
}

// ------------------------------------------------------------------ alert

alert_screen::alert_screen(std::string text, int ticks, next_fn on_key, next_fn on_timeout)
    : text_(std::move(text)), ticks_(ticks), on_key_(std::move(on_key)),
      on_timeout_(std::move(on_timeout)) {}

screen_action alert_screen::update(screen_context& ctx) {
    const bool key = ctx.input.any_pressed();
    const bool timed_out = --ticks_ <= 0;
    if (!key && !timed_out)
        return screen_action::none();
    auto& way = key ? on_key_ : on_timeout_;
    if (auto next = way ? way() : nullptr)
        return screen_action::replace(std::move(next));
    return screen_action::pop();
}

void alert_screen::draw(screen_context& ctx) {
    ctx.renderer.clear(0, ctx.colors.background);
    draw_centered(ctx, 92, text_, ctx.colors.highlight);
}

// ------------------------------------------------------------------ system

system_screen::system_screen(environment env, entt::entity system, talk_factory talk,
                             trade_factory trade, ship_factory ships, ship_factory flight, fight_factory fight)
    : env_(env), system_(system), talk_(std::move(talk)), trade_(std::move(trade)),
      ships_(std::move(ships)), flight_(std::move(flight)), fight_(std::move(fight)) {
    const auto& s = env_.world.get<star_system_info>(system_);
    // (A system whose base was destroyed is abandoned: nobody is there to talk to.)
    owner_ = s.trailer[3] != 0 ? 0 : s.race;
    can_talk_ = owner_ >= 2 && talk_ && talk_(owner_) != nullptr;
    can_trade_ = owner_ >= 2 && trade_ && trade_(owner_) != nullptr;
    can_mine_ = player() != entt::null && env_.world.get<location>(player()).system == system_;
    menu_.set_items({{"TALK TO " + race_name(env_.strings, owner_), can_talk_},
                     {"TRADE WITH " + race_name(env_.strings, owner_), can_trade_},
                     {"MINE A DEPOSIT", can_mine_},
                     {"FLY", flight_ != nullptr},
                     {"VIEW SHIP", ships_ != nullptr},
                     {"LEAVE", true}});
    menu_.select(can_talk_ ? 0 : can_trade_ ? 1 : can_mine_ ? 2 : 5);
}

entt::entity system_screen::player() const {
    for (auto p : env_.world.view<player_tag, location>())
        return p;
    return entt::null;
}

void system_screen::mine_next_deposit() {
    const auto who = player();
    if (who == entt::null)
        return;
    auto& hold = env_.world.get_or_emplace<survey::mining_hold>(who);
    auto& deposits = env_.world.get<system_deposits>(system_);
    // The ship picks the first deposit that has not been mined yet.
    std::size_t slot = deposits.slots.size();
    for (std::size_t i = 0; i < deposits.slots.size(); ++i) {
        if (deposits.slots[i] != survey::no_deposit && !survey::is_mined(deposits.slots[i])) {
            slot = i;
            break;
        }
    }
    survey::mining_site site{
        true, true, true, slot < deposits.slots.size() ? deposits.slots[slot] : survey::no_deposit};
    const auto result = survey::mine(hold, site);
    if (slot < deposits.slots.size())
        deposits.slots[slot] = site.deposit;
    switch (result) {
    case survey::mine_result::mined: {
        // What is mined goes into the hold's resource counts (the fifth kind, a colony site, has
        // no count of its own: it is the mined deposit).
        const int type = survey::deposit_type(site.deposit);
        if (auto* cargo = env_.world.try_get<trade::ship_cargo>(who);
            cargo && type >= 0 && static_cast<std::size_t>(type) < cargo->goods.resources.size())
            ++cargo->goods.resources[static_cast<std::size_t>(type)];
    }
        status_ = "MINED TYPE " + std::to_string(survey::deposit_type(site.deposit)) + ", " +
                  std::to_string(hold.pods) + " PODS LEFT";
        break;
    case survey::mine_result::no_pods:
        status_ = "NO PODS LEFT";
        break;
    case survey::mine_result::no_deposit:
    case survey::mine_result::already_mined:
        status_ = "NOTHING LEFT TO MINE";
        break;
    default:
        status_ = "CANNOT MINE HERE";
        break;
    }
}

screen_action system_screen::update(screen_context& ctx) {
    if (talked_) {
        // Back from the conversation: if it ended in hostilities ("Fight"), the ship goes into
        // battle with the system's base.
        talked_ = false;
        const auto who = player();
        if (who != entt::null && fight_) {
            if (auto* vars = env_.world.try_get<variables>(who); vars && vars->get("hostile") == 2) {
                vars->values["hostile"] = 0;
                if (auto next = fight_(owner_, system_))
                    return screen_action::push(std::move(next));
            }
        }
    }
    switch (menu_.handle(ctx.input)) {
    case ui::menu::result::back:
        return screen_action::pop();
    case ui::menu::result::chosen:
        if (menu_.selected() == 0 && can_talk_) {
            if (auto next = talk_(owner_)) {
                talked_ = true;
                return screen_action::push(std::move(next));
            }
        }
        if (menu_.selected() == 1 && can_trade_) {
            if (auto next = trade_(owner_))
                return screen_action::push(std::move(next));
        }
        if (menu_.selected() == 2 && can_mine_) {
            mine_next_deposit();
            return screen_action::none();
        }
        if (menu_.selected() == 3 && flight_) {
            if (auto next = flight_())
                return screen_action::push(std::move(next));
        }
        if (menu_.selected() == 4 && ships_) {
            if (auto next = ships_())
                return screen_action::push(std::move(next));
        }
        if (menu_.selected() == 5)
            return screen_action::pop();
        return screen_action::none();
    case ui::menu::result::none:
        break;
    }
    return screen_action::none();
}

void system_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& s = env_.world.get<star_system_info>(system_);
    const auto& occ = env_.world.get<system_deposits>(system_);
    r.clear(0, ctx.colors.background);
    draw_centered(ctx, 8, s.name, ctx.colors.highlight);
    ui::draw_frame(r, {}, {12, 20, 296, 120}, ctx.colors.frame);
    draw_text(ctx, 20, 28, "OWNER: " + race_name(env_.strings, s.race), ctx.colors.text);
    draw_text(ctx, 20, 38, std::string("STATUS: ") + kind_label(s.kind), ctx.colors.text);
    draw_text(ctx, 20, 48,
              "POSITION: " + std::to_string(s.x) + ", " + std::to_string(s.y) + ", " +
                  std::to_string(s.z),
              ctx.colors.dim);
    draw_text(ctx, 20, 62, "DEPOSITS:", ctx.colors.text);
    int row = 0;
    for (std::size_t i = 0; i < occ.slots.size(); ++i) {
        if (occ.slots[i] == 0xFF)
            continue;
        draw_text(ctx, 26 + (row % 2) * 140, 72 + (row / 2) * 9,
                  "TYPE " + std::to_string(occ.slots[i] & 0xF) +
                      ((occ.slots[i] & 0x10) ? " (MINED)" : ""),
                  ctx.colors.text);
        ++row;
    }
    if (row == 0)
        draw_text(ctx, 26, 72, "NOTHING", ctx.colors.dim);
    if (!status_.empty())
        draw_text(ctx, 20, 132, status_, ctx.colors.highlight);
    menu_.draw(r, {}, ctx.font, ctx.colors, 30, 150, 120, ctx.line_height);
}

// ------------------------------------------------------------------ dialog

dialog_screen::dialog_screen(std::shared_ptr<const dialog::graph> graph,
                             std::map<std::string, std::int64_t>& variables,
                             const content::string_table& strings, std::string speaker)
    : graph_(std::move(graph)), runner_(*graph_, variables), strings_(strings),
      speaker_(std::move(speaker)) {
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
        if (!has_choices_)
            items.push_back({"CONTINUE", true});
    }
    menu_.set_items(std::move(items));
}

screen_action dialog_screen::update(screen_context& ctx) {
    if (runner_.finished())
        return screen_action::pop();
    if (menu_.handle(ctx.input) == ui::menu::result::chosen) {
        if (has_choices_)
            runner_.choose(static_cast<std::size_t>(menu_.selected()));
        else
            runner_.advance();
        if (runner_.finished())
            return screen_action::pop();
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
            if (y > 100)
                break;
        }
    }
    ui::draw_frame(r, {}, {12, 112, 296, 80}, ctx.colors.frame);
    menu_.draw(r, {}, ctx.font, ctx.colors, 20, 118, 276, ctx.line_height);
}

// ------------------------------------------------------------------- trade

namespace {

const char* status_message(trade::status st) {
    switch (st) {
    case trade::status::ok:
        return "";
    case trade::status::invalid_item:
        return "NOT TRADABLE";
    case trade::status::not_traded:
        return "THEY WILL NOT TRADE THAT";
    case trade::status::none_left:
        return "NONE LEFT TO OFFER";
    case trade::status::table_full:
        return "THE TABLE IS FULL";
    case trade::status::fuel_unavailable:
        return "NO FUEL TO SPARE";
    }
    return "";
}

} // namespace

trade_screen::trade_screen(const content::string_table& strings, std::string race,
                           const trade::price_row& prices, trade::ship_cargo& cargo,
                           std::function<void(const trade::deal&)> on_deal)
    : strings_(strings), race_(std::move(race)), cargo_(&cargo),
      session_(prices, cargo.goods, cargo.fuel), on_deal_(std::move(on_deal)) {}

std::string trade_screen::item_name(int item) const {
    return strings_.get("item.name." + std::to_string(item));
}

std::vector<int> trade_screen::left_items() const {
    std::vector<int> out;
    const int first = category_ == trade::category::components ? 0 : trade::first_resource;
    const int last =
        category_ == trade::category::components ? trade::component_count : trade::item_count;
    for (int i = first; i < last; ++i) {
        if (session_.race_buys(i) && session_.committed().count(i) > 0)
            out.push_back(i);
    }
    return out;
}

std::vector<int> trade_screen::right_items() const {
    std::vector<int> out;
    const int first = category_ == trade::category::components ? 0 : trade::first_resource;
    const int last =
        category_ == trade::category::components ? trade::fuel_item + 1 : trade::item_count;
    for (int i = first; i < last; ++i) {
        if (session_.prices().sells[static_cast<std::size_t>(i)] != 0)
            out.push_back(i);
    }
    return out;
}

screen_action trade_screen::update(screen_context& ctx) {
    const auto left = left_items();
    const auto right = right_items();
    if (!left.empty())
        left_cursor_ = std::min(left_cursor_, left.size() - 1);
    if (!right.empty())
        right_cursor_ = std::min(right_cursor_, right.size() - 1);
    auto& cursor = on_right_ ? right_cursor_ : left_cursor_;
    const auto& list = on_right_ ? right : left;

    if (ctx.input.pressed("ui.back"))
        return screen_action::pop();
    if (ctx.input.pressed("ui.left"))
        on_right_ = false;
    if (ctx.input.pressed("ui.right"))
        on_right_ = true;
    if (ctx.input.pressed("ui.up") && cursor > 0)
        --cursor;
    if (ctx.input.pressed("ui.down") && !list.empty() && cursor + 1 < list.size())
        ++cursor;
    if (ctx.input.pressed("trade.category")) {
        category_ = category_ == trade::category::components ? trade::category::resources
                                                             : trade::category::components;
        left_cursor_ = right_cursor_ = 0;
        message_.clear();
    }
    if (ctx.input.pressed("ui.select") && !list.empty()) {
        const int item = list[cursor];
        message_ = status_message(on_right_ ? session_.request(item) : session_.offer(item));
    }
    if (ctx.input.pressed("trade.cancel")) {
        session_.cancel(category_);
        message_ = "TABLE CLEARED";
    }
    if (ctx.input.pressed("trade.accept")) {
        const auto d = session_.accept(category_);
        if (d.accepted) {
            cargo_->goods = session_.committed();
            cargo_->fuel = session_.fuel_level();
            message_ = d.refilled_fuel ? "DEAL DONE - TANK FILLED" : "DEAL DONE";
            if (on_deal_)
                on_deal_(d);
        } else {
            message_ = "THE OFFER MUST BE WORTH AT LEAST THE REQUEST";
        }
    }
    return screen_action::none();
}

void trade_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    const bool comps = category_ == trade::category::components;
    draw_centered(ctx, 4, "TRADE WITH " + race_ + (comps ? " - COMPONENTS" : " - RESOURCES"),
                  ctx.colors.highlight);
    ui::draw_frame(r, {}, {6, 14, 150, 110}, on_right_ ? ctx.colors.frame : ctx.colors.highlight);
    ui::draw_frame(r, {}, {164, 14, 150, 110}, on_right_ ? ctx.colors.highlight : ctx.colors.frame);
    draw_text(ctx, 10, 17, "YOU OFFER", ctx.colors.dim);
    draw_text(ctx, 168, 17, "THEY SELL", ctx.colors.dim);

    auto draw_list = [&](const std::vector<int>& items, std::size_t cursor, bool active, int x,
                         bool selling) {
        // Show a window of eight rows around the cursor.
        const std::size_t first = cursor >= 8 ? cursor - 7 : 0;
        for (std::size_t i = first; i < items.size() && i < first + 8; ++i) {
            const int item = items[i];
            const int y = 28 + static_cast<int>(i - first) * ctx.line_height;
            std::string line = item_name(item);
            if (line.size() > 17)
                line.resize(17);
            const int price = selling ? session_.prices().sells[static_cast<std::size_t>(item)]
                                      : session_.prices().buys[static_cast<std::size_t>(item)];
            const std::string tail = selling ? " " + std::to_string(price)
                                             : " x" + std::to_string(session_.available(item)) +
                                                   " " + std::to_string(price);
            const bool usable = selling ? session_.race_sells(item) : session_.available(item) > 0;
            const bool here = active && i == cursor;
            if (here)
                r.fill_rect({}, {ctx.colors.highlight, render::color_op::replace},
                            {x - 2, y - 1, 146, ctx.line_height});
            render::text_style st;
            st.fg = here ? ctx.colors.highlight_text : usable ? ctx.colors.text : ctx.colors.dim;
            r.draw_text({}, ctx.font, st, x, y, line);
            r.draw_text({}, ctx.font, st, x + 150 - 8 - r.text_width(ctx.font, tail), y, tail);
        }
        if (items.empty())
            draw_text(ctx, x, 28, "NOTHING", ctx.colors.dim);
    };
    draw_list(left_items(), left_cursor_, !on_right_, 10, false);
    draw_list(right_items(), right_cursor_, on_right_, 168, true);

    const int offered = session_.offered_value(category_),
              requested = session_.requested_value(category_);
    draw_text(ctx, 10, 128,
              "ON THE TABLE:  YOU OFFER " + std::to_string(offered) + "   THEY ASK " +
                  std::to_string(requested),
              session_.acceptable(category_) ? ctx.colors.highlight : ctx.colors.text);
    auto names = [&](const std::vector<int>& items) {
        std::string out;
        for (int item : items)
            out += (out.empty() ? "" : ", ") + item_name(item);
        return out.empty() ? std::string("-") : out;
    };
    const auto offered_line = "GIVE: " + names(session_.offered(category_));
    const auto requested_line = "GET: " + names(session_.requested(category_));
    draw_text(ctx, 10, 140, offered_line.substr(0, 64), ctx.colors.dim);
    draw_text(ctx, 10, 150, requested_line.substr(0, 64), ctx.colors.dim);
    draw_text(ctx, 10, 166,
              "CASINGS: " + std::to_string(session_.available(trade::currency_item)) +
                  "   FUEL: " + std::to_string(session_.fuel_level()),
              ctx.colors.text);
    draw_text(ctx, 10, 178, message_, ctx.colors.highlight);
    draw_text(ctx, 10, 190, "ENTER PUT  A DEAL  C CLEAR  TAB SWITCH  ESC BACK", ctx.colors.dim);
}

// ------------------------------------------------------------------ conversation

conversation_screen::conversation_screen(std::shared_ptr<const dialog::conversation> conversation,
                                         std::shared_ptr<const formats::dialog_bin> bin,
                                         std::map<std::string, std::int64_t>& variables,
                                         std::string speaker, action_handler actions)
    : conversation_(std::move(conversation)), bin_(std::move(bin)), speaker_(std::move(speaker)),
      handler_(std::move(actions)),
      runner_(*conversation_, variables,
              [this](const std::string& action, std::map<std::string, std::int64_t>& vars) {
                  if (!handler_)
                      return;
                  if (auto next = handler_(action, vars))
                      pending_ = std::move(next);
              }) {
    rebuild_menu();
}

void conversation_screen::rebuild_menu() {
    std::vector<ui::menu::item> items;
    option_count_ = 0;
    if (const auto* st = runner_.current();
        st && runner_.node() >= 0 &&
        static_cast<std::size_t>(runner_.node()) < bin_->nodes.size()) {
        for (const auto& label : bin_->options(static_cast<std::size_t>(runner_.node())))
            items.push_back({formats::unwrap_text(label), true});
        option_count_ = items.size();
    }
    if (items.empty())
        items.push_back({"CONTINUE", true});
    menu_.set_items(std::move(items));
}

screen_action conversation_screen::update(screen_context& ctx) {
    if (!tune_started_) {
        tune_started_ = true;
        if (tune_ != 0)
            ctx.play(tune_);
    }
    auto leave = [&] {
        if (tune_after_ != 0)
            ctx.play(tune_after_);
        return screen_action::pop();
    };
    if (runner_.finished())
        return leave();
    if (menu_.handle(ctx.input) == ui::menu::result::chosen) {
        runner_.choose(option_count_ == 0 ? 0 : static_cast<std::size_t>(menu_.selected()));
        if (runner_.finished())
            return leave();
        rebuild_menu();
        if (pending_)
            return screen_action::push(std::move(pending_));
    }
    return screen_action::none();
}

void conversation_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    draw_centered(ctx, 6, speaker_, ctx.colors.highlight);
    ui::draw_frame(r, {}, {12, 16, 296, 80}, ctx.colors.frame);
    if (const auto* st = runner_.current();
        st && runner_.node() >= 0 &&
        static_cast<std::size_t>(runner_.node()) < bin_->nodes.size()) {
        const auto lines = ui::wrap_text(
            r, ctx.font,
            formats::unwrap_text(bin_->prose(static_cast<std::size_t>(runner_.node()))), 280);
        int y = 22;
        for (const auto& line : lines) {
            draw_text(ctx, 20, y, line, ctx.colors.text);
            y += ctx.line_height;
            if (y > 88)
                break;
        }
    }
    ui::draw_frame(r, {}, {12, 102, 296, 90}, ctx.colors.frame);
    menu_.draw(r, {}, ctx.font, ctx.colors, 20, 108, 276, ctx.line_height);
}

} // namespace starspeed::games::screens

// -------------------------------------------------------------------- ship view

namespace starspeed::games::screens {

int ship_palette::nearest(const content::palette& p, const content::rgb& want) {
    int best = 0, best_distance = 1 << 30;
    for (int i = 0; i < 256; ++i) {
        const auto& c = p.colors[static_cast<std::size_t>(i)];
        const int dr = c.r - want.r, dg = c.g - want.g, db = c.b - want.b;
        const int d = dr * dr + dg * dg + db * db;
        if (d < best_distance)
            best_distance = d, best = i;
    }
    return best;
}

void ship_palette::apply(render::renderer& r, const content::palette& ship, const ui::theme& t) {
    if (active)
        return;
    const auto& now = r.palette().colors;
    saved.assign(now.begin(), now.end());
    text = static_cast<render::color_index>(nearest(ship, now[t.text]));
    dim = static_cast<render::color_index>(nearest(ship, now[t.dim]));
    highlight = static_cast<render::color_index>(nearest(ship, now[t.highlight]));
    frame = static_cast<render::color_index>(nearest(ship, now[t.frame]));
    r.set_palette(0, std::span<const content::rgb>(ship.colors.data(), 256));
    active = true;
}

void ship_palette::restore(render::renderer& r) {
    if (!active)
        return;
    r.set_palette(0, std::span<const content::rgb>(saved.data(), saved.size()));
    active = false;
}

} // namespace starspeed::games::screens

namespace starspeed::games::screens {

namespace {
constexpr int view_width = 320, view_height = 150;
} // namespace

ship_view_screen::ship_view_screen(assets a)
    : assets_(std::move(a)), renderer_(*assets_.trig),
      picture_(static_cast<std::size_t>(view_width) * view_height) {
    renderer_.set_colours(assets_.colours);
    renderer_.set_window({0, 0, view_width - 1, view_height - 1, view_width / 2, view_height / 2});
    renderer_.set_view(space3d::mat3{{{32767, 0, 0}, {0, 32767, 0}, {0, 0, 32767}}}, 0x80, true);
}

screen_action ship_view_screen::update(screen_context& ctx) {
    constexpr std::uint16_t step = 0x0100;
    if (ctx.input.down("ui.left"))
        yaw_ = static_cast<std::uint16_t>(yaw_ - step);
    if (ctx.input.down("ui.right"))
        yaw_ = static_cast<std::uint16_t>(yaw_ + step);
    if (ctx.input.down("ui.up"))
        pitch_ = static_cast<std::uint16_t>(pitch_ + step);
    if (ctx.input.down("ui.down"))
        pitch_ = static_cast<std::uint16_t>(pitch_ - step);
    const auto count = assets_.models->objects.size();
    if (ctx.input.pressed("ui.select") && count > 0) {
        // Skip empty catalog records.
        for (std::size_t tries = 0; tries < count; ++tries) {
            object_ = (object_ + 1) % count;
            if (!assets_.models->objects[object_].detail.empty())
                break;
        }
    }
    if (ctx.input.pressed("ui.back")) {
        palette_.restore(ctx.renderer);
        return screen_action::pop();
    }
    return screen_action::none();
}

void ship_view_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    palette_.apply(r, assets_.palette, ctx.colors);
    r.clear(0, 0);
    std::fill(picture_.begin(), picture_.end(), std::uint8_t{0});
    if (object_ < assets_.models->objects.size() &&
        !assets_.models->objects[object_].detail.empty()) {
        const auto& t = *assets_.trig;
        const auto& object = assets_.models->objects[object_];
        // Stand the ship at a distance that fits its radius.
        const auto radius = object.detail.front().body.radius;
        const std::int16_t distance = static_cast<std::int16_t>(-std::max<int>(radius * 3, 64));
        const auto orientation = space3d::rotation_zyx(t, 0, pitch_, yaw_);
        const std::array<std::int16_t, 32> animation{};
        renderer_.draw({picture_.data(), view_width}, object, 0, 0, distance, orientation,
                       animation);
    }
    content::image shot;
    shot.width = view_width;
    shot.height = view_height;
    shot.pixels = picture_;
    r.draw_sprite({}, 0, 0, shot);
    ui::draw_frame(r, {}, {0, view_height, 320, 50}, palette_.frame);
    draw_text(ctx, 8, view_height + 8, assets_.title + " " + std::to_string(object_),
              palette_.highlight);
    draw_text(ctx, 8, view_height + 22, "ARROWS TURN   ENTER NEXT   ESC BACK", palette_.dim);
}

} // namespace starspeed::games::screens

// ----------------------------------------------------------------------- flight

namespace starspeed::games::screens {

namespace {
constexpr std::uint16_t key_turn = 0x2000; // what one key press adds to a turn rate
constexpr int ticks_per_frame =
    5; // timer ticks per flight frame: a stand-in for the original's count
constexpr std::int16_t stand_in_top_speed = 100;
} // namespace

flight_screen::flight_screen(assets a)
    : assets_(std::move(a)), renderer_(*assets_.view.trig),
      picture_(static_cast<std::size_t>(view_width) * view_height) {
    renderer_.set_colours(assets_.view.colours);
    renderer_.set_window({0, 0, view_width - 1, view_height - 1, view_width / 2, view_height / 2});
    ship_.top_speed = stand_in_top_speed;
    attitude_.orientation = flight::identity();
    // A scattering of the catalog's objects around the start, deterministic so runs repeat.
    const auto& objects = assets_.view.models->objects;
    std::uint32_t seed = 12345;
    auto next = [&] {
        seed = seed * 1103515245u + 12345u;
        return static_cast<int>((seed >> 16) & 0x7FFF);
    };
    for (int round = 0; round < 2; ++round) {
        for (const auto model : assets_.scene_models) {
            if (model >= objects.size() || objects[model].detail.empty())
                continue;
            bodies_.push_back({model, static_cast<std::int16_t>(next() % 2400 - 1200),
                               static_cast<std::int16_t>(next() % 2400 + 200),
                               static_cast<std::int16_t>(next() % 1200 - 600)});
        }
    }
}

screen_action flight_screen::update(screen_context& ctx) {
    const auto& in = ctx.input;
    if (in.pressed("ui.back")) {
        palette_.restore(ctx.renderer);
        return screen_action::pop();
    }
    // Controls, as the original reads them: each press of a turn key sets one step of turn for this
    // frame. Left and right yaw (roll with Shift), up and down pitch.
    flight::turn_rates rates;
    const bool shift = in.down("flight.shift");
    auto add = [](std::uint16_t& rate, int by) { rate = static_cast<std::uint16_t>(rate + by); };
    if (in.pressed("flight.pitch_up"))
        add(rates.pitch, key_turn);
    if (in.pressed("flight.pitch_down"))
        add(rates.pitch, -key_turn);
    if (in.pressed("flight.left"))
        add(shift ? rates.roll : rates.yaw, shift ? key_turn : -key_turn);
    if (in.pressed("flight.right"))
        add(shift ? rates.roll : rates.yaw, shift ? -key_turn : key_turn);
    if (in.pressed("flight.throttle_full"))
        throttle_.full(ship_);
    if (in.pressed("flight.throttle_up"))
        throttle_.faster(ship_);
    if (in.pressed("flight.throttle_down"))
        throttle_.slower();

    if (rates.yaw || rates.pitch || rates.roll)
        flight::turn(attitude_, *assets_.math, rates);
    if (++frame_clock_ >= ticks_per_frame) {
        frame_clock_ = 0;
        flight::accelerate(ship_, throttle_.target, ticks_per_frame);
        ship_.heading = attitude_.heading;
        ship_.pitch = attitude_.pitch;
        ship_.roll = attitude_.roll;
        flight::advance(ship_, *assets_.math, ticks_per_frame);
    }
    return screen_action::none();
}

void flight_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    palette_.apply(r, assets_.view.palette, ctx.colors);
    r.clear(0, 0);
    std::fill(picture_.begin(), picture_.end(), std::uint8_t{0});
    const auto& t = *assets_.view.trig;
    // The camera turns as the ship does; objects are placed relative to the ship (x right, depth
    // as a negative z), far ones first so near ones cover them.
    const auto neg = [](std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); };
    renderer_.set_view(
        space3d::rotation_zyx(t, attitude_.heading, neg(attitude_.pitch), attitude_.roll), 0x80,
        true);
    const auto objects_orientation = space3d::rotation_zyx(t, 0, 0, 0);
    struct placed {
        const body* b;
        std::int16_t x, y, z;
        int distance;
    };
    std::vector<placed> order;
    for (const auto& b : bodies_) {
        const auto dx = static_cast<std::int16_t>(b.x - ship_.x),
                   dy = static_cast<std::int16_t>(b.y - ship_.y),
                   dz = static_cast<std::int16_t>(b.z - ship_.z);
        order.push_back({&b, dx, dz, static_cast<std::int16_t>(-dy),
                         std::abs(dx) + std::abs(dy) + std::abs(dz)});
    }
    std::sort(order.begin(), order.end(),
              [](const placed& a, const placed& b) { return a.distance > b.distance; });
    const std::array<std::int16_t, 32> animation{};
    for (const auto& p : order)
        renderer_.draw({picture_.data(), view_width}, assets_.view.models->objects[p.b->model], p.x,
                       p.y, p.z, objects_orientation, animation);
    content::image shot;
    shot.width = view_width;
    shot.height = view_height;
    shot.pixels = picture_;
    r.draw_sprite({}, 0, 0, shot);
    ui::draw_frame(r, {}, {0, view_height, 320, 50}, palette_.frame);
    draw_text(ctx, 8, view_height + 6,
              "SPEED " + std::to_string(ship_.speed) + "  THROTTLE " +
                  std::to_string(throttle_.target) + "  HEADING " +
                  std::to_string(attitude_.heading * 360 / 65536),
              palette_.highlight);
    draw_text(ctx, 8, view_height + 18, "ARROWS TURN  SHIFT+ARROWS ROLL  F + = - THROTTLE",
              palette_.dim);
    draw_text(ctx, 8, view_height + 30, "ESC LEAVE", palette_.dim);
}

} // namespace starspeed::games::screens
