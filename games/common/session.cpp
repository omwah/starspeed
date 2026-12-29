#include "games/common/session.h"

#include "core/words.h"
#include "games/common/audio/cue_names.h"
#include "games/common/hooks/events.h"
#include "games/common/hooks/tick_settling.h"
#include "games/common/preferences.h"
#include "games/common/present/presentation.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <cstdio>

namespace starspeed::games {

session::session(content::font font, input::bindings bindings, content::font cockpit_font,
                 present::presentation* drawing)
    : font_(std::move(font)), cockpit_font_(std::move(cockpit_font)),
      bindings_(std::move(bindings)), state_(bindings_), drawing_(drawing),
      renderer_(drawing ? drawing->make_renderer() : std::make_unique<render::indexed_renderer>()) {
    ui::install_ui_palette(*renderer_);
}

session::~session() {
    if (events_) {
        events_->unsubscribe<hooks::game_loaded>(loaded_token_);
        events_->unsubscribe<hooks::game_started>(started_token_);
    }
    if (requests_)
        requests_->set_fight_probe(nullptr);
}

void session::set_events(ext::event_bus* events) {
    if (events_) {
        events_->unsubscribe<hooks::game_loaded>(loaded_token_);
        events_->unsubscribe<hooks::game_started>(started_token_);
    }
    events_ = events;
    shown_.clear();
    if (!events_)
        return;
    // (First, before the scripts' handlers: what they ask for as the game is loaded or started is
    // kept, and what was asked before is dropped.)
    loaded_token_ = events_->subscribe<hooks::game_loaded>(
        [this](hooks::game_loaded&) {
            // The screens on display belong to the game that was left: they are not told of as
            // they go. The loaded game's screen is told `resumed` whenever it comes.
            for (auto& screen : shown_)
                screen.old = true;
            // (Nor is a fight of theirs one of the loaded game's.)
            left_by_load_.clear();
            for (std::size_t i = 0; i < stack_.size(); ++i)
                left_by_load_.push_back(stack_.at(i)->screen_serial());
            loading_ = true;
            if (requests_)
                requests_->drop_openings();
        },
        ext::event_bus::first);
    started_token_ = events_->subscribe<hooks::game_started>(
        [this](hooks::game_started&) {
            loading_ = false;
            left_by_load_.clear();
            if (requests_)
                requests_->drop_openings();
        },
        ext::event_bus::first);
}

void session::set_requests(std::shared_ptr<hooks::script_requests> requests, request_maker make) {
    if (requests_)
        requests_->set_fight_probe(nullptr);
    requests_ = std::move(requests);
    make_requested_ = std::move(make);
    if (requests_)
        requests_->set_fight_probe([this] {
            // (The topmost cockpit says: one under it is one the ship has left. One of a game a
            // load has left is not the loaded game's.)
            for (std::size_t i = stack_.size(); i-- > 0;)
                if (const auto* const screen = stack_.at(i);
                    screen->is_a_cockpit() &&
                    std::ranges::find(left_by_load_, screen->screen_serial()) ==
                        left_by_load_.end())
                    return screen->holds_a_fight();
            return false;
        });
}

void session::tell_screens() {
    tell_changes();
    // A load is over once the screen it resumes at is on the stack; its mark is for that load
    // alone (a screen a load resumed at, still on the stack at the next load, is not that one's).
    for (std::size_t i = 0; i < stack_.size(); ++i)
        if (auto* const screen = stack_.at(i); screen->opened_by_load()) {
            loading_ = false;
            screen->forget_opened_by_load();
        }
}

void session::tell_changes() {
    // (What stayed is the screens from the bottom up that are still the ones shown there.)
    std::size_t kept = 0;
    while (kept < shown_.size() && kept < stack_.size() &&
           stack_.at(kept)->screen_serial() == shown_[kept].serial)
        ++kept;
    if (kept == shown_.size() && kept == stack_.size())
        return;
    // (The screens' own events are told whoever listens; the session's only to a listener.)
    const bool told_closed = events_ && events_->heard<hooks::screen_closed>();
    const bool told_opened = events_ && events_->heard<hooks::screen_opened>();
    // Those that left, from the top down; those of a game left by a load are not told of.
    while (shown_.size() > kept) {
        auto gone = std::move(shown_.back());
        shown_.pop_back();
        if (gone.old)
            continue;
        if (told_closed)
            events_->publish(hooks::screen_closed{std::move(gone.name), gone.resumed});
        for (auto& told : gone.closed)
            told();
    }
    // Those that came, from the bottom up. (What the screen tells of the game is not told of one
    // a load opened: the saved game holds what was told before.)
    for (std::size_t i = kept; i < stack_.size(); ++i) {
        auto* const screen = stack_.at(i);
        const bool resumed = screen->opened_by_load();
        auto tells = screen->take_shown_tells();
        // (The name is kept for a listener of the screens alone.)
        shown_.push_back(
            {screen->screen_serial(),
             told_opened || told_closed ? std::string(screen->name()) : std::string(), resumed,
             false, resumed ? std::vector<std::function<void()>>{} : std::move(tells.closed)});
        if (told_opened)
            events_->publish(hooks::screen_opened{shown_.back().name, resumed});
        if (resumed)
            continue;
        std::ranges::stable_sort(tells.opened, {}, [](const auto& t) { return t.first; });
        for (auto& [order, told] : tells.opened)
            told();
    }
}

void session::settle(ui::screen_context& ctx) {
    // The screens started afresh (back to the title, a game over): what was asked in earlier ticks
    // belonged to the game that is left, unless they are on the way to a loaded game's screen,
    // that restart included. (Looked at before the screens are told of, which ends the load once
    // its screen is there.)
    if (const auto restarts = stack_.restarts(); restarts != restarts_seen_) {
        restarts_seen_ = restarts;
        if (requests_ && !loading_)
            requests_->drop_earlier_openings();
    }
    // (What the game finds changed by comparing is told first, as part of the tick it came in.)
    if (events_ && events_->heard<hooks::tick_settling>())
        events_->publish(hooks::tick_settling{});
    // (A scene placed before what a moment led to comes in its place before it is told of; only
    // one placed on this tick holds anything back, or replaces a moment's own part.)
    const std::uint64_t this_tick = requests_ ? requests_->now() : 0;
    hold_for_placed_scene(this_tick);
    tell_screens();
    if (!requests_)
        return;
    requests_->end_tick();
    requests_->drop_unwanted();
    for (const auto& asked : requests_->take_presentation())
        ctx.play(asked.what == hooks::script_request::kind::music && asked.name == "stop"
                     ? cues::silence
                     : asked.name);
    if (!make_requested_)
        return;
    make_save_asked();
    // (Each is opened over the screen then on top, while it takes them; what opening one asks for
    // waits for the next tick. A scene placed at a moment is opened over whatever is on top, one
    // at a time.)
    for (std::size_t left = requests_->openings().size(); left > 0; --left) {
        requests_->drop_unwanted();
        // (Not over a fight under the screen on top: a chart opened from a fight's cockpit.)
        auto* const top = stack_.top();
        if (!top || requests_->fight_on())
            break;
        const bool placed = requests_->placed_waiting();
        if (placed ? top->screen_serial() == placed_serial_ : !top->takes_requests())
            break;
        const auto asked = requests_->next_opening();
        if (!asked)
            break;
        auto made = make_asked(*asked);
        if (!made)
            continue;
        if (placed) {
            placed_serial_ = made->screen_serial();
            if (asked->replaced && asked->tick == this_tick)
                asked->replaced();
        }
        stack_.apply(top->open_page(ctx, std::move(made)));
        tell_screens();
    }
}

void session::make_save_asked() {
    // (Only of a screen that was on top a tick ago as well: one uncovered in this tick has yet to
    // do what the page over it left to be done, such as the attack a talk ended in.)
    auto* const top = stack_.top();
    const auto last_top = std::exchange(settled_top_, top ? top->screen_serial() : 0);
    const auto* const waits = requests_->save_waiting();
    if (!waits || !top || top->screen_serial() != last_top || requests_->fight_on())
        return;
    // (A screen that is no place for it is asked again a few times a second, and the file is
    // written once a second at the most.)
    constexpr std::uint64_t between_tries = 14, between_saves = 70;
    if ((ticks_ - save_tried_ < between_tries && save_tried_ != 0) ||
        (ticks_ - saved_ < between_saves && saved_ != 0))
        return;
    save_tried_ = ticks_;
    requests_->make_save([&](const hooks::script_request& waiting) {
        auto asked = waiting;
        asked.over = top->shown_screen();
        asked.not_here = std::make_shared<bool>(false);
        make_asked(asked);
        if (*asked.not_here)
            return false;
        save_tried_ = 0;
        saved_ = ticks_;
        return true;
    });
}

std::unique_ptr<ui::screen> session::make_asked(const hooks::script_request& asked) {
    std::string why;
    auto made = make_requested_(asked, why);
    if (!made && !why.empty())
        std::fputs(core::tr("session.mod_request_not_done",
                            {asked.mod, hooks::request_kind_name(asked.what),
                             asked.what == hooks::script_request::kind::talk
                                 ? std::to_string(asked.species).c_str()
                                 : asked.name.c_str(),
                             why})
                       .c_str(),
                   stderr);
    if (!made && asked.replaced)
        std::fputs(core::tr("session.mod_3d_scene_not_played", {asked.mod, asked.name}).c_str(),
                   stderr);
    return made;
}

namespace {

/// A 3D scene shown in place of the screen it holds back, which takes its place as the scene ends.
class scene_first final : public ui::screen {
public:
    scene_first(std::unique_ptr<ui::screen> scene, std::unique_ptr<ui::screen> held)
        : scene_(std::move(scene)), held_(std::move(held)) {}
    ui::screen_action update(ui::screen_context& ctx) override {
        auto action = scene_->update(ctx);
        switch (action.what) {
        case ui::screen_action::kind::pop:
            return ui::screen_action::replace(std::move(held_));
        case ui::screen_action::kind::replace:
            scene_ = std::move(action.next);
            return ui::screen_action::none();
        default:
            return action;
        }
    }
    void draw(ui::screen_context& ctx) override { scene_->draw(ctx); }
    bool captures_mouse() const override { return scene_->captures_mouse(); }
    bool uses_escape() const override { return scene_->uses_escape(); }
    core::layout_space layout() const override { return scene_->layout(); }
    bool keeps_layout() const override { return scene_->keeps_layout(); }
    bool moves_between_ticks() const override { return scene_->moves_between_ticks(); }
    std::optional<std::uint64_t> frames_made() const override { return scene_->frames_made(); }
    std::uint64_t screen_serial() const override { return scene_->screen_serial(); }
    std::string_view name() const override { return scene_->name(); }
    ui::screen* shown_screen() override { return scene_->shown_screen(); }
    std::uint64_t run_hash() const override { return scene_->run_hash(); }
    shown_tells take_shown_tells() override { return scene_->take_shown_tells(); }
    ui::screen_action open_page(ui::screen_context& ctx,
                                std::unique_ptr<ui::screen> page) override {
        return scene_->open_page(ctx, std::move(page));
    }

private:
    std::unique_ptr<ui::screen> scene_;
    std::unique_ptr<ui::screen> held_;
};

} // namespace

void session::hold_for_placed_scene(std::uint64_t this_tick) {
    if (!requests_ || !make_requested_ || !requests_->placed_waiting() || requests_->fight_on())
        return;
    const auto& first = requests_->openings().front();
    if ((first.place != "before" && first.place != "instead") || first.tick != this_tick)
        return;
    // (Only a screen that has only just come, of which nothing has been told: one told of already
    // has the scene as its first page.)
    auto* const top = stack_.top();
    const std::size_t n = stack_.size();
    if (!top || top->opened_by_load() || top->screen_serial() == placed_serial_ ||
        (shown_.size() >= n && shown_[n - 1].serial == top->screen_serial()))
        return;
    const auto asked = requests_->next_opening();
    auto scene = make_asked(*asked);
    if (!scene)
        return;
    placed_serial_ = scene->screen_serial();
    if (asked->replaced)
        asked->replaced();
    auto held = stack_.take_top();
    stack_.push(std::make_unique<scene_first>(std::move(scene), std::move(held)));
}

void session::fit_space() {
    layout_ = stack_.layout();
    per_unit_ = drawing_ ? drawing_->pixels_per_unit(layout_) : 1;
    renderer_->begin_frame(layout_);
    state_.set_space({layout_.width, layout_.height, per_unit_});
}

void session::set_preferences(std::shared_ptr<preferences> kept) {
    preferences_ = std::move(kept);
    // (What is in force from the start makes no noise of its own.)
    sound_on_ = preferences_->values().audio.sound;
    preferences_->listen([this, bound = preferences_->values().binding_overrides.all()](
                             const settings::settings& s) mutable {
        switch_sound(s.audio.sound);
        // (Keys chosen anew in the game count at once.)
        if (s.binding_overrides.all() != bound) {
            bound = s.binding_overrides.all();
            bindings_ = actions_->defaults();
            bindings_.apply_overrides(s.binding_overrides);
        }
    });
}

void session::switch_sound(bool on) {
    if (on == sound_on_)
        return;
    sound_on_ = on;
    if (sound_) {
        if (sound_on_)
            sound_->play(cues::confirm);
        else
            sound_->stop();
    }
}

void session::feed(const input::input_event& e) {
    fit_space();
    using kind = input::input_event::kind;
    const bool button = e.type == kind::button;
    if (button && !taking_back_.empty() && e.code == taking_back_) {
        if (!e.pressed)
            taking_back_.clear();
        return;
    }
    if (mouse_let_go_ && screen_holds_mouse()) {
        if (e.type == kind::pointer)
            return;
        if (button && e.code.starts_with("mouse:")) {
            if (e.pressed) {
                mouse_let_go_ = false;
                taking_back_ = e.code;
                state_.forget_pointer(); // (where it comes back is not a movement)
            }
            return;
        }
    }
    if (button && e.pressed && !e.repeat && e.code == "key:escape" && screen_holds_mouse() &&
        !stack_.top()->uses_escape() && !state_.down("flight.shift"))
        mouse_let_go_ = true;
    state_.handle(e);
}

std::optional<std::pair<int, int>> session::take_pointer_place() {
    auto* top = stack_.top();
    auto place = top ? top->take_pointer_place() : std::nullopt;
    if (place) {
        fit_space();
        place = std::pair{place->first * per_unit_, place->second * per_unit_};
        state_.forget_pointer();
        state_.handle({input::input_event::kind::pointer, {}, false, place->first, place->second});
    }
    return place;
}

void session::tap(const std::string& code) {
    // A press is seen for one tick; the release follows after it.
    feed({input::input_event::kind::button, code, true, 0, 0});
    tick();
    feed({input::input_event::kind::button, code, false, 0, 0});
}

bool session::tick() {
    ++ticks_;
    fit_space();
    // (The screens the host put on the stack since the last tick.)
    tell_screens();
    const std::uint64_t before = on_display();
    // Alt-V turns the sound off and on (the original's keyboard poll does it wherever keys are
    // read, and the key goes no further); turning it on plays the confirming sound, turning it off
    // stops.
    if (state_.code_pressed("key:v") &&
        (state_.code_down("key:left_alt") || state_.code_down("key:right_alt"))) {
        if (preferences_) {
            preferences_->change([on = !sound_on_](settings::settings& s) { s.audio.sound = on; });
            preferences_->save();
        } else
            switch_sound(!sound_on_);
        state_.swallow_presses();
    }
    // Alt-Q asks, wherever the game is, whether to end it (the original's key for leaving).
    ui::screen_context ctx{*renderer_, state_, font_, theme_};
    ctx.cockpit_font = cockpit_font_.glyphs.empty() ? &font_ : &cockpit_font_;
    ctx.sound = sound_on_ ? sound_ : nullptr;
    ctx.layout = layout_;
    ctx.tick = ticks_;
    if (quit_prompt_ && state_.code_pressed("key:q") &&
        (state_.code_down("key:left_alt") || state_.code_down("key:right_alt")) && stack_.top() &&
        stack_.top()->name() != "quit_prompt") {
        if (auto prompt = quit_prompt_(screen_holds_mouse())) {
            stack_.push(std::move(prompt));
            settle(ctx);
            state_.end_tick();
            note_screen(before);
            return true;
        }
    }
    // A key may open a page over the screen, which does not see the key then.
    if (auto* const top = stack_.top(); page_keys_ && top && top->takes_pages())
        if (auto page = page_keys_(state_)) {
            const bool running = stack_.apply(top->open_page(ctx, std::move(page)));
            settle(ctx);
            state_.end_tick();
            note_screen(before);
            return running;
        }
    const bool running = stack_.update(ctx);
    settle(ctx);
    state_.end_tick();
    note_screen(before);
    if (auto* const top = stack_.top(); top && top->take_input_break())
        state_.ignore_held();
    return running;
}

void session::sound_the_place() {
    // (The sound alone: nothing of the game's state is read or changed but the screens' names.)
    if (!sound_ || !sound_on_ || !sound_->map().has_places())
        return;
    std::string_view bed;
    for (std::size_t i = stack_.size(); i-- > 0;)
        if (const auto said = sound_->map().bed_of(stack_.at(i)->name())) {
            bed = *said;
            break;
        }
    sound_->set_ambience(bed);
}

void session::note_screen(std::uint64_t before) {
    sound_the_place();
    if (on_display() != before)
        state_.ignore_held();
}

const content::image& session::draw(std::int32_t sub_tick) {
    draw_screens(sub_tick);
    return renderer_->screen_image();
}

void session::describe_frames(bool on) {
    if (auto* planes = dynamic_cast<render::two_plane_renderer*>(renderer_.get()))
        planes->set_layers_kept(on);
}

void session::renew_renderer() {
    if (!drawing_)
        return;
    auto made = drawing_->make_renderer();
    made->set_palette(0, renderer_->palette().colors);
    made->begin_frame(layout_);
    made->draw_sprite({}, 0, 0, renderer_->snapshot());
    renderer_ = std::move(made);
}

render::frame session::draw_frame(std::int32_t sub_tick) {
    draw_screens(sub_tick);
    return renderer_->describe_frame();
}

void session::draw_screens(std::int32_t sub_tick) {
    fit_space();
    ui::screen_context ctx{*renderer_, state_, font_, theme_};
    ctx.cockpit_font = cockpit_font_.glyphs.empty() ? &font_ : &cockpit_font_;
    ctx.sound = sound_on_ ? sound_ : nullptr;
    ctx.layout = layout_;
    ctx.tick = ticks_;
    ctx.sub_tick = sub_tick;
    stack_.draw(ctx);
}

} // namespace starspeed::games
