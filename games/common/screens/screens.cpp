#include "games/common/screens/screens.h"

#include "games/common/survey/survey.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/world/components.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <cmath>

namespace starspeed::games::screens {

namespace {
// A conversation scene's animation takes one step per frame. The original paces its frames in
// pairs: the scene's pause (two ticks of the PC's 18.2 Hz timer) is waited out once for every two
// frames, so the animation runs one step per timer tick (0.055 s). At the slice's 70 simulation
// ticks a second that is 3.85 ticks: counted here in hundredths.
constexpr int scene_step_hundredths = 385;

/// A palette index for a species' marker, from the toolkit's range.
render::color_index species_color(int species) {
    static const render::color_index colors[] = {247, 252, 253, 254, 255, 249,
                                                 248, 251, 245, 244, 243, 242};
    return colors[static_cast<std::size_t>(species) % std::size(colors)];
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

std::string species_name(const content::string_table& strings, int species) {
    if (species == no_species)
        return "NONE";
    if (species == player_species)
        return "HUMAN";
    if (const auto* s = strings.find("species.name." + std::to_string(species - 2)))
        return *s;
    return "SPECIES " + std::to_string(species);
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
        return ui::ask_to_quit();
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
    owner_ = s.trailer[3] != 0 ? 0 : s.species;
    can_talk_ = owner_ >= 2 && talk_ && talk_(owner_) != nullptr;
    can_trade_ = owner_ >= 2 && trade_ && trade_(owner_) != nullptr;
    can_mine_ = player() != entt::null && env_.world.get<location>(player()).system == system_;
    make_menu();
    menu_.select(first_line());
}

void system_screen::set_layout(const system_view_layout& layout) {
    layout_ = layout;
    make_menu();
    menu_.select(first_line());
}

bool system_screen::surveyed() const {
    return !layout_.hide_unvisited || env_.world.get<star_system_info>(system_).trailer[1] != 0;
}

bool system_screen::scanned() const {
    return !layout_.hide_unscanned || env_.world.get<star_system_info>(system_).trailer[2] != 0;
}

bool system_screen::open(int what) const {
    return surveyed() && (what == 0 ? can_talk_ : what == 1 ? can_trade_ : can_mine_ && scanned());
}

int system_screen::first_line() const {
    for (int what : {0, 1, 2})
        if (open(what))
            if (const auto at = std::ranges::find(lines_, what); at != lines_.end())
                return static_cast<int>(at - lines_.begin());
    return static_cast<int>(lines_.size()) - 1;
}

std::string system_screen::word(const std::vector<std::string>& list, std::size_t index,
                                std::string_view fallback) {
    return index < list.size() && !list[index].empty() ? list[index] : std::string(fallback);
}

std::string system_screen::owner_name(int species) const {
    return species == no_species && !words_.nobody.empty() ? words_.nobody
                                                           : species_name(env_.strings, species);
}

void system_screen::make_menu() {
    // (A system not yet surveyed does not give its owner away on the lines.)
    const auto name = surveyed() ? owner_name(owner_) : word(words_.unvisited, 1, "?");
    const std::vector<ui::menu::item> all{
        {word(words_.menu, 0, "TALK TO ") + name, open(0)},
        {word(words_.menu, 1, "TRADE WITH ") + name, open(1)},
        {word(words_.menu, 2, "MINE A DEPOSIT"), open(2)},
        {word(words_.menu, 3, "FLY"), flight_ != nullptr || leave_ != nullptr},
        {word(words_.menu, 4, "VIEW SHIP"), ships_ != nullptr},
        {word(words_.menu, 5, "LEAVE"), true}};
    std::vector<ui::menu::item> shown;
    lines_.clear();
    for (int what = 0; what < 6; ++what) {
        // (A page that leaves out what cannot apply: nobody to talk to or trade with here, no mining,
        // flying or ship viewer in the game.)
        if (layout_.hide_closed && ((what < 2 && !all[static_cast<std::size_t>(what)].enabled) ||
                                    (what == 2 && !mining_offered_) ||
                                    ((what == 3 || what == 4) &&
                                     !all[static_cast<std::size_t>(what)].enabled)))
            continue;
        if (std::ranges::find(layout_.left_out, what) == layout_.left_out.end()) {
            shown.push_back(all[static_cast<std::size_t>(what)]);
            lines_.push_back(what);
        }
    }
    menu_.set_items(std::move(shown));
}

void system_screen::set_words(const supply::system_page_words& words) {
    words_ = words;
    const auto selected = menu_.selected();
    make_menu();
    menu_.select(selected);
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
    auto* kept = env_.world.try_get<survey::mining_hold>(who);
    if (!kept) {
        survey::mining_hold fresh;
        fresh.pods = starting_pods_;
        if (own_kinds_)
            fresh.stock.assign(deposit_yields_.size(), 0);
        kept = &env_.world.emplace<survey::mining_hold>(who, std::move(fresh));
    }
    auto& hold = *kept;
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
    if (own_kinds_) {
        site.yields_to_hold = false;
        const auto type = static_cast<std::size_t>(survey::deposit_type(site.deposit));
        site.yields_item = type < deposit_yields_.size() ? deposit_yields_[type] : -1;
    }
    auto* cargo = env_.world.try_get<trade::ship_cargo>(who);
    auto* const goods = cargo ? &cargo->goods : nullptr;
    const auto result = miner_ ? miner_(hold, site, goods) : survey::mine_into(hold, site, goods);
    if (result == survey::mine_result::mined && slot < deposits.slots.size())
        deposits.slots[slot] = site.deposit;
    if (result == survey::mine_result::mined && mined_)
        mined_(survey::deposit_type(site.deposit));
    switch (result) {
    case survey::mine_result::mined:
        status_ = word(words_.messages, 0,
                       "MINED TYPE " + std::to_string(survey::deposit_type(site.deposit)) + ", " +
                           std::to_string(hold.pods) + " PODS LEFT");
        break;
    case survey::mine_result::no_pods:
        status_ = word(words_.messages, 1, "NO PODS LEFT");
        break;
    case survey::mine_result::no_deposit:
    case survey::mine_result::already_mined:
        status_ = word(words_.messages, 2, "NOTHING LEFT TO MINE");
        break;
    default:
        status_ = word(words_.messages, 3, "CANNOT MINE HERE");
        break;
    }
}

std::optional<int> system_screen::line_under(int x, int y, int line_height) const {
    if (!layout_.pointer)
        return std::nullopt;
    const auto& p = *layout_.pointer;
    const int step = p.step > 0 ? p.step : std::max(1, line_height);
    if (x < p.at.x || x >= p.at.x + p.width || y < p.at.y)
        return std::nullopt;
    const int line = (y - p.at.y) / step;
    if (line >= static_cast<int>(menu_.items().size()))
        return std::nullopt;
    return line;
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
        // (A page that was brought up over nothing goes where the game's flow sends it, as flying
        // does.)
        if (layout_.leave_by_flow && leave_)
            if (auto next = leave_())
                return screen_action::replace(std::move(next));
    }
    // (The save and load keys come after what the conversation left to do: a save would keep a page
    // whose attack is still to come.)
    std::string refused;
    if (auto filed = file_keys_.poll(ctx.input, name(), system_, &refused))
        return std::move(*filed);
    if (!refused.empty())
        status_ =
            std::move(refused); // (a save key where the game does not let the page be saved at)
    auto answer = ui::menu::result::none;
    bool pointed = false; // (a click took the line under the pointer)
    if (layout_.pointer) {
        const auto& in = ctx.input;
        const auto under = line_under(in.pointer_x(), in.pointer_y(), ctx.line_height);
        const bool enabled = under && menu_.items()[static_cast<std::size_t>(*under)].enabled;
        if (enabled && (in.pointer_dx() != 0 || in.pointer_dy() != 0))
            menu_.select(*under);
        // (A click takes only the line it is on.)
        if (in.code_pressed("mouse:left") && in.pressed("ui.select")) {
            if (!enabled)
                return screen_action::none();
            menu_.select(*under);
            answer = ui::menu::result::chosen;
            pointed = true;
        }
    }
    if (!pointed)
        answer = menu_.handle(ctx.input);
    switch (answer) {
    case ui::menu::result::back:
        if (layout_.leave_by_flow && leave_)
            if (auto next = leave_())
                return screen_action::replace(std::move(next));
        return screen_action::pop();
    case ui::menu::result::chosen: {
        const int line = menu_.selected() < static_cast<int>(lines_.size())
                             ? lines_[static_cast<std::size_t>(menu_.selected())]
                             : -1;
        if (line == 0 && open(0)) {
            if (auto next = talk_(owner_)) {
                talked_ = true;
                return screen_action::push(std::move(next));
            }
        }
        if (line == 1 && open(1)) {
            if (auto next = trade_(owner_))
                return screen_action::push(std::move(next));
        }
        if (line == 2 && open(2)) {
            mine_next_deposit();
            return screen_action::none();
        }
        if (line == 3 && leave_) {
            if (auto next = leave_())
                return screen_action::replace(std::move(next));
        }
        if (line == 3 && flight_) {
            if (auto next = flight_())
                return screen_action::push(std::move(next));
        }
        if (line == 4 && ships_) {
            if (auto next = ships_())
                return screen_action::push(std::move(next));
        }
        if (line == 5 && layout_.leave_by_flow && leave_)
            if (auto next = leave_())
                return screen_action::replace(std::move(next));
        if (line == 5)
            return screen_action::pop();
        return screen_action::none();
    }
    case ui::menu::result::none:
        break;
    }
    return screen_action::none();
}

void system_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& L = layout_;
    const auto& s = env_.world.get<star_system_info>(system_);
    const auto& occ = env_.world.get<system_deposits>(system_);
    // The toolkit's colours, with those the record gives in their place.
    ui::theme c = ctx.colors;
    const auto take = [](render::color_index& role, std::optional<render::color_index> given) {
        if (given)
            role = *given;
    };
    take(c.background, L.colours.background);
    take(c.text, L.colours.text);
    take(c.dim, L.colours.dim);
    take(c.highlight, L.colours.highlight);
    take(c.highlight_text, L.colours.highlight_text);
    take(c.frame, L.colours.frame);
    // The page's body font: the large one, or the small one of the cockpit's messages.
    const content::font& font = L.font == system_view_layout::body_font::small && ctx.cockpit_font
                                    ? *ctx.cockpit_font
                                    : ctx.font;
    const auto draw_in = [&](int x, int y, std::string_view text, render::color_index colour) {
        render::text_style st;
        st.fg = colour;
        r.draw_text({}, font, st, x, y, text);
    };
    const auto at = [&](const system_view_layout::place& p, std::string_view text,
                        render::color_index colour) { draw_in(p.x, p.y, text, colour); };
    // The menu, with its frame and the line of keys under the page where the layout has them.
    const auto draw_menu = [&] {
        if (L.menu_frame && L.panels)
            draw_default_panel(r, c, *L.menu_frame);
        else if (L.menu_frame)
            ui::draw_frame(r, {}, *L.menu_frame, c.frame);
        menu_.draw(r, {}, font, c, L.menu.at.x, L.menu.at.y, L.menu.width,
                   L.menu.step > 0 ? L.menu.step : ctx.line_height);
        if (!L.hint.empty())
            draw_in(L.hint_at.x, L.hint_at.y, L.hint, c.dim);
    };

    // (A page with a picture is in the picture's colours, whichever screen was drawn before it: a
    // page that opens first, such as a loaded game's, would otherwise be drawn in black.)
    const bool known = surveyed();
    if (L.picture && picture_ && picture_->format == content::pixel_format::indexed8) {
        ui::install_image_palette(r, *picture_);
        if (L.picture->fitted)
            ui::install_ui_palette(r); // (the default page's colours are the toolkit's)
    }
    r.clear(0, c.background);
    if (L.picture && L.picture->fitted) {
        draw_default_panel(r, c, L.picture->area);
        if (known && picture_)
            draw_default_picture(r, c, L.picture->area, *picture_);
    }
    // (A picture is drawn first, so that nothing the layout puts over it is hidden; a system the
    // ship has not been to has none.)
    if (known && L.picture && !L.picture->fitted && picture_ &&
        picture_->format == content::pixel_format::indexed8)
        r.draw_sprite({}, L.picture->area.x, L.picture->area.y, *picture_);
    const int name_w = r.text_width(font, s.name);
    draw_in(std::max(L.title.x, L.title.x + (L.title.width - name_w) / 2), L.title.y, s.name,
            c.highlight);
    if (L.panels)
        draw_default_panel(r, c, L.frame);
    else
        ui::draw_frame(r, {}, L.frame, c.frame);
    if (L.fuel && fuel_aboard_)
        at(*L.fuel, fuel_words_ + std::to_string(fuel_aboard_()), c.text);
    if (!known) {
        // (All that is known of a place the ship has not been to is where it lies.)
        at(L.position,
           (words_.position.empty() ? "POSITION: " : words_.position) + std::to_string(s.x) + ", " +
               std::to_string(s.y) + ", " + std::to_string(s.z),
           c.dim);
        if (!words_.unvisited.empty())
            at(L.message, words_.unvisited[0], c.highlight);
        draw_menu();
        return;
    }
    at(L.owner, (words_.owner.empty() ? "OWNER: " : words_.owner) + owner_name(s.species), c.text);
    // (The kinds of place are listed home, colony, uninhabited.)
    const std::size_t kind_at = s.kind == 2 ? 0 : s.kind == 1 ? 1 : 2;
    at(L.status,
       (words_.status.empty() ? "STATUS: " : words_.status) +
           word(words_.kinds, kind_at, kind_label(s.kind)),
       c.text);
    at(L.position,
       (words_.position.empty() ? "POSITION: " : words_.position) + std::to_string(s.x) + ", " +
           std::to_string(s.y) + ", " + std::to_string(s.z),
       c.dim);
    at(L.deposits_heading, words_.deposits.empty() ? "DEPOSITS:" : words_.deposits, c.text);
    if (!scanned()) {
        // (What lies in the place is read by a scan: until then the page says so, or that it was
        // refused.)
        const auto& say = scan_refused_ ? word(words_.unscanned, 1, "SCAN REFUSED")
                                        : word(words_.unscanned, 0, "NOT SCANNED");
        at(L.nothing, say, c.dim);
    }
    const auto& grid = L.deposits;
    const int columns = std::max(1, grid.columns);
    int row = 0;
    for (std::size_t i = 0; i < occ.slots.size() && scanned(); ++i) {
        if (occ.slots[i] == 0xFF)
            continue;
        draw_in(grid.first.x + (row % columns) * grid.across,
                grid.first.y + (row / columns) * grid.down,
                word(words_.deposit_kinds, static_cast<std::size_t>(occ.slots[i] & 0xF),
                     "TYPE " + std::to_string(occ.slots[i] & 0xF)) +
                    ((occ.slots[i] & 0x10)
                         ? (words_.mined_mark.empty() ? " (MINED)" : words_.mined_mark)
                         : ""),
                c.text);
        ++row;
    }
    if (row == 0 && scanned())
        at(L.nothing, words_.nothing.empty() ? "NOTHING" : words_.nothing, c.dim);
    if (!status_.empty())
        at(L.message, status_, c.highlight);
    if (L.description && !description_.empty()) {
        const auto& d = *L.description;
        const int step = d.step > 0 ? d.step : ctx.line_height;
        int line = 0;
        for (const auto& text : ui::wrap_text(r, font, description_, d.width)) {
            if (line >= d.lines)
                break;
            draw_in(d.at.x, d.at.y + line * step, text, c.text);
            ++line;
        }
    }
    draw_menu();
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

trade_screen::trade_screen(const content::string_table& strings, std::string species,
                           const trade::price_row& prices, trade::ship_cargo& cargo,
                           std::function<void(const trade::deal&)> on_deal,
                           const trade::rule_numbers& numbers)
    : strings_(strings), species_(std::move(species)), cargo_(&cargo),
      session_(prices, cargo.goods, cargo.fuel, numbers), on_deal_(std::move(on_deal)) {}

std::string trade_screen::item_name(int item) const {
    const auto key = "item.name." + std::to_string(item);
    if (strings_.find(key))
        return strings_.get(key);
    // (A game whose words do not name its items shows the list's own names.)
    const auto& items = session_.committed().items();
    if (items.valid(item))
        return items.at(item).name.empty() ? items.at(item).id : items.at(item).name;
    return key;
}

std::vector<int> trade_screen::left_items() const {
    std::vector<int> out;
    for (const int i : session_.committed().items().on_table(category_)) {
        if (session_.species_buys(i) && session_.committed().count(i) > 0)
            out.push_back(i);
    }
    return out;
}

std::vector<int> trade_screen::right_items() const {
    std::vector<int> out;
    for (const int i : session_.committed().items().on_table(category_)) {
        if (session_.prices().sells[static_cast<std::size_t>(i)] != 0)
            out.push_back(i);
    }
    return out;
}

screen_action trade_screen::update(screen_context& ctx) {
    if (auto filed = file_keys_.poll(ctx.input, name(), entt::null))
        return std::move(*filed);
    const auto left = left_items();
    const auto right = right_items();
    if (!left.empty())
        left_cursor_ = std::min(left_cursor_, left.size() - 1);
    if (!right.empty())
        right_cursor_ = std::min(right_cursor_, right.size() - 1);
    auto& cursor = on_right_ ? right_cursor_ : left_cursor_;
    const auto& list = on_right_ ? right : left;

    const auto put = [&] {
        // (Read again: the pointer may have moved the cursor to the other list.)
        const auto& now = on_right_ ? right : left;
        const auto at = on_right_ ? right_cursor_ : left_cursor_;
        if (now.empty())
            return;
        const int item = now[at];
        message_ = status_message(on_right_ ? session_.request(item) : session_.offer(item));
    };
    const auto switch_category = [&] {
        category_ = category_ == trade::category::components ? trade::category::resources
                                                             : trade::category::components;
        left_cursor_ = right_cursor_ = 0;
        message_.clear();
    };
    const auto clear_table = [&] {
        session_.cancel(category_);
        message_ = "TABLE CLEARED";
    };
    const auto settle = [&] {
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
    };
    if (ctx.input.pressed("ui.back"))
        return screen_action::pop();
    if (metrics_) {
        // The page laid out for a pack's frame is moved with the arrows alone: up and down in a
        // list (down from its last entry reaches the buttons under the lists), left and right
        // between the lists, or between the buttons, and the choosing key does what the entry or
        // the button says.
        const auto& in = ctx.input;
        if (in.pressed("ui.up")) {
            if (in_buttons_)
                in_buttons_ = false;
            else if (cursor > 0)
                --cursor;
        }
        if (in.pressed("ui.down")) {
            if (!in_buttons_ && (list.empty() || cursor + 1 >= list.size()))
                in_buttons_ = true;
            else if (!in_buttons_)
                ++cursor;
        }
        if (in.pressed("ui.left")) {
            if (in_buttons_)
                button_ = button_ > 0 ? button_ - 1 : 0;
            else
                on_right_ = false;
        }
        if (in.pressed("ui.right")) {
            if (in_buttons_)
                button_ = button_ < 2 ? button_ + 1 : 2;
            else
                on_right_ = true;
        }
        // The pointer: over a line of a list or a button it points there, and a click does what the
        // choosing key does there; a click anywhere else does nothing.
        const auto g = default_trade_geometry_for(*metrics_);
        const bool moved = in.pointer_dx() != 0 || in.pointer_dy() != 0;
        const bool click = in.code_pressed("mouse:left") && in.pressed("ui.select");
        bool over = false;
        for (int b = 0; b < 3 && !over; ++b)
            if (in_rect(g.button(*metrics_, b), in.pointer_x(), in.pointer_y())) {
                over = true;
                if (moved || click)
                    in_buttons_ = true, button_ = b;
            }
        for (const bool side : {false, true}) {
            if (over)
                break;
            const auto& items = side ? right : left;
            auto& at = side ? right_cursor_ : left_cursor_;
            const std::size_t first =
                at >= static_cast<std::size_t>(g.rows) ? at + 1 - static_cast<std::size_t>(g.rows) : 0;
            const int x = g.list_x(*metrics_, side);
            for (int k = 0; k < g.rows && first + static_cast<std::size_t>(k) < items.size(); ++k)
                if (in_rect(g.row_band(*metrics_, x, k), in.pointer_x(), in.pointer_y())) {
                    over = true;
                    if (moved || click) {
                        in_buttons_ = false;
                        on_right_ = side;
                        at = first + static_cast<std::size_t>(k);
                    }
                    break;
                }
        }
        if (in.pressed("ui.select") && !(click && !over)) {
            if (!in_buttons_)
                put();
            else if (button_ == 0)
                settle();
            else if (button_ == 1)
                clear_table();
            else
                switch_category();
        }
    } else {
        if (ctx.input.pressed("ui.left"))
            on_right_ = false;
        if (ctx.input.pressed("ui.right"))
            on_right_ = true;
        if (ctx.input.pressed("ui.up") && cursor > 0)
            --cursor;
        if (ctx.input.pressed("ui.down") && !list.empty() && cursor + 1 < list.size())
            ++cursor;
        if (ctx.input.pressed("trade.category"))
            switch_category();
        if (ctx.input.pressed("ui.select"))
            put();
        if (ctx.input.pressed("trade.cancel"))
            clear_table();
        if (ctx.input.pressed("trade.accept"))
            settle();
    }
    // (Asked here rather than as the screen draws: a mod may be what decides.)
    good_offer_ = session_.acceptable(category_);
    return screen_action::none();
}

void trade_screen::draw_default(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& m = *metrics_;
    const int W = m.space.width, mg = m.margin, pd = m.pad, row = m.row, text = m.text;
    const auto& c = ctx.colors;
    r.clear(0, c.background);
    const bool comps = category_ == trade::category::components;
    const auto title = "TRADE WITH " + species_ + (comps ? " - COMPONENTS" : " - RESOURCES");
    const auto g = default_trade_geometry_for(m);
    const int top = g.top, hint_y = g.hint_y, button_y = g.button_y, button_h = g.button_h,
              frame_h = g.frame_h, rows = g.rows, frame_w = g.frame_w;
    if (g.wide) {
        draw_default_panel(r, c, g.title_bar);
        draw_text(ctx,
                  g.title_bar.x + std::max(pd, (g.title_bar.w - r.text_width(ctx.font, title)) / 2),
                  g.title_bar.y + pd, title, c.highlight);
    } else {
        draw_text(ctx, std::max(mg, (W - r.text_width(ctx.font, title)) / 2), mg, title, c.highlight);
    }
    const auto draw_list = [&](const std::vector<int>& items, std::size_t cursor, bool active,
                               int x, bool selling) {
        const bool lit = active && !in_buttons_;
        draw_default_panel(r, c, {x, top, frame_w, frame_h}, active);
        draw_text(ctx, x + pd + 1, top + pd, selling ? "THEY SELL" : "YOU OFFER", c.dim);
        const auto shown = static_cast<std::size_t>(rows);
        const std::size_t first = cursor >= shown ? cursor + 1 - shown : 0;
        for (std::size_t i = first; i < items.size() && i < first + shown; ++i) {
            const int item = items[i];
            const int y = top + pd + row + static_cast<int>(i - first) * row;
            const int price = selling ? session_.prices().sells[static_cast<std::size_t>(item)]
                                      : session_.prices().buys[static_cast<std::size_t>(item)];
            const std::string tail = selling ? " " + std::to_string(price)
                                             : " x" + std::to_string(session_.available(item)) +
                                                   " " + std::to_string(price);
            const bool usable =
                selling ? session_.species_sells(item) : session_.available(item) > 0;
            const bool here = lit && i == cursor;
            if (here)
                r.fill_rect({}, {c.highlight, render::color_op::replace},
                            {x + pd, y - 1, frame_w - 2 * pd, row});
            render::text_style st;
            st.fg = here ? c.highlight_text : usable ? c.text : c.dim;
            const int tail_w = r.text_width(ctx.font, tail);
            std::string line = item_name(item);
            const int room = (frame_w - 2 * pd - 2 - tail_w) / std::max(1, m.glyph);
            if (static_cast<int>(line.size()) > room)
                line.resize(static_cast<std::size_t>(std::max(0, room)));
            r.draw_text({}, ctx.font, st, x + pd + 1, y, line);
            r.draw_text({}, ctx.font, st, x + frame_w - pd - 1 - tail_w, y, tail);
        }
        if (items.empty())
            draw_text(ctx, x + pd + 1, top + pd + row, "NOTHING", c.dim);
    };
    draw_list(left_items(), left_cursor_, !on_right_, g.list_x(m, false), false);
    draw_list(right_items(), right_cursor_, on_right_, g.list_x(m, true), true);

    const int offered = session_.offered_value(category_),
              requested = session_.requested_value(category_);
    const auto names = [&](const std::vector<int>& items) {
        std::string out;
        for (int item : items)
            out += (out.empty() ? "" : ", ") + item_name(item);
        return out.empty() ? std::string("-") : out;
    };
    const int currency = session_.committed().items().currency_item();
    const std::string casings =
        "CASINGS: " + std::to_string(currency < 0 ? 0 : session_.available(currency));
    const std::string fuel = "FUEL: " + std::to_string(session_.fuel_level());
    const std::string table_line = "TABLE: YOU OFFER " + std::to_string(offered) + "  THEY ASK " +
                                   std::to_string(requested);
    if (g.wide) {
        // The table between the lists: what is offered and asked for, what is on it, and what the
        // ship holds, as many lines as the panel has room for.
        draw_default_panel(r, c, g.middle);
        const int mx = g.middle.x + pd + 1, inner = g.middle.w - 2 * pd - 2;
        int y = g.middle.y + pd;
        const int bottom = g.middle.y + g.middle.h - pd - 2 * row;
        draw_text(ctx, mx, y, "ON THE TABLE", c.dim);
        y += row;
        draw_text(ctx, mx, y, "YOU OFFER " + std::to_string(offered),
                  good_offer_ ? c.highlight : c.text);
        y += row;
        draw_text(ctx, mx, y, "THEY ASK " + std::to_string(requested), good_offer_ ? c.highlight : c.text);
        y += 2 * row;
        for (const auto& [heading, items] :
             {std::pair{"GIVE", session_.offered(category_)}, std::pair{"GET", session_.requested(category_)}}) {
            draw_text(ctx, mx, y, heading, c.dim);
            y += row;
            for (const auto& line : ui::wrap_text(r, ctx.font, names(items), inner)) {
                if (y + row > bottom)
                    break;
                draw_text(ctx, mx, y, line, c.text);
                y += row;
            }
            y += row / 2;
        }
        draw_text(ctx, mx, g.middle.y + g.middle.h - pd - 2 * row, casings, c.text);
        draw_text(ctx, mx, g.middle.y + g.middle.h - pd - row, fuel, c.text);
    } else {
        const int chars = std::max(8, (W - 2 * mg) / std::max(1, m.glyph));
        const auto fit = [&](std::string line) {
            if (static_cast<int>(line.size()) > chars)
                line.resize(static_cast<std::size_t>(chars));
            return line;
        };
        const int info_y = g.info_y;
        draw_text(ctx, mg, info_y, fit(table_line), good_offer_ ? c.highlight : c.text);
        draw_text(ctx, mg, info_y + row, fit("GIVE: " + names(session_.offered(category_))), c.dim);
        draw_text(ctx, mg, info_y + 2 * row, fit("GET: " + names(session_.requested(category_))), c.dim);
        draw_text(ctx, mg, info_y + 3 * row, fit(casings + "   " + fuel), c.text);
        draw_text(ctx, mg, info_y + 4 * row, fit(message_), c.highlight);
    }

    if (g.wide) {
        r.fill_rect({}, {c.frame, render::color_op::replace}, {mg, g.rule_y, W - 2 * mg, 1});
        draw_default_panel(r, c, g.message_bar);
        std::string line = message_;
        const int room = (g.message_bar.w - 2 * pd - 2) / std::max(1, m.glyph);
        if (static_cast<int>(line.size()) > room)
            line.resize(static_cast<std::size_t>(std::max(0, room)));
        draw_text(ctx, g.message_bar.x + pd + 1, g.message_bar.y + (g.message_bar.h - text) / 2, line,
                  c.highlight);
    }
    const std::string labels[3] = {"DEAL", "CLEAR", comps ? "RESOURCES" : "COMPONENTS"};
    const int button_w = g.button_w;
    for (int b = 0; b < 3; ++b) {
        const int x = g.button(m, b).x;
        const bool here = in_buttons_ && b == button_;
        if (here) {
            r.fill_rect({}, {c.highlight, render::color_op::replace}, {x, button_y, button_w, button_h});
        } else {
            r.fill_rect({}, {c.button, render::color_op::replace}, {x, button_y, button_w, button_h});
            ui::draw_frame(r, {}, {x, button_y, button_w, button_h}, c.frame);
        }
        const int w = r.text_width(ctx.font, labels[b]);
        render::text_style st;
        st.fg = here ? c.highlight_text : (b == 0 && good_offer_ ? c.highlight : c.text);
        r.draw_text({}, ctx.font, st, x + std::max(0, (button_w - w) / 2),
                    button_y + (button_h - text) / 2, labels[b]);
    }
    draw_text(ctx, mg, hint_y, trade_hint, c.dim);
}

void trade_screen::draw(screen_context& ctx) {
    if (metrics_) {
        draw_default(ctx);
        return;
    }
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    const bool comps = category_ == trade::category::components;
    draw_centered(ctx, 4, "TRADE WITH " + species_ + (comps ? " - COMPONENTS" : " - RESOURCES"),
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
            const bool usable = selling ? session_.species_sells(item) : session_.available(item) > 0;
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
              good_offer_ ? ctx.colors.highlight : ctx.colors.text);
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
    const int currency = session_.committed().items().currency_item();
    draw_text(ctx, 10, 166,
              "CASINGS: " + std::to_string(currency < 0 ? 0 : session_.available(currency)) +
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
      handler_(std::move(actions)), vars_(&variables),
      runner_(*conversation_, variables,
              [this](const std::string& action, std::map<std::string, std::int64_t>& vars) {
                  if (!handler_)
                      return;
                  if (auto next = handler_(action, vars))
                      pending_ = std::move(next);
              }) {
    rebuild_menu();
}

const std::string& conversation_screen::word_for(int node) const {
    if (!word_ || word_->first != node)
        word_.emplace(node, insert_(node));
    return word_->second;
}

std::string conversation_screen::inserted(std::string text) const {
    auto at = text.find("%s");
    if (at == std::string::npos || !insert_ || runner_.node() < 0)
        return text;
    // (The original sets the same word at every "%s" of the text.)
    const auto& word = word_for(runner_.node());
    for (; at != std::string::npos; at = text.find("%s", at + word.size()))
        text.replace(at, 2, word);
    return text;
}

// The buttons a call between ships leaves out: those whose choice runs a trade (the first of the
// node's buttons is the node's option `left_count`).
std::vector<std::size_t> conversation_screen::hidden_buttons() const {
    std::vector<std::size_t> out;
    const auto* const st = runner_.current();
    const int at = runner_.node();
    if (!tr_ || !tr_->ship_talk || !st || at < 0 ||
        static_cast<std::size_t>(at) >= bin_->nodes.size())
        return out;
    const auto node = listed_node(static_cast<std::size_t>(at));
    for (std::size_t j = 0; j < node.right_count; ++j) {
        const std::size_t option = st->list.empty() ? node.left_count + j : j;
        if (option < st->choices.size() && runner_.hides(st->choices[option]))
            out.push_back(j);
    }
    return out;
}

std::size_t conversation_screen::option_of(std::size_t k) const {
    const auto hidden = hidden_buttons();
    if (hidden.empty())
        return k;
    const int at = runner_.node();
    const auto left = listed_node(static_cast<std::size_t>(at)).left_count;
    if (k < left)
        return k;
    std::size_t j = 0, shown = 0;
    for (;; ++j) {
        if (std::ranges::find(hidden, j) != hidden.end())
            continue;
        if (shown++ == k - left)
            break;
    }
    return left + j;
}

formats::dialog_node conversation_screen::shown_node(std::size_t n) const {
    auto node = listed_node(n);
    const auto hidden = hidden_buttons();
    if (hidden.empty())
        return node;
    std::size_t kept = 0;
    for (std::size_t j = 0; j < node.right_count; ++j)
        if (std::ranges::find(hidden, j) == hidden.end())
            node.right[kept++] = node.right[j];
    node.right_count = static_cast<decltype(node.right_count)>(kept);
    return node;
}

formats::dialog_node conversation_screen::listed_node(std::size_t n) const {
    formats::dialog_node node = bin_->nodes.at(n);
    const auto* st = runner_.current();
    if (!st || st->list.empty())
        return node;
    node.left.fill(formats::no_text);
    node.left_count = 0;
    const std::size_t most =
        tr_ ? static_cast<std::size_t>(tr_->layout.choice_count) : node.left.size();
    for (const auto line : runner_.lines()) {
        if (node.left_count >= std::min(most, node.left.size()))
            break;
        node.left[node.left_count++] = bin_->offset_of(st->list[line].text);
    }
    return node;
}

std::string conversation_screen::said(std::size_t n) const {
    return inserted(runner_.filled(bin_->prose(n)));
}

void conversation_screen::tell_words() const {
    const auto* const st = runner_.current();
    const int node = runner_.node();
    if (!observer_.said || !st || node < 0 ||
        static_cast<std::size_t>(node) >= bin_->nodes.size() ||
        (observer_.hears_words && !observer_.hears_words()))
        return;
    const auto at = static_cast<std::size_t>(node);
    shown_words shown{st->id, node, formats::unwrap_text(said(at)), {}};
    const auto prose = runner_.filled(bin_->prose(at));
    if (insert_ && prose.find("%s") != std::string::npos)
        shown.words.push_back(word_for(node));
    std::size_t figure = 0;
    for (std::size_t i = 0; i < st->figures.size(); ++i) {
        figure = prose.find('[', figure);
        if (figure == std::string::npos || figure + 1 >= prose.size())
            break;
        shown.words.emplace_back(1, prose[figure + 1]);
        figure += 2;
    }
    observer_.said(std::move(shown));
}

void conversation_screen::tell_choice(int option) const {
    const auto* const st = runner_.current();
    const int node = runner_.node();
    if (!observer_.chose || !st || (observer_.hears_choices && !observer_.hears_choices()))
        return;
    taken_choice taken{st->id, option, -1, {}};
    if (option_count_ > 0 && node >= 0 && static_cast<std::size_t>(node) < bin_->nodes.size()) {
        const auto shown = shown_node(static_cast<std::size_t>(node));
        const auto k = static_cast<std::size_t>(option);
        if (k < option_count_) {
            const auto offset =
                k < shown.left_count ? shown.left[k] : shown.right[k - shown.left_count];
            // (A line of the state's own list says which text it is.)
            taken.text_id = !st->list.empty() && k < shown.left_count
                                ? st->list[runner_.lines()[k]].text
                                : bin_->number_of(offset);
            taken.text = inserted(formats::unwrap_text(bin_->text_at(offset)));
        }
    }
    observer_.chose(std::move(taken));
}

std::vector<std::string> conversation_screen::offers() const {
    std::vector<std::string> out;
    const int at = runner_.node();
    if (!runner_.current() || at < 0 || static_cast<std::size_t>(at) >= bin_->nodes.size())
        return out;
    const auto node = shown_node(static_cast<std::size_t>(at));
    for (std::size_t k = 0; k < node.left_count; ++k)
        out.push_back(inserted(formats::unwrap_text(bin_->text_at(node.left[k]))));
    for (std::size_t k = 0; k < node.right_count; ++k)
        out.push_back(inserted(formats::unwrap_text(bin_->text_at(node.right[k]))));
    return out;
}

void conversation_screen::rebuild_menu() {
    word_.reset();
    std::vector<ui::menu::item> items;
    option_count_ = 0;
    if (const auto* st = runner_.current();
        st && runner_.node() >= 0 &&
        static_cast<std::size_t>(runner_.node()) < bin_->nodes.size()) {
        const auto node = shown_node(static_cast<std::size_t>(runner_.node()));
        for (std::size_t k = 0; k < node.left_count; ++k)
            items.push_back({inserted(formats::unwrap_text(bin_->text_at(node.left[k]))), true});
        for (std::size_t k = 0; k < node.right_count; ++k)
            items.push_back({inserted(formats::unwrap_text(bin_->text_at(node.right[k]))), true});
        option_count_ = items.size();
        // (The word the node's own text wants is had now too.)
        static_cast<void>(said(static_cast<std::size_t>(runner_.node())));
    }
    if (items.empty())
        items.push_back({"CONTINUE", true});
    menu_.set_items(std::move(items));
    // (The scene's script reads the node's tune variant from its first variable, as the original sets it.)
    if (scene_)
        scene_->set_variable(0, static_cast<std::int16_t>(runner_.music()));
}

void conversation_screen::set_pan_variable(int i, int v) {
    if (scene_)
        scene_->set_variable(i, static_cast<std::int16_t>(v));
}

bool conversation_screen::restore(const std::string& id, std::string previous) {
    if (!runner_.resume(id, std::move(previous)))
        return false;
    pending_.reset(); // (what the talk's opening handed on is not for a talk loaded at a state)
    untold_ = true;
    rebuild_menu();
    placed_ = false;
    scrolled_ = 0;
    scroll_dir_ = 0;
    lit_ = false;
    toggles_seen_ = 0;
    first_toggle_ = 2;
    node_tick_ = 0;
    word_.reset();
    return true;
}

void conversation_screen::jump(const std::string& id) {
    runner_.jump(id);
    untold_ = true;
    rebuild_menu();
    placed_ = false;
    scrolled_ = 0;
    scroll_dir_ = 0;
    lit_ = false;
    toggles_seen_ = 0;
    first_toggle_ = updates_ == 0 ? 2 : 0; // (a talk's first node waits two ticks, the next ones none)
    node_tick_ = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
}

void conversation_screen::restart_flash(int first) {
    node_tick_ = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
    first_toggle_ = first;
    lit_ = false;
    toggles_seen_ = 0;
    flash_phase_ = 0;
}

void conversation_screen::begin_scroll(int button) {
    if (scroll_dir_ != 0)
        return;
    const int node = runner_.node();
    // (A talk's words come up a tick after its scene: until a tick has shown them there is nothing below.)
    const bool shown = static_cast<long long>(updates_ - 1) * 182065 / 700000 >= 1;
    const bool below = shown && node >= 0 && static_cast<std::size_t>(node) < bin_->nodes.size() &&
                       words_below(static_cast<std::size_t>(node), scrolled_, 0);
    if (button == 1 && scrolled_ > 0)
        --scrolled_;
    else if (!(button == 2 && below)) {
        restart_flash(3); // (nothing to scroll: the original's selection loop starts over)
        return;
    }
    click_ = true;
    scroll_dir_ = button;
    scroll_from_ = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
    // The place's flashing starts over twelve ticks after the key (read off the original's frames).
    node_tick_ = scroll_from_ + 12;
    lit_ = false;
    first_toggle_ = 0;
    toggles_seen_ = 0;
    flash_phase_ = 0;
}

screen_action conversation_screen::update(screen_context& ctx) {
    if (std::exchange(word_stale_, false)) {
        word_.reset();
        if (const int node = runner_.node();
            runner_.current() && node >= 0 && static_cast<std::size_t>(node) < bin_->nodes.size())
            static_cast<void>(said(static_cast<std::size_t>(node)));
    }
    if (std::exchange(untold_, false))
        tell_words();
    if (scene_) {
        // The scene takes a step at every second tick of the original's 18.2 Hz clock, and the terrain's
        // colours turn one place on the tick before it.
        ++updates_;
        const int elapsed = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
        for (; scene_steps_ < elapsed / 2; ++scene_steps_)
            scene_->step();
        turned_ = (elapsed + 1) / 2;
        for (; flickers() && flicker_seen_ < turned_; ++flicker_seen_) {
            if (flicker_left_ > 0) {
                ++flicker_turns_;
                --flicker_left_;
            }
            if (chance_.next15() % 20 == 0) {
                flicker_left_ = 16;
                flicker_turns_ = 0;
            }
        }
        // The words scroll in four frames (read off the original's: a scroll down shows its frames 0, 2, 5 and 7
        // ticks after the key, a scroll up 2, 5, 7 and 8); the selection starts over 11 ticks after the key.
        if (scroll_dir_ != 0 && elapsed >= scroll_from_ + 11) {
            if (scroll_dir_ == 2)
                ++scrolled_;
            scroll_dir_ = 0;
            lit_ = true; // (the button shows lit, not yet red, as the scroll ends)
        }
    }
    if (!tune_started_) {
        tune_started_ = true;
        if (tune_ != 0)
            ctx.play_number(tune_);
    }
    auto leave = [&] {
        end_talk();
        if (tune_after_ != 0)
            ctx.play_number(tune_after_);
        if (after_)
            if (auto next = after_())
                return screen_action::replace(std::move(next));
        return screen_action::pop();
    };
    if (runner_.finished())
        return leave();
    // (The save and load keys: not while a choice is on its way or the words scroll, nor with
    // something to hand on, for a save would keep a talk that is not at rest.)
    if (taken_ < 0 && scroll_dir_ == 0 && !pending_)
        if (auto filed = file_keys_.poll(ctx.input, name(), entt::null))
            return std::move(*filed);
    int chosen = -1;
    // (The plain page for a pack's frame turns the pages of words that do not fit.)
    if (metrics_ && !(tr_ && scene_)) {
        if (ctx.input.pressed("ui.right"))
            ++text_page_;
        if (ctx.input.pressed("ui.left"))
            --text_page_;
    }
    if (tr_ && scene_ && (taken_ >= 0 || scroll_dir_ != 0)) {
        // (a choice is on its way, or the words are scrolling)
    } else if (tr_ && scene_) {
        // The translator's pointer: where the state starts it, and the keys and the mouse move it.
        const auto& in = ctx.input;
        if (!placed_) {
            placed_ = true;
            place_ = start_place();
            scrolled_ = 0;
        }
        const bool moved = in.pointer_dx() != 0 || in.pointer_dy() != 0;
        if (moved) {
            keyed_ = false;
            if (const int under = place_at(in.pointer_x(), in.pointer_y()); under != 99)
                place_ = under;
        }
        for (int direction = 0; direction < 4; ++direction) {
            static constexpr const char* keys[4] = {"ui.up", "ui.down", "ui.right", "ui.left"};
            if (in.pressed(keys[direction]))
                move_place(direction), keyed_ = true;
        }
        if (in.pressed("ui.select")) {
            int at = place_;
            if (!keyed_)
                if (const int under = place_at(in.pointer_x(), in.pointer_y()); under != 99)
                    at = under;
            if (at == 1 || at == 2)
                begin_scroll(at);
            else
                chosen = choice_of(at);
        }
        // Page Up and Page Down scroll the words and leave the pointer on the scroll button.
        if (in.code_pressed("key:pageup") || in.code_pressed("key:pagedown")) {
            const int at = in.code_pressed("key:pageup") ? 1 : 2;
            begin_scroll(at); // (the pointer stays where it is)
        }
    } else if (metrics_ && point_at_choice(ctx.input, chosen)) {
        // (the pointer took a line, or a click that took none did nothing)
    } else if (menu_.handle(ctx.input) == ui::menu::result::chosen) {
        chosen = menu_.selected();
    }
    if (picked_ >= 0) {
        chosen = option_count_ > 0 ? std::min<int>(picked_, static_cast<int>(option_count_) - 1) : 0;
        picked_ = -1;
    }
    // (A line whose conditions have stopped holding is not taken, and is not heard being taken.)
    if (chosen >= 0 && !runner_.still_holds(
                           option_count_ == 0 ? 0 : option_of(static_cast<std::size_t>(chosen)))) {
        rebuild_menu();
        tell_words();
        chosen = -1;
    }
    if (tr_ && scene_) {
        const int elapsed = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
        // (The pointer's place goes dark on the second tick after the key, or the first where that is an even one, and
        // the next node is up two ticks after that.)
        if (taken_ < 0 && chosen >= 0)
            taken_ = chosen, taken_at_ = elapsed, chosen = -1;
        else if (taken_ >= 0 && elapsed >= dark_from() + 2)
            chosen = taken_, taken_ = -1;
        else
            chosen = -1;
        if (chosen >= 0) {
            // The flashing keeps its own time across nodes.
            int next = node_tick_ + first_toggle_ + 4 * toggles_seen_;
            while (next < elapsed)
                next += 4;
            node_tick_ = elapsed;
            first_toggle_ = next - elapsed;
            click_ = true; // (a choice is heard as the original's effect 26)
        }
        if (click_) {
            click_ = false;
            ctx.play(cues::confirm);
        }
    }
    if (chosen >= 0) {
        if (sync_)
            sync_(false);
        tell_choice(option_count_ == 0 ? 0 : chosen);
        runner_.choose(option_count_ == 0 ? 0 : option_of(static_cast<std::size_t>(chosen)));
        if (sync_)
            sync_(true);
        if (runner_.finished()) {
            if (pending_) { // (the talk ends in a page of its own, the ending say)
                end_talk();
                if (tune_after_ != 0)
                    ctx.play_number(tune_after_);
                return screen_action::replace(std::move(pending_));
            }
            return leave();
        }
        rebuild_menu();
        tell_words();
        placed_ = false;
        lit_ = tr_ && scene_;   // (the new node's pointer is up with its words)
        toggles_seen_ = 0;
        if (pending_) {
            word_stale_ = true;
            return screen_action::push(std::move(pending_));
        }
    }
    if (scene_) {
        // The lit button toggles two ticks after the first node begins and every four after that.
        const int elapsed = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
        for (const int rel = elapsed - node_tick_;
             rel >= first_toggle_ && toggles_seen_ < (rel - first_toggle_) / 4 + 1;) {
            const int at = node_tick_ + first_toggle_ + 4 * toggles_seen_;
            if (taken_ >= 0 && at == dark_from()) {
                first_toggle_ += 2; // (a change that falls due as the place goes dark comes two ticks late)
                break;
            }
            ++toggles_seen_;
            if (flash_phase_ == 0)
                red_since_ = at;
            flash_phase_ ^= 1;
        }
    }
    return screen_action::none();
}

bool conversation_screen::point_at_choice(const input::input_state& in, int& chosen) {
    // The pointer chooses the enabled line it is over, a click on one says it, a click anywhere
    // else does nothing, and a notch of the wheel moves three lines. (The line under the pointer is
    // found by the same measures that draw the lines.)
    const auto& m = *metrics_;
    const int count = static_cast<int>(menu_.items().size());
    const auto g = default_talk_geometry_for(m, count);
    const int first = menu_.selected() >= g.choice_rows ? menu_.selected() + 1 - g.choice_rows : 0;
    int under = -1;
    for (int k = 0; k < g.choice_rows && first + k < count; ++k)
        if (in_rect(g.choice_band(m, k), in.pointer_x(), in.pointer_y()))
            under = first + k;
    const bool enabled = under >= 0 && menu_.items()[static_cast<std::size_t>(under)].enabled;
    if (enabled && (in.pointer_dx() != 0 || in.pointer_dy() != 0))
        menu_.select(under);
    if (in.code_pressed("mouse:wheel_up"))
        menu_.select(std::max(0, menu_.selected() - 3));
    if (in.code_pressed("mouse:wheel_down"))
        menu_.select(std::min(count - 1, menu_.selected() + 3));
    if (!in.code_pressed("mouse:left") || !in.pressed("ui.select"))
        return false;
    if (enabled) {
        menu_.select(under);
        chosen = under;
    } else if (count > g.choice_rows) {
        // (A click on a scroll arrow moves the list as a notch of the wheel does.)
        if (in_rect(g.up_arrow(m), in.pointer_x(), in.pointer_y()))
            menu_.select(std::max(0, menu_.selected() - 3));
        else if (in_rect(g.down_arrow(m), in.pointer_x(), in.pointer_y()))
            menu_.select(std::min(count - 1, menu_.selected() + 3));
    }
    return true;
}

void conversation_screen::draw_default(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& m = *metrics_;
    const int W = m.space.width, mg = m.margin, pd = m.pad, row = m.row, text = m.text;
    const int count = static_cast<int>(menu_.items().size());
    const auto g = default_talk_geometry_for(m, count);
    const auto& c = ctx.colors;

    // The scene: the picture the pack has for the speaker or the place, or the speaker's name.
    if (g.wide) {
        draw_default_panel(r, c, g.scene);
        if (!scene_picture_ || !draw_default_picture(r, c, g.scene, *scene_picture_)) {
            const auto lines = ui::wrap_text(r, ctx.font, speaker_, g.scene.w - 2 * pd - 2);
            int y = g.scene.y + std::max(pd, (g.scene.h - static_cast<int>(lines.size()) * row) / 2);
            for (const auto& line : lines) {
                draw_text(ctx, g.scene.x + std::max(0, (g.scene.w - r.text_width(ctx.font, line)) / 2),
                          y, line, c.highlight);
                y += row;
            }
        }
    } else {
        draw_text(ctx, std::max(mg, (W - r.text_width(ctx.font, speaker_)) / 2), mg, speaker_,
                  c.highlight);
    }

    // The words, in pages of as many lines as the frame holds (the speaker's name over them where the
    // page is wide: the picture may not show it).
    draw_default_panel(r, c, g.words);
    const int inner = g.words.w - 2 * pd - 2;
    const int head = g.wide ? row : 0;
    if (g.wide)
        draw_text(ctx, g.words.x + pd + 1, g.words.y + pd, speaker_, c.highlight);
    if (const auto* st = runner_.current();
        st && runner_.node() >= 0 && static_cast<std::size_t>(runner_.node()) < bin_->nodes.size()) {
        if (paged_node_ != runner_.node())
            paged_node_ = runner_.node(), text_page_ = 0;
        const auto lines = ui::wrap_text(
            r, ctx.font, formats::unwrap_text(said(static_cast<std::size_t>(runner_.node()))),
            inner);
        const int per_page = std::max(1, (g.words.h - 2 * pd - head) / row);
        const int pages = std::max(1, (static_cast<int>(lines.size()) + per_page - 1) / per_page);
        text_page_ = std::clamp(text_page_, 0, pages - 1);
        for (int i = 0; i < per_page; ++i) {
            const auto at = static_cast<std::size_t>(text_page_ * per_page + i);
            if (at >= lines.size())
                break;
            draw_text(ctx, g.words.x + pd + 1, g.words.y + pd + head + i * row, lines[at], c.text);
        }
        if (pages > 1) {
            const auto where = "<  " + std::to_string(text_page_ + 1) + "/" + std::to_string(pages) + "  >";
            draw_text(ctx, g.words.x + g.words.w - pd - 1 - r.text_width(ctx.font, where),
                      g.words.y + g.words.h - pd - text, where, c.dim);
        }
    }

    // The replies, a button to a row; a window of them where there are more than the page holds, with
    // the scroll arrows to the side.
    const int selected = menu_.selected();
    const int first = selected >= g.choice_rows ? selected + 1 - g.choice_rows : 0;
    for (int i = first; i < count && i < first + g.choice_rows; ++i) {
        const auto band = g.choice_band(m, i - first);
        const bool here = i == selected;
        const bool enabled = menu_.items()[static_cast<std::size_t>(i)].enabled;
        if (here) {
            r.fill_rect({}, {c.highlight, render::color_op::replace}, band);
        } else {
            r.fill_rect({}, {c.button, render::color_op::replace}, band);
            ui::draw_frame(r, {}, band, c.frame);
        }
        render::text_style st;
        st.fg = here ? c.highlight_text : enabled ? c.text : c.dim;
        r.draw_text({}, ctx.font, st, band.x + pd + 2, band.y + (band.h - text) / 2,
                    menu_.items()[static_cast<std::size_t>(i)].label, render::clip_all);
    }
    if (count > g.choice_rows) {
        const auto arrow = [&](const render::rect& area, bool up, bool more) {
            if (more)
                r.fill_rect({}, {c.button, render::color_op::replace}, area);
            ui::draw_frame(r, {}, area, more ? c.highlight : c.frame);
            draw_default_arrow(r, area, up, more ? c.highlight : c.dim);
        };
        arrow(g.up_arrow(m), true, first > 0);
        arrow(g.down_arrow(m), false, first + g.choice_rows < count);
    }
    draw_text(ctx, mg, g.hint_y, "UP DOWN CHOOSE   RETURN SAY   LEFT RIGHT PAGE   ESC BACK", c.dim);
}

void conversation_screen::draw(screen_context& ctx) {
    if (tr_ && scene_) {
        draw_translator(ctx);
        return;
    }
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    if (metrics_) {
        draw_default(ctx);
        return;
    }
    draw_centered(ctx, 6, speaker_, ctx.colors.highlight);
    ui::draw_frame(r, {}, {12, 16, 296, 80}, ctx.colors.frame);
    if (const auto* st = runner_.current();
        st && runner_.node() >= 0 &&
        static_cast<std::size_t>(runner_.node()) < bin_->nodes.size()) {
        const auto lines = ui::wrap_text(
            r, ctx.font,
            formats::unwrap_text(said(static_cast<std::size_t>(runner_.node()))), 280);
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
constexpr int view_width = 320, view_height = 200;
} // namespace

ship_view_screen::ship_view_screen(parade p, core::shared_rng chance)
    : parade_(std::move(p)), rng_(std::move(chance)),
      painter_(present::make_painter(parade_.presentation, *parade_.trig)),
      picture_(static_cast<std::size_t>(view_width) * view_height) {
    view3d_.colours = &present::own_colours;
    view3d_.window = {
        0, 0, view_width - 1, view_height - 1, (view_width - 1) / 2, (view_height - 1) / 2};
    view3d_.camera = space3d::rotation_zyx(*parade_.trig, 0, parade_.pitch, 0);
}

bool ship_view_screen::muster() {
    for (; species_ < count_; ++species_) {
        if (parade_.species_list[species_].empty())
            continue;
        if (!parade_.only.empty() && std::ranges::find(parade_.only, species_) == parade_.only.end())
            continue;
        if (auto loaded = parade_.load(species_)) {
            fleet_ = std::move(*loaded);
            shot_ = 0;
            // (A ship listed with no distance comes as close as its model is big.)
            for (auto& listed : parade_.species_list[species_])
                if (listed.distance <= 0 && listed.model >= 0 &&
                    static_cast<std::size_t>(listed.model) < fleet_.models->objects.size()) {
                    const auto& levels =
                        fleet_.models->objects[static_cast<std::size_t>(listed.model)].detail;
                    listed.distance = levels.empty() ? 1 : std::max<int>(1, levels[0].body.radius);
                }
            new_colours_ = first_of_species_ = true;
            stars_.scatter(rng_, parade_.star_tables, view_width, view_height);
            return true;
        }
    }
    return false;
}

void ship_view_screen::frame() {
    shown_distance_ = distance_;
    shown_spin_ = spin_;
    // (The original counts a species' first frame at four frames a second: the ship comes a longer step closer in it.)
    const int per_second = first_of_species_ ? 4 : frame_rate;
    first_of_species_ = false;
    distance_ += static_cast<std::int16_t>(showing().distance * 2 - distance_) / per_second;
    if (!hand_held_)
        spin_ = static_cast<std::uint16_t>(spin_ + ticks_per_frame * 0x80);
    flight::starfield::motion m;
    m.speed = speed;
    m.frame_ticks = per_second;
    m.field_width = view_width - 1;
    m.field_height = view_height - 1;
    stars_.step(*parade_.math, rng_, parade_.star_tables, m, view_width - 1, view_height - 1);
}

screen_action ship_view_screen::update(screen_context& ctx) {
    const auto leave = [&] {
        if (parade_.closing_sound)
            ctx.play(cues::silence);
        palette_.restore(ctx.renderer);
        return screen_action::pop();
    };
    if (!begun_) {
        begun_ = true;
        count_ = ctx.input.down("flight.stick_roll") || !parade_.only.empty()
                     ? parade_.species_list.size()
                     : std::min<std::size_t>(usual_places, parade_.species_list.size());
        ctx.play(cues::title);
        if (!muster())
            return leave();
        frame();
        // (The button that asks for them all does not count as the first one to move on: it is waited out.)
        if (ctx.input.down("flight.stick_roll"))
            return screen_action::none();
    }
    if (fleet_.blink)
        fleet_.blink->step();
    // The left button held turns the ship by hand: across the page is half a turn, whatever the
    // page's size.
    hand_held_ = parade_.hand && ctx.input.code_down("mouse:left");
    if (hand_held_) {
        const int width = std::max(1, parade_.space.width);
        hand_yaw_ = static_cast<std::uint16_t>(hand_yaw_ + ctx.input.pointer_dx() * 0x8000 / width);
        hand_pitch_ =
            static_cast<std::uint16_t>(hand_pitch_ + ctx.input.pointer_dy() * 0x8000 / width);
    }
    // The wheel zooms (a notch is no key to move on).
    if (parade_.hand && ctx.input.code_pressed("mouse:wheel_up"))
        zoom_ = std::min(zoom_most, zoom_ + zoom_notch);
    if (parade_.hand && ctx.input.code_pressed("mouse:wheel_down"))
        zoom_ = std::max(zoom_least, zoom_ - zoom_notch);
    const bool back = ctx.input.pressed("ui.back");
    if (back || ctx.input.any_pressed()) {
        hand_yaw_ = hand_pitch_ = 0;
        zoom_ = zoom_usual;
        ctx.play(cues::confirm);
        if (back)
            return leave();
        if (++shot_ >= parade_.species_list[species_].size()) {
            ++species_;
            if (!muster()) {
                // (Round again to the first of all, if the list is asked to go round.)
                species_ = 0;
                if (!parade_.loop || !muster())
                    return leave();
            }
        }
        frame();
        return screen_action::none();
    }
    // (The game's clock misses one simulation tick in seven.)
    if (++clock_skip_ >= 7)
        clock_skip_ = 0;
    else if (++clock_ >= ticks_per_frame) {
        clock_ = 0;
        frame();
    }
    return screen_action::none();
}

space3d::mat3 ship_view_screen::oriented(const space3d::trig& trig, std::uint16_t heading,
                                         std::uint16_t pitch, std::uint16_t screen_pitch) {
    const auto own = space3d::object_orientation(trig, heading, pitch, 0);
    if (screen_pitch == 0)
        return own; // (the ship as the original shows it, to the last bit)
    // A turn about the screen's horizontal axis (x), put after the ship's own turn.
    const std::int16_t s = trig.sin(screen_pitch), c = trig.cos(screen_pitch);
    const space3d::mat3 about_x{{{32767, 0, 0}, {0, c, s}, {0, static_cast<std::int16_t>(-s), c}}};
    return space3d::multiply(own, about_x);
}

ship_view_screen::pose ship_view_screen::posed() const {
    pose p;
    p.model = showing().model;
    p.heading = static_cast<std::uint16_t>(shown_spin_ + hand_yaw_);
    const auto look = species_ < parade_.looks.size() ? parade_.looks[species_] : ship_look{};
    p.pitch = static_cast<std::uint16_t>(look.pitch);
    p.screen_pitch = hand_pitch_;
    p.orientation = oriented(*parade_.trig, p.heading, p.pitch, p.screen_pitch);
    const auto away = [&](int angle) {
        return static_cast<std::int16_t>(-flight::flight_math::mul(
            static_cast<std::int16_t>(shown_distance_), parade_.math->sin(static_cast<std::uint16_t>(angle))));
    };
    p.y = away(parade_.pitch);
    p.z = away(0x4000 - parade_.pitch);
    p.zoom = zoom_;
    // Smaller than usual: the ship stands farther off in proportion. (Larger is the view's zoom, as
    // the eye cannot come inside it.)
    if (zoom_ < zoom_usual) {
        p.y = p.y * zoom_usual / zoom_;
        p.z = p.z * zoom_usual / zoom_;
    }
    // Which of a ship's lit parts show is fixed for some species.
    const auto by_model = look.model_lights.find(p.model);
    const int lit = by_model != look.model_lights.end() ? by_model->second : look.lights;
    for (int bit = 0; bit < 8; ++bit)
        p.animation[static_cast<std::size_t>(1 + bit)] = static_cast<std::int16_t>((lit >> bit) & 1);
    return p;
}

void ship_view_screen::draw(screen_context& ctx) {
    if (species_ >= count_)
        return;
    auto& r = ctx.renderer;
    palette_.apply(r, fleet_.palette, ctx.colors);
    if (new_colours_) {
        r.set_palette(0, std::span<const content::rgb>(fleet_.palette.colors.data(), 256));
        new_colours_ = false;
    }
    if (fleet_.blink)
        for (const int entry :
             {flight::palette_blink::flash_entry, flight::palette_blink::pulse_entry,
              flight::palette_blink::amber_entry, flight::palette_blink::blue_entry}) {
            if (!fleet_.blink->has(entry))
                continue;
            const auto c = fleet_.blink->at(entry);
            const content::rgb colour = content::palette::from_vga6(c[0], c[1], c[2]);
            r.set_palette(entry, std::span<const content::rgb>(&colour, 1));
        }
    std::fill(picture_.begin(), picture_.end(), std::uint8_t{0});
    for (int i = 0; i < stars_.size(); ++i) {
        const auto s = stars_.at(i);
        const int x = (view_width - 1) / 2 + s.x, y = (view_height - 1) / 2 + s.y;
        if (x >= 0 && x < view_width && y >= 0 && y < view_height)
            picture_[static_cast<std::size_t>(y) * view_width + static_cast<std::size_t>(x)] =
                static_cast<std::uint8_t>(s.colour);
    }
    // A presentation that draws meshes has them drawn on a layer over the picture, as fine as
    // the frame allows for a page of the original's size.
    const bool meshes = parade_.presentation && parade_.presentation->draws_meshes();
    const int mesh_per_unit =
        meshes ? std::max(1, parade_.presentation->pixels_per_unit(core::layout_space{})) : 1;
    if (meshes) {
        mesh_layer_.width = view_width * mesh_per_unit;
        mesh_layer_.height = view_height * mesh_per_unit;
        mesh_layer_.format = content::pixel_format::rgba8;
        mesh_layer_.pixels.assign(static_cast<std::size_t>(mesh_layer_.width) *
                                      static_cast<std::size_t>(mesh_layer_.height) * 4,
                                  0);
    }
    const auto shown = posed();
    view3d_.zoom = 0x80 * std::max(shown.zoom, zoom_usual) / zoom_usual;
    if (shown.model >= 0 && static_cast<std::size_t>(shown.model) < fleet_.models->objects.size() &&
        !fleet_.models->objects[static_cast<std::size_t>(shown.model)].detail.empty()) {
        auto model = present::object_of(*fleet_.models, static_cast<std::size_t>(shown.model));
        model.y = shown.y, model.z = shown.z;
        model.orientation = shown.orientation;
        model.animation = shown.animation;
        present::paint_target target{picture_.data(), view_width};
        if (meshes) {
            target.rgba = mesh_layer_.pixels.data();
            target.width = mesh_layer_.width, target.height = mesh_layer_.height;
            target.per_unit = mesh_per_unit;
        }
        painter_->begin(view3d_, target);
        painter_->draw(model);
        painter_->end();
    }
    content::image shot_image;
    shot_image.width = view_width;
    shot_image.height = view_height;
    shot_image.pixels = picture_;
    r.clear(0, 0);
    // The picture fills the page, or in a page of another size the part of it above the words.
    const auto& space = parade_.space;
    const bool framed = space != core::layout_space{};
    const auto& listed = showing();
    const auto& small = ctx.cockpit_font && framed ? *ctx.cockpit_font : ctx.font;
    const int line_step = std::max(1, small.rows() / std::max(1, small.detail)) + 4;
    const int words_height = framed && !listed.name.empty() ? 4 * line_step + 8 : 0;
    int x = 0, y = 0, w = view_width, h = view_height;
    if (framed) {
        h = space.height - words_height;
        w = h * view_width / view_height;
        x = (space.width - w) / 2;
        r.draw_sprite_scaled({}, x, y, w, h, shot_image);
    } else {
        r.draw_sprite({}, 0, 0, shot_image);
    }
    if (meshes)
        r.draw_sprite_scaled({}, x, y, w, h, mesh_layer_);
    // A ship that has a name is shown with it, and its line, wrapped, under it.
    if (framed && !listed.name.empty()) {
        render::text_style name_style;
        name_style.fg = palette_.highlight;
        const auto centred = [&](int at, std::string_view text, render::text_style& style) {
            r.draw_text({}, small, style,
                        std::max(0, (space.width - r.text_width(small, text)) / 2), at, text);
        };
        int at = h + 4;
        centred(at, listed.name, name_style);
        render::text_style line_style;
        line_style.fg = palette_.text;
        std::string line;
        at += line_step;
        for (std::size_t from = 0; from < listed.about.size();) {
            const auto next = listed.about.find(' ', from);
            const auto word = listed.about.substr(
                from, next == std::string::npos ? std::string::npos : next - from);
            const auto tried = line.empty() ? word : line + " " + word;
            if (!line.empty() && r.text_width(small, tried) > space.width - 40) {
                centred(at, line, line_style);
                at += line_step, line.clear();
                continue; // (the word goes on the next line)
            }
            line = tried;
            from = next == std::string::npos ? listed.about.size() : next + 1;
        }
        if (!line.empty())
            centred(at, line, line_style);
    }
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
    : assets_(std::move(a)),
      painter_(present::make_painter(assets_.view.presentation, *assets_.view.trig)),
      picture_(static_cast<std::size_t>(view_width) * view_height) {
    view3d_.colours = &assets_.view.colours;
    view3d_.window = {0, 0, view_width - 1, view_height - 1, view_width / 2, view_height / 2};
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
    view3d_.camera =
        space3d::rotation_zyx(t, attitude_.heading, neg(attitude_.pitch), attitude_.roll);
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
    painter_->begin(view3d_, {picture_.data(), view_width});
    for (const auto& p : order) {
        auto model = present::object_of(*assets_.view.models, p.b->model);
        model.x = p.x, model.y = p.y, model.z = p.z;
        model.orientation = objects_orientation;
        model.animation = animation;
        painter_->draw(model);
    }
    painter_->end();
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
