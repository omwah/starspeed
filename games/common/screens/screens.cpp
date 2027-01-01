#include "games/common/screens/screens.h"

#include "core/frame_stages.h"
#include "core/words.h"
#include "games/common/screens/pilot.h"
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

void draw_text(screen_context& ctx, int x, int y, std::string_view text, render::ink color) {
    render::text_style st;
    st.fg = color;
    ctx.renderer.draw_text({}, ctx.font, st, x, y, text);
}

void draw_centered(screen_context& ctx, int y, std::string_view text, render::ink color) {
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
    return core::tr("screens.species", {std::to_string(species)});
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
                             trade_factory trade, ship_factory ships, ship_factory flight,
                             fight_factory fight)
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
    // (The default page starts on the first thing to do here; on the line that leaves only where
    // there is nothing else.)
    if (page_)
        for (std::size_t i = 0; i < lines_.size(); ++i)
            if (lines_[i] != 5 && menu_.items()[i].enabled)
                return static_cast<int>(i);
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
    if (species == player_species && !words_.player.empty())
        return words_.player;
    if (species == no_species && page_ && words_.nobody.empty())
        return "Nobody";
    return species == no_species && !words_.nobody.empty() ? words_.nobody
                                                           : species_name(env_.strings, species);
}

void system_screen::make_menu() {
    // (A system not yet surveyed does not give its owner away on the lines.)
    const auto name = surveyed() ? owner_name(owner_) : word(words_.unvisited, 1, "?");
    // (The default page writes its own words in small letters, as the interface's menus do.)
    const auto line = [this](std::size_t what, const char* usual, const char* on_page) {
        return word(words_.menu, what, page_ ? on_page : usual);
    };
    const std::vector<ui::menu::item> all{
        {line(0, core::tr("screens.talk").c_str(), core::tr("screens.talk_2").c_str()) + name,
         open(0)},
        {line(1, core::tr("screens.trade").c_str(), core::tr("screens.trade_2").c_str()) + name,
         open(1)},
        {line(2, core::tr("screens.mine_deposit").c_str(),
              core::tr("screens.mine_deposit_2").c_str()),
         open(2)},
        {line(3, "FLY", core::tr("screens.return_ship").c_str()),
         flight_ != nullptr || leave_ != nullptr},
        {line(4, core::tr("screens.view_ship").c_str(), core::tr("screens.look_ship").c_str()),
         ships_ != nullptr},
        {line(5, "LEAVE", "Back"), true}};
    std::vector<ui::menu::item> shown;
    lines_.clear();
    for (int what = 0; what < 6; ++what) {
        // (The lines added stand above the one that leaves.)
        if (what == 5 && surveyed())
            for (std::size_t i = 0; i < added_.size(); ++i) {
                shown.push_back({added_[i].first, true});
                lines_.push_back(6 + static_cast<int>(i));
            }
        // (Where the game has a line of its own for a place with no owner, no line names one.)
        if (what < 2 && surveyed() && owner_ == no_species && !words_.unheld.empty())
            continue;
        // (A page that leaves out what cannot apply: nobody to talk to or trade with here, no
        // mining, flying or ship viewer in the game.)
        if (layout_.hide_closed &&
            ((what < 2 && !all[static_cast<std::size_t>(what)].enabled) ||
             (what == 2 && !mining_offered_) ||
             ((what == 3 || what == 4) && !all[static_cast<std::size_t>(what)].enabled)))
            continue;
        if (std::ranges::find(layout_.left_out, what) == layout_.left_out.end()) {
            shown.push_back(all[static_cast<std::size_t>(what)]);
            lines_.push_back(what);
        }
    }
    menu_.set_items(std::move(shown));
}

void system_screen::add_line(std::string words, std::function<std::unique_ptr<screen>()> open) {
    added_.emplace_back(std::move(words), std::move(open));
    make_menu();
    menu_.select(first_line());
}

void system_screen::set_words(const supply::system_page_words& words) {
    words_ = words;
    const auto selected = menu_.selected();
    make_menu();
    // (The words may leave lines out, so the default page finds its first one again.)
    menu_.select(page_ ? first_line() : selected);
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
                       page_ ? core::tr("screens.mined_pods_left", {std::to_string(hold.pods)})
                             : core::tr("screens.mined_type_pods_left",
                                        {std::to_string(survey::deposit_type(site.deposit)),
                                         std::to_string(hold.pods)}));
        break;
    case survey::mine_result::no_pods:
        status_ =
            word(words_.messages, 1,
                 page_ ? core::tr("screens.there_no_pods_left") : core::tr("screens.no_pods_left"));
        break;
    case survey::mine_result::no_deposit:
    case survey::mine_result::already_mined:
        status_ = word(words_.messages, 2,
                       page_ ? core::tr("screens.nothing_left_mine_here")
                             : core::tr("screens.nothing_left_mine"));
        break;
    default:
        status_ = word(words_.messages, 3,
                       page_ ? core::tr("screens.nothing_can_mined_here")
                             : core::tr("screens.cannot_mine_here"));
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
            if (auto* vars = env_.world.try_get<variables>(who);
                vars && vars->get("hostile") == 2) {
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
    if (page_) {
        answer = handle_page(ctx);
        pointed = true;
    } else if (layout_.pointer) {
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
        if (line >= 6 && static_cast<std::size_t>(line - 6) < added_.size())
            if (auto next = added_[static_cast<std::size_t>(line - 6)].second())
                return screen_action::push(std::move(next));
        return screen_action::none();
    }
    case ui::menu::result::none:
        break;
    }
    return screen_action::none();
}

void system_screen::draw(screen_context& ctx) {
    if (page_)
        return draw_page(ctx);
    auto& r = ctx.renderer;
    const auto& L = layout_;
    const auto& s = env_.world.get<star_system_info>(system_);
    const auto& occ = env_.world.get<system_deposits>(system_);
    // The toolkit's colours, with those the record gives in their place.
    ui::theme c = ctx.colors;
    ui::colour_places* places = nullptr; // (those of its colours that are no entries, once found)
    const auto take = [&places](render::ink& role, const std::optional<int>& given) {
        if (given)
            role = render::ink(places ? places->entry(*given) : *given);
    };
    const auto take_all = [&] {
        take(c.background, L.colours.background);
        take(c.text, L.colours.text);
        take(c.dim, L.colours.dim);
        take(c.highlight, L.colours.highlight);
        take(c.highlight_text, L.colours.highlight_text);
        take(c.frame, L.colours.frame);
    };
    take_all();
    // The page's body font: the large one, or the small one of the cockpit's messages.
    const content::font& font = body_font(ctx);
    const auto draw_in = [&](int x, int y, std::string_view text, render::ink colour) {
        render::text_style st;
        st.fg = colour;
        r.draw_text({}, font, st, x, y, text);
    };
    const auto at = [&](const system_view_layout::place& p, std::string_view text,
                        render::ink colour) { draw_in(p.x, p.y, text, colour); };
    // The menu, with its frame and the line of keys under the page where the layout has them.
    const auto draw_menu = [&] {
        if (L.menu_frame)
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
    } else if (L.picture && picture_ && colours_) {
        r.set_palette(0, colours_->colors);
        ui::install_ui_palette(r);
    }
    std::vector<int> given;
    for (const int* const colour : system_view_colours(layout_))
        given.push_back(*colour);
    // (A display in full colour draws them as they are.)
    if (!r.draws_own_colours() && std::ranges::any_of(given, ui::is_own_colour)) {
        auto used = picture_ ? ui::entries_used(*picture_) : std::bitset<256>();
        const auto& t = ctx.colors;
        for (const auto entry : {t.text, t.dim, t.highlight, t.highlight_text, t.frame,
                                 t.background, t.panel, t.button, t.warning})
            used.set(entry.entry());
        places = &places_.in(r.palette(), used, std::move(given));
        take_all();
        places->show(r);
    }
    r.clear(0, c.background);
    if (L.picture && L.picture->fitted) {
        draw_default_panel(r, c, L.picture->area);
        if (known && picture_)
            draw_default_picture(r, c, L.picture->area, *picture_);
    }
    // (A picture is drawn first, so that nothing the layout puts over it is hidden; a system the
    // ship has not been to has none.)
    if (known && L.picture && !L.picture->fitted && picture_) {
        if (picture_->format == content::pixel_format::indexed8)
            r.draw_sprite({}, L.picture->area.x, L.picture->area.y, *picture_);
        else // (one in full colour has its own size, and is made to fit the area)
            kept_picture_.draw(r, *picture_, L.picture->area);
    }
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
    at(L.owner,
       s.species == no_species && !words_.unheld.empty()
           ? words_.unheld
           : (words_.owner.empty() ? "OWNER: " : words_.owner) + owner_name(s.species),
       c.text);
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
        const auto& say = scan_refused_
                              ? word(words_.unscanned, 1, core::tr("screens.scan_refused"))
                              : word(words_.unscanned, 0, core::tr("screens.not_scanned"));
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
                     core::tr("screens.type", {std::to_string(occ.slots[i] & 0xF)})) +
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

const char* trade_status_message(trade::status st) {
    switch (st) {
    case trade::status::ok:
        return "";
    case trade::status::invalid_item:
        return core::tr("screens.not_tradable").c_str();
    case trade::status::not_traded:
        return core::tr("screens.they_will_not_trade").c_str();
    case trade::status::none_left:
        return core::tr("screens.none_left_offer").c_str();
    case trade::status::table_full:
        return core::tr("screens.table_full").c_str();
    case trade::status::fuel_unavailable:
        return core::tr("screens.no_fuel_spare").c_str();
    case trade::status::refused:
        return ""; // (the page says the rule's own words)
    }
    return "";
}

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
    if (page_)
        return update_pack_page(ctx);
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
        const auto status = on_right_ ? session_.request(item) : session_.offer(item);
        message_ = trade_status_message(status);
        if (status != trade::status::ok && ways_.refused)
            ways_.refused(item, trade_refusal_word(status));
    };
    const auto switch_category = [&] {
        category_ = category_ == trade::category::components ? trade::category::resources
                                                             : trade::category::components;
        left_cursor_ = right_cursor_ = 0;
        message_.clear();
    };
    const auto clear_table = [&] {
        session_.cancel(category_);
        message_ = core::tr("screens.table_cleared");
    };
    const auto settle = [&] {
        const auto d = session_.accept(category_);
        if (d.accepted) {
            cargo_->goods = session_.committed();
            cargo_->fuel = session_.fuel_level();
            message_ = d.refilled_fuel ? core::tr("screens.deal_done_tank_filled")
                                       : core::tr("screens.deal_done");
            if (on_deal_)
                on_deal_(d);
        } else {
            message_ = core::tr("screens.offer_must_worth_least_request");
            if (ways_.refused)
                ways_.refused(-1, "deal");
        }
    };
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
    if (ctx.input.pressed("trade.category"))
        switch_category();
    if (ctx.input.pressed("ui.select"))
        put();
    if (ctx.input.pressed("trade.cancel"))
        clear_table();
    if (ctx.input.pressed("trade.accept"))
        settle();

    // (Asked here rather than as the screen draws: a mod may be what decides.)
    good_offer_ = session_.acceptable(category_);
    return screen_action::none();
}

void trade_screen::draw(screen_context& ctx) {
    if (page_) {
        draw_default(ctx);
        return;
    }
    auto& r = ctx.renderer;
    r.clear(0, ctx.colors.background);
    const bool comps = category_ == trade::category::components;
    draw_centered(ctx, 4,
                  core::tr("screens.trade_3", {species_, (comps ? core::tr("screens.components")
                                                                : core::tr("screens.resources"))}),
                  ctx.colors.highlight);
    ui::draw_frame(r, {}, {6, 14, 150, 110}, on_right_ ? ctx.colors.frame : ctx.colors.highlight);
    ui::draw_frame(r, {}, {164, 14, 150, 110}, on_right_ ? ctx.colors.highlight : ctx.colors.frame);
    draw_text(ctx, 10, 17, core::tr("screens.you_offer"), ctx.colors.dim);
    draw_text(ctx, 168, 17, core::tr("screens.they_sell"), ctx.colors.dim);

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
            const bool usable =
                selling ? session_.species_sells(item) : session_.available(item) > 0;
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
              core::tr("screens.on_table_you_offer_they",
                       {std::to_string(offered), std::to_string(requested)}),
              good_offer_ ? ctx.colors.highlight : ctx.colors.text);
    auto names = [&](const std::vector<int>& items) {
        std::string out;
        for (int item : items)
            out += (out.empty() ? "" : ", ") + item_name(item);
        return out.empty() ? std::string("-") : out;
    };
    const auto offered_line = core::tr("screens.give", {names(session_.offered(category_))});
    const auto requested_line = core::tr("screens.get", {names(session_.requested(category_))});
    draw_text(ctx, 10, 140, offered_line.substr(0, 64), ctx.colors.dim);
    draw_text(ctx, 10, 150, requested_line.substr(0, 64), ctx.colors.dim);
    const int currency = session_.committed().items().currency_item();
    draw_text(ctx, 10, 166,
              core::tr("screens.casings_fuel",
                       {std::to_string(currency < 0 ? 0 : session_.available(currency)),
                        std::to_string(session_.fuel_level())}),
              ctx.colors.text);
    draw_text(ctx, 10, 178, message_, ctx.colors.highlight);
    draw_text(ctx, 10, 190, core::tr("screens.enter_put_deal_c_clear"), ctx.colors.dim);
}

// ------------------------------------------------------------------ conversation

conversation_screen::conversation_screen(std::shared_ptr<const dialog::conversation> conversation,
                                         std::shared_ptr<const formats::dialog_bin> bin,
                                         std::map<std::string, std::int64_t>& variables,
                                         std::string speaker, action_handler actions,
                                         text_map* texts, dialog::answers_fn answers)
    : conversation_(std::move(conversation)), bin_(std::move(bin)), speaker_(std::move(speaker)),
      handler_(std::move(actions)),
      runner_(
          *conversation_, variables,
          [this](const std::string& action, std::map<std::string, std::int64_t>& vars) {
              if (!handler_)
                  return;
              if (auto next = handler_(action, vars))
                  pending_ = std::move(next);
          },
          texts, std::move(answers)),
      vars_(&variables) {
    rebuild_menu();
}

screen_action conversation_screen::end_in_page(screen_context& ctx) {
    end_talk();
    if (tune_after_ != 0)
        ctx.play_number(tune_after_);
    auto page = std::move(pending_);
    if (ends_in_page_)
        page = ends_in_page_(std::move(page));
    return screen_action::replace(std::move(page));
}

const std::string& conversation_screen::word_for(int node) const {
    if (!word_ || word_->first != node)
        word_.emplace(node, insert_(node));
    return word_->second;
}

std::string conversation_screen::inserted(std::string text) const {
    auto at = text.find("%s");
    if (at != std::string::npos && insert_ && runner_.node() >= 0) {
        // (The original sets the same word at every "%s" of the text.)
        const auto& word = word_for(runner_.node());
        for (; at != std::string::npos; at = text.find("%s", at + word.size()))
            text.replace(at, 2, word);
    }
    // (The names are set last and all at once, so that nothing in one is read as a place for a
    // word.)
    return with_names(text);
}

std::string conversation_screen::with_names(const std::string& text) const {
    if (text.find('{') == std::string::npos)
        return text;
    auto names = names_;
    if (pilot_name_ && text.find(pilot_placeholder) != std::string::npos)
        names.emplace("pilot", pilot_name_());
    return dialog::fill_names(text, names);
}

std::string conversation_screen::other_speaker() const {
    auto who = runner_.speaker();
    if (who.empty())
        return {};
    const auto named = runner_.speaker_name();
    return named.empty() ? who : inserted(named);
}

std::string conversation_screen::talker() const {
    return with_names(speaker_);
}

std::string conversation_screen::speaker_now() const {
    auto other = other_speaker();
    return other.empty() ? talker() : other;
}

void conversation_screen::take_names() {
    if (!conversation_->inserts.empty())
        names_ = runner_.names_now();
}

// The buttons a call between ships leaves out: those whose choice runs a trade.
std::vector<std::size_t> conversation_screen::hidden_buttons() const {
    std::vector<std::size_t> out;
    const auto* const st = runner_.current();
    const int at = runner_.node();
    if (!tr_ || !tr_->ship_talk || !st || at < 0 ||
        static_cast<std::size_t>(at) >= bin_->nodes.size())
        return out;
    const auto& node = bin_->nodes[static_cast<std::size_t>(at)];
    for (std::size_t j = 0; j < node.right_count; ++j) {
        const std::size_t option = st->list.empty() ? node.left_count + j : j;
        if (option < st->choices.size() && runner_.hides(st->choices[option]))
            out.push_back(j);
    }
    return out;
}

std::size_t conversation_screen::option_of(std::size_t k) const {
    const auto* const st = runner_.current();
    const int at = runner_.node();
    if (!st || at < 0 || static_cast<std::size_t>(at) >= bin_->nodes.size())
        return k;
    const auto left = listed_node(static_cast<std::size_t>(at)).left.size();
    if (k < left)
        return k;
    const auto hidden = hidden_buttons();
    std::size_t j = 0, shown = 0;
    for (;; ++j) {
        if (std::ranges::find(hidden, j) != hidden.end())
            continue;
        if (shown++ == k - left)
            break;
    }
    // (The runner numbers the buttons after all the lines, those with no place on the page too.)
    return (st->list.empty() ? left : runner_.lines().size()) + j;
}

conversation_screen::node_answers conversation_screen::shown_node(std::size_t n) const {
    auto node = listed_node(n);
    const auto hidden = hidden_buttons();
    for (auto j = hidden.rbegin(); j != hidden.rend(); ++j)
        node.right.erase(node.right.begin() + static_cast<std::ptrdiff_t>(*j));
    return node;
}

std::size_t conversation_screen::most_lines() const {
    if (!runner_.asks_answers())
        return tr_ ? static_cast<std::size_t>(tr_->layout.choice_count)
                   : formats::dialog_limits{}.left;
    // (The plain page's answers scroll, a room's strip does too, and a page of captions sets them
    // in as many columns as they take. A panel has the places its layout gives.)
    if (!tr_ || tr_->layout.captions || (presenter_ && !scene_runs_))
        return static_cast<std::size_t>(-1);
    return static_cast<std::size_t>(tr_->layout.choice_count);
}

conversation_screen::node_answers conversation_screen::listed_node(std::size_t n) const {
    node_answers out;
    const auto& node = bin_->nodes.at(n);
    const auto take = [&](std::uint16_t offset) {
        return answer_words{bin_->text_at(offset), bin_->number_of(offset)};
    };
    for (std::size_t j = 0; j < node.right_count; ++j)
        out.right.push_back(take(node.right[j]));
    const auto* const st = runner_.current();
    if (!st || st->list.empty()) {
        for (std::size_t k = 0; k < node.left_count; ++k)
            out.left.push_back(take(node.left[k]));
        return out;
    }
    const auto& lines = runner_.lines();
    for (std::size_t k = 0; k < std::min(lines.size(), most_lines()); ++k) {
        if (const auto* const given = runner_.given_text(k)) {
            out.left.push_back({*given, -1});
            continue;
        }
        const int text = st->list[lines[k]].text;
        out.left.push_back({bin_->text_at(bin_->offset_of(text)), text});
    }
    return out;
}

std::string conversation_screen::label_of(const answer_words& answer) const {
    return inserted(formats::unwrap_text(answer.text));
}

std::string conversation_screen::panel_label(const answer_words& answer) const {
    return inserted(answer.text);
}

std::string conversation_screen::said(std::size_t n) const {
    return inserted(runner_.filled(bin_->prose(n), bin_->marks_dropped));
}

std::string conversation_screen::panel_words(std::size_t n) const {
    const auto name = other_speaker();
    return name.empty() ? said(n) : name + ":\r" + said(n);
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
    const auto prose = bin_->prose(at);
    const auto filled = runner_.filled(prose, bin_->marks_dropped);
    if (insert_ && filled.find("%s") != std::string::npos)
        shown.words.push_back(word_for(node));
    for (auto& figure : runner_.figures_in(prose, bin_->marks_dropped))
        shown.words.push_back(std::move(figure));
    for (const auto& [name, word] : names_)
        if (filled.find("{" + name + "}") != std::string::npos)
            shown.words.push_back(word);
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
            const auto& answer =
                k < shown.left.size() ? shown.left[k] : shown.right[k - shown.left.size()];
            taken.text_id = answer.text_id;
            taken.text = label_of(answer);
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
    for (const auto* const side : {&node.left, &node.right})
        for (const auto& answer : *side)
            out.push_back(label_of(answer));
    return out;
}

std::string conversation_screen::offer_closed(std::size_t k) const {
    if (!closed_why_ || option_count_ == 0 || k >= option_count_)
        return {};
    const auto* const choice = runner_.choice_at(option_of(k));
    if (!choice || !std::ranges::any_of(choice->actions, [this](const std::string& a) {
            return a.starts_with(closed_prefix_);
        }))
        return {};
    return closed_why_();
}

void conversation_screen::rebuild_menu() {
    word_.reset();
    take_names();
    ++menu_serial_;
    std::vector<ui::menu::item> items;
    option_count_ = 0;
    if (const auto* st = runner_.current();
        st && runner_.node() >= 0 &&
        static_cast<std::size_t>(runner_.node()) < bin_->nodes.size()) {
        for (auto& offer : offers())
            items.push_back({std::move(offer), true});
        option_count_ = items.size();
        if (const auto all = runner_.lines().size();
            runner_.asks_answers() && all > most_lines() && !std::exchange(told_of_more_, true))
            std::fputs(core::tr("screens.talk_more_answers_than_places",
                                {st->id, std::to_string(all), std::to_string(most_lines())})
                           .c_str(),
                       stderr);
        // (The word the node's own text wants is had now too.)
        static_cast<void>(said(static_cast<std::size_t>(runner_.node())));
    }
    if (items.empty())
        items.push_back({"CONTINUE", true});
    const auto count = static_cast<int>(items.size());
    answers_.set_items(std::move(items));
    // (The answer the state lights first. The panel's pointer has places of its own to start at.)
    const int first = runner_.current() ? runner_.entry() : 0;
    answers_.select(first >= 0 && first < count ? first : 0);
    // (The scene's script reads the node's tune variant from its first variable, as the original
    // sets it.)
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
    speak_due_ = true;
    return true;
}

void conversation_screen::jump(const std::string& id) {
    runner_.jump(id);
    untold_ = true;
    speak_due_ = true;
    rebuild_menu();
    placed_ = false;
    scrolled_ = 0;
    scroll_dir_ = 0;
    lit_ = false;
    toggles_seen_ = 0;
    first_toggle_ =
        updates_ == 0 ? 2 : 0; // (a talk's first node waits two ticks, the next ones none)
    node_tick_ = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
}

void conversation_screen::restart_flash(int first) {
    node_tick_ = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
    first_toggle_ = first;
    lit_ = false;
    toggles_seen_ = 0;
    flash_phase_ = 0;
}

bool conversation_screen::can_scroll(int button) const {
    if (button == 1)
        return scrolled_ > 0;
    const int node = runner_.node();
    // (A talk's words come up a tick after its scene: until a tick has shown them there is nothing
    // below.)
    const bool shown = static_cast<long long>(updates_ - 1) * 182065 / 700000 >= 1;
    return button == 2 && shown && node >= 0 &&
           static_cast<std::size_t>(node) < bin_->nodes.size() &&
           words_below(static_cast<std::size_t>(node), scrolled_, 0);
}

void conversation_screen::begin_scroll(int button) {
    if (scroll_dir_ != 0)
        return;
    if (!can_scroll(button)) {
        restart_flash(3); // (nothing to scroll: the original's selection loop starts over)
        return;
    }
    if (button == 1)
        --scrolled_;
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

void conversation_screen::tell_state() const {
    if (observer_.at_state)
        observer_.at_state(runner_.current() ? runner_.current()->id : std::string());
}

// The sprite speaker takes a step at every tick of the game's clock; it says the words a node shows
// as they come up.
void conversation_screen::step_speaker(const screen_context& ctx) {
    if (!speaker_view_)
        return;
    const int node = runner_.node();
    const bool due = std::exchange(speak_due_, false);
    // (The picture is of the one talked to, whose mouth does not move for another's words.)
    if (runner_.current() && node >= 0 && static_cast<std::size_t>(node) < bin_->nodes.size() &&
        runner_.speaker().empty()) {
        const auto at = static_cast<std::size_t>(node);
        if (!speaker_view_->live()) {
            if (due)
                speaker_view_->speak(spoken_letters(said(at)));
        } else if (due) {
            spoken_page_ = 0;
            express_state();
            speaker_view_->speak(page_words(ctx, at, 0));
        } else if (const int page = shown_page(); page > spoken_page_) {
            spoken_page_ = page;
            speaker_view_->speak(page_words(ctx, at, page));
        }
    }
    speaker_view_->step();
}

void conversation_screen::express_state() {
    const auto look = runner_.expression();
    if (!speaker_view_->express(look) && untold_looks_.insert(look).second)
        std::fputs(
            core::tr("screens.speaker_has_no_expression", {speaker_view_->speaker().sprite, look})
                .c_str(),
            stderr);
}

int conversation_screen::shown_page() const {
    if (presenter_ && !scene_runs_)
        return 0;
    if (tr_ && scene_)
        return tr_->layout.captions ? std::max(caption_page_, page_heard_) : 0;
    return metrics_ ? words_.page() : 0;
}

std::string conversation_screen::page_words(const screen_context& ctx, std::size_t node, int page) {
    const auto all = formats::unwrap_text(said(node));
    std::vector<std::string> lines;
    std::size_t a_page = 0;
    if (presenter_ && !scene_runs_) {
        return all;
    } else if (tr_ && scene_) {
        if (!tr_->layout.captions)
            return all;
        lines = caption_lines_;
        a_page = lines_of_a_caption;
    } else if (metrics_) {
        const auto look = default_talk_page_for(*metrics_, ctx.renderer, ctx.font, answers_)
                              .places.words_look(*metrics_, ctx.colors);
        lines = ui::words_box::wrap(ctx.renderer, ctx.font, look, all);
        a_page = static_cast<std::size_t>(ui::words_box::lines_a_page(look));
    } else {
        return all;
    }
    std::string out;
    const auto first = static_cast<std::size_t>(page) * a_page;
    for (std::size_t i = first; i < std::min(lines.size(), first + a_page); ++i)
        out += (out.empty() ? "" : " ") + lines[i];
    return out;
}

void conversation_screen::draw_scene_sprite(render::renderer& r, const ui::theme& colours,
                                            const render::rect& area) {
    const auto& sheet = *speaker_view_->speaker().sheet;
    if (sheet.palette) {
        content::image colours_of;
        colours_of.pal = sheet.palette;
        colours_of.pal_first = sheet.pal_first, colours_of.pal_last = sheet.pal_last;
        ui::install_image_palette(r, colours_of);
    }
    ui::install_ui_palette(r); // (the default page's colours are the toolkit's)
    ui::draw_frame(r, {}, area, colours.frame);
    // (The speaker's scene fitted to the frame, in proportion, in the middle. One that sets itself
    // into whatever it is drawn on has all of it.)
    const int room_w = std::max(1, area.w - 2), room_h = std::max(1, area.h - 2);
    const auto& speaker = speaker_view_->speaker();
    const auto [space_w, space_h] =
        speaker.framed && speaker.space_w <= 0 ? std::pair{room_w, room_h} : speaker_view_->space();
    const bool by_width =
        static_cast<long long>(room_w) * space_h <= static_cast<long long>(room_h) * space_w;
    const sprite_scale scale =
        by_width ? sprite_scale{room_w, space_w} : sprite_scale{room_h, space_h};
    const int w = std::max(1, scale.of(space_w)), h = std::max(1, scale.of(space_h));
    render::view inside;
    inside.origin_x = area.x + 1 + (room_w - w) / 2;
    inside.origin_y = area.y + 1 + (room_h - h) / 2;
    inside.max_x = w - 1, inside.max_y = h - 1;
    speaker_stage stage;
    stage.area = {0, 0, w, h};
    stage.across = space_w;
    speaker_view_->draw(r, inside, 0, 0, scale, &stage);
}

screen_action conversation_screen::update(screen_context& ctx) {
    tell_state();
    if (std::exchange(word_stale_, false)) {
        word_.reset();
        if (const int node = runner_.node();
            runner_.current() && node >= 0 && static_cast<std::size_t>(node) < bin_->nodes.size())
            static_cast<void>(said(static_cast<std::size_t>(node)));
        refresh_answers();
        refresh_captions(ctx.renderer);
    }
    if (std::exchange(untold_, false))
        tell_words();
    make_captions(ctx.renderer);
    step_speaker(ctx);
    for (auto& figure : terrain_figures_)
        figure.step();
    if (scene_ && (!presenter_ || scene_runs_)) {
        // The scene takes a step at every second tick of the original's 18.2 Hz clock, and the
        // terrain's colours turn one place on the tick before it.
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
        // The words scroll in four frames (read off the original's: a scroll down shows its frames
        // 0, 2, 5 and 7 ticks after the key, a scroll up 2, 5, 7 and 8); the selection starts over
        // 11 ticks after the key.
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
    // (A page an action put over the talk, as it opened or with its last choice.)
    if (pages_over_)
        if (auto over = pages_over_()) {
            word_stale_ = true;
            return screen_action::push(std::move(over));
        }
    if (runner_.finished())
        return ends_after_page_over_ && pending_ ? end_in_page(ctx) : leave();
    // (The save and load keys: not while a choice is on its way or the words scroll, nor with
    // something to hand on, for a save would keep a talk that is not at rest.)
    if (taken_ < 0 && scroll_dir_ == 0 && !pending_ && !presenter_)
        if (auto filed = file_keys_.poll(ctx.input, name(), entt::null))
            return std::move(*filed);
    if (leave_page_ && !review_ && ctx.input.pressed("room.leave"))
        if (auto over = leave_page_())
            return screen_action::push(std::move(over));
    int chosen = -1;
    // (The plain page for a pack's frame turns the pages of words that do not fit; the one reply
    // there is goes on through them first.)
    const bool plain = metrics_ && !(tr_ && scene_) && !presenter_;
    const bool page_turned = plain && turn_words(ctx);
    if (presenter_) {
        // (Shown elsewhere: the presenter gives the offer taken.)
        present();
        if (const auto taken = presenter_->taken())
            chosen = *taken;
    } else if (translated() && (taken_ >= 0 || scroll_dir_ != 0)) {
        // (a choice is on its way, or the words are scrolling)
    } else if (captions()) {
        captions_input(ctx, chosen);
    } else if (translated()) {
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
        } else if (const int wheel = ui::wheel_way(in);
                   wheel != 0 && can_scroll(wheel < 0 ? 1 : 2)) {
            begin_scroll(wheel < 0 ? 1 : 2); // (the wheel: a line a notch, where there is one)
        }
    } else if (page_turned) {
        // (the wheel or a click turned a page of the words)
    } else if (metrics_ && point_at_choice(ctx.renderer, ctx.font, ctx.input, chosen)) {
        // (the pointer took a line, or a click that took none did nothing)
    } else if (answers_.handle(ctx.input) == ui::menu::result::chosen) {
        chosen = answers_.selected();
    }
    if (plain && chosen >= 0 && answers_.items().size() <= 1 && words_.go_on(words_pages(ctx)))
        chosen = -1;
    if (chosen < 0 && !presenter_)
        step_going_on(ctx, chosen);
    if (picked_ >= 0) {
        chosen =
            option_count_ > 0 ? std::min<int>(picked_, static_cast<int>(option_count_) - 1) : 0;
        picked_ = -1;
    }
    // (A line whose conditions have stopped holding is not taken, and is not heard being taken.)
    if (chosen >= 0 && !runner_.still_holds(
                           option_count_ == 0 ? 0 : option_of(static_cast<std::size_t>(chosen)))) {
        rebuild_menu();
        tell_words();
        chosen = -1;
    }
    if (translated()) {
        const int elapsed = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
        // (The pointer's place goes dark on the second tick after the key, or the first where that
        // is an even one, and the next node is up two ticks after that.)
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
    // (An offer closed for the moment is not taken: it is asked as it is taken, not only as it
    // is drawn, since the fight that closes it may have begun in between.)
    if (chosen >= 0 && !offer_closed(static_cast<std::size_t>(chosen)).empty()) {
        ctx.play(cues::refused);
        chosen = -1;
    }
    if (chosen >= 0) {
        if (sync_)
            sync_(false);
        tell_choice(option_count_ == 0 ? 0 : chosen);
        if (captions() && option_count_ > 0)
            transcript_.push_back({true, answers_.items()[static_cast<std::size_t>(chosen)].label});
        runner_.choose(option_count_ == 0 ? 0 : option_of(static_cast<std::size_t>(chosen)));
        tell_state();
        if (sync_)
            sync_(true);
        if (runner_.finished()) {
            // (A page put over the talk by its last choice comes first; the talk ends as it goes.)
            if (pages_over_)
                if (auto over = pages_over_()) {
                    ends_after_page_over_ = true;
                    word_stale_ = true;
                    return screen_action::push(std::move(over));
                }
            if (pending_) // (the talk ends in a page of its own, the ending say)
                return end_in_page(ctx);
            return leave();
        }
        rebuild_menu();
        tell_words();
        speak_due_ = true;
        placed_ = false;
        lit_ = tr_ && scene_; // (the new node's pointer is up with its words)
        toggles_seen_ = 0;
        if (pending_) {
            word_stale_ = true;
            return screen_action::push(std::move(pending_));
        }
    }
    if (scene_ && !presenter_) {
        // The lit button toggles two ticks after the first node begins and every four after that.
        const int elapsed = static_cast<int>(static_cast<long long>(updates_) * 182065 / 700000);
        for (const int rel = elapsed - node_tick_;
             rel >= first_toggle_ && toggles_seen_ < (rel - first_toggle_) / 4 + 1;) {
            const int at = node_tick_ + first_toggle_ + 4 * toggles_seen_;
            if (taken_ >= 0 && at == dark_from()) {
                first_toggle_ +=
                    2; // (a change that falls due as the place goes dark comes two ticks late)
                break;
            }
            ++toggles_seen_;
            if (flash_phase_ == 0)
                red_since_ = at;
            flash_phase_ ^= 1;
        }
    }
    if (presenter_)
        present();
    return screen_action::none();
}

void conversation_screen::present() {
    if (!presenter_ || presented_ == menu_serial_ || runner_.finished())
        return;
    presented_ = menu_serial_;
    std::string words;
    if (const int node = runner_.node();
        runner_.current() && node >= 0 && static_cast<std::size_t>(node) < bin_->nodes.size())
        words = formats::unwrap_text(said(static_cast<std::size_t>(node)));
    std::vector<std::string> offers;
    for (const auto& item : answers_.items())
        offers.push_back(item.label);
    const auto* const state = runner_.current();
    talk_presenter::spoken shown{talker(), std::move(words), std::move(offers)};
    shown.first = std::max(0, answers_.selected());
    if (state) {
        shown.by = runner_.speaker();
        shown.name = inserted(runner_.speaker_name());
        shown.goes_on = state->goes_on;
        shown.expression = runner_.expression();
    }
    presenter_->show(shown);
}

// (The words themselves are read anew at each picture; what stays is what was made of them.)
void conversation_screen::refresh_answers() {
    const auto* const state = runner_.current();
    if (!state || (conversation_->inserts.empty() && !runner_.asks_answers()))
        return;
    const auto names = names_;
    // (The page may have changed the ship, a trade say: what the variables hold of it is read anew
    // first, or the script would be asked with the old figures, and they would go into the ship.)
    if (sync_)
        sync_(false);
    if (runner_.asks_answers())
        runner_.remake_lines();
    take_names();
    if (sync_)
        sync_(true);
    const auto now = offers();
    const auto same = [](const ui::menu::item& item, const std::string& text) {
        return item.label == text;
    };
    if (names == names_ &&
        (option_count_ == 0 ? now.empty() : std::ranges::equal(answers_.items(), now, same)))
        return;
    const int chosen = answers_.selected();
    rebuild_menu();
    answers_.select(std::min(chosen, static_cast<int>(answers_.items().size()) - 1));
}

void conversation_screen::step_going_on(screen_context& ctx, int& chosen) {
    const auto* const state = runner_.current();
    const int node = runner_.node();
    if (held_still_ || !state || !state->goes_on || node < 0 ||
        static_cast<std::size_t>(node) >= bin_->nodes.size() || review_ || taken_ >= 0 ||
        scroll_dir_ != 0)
        return;
    if (std::exchange(going_of_, menu_serial_) != menu_serial_)
        going_ticks_ = 0;
    const auto at = static_cast<std::size_t>(node);
    const int whole =
        *state->goes_on > 0 ? *state->goes_on : dialog::reading_ticks(spoken_letters(said(at)));
    // The pages the words take here, and the one shown (on the panel, the lines it is moved by).
    const bool paged = metrics_ && !(tr_ && scene_);
    int pages = 1, page = 0;
    if (captions()) {
        pages = std::max(1, caption_pages()), page = caption_page_;
    } else if (translated()) {
        while (words_below(at, pages - 1, 0))
            ++pages;
        page = std::min(scrolled_, pages - 1);
    } else if (paged) {
        pages = std::max(1, words_pages(ctx)), page = std::min(words_.page(), pages - 1);
    }
    // (A page the player turned to begins its own share of the time.)
    const auto begins = [&](int k) {
        return static_cast<int>(static_cast<long long>(whole) * k / pages);
    };
    if (going_ticks_ < begins(page) || going_ticks_ > begins(page + 1))
        going_ticks_ = begins(page);
    if (++going_ticks_ < begins(page + 1))
        return;
    if (page + 1 >= pages)
        chosen = 0;
    else if (captions())
        ++caption_page_;
    else if (translated())
        begin_scroll(2);
    else
        words_.go_on(pages);
}

bool conversation_screen::point_at_choice(const render::renderer& r, const content::font& font,
                                          const input::input_state& in, int& chosen) {
    // (The replies are where the page draws them, laid out for those there are.)
    return answers_.point(in, default_talk_page_for(*metrics_, r, font, answers_).replies, chosen);
}

int conversation_screen::words_pages(const screen_context& ctx) {
    const int node = runner_.node();
    if (!runner_.current() || node < 0 || static_cast<std::size_t>(node) >= bin_->nodes.size())
        return 1;
    const auto page = default_talk_page_for(*metrics_, ctx.renderer, ctx.font, answers_);
    return ui::words_box::pages(ctx.renderer, ctx.font,
                                page.places.words_look(*metrics_, ctx.colors),
                                formats::unwrap_text(said(static_cast<std::size_t>(node))));
}

bool conversation_screen::turn_words(const screen_context& ctx) {
    const auto& in = ctx.input;
    if (paged_node_ != runner_.node())
        paged_node_ = runner_.node(), words_.first_page();
    words_.handle(in);
    if (!in.code_pressed("mouse:left") && ui::list_notches(in) == 0)
        return false;
    const auto page = default_talk_page_for(*metrics_, ctx.renderer, ctx.font, answers_);
    // (Over the replies the wheel is theirs where they scroll.)
    const bool theirs =
        page.replies.bar.needed() && ui::inside(page.replies.area, in.pointer_x(), in.pointer_y());
    return words_.point(in, ctx.renderer, ctx.font, page.places.words_look(*metrics_, ctx.colors),
                        words_pages(ctx), !theirs);
}

void conversation_screen::draw_default(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& m = *metrics_;
    const int W = m.space.width, mg = m.margin, pd = m.pad, row = m.row;
    // (The page's colours are the toolkit's, whatever was shown before it, and whether or not
    // there is a picture that brings them.)
    ui::install_ui_palette(r);
    auto page = default_talk_page_for(m, r, ctx.font, answers_);
    const auto& g = page.places;
    const auto speaker = speaker_now();
    const auto& c = ctx.colors;

    // The scene: the picture the pack has for the speaker or the place, or the speaker's name.
    if (g.wide) {
        draw_default_panel(r, c, g.scene);
        if (speaker_view_) {
            draw_scene_sprite(r, c, g.scene);
        } else if (scene_picture_ && scene_picture_->format == content::pixel_format::rgba8) {
            ui::draw_frame(r, {}, g.scene, c.frame);
            scene_kept_.draw(r, *scene_picture_,
                             {g.scene.x + 1, g.scene.y + 1, std::max(1, g.scene.w - 2),
                              std::max(1, g.scene.h - 2)});
        } else if (!scene_picture_ || !draw_default_picture(r, c, g.scene, *scene_picture_)) {
            const auto lines = ui::wrap_text(r, ctx.font, speaker, g.scene.w - 2 * pd - 2);
            int y =
                g.scene.y + std::max(pd, (g.scene.h - static_cast<int>(lines.size()) * row) / 2);
            for (const auto& line : lines) {
                draw_text(ctx,
                          g.scene.x + std::max(0, (g.scene.w - r.text_width(ctx.font, line)) / 2),
                          y, line, c.highlight);
                y += row;
            }
        }
    } else {
        draw_text(ctx, std::max(mg, (W - r.text_width(ctx.font, speaker)) / 2), mg, speaker,
                  c.highlight);
    }

    // The words, in pages of as many lines as the frame holds (the speaker's name over them where
    // the page is wide: the picture may not show it).
    std::optional<std::string> words;
    if (const auto* st = runner_.current();
        st && runner_.node() >= 0 &&
        static_cast<std::size_t>(runner_.node()) < bin_->nodes.size()) {
        if (paged_node_ != runner_.node())
            paged_node_ = runner_.node(), words_.first_page();
        words = formats::unwrap_text(said(static_cast<std::size_t>(runner_.node())));
    }
    words_.draw(r, ctx.font, g.words_look(m, c), speaker,
                words ? std::optional<std::string_view>(*words) : std::nullopt);

    // The replies, as the interface's controls are drawn; a window of them where there are more
    // than the page holds, with a scroll bar beside them.
    page.replies.look = ui::dressed(page.replies.look, scheme_.in(r));
    answers_.draw(r, ctx.font, page.replies);
    draw_text(ctx, mg, g.hint_y, core::tr("screens.up_down_choose_return_say"), c.dim);
}

void conversation_screen::draw(screen_context& ctx) {
    if (presenter_)
        return; // (its presenter draws it)
    if (captions()) {
        draw_captions(ctx);
        return;
    }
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
    draw_centered(ctx, 6, speaker_now(), ctx.colors.highlight);
    ui::draw_frame(r, {}, {12, 16, 296, 80}, ctx.colors.frame);
    if (const auto* st = runner_.current();
        st && runner_.node() >= 0 &&
        static_cast<std::size_t>(runner_.node()) < bin_->nodes.size()) {
        const auto lines = ui::wrap_text(
            r, ctx.font, formats::unwrap_text(said(static_cast<std::size_t>(runner_.node()))), 280);
        int y = 22;
        for (const auto& line : lines) {
            draw_text(ctx, 20, y, line, ctx.colors.text);
            y += ctx.line_height;
            if (y > 88)
                break;
        }
    }
    ui::draw_frame(r, {}, {12, 102, 296, 90}, ctx.colors.frame);
    answers_.as_menu().draw(r, {}, ctx.font, ctx.colors, 20, 108, 276, ctx.line_height);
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
    text = render::ink(nearest(ship, t.text.seen_in(r.palette())));
    dim = render::ink(nearest(ship, t.dim.seen_in(r.palette())));
    highlight = render::ink(nearest(ship, t.highlight.seen_in(r.palette())));
    frame = render::ink(nearest(ship, t.frame.seen_in(r.palette())));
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
        if (!parade_.only.empty() &&
            std::ranges::find(parade_.only, species_) == parade_.only.end())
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
    // (The original counts a species' first frame at four frames a second: the ship comes a longer
    // step closer in it.)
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
        // (The button that asks for them all does not count as the first one to move on: it is
        // waited out.)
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
        return static_cast<std::int16_t>(
            -flight::flight_math::mul(static_cast<std::int16_t>(shown_distance_),
                                      parade_.math->sin(static_cast<std::uint16_t>(angle))));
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
        p.animation[static_cast<std::size_t>(1 + bit)] =
            static_cast<std::int16_t>((lit >> bit) & 1);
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
    if (meshes)
        mesh_layer_.start(view_width * mesh_per_unit, view_height * mesh_per_unit);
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
            target.rgba = mesh_layer_.pixels();
            target.width = mesh_layer_.width(), target.height = mesh_layer_.height();
            target.per_unit = mesh_per_unit;
            target.layer = &mesh_layer_;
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
    if (meshes) {
        const core::stage_scope blending(core::stage::layer_blend);
        r.place_layer({}, x, y, w, h, mesh_layer_);
    }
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
    // (On a layer over the picture, where the presentation draws meshes.)
    auto* const from = assets_.view.presentation;
    const bool meshes = from && from->draws_meshes();
    present::paint_target target{picture_.data(), view_width};
    if (meshes) {
        target.per_unit = std::max(1, from->pixels_per_unit(core::layout_space{}));
        mesh_layer_.start(view_width * target.per_unit, view_height * target.per_unit);
        target.rgba = mesh_layer_.pixels();
        target.width = mesh_layer_.width(), target.height = mesh_layer_.height();
        target.layer = &mesh_layer_;
    }
    painter_->begin(view3d_, target);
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
    if (meshes)
        r.place_layer({}, 0, 0, view_width, view_height, mesh_layer_);
    ui::draw_frame(r, {}, {0, view_height, 320, 50}, palette_.frame);
    draw_text(ctx, 8, view_height + 6,
              core::tr("screens.speed_throttle_heading",
                       {std::to_string(ship_.speed), std::to_string(throttle_.target),
                        std::to_string(attitude_.heading * 360 / 65536)}),
              palette_.highlight);
    draw_text(ctx, 8, view_height + 18, core::tr("screens.arrows_turn_shift_arrows_roll"),
              palette_.dim);
    draw_text(ctx, 8, view_height + 30, core::tr("screens.esc_leave"), palette_.dim);
}

} // namespace starspeed::games::screens
