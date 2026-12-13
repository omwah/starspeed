#include "games/common/session.h"

#include "games/common/audio/cue_names.h"
#include "games/common/preferences.h"
#include "games/common/present/presentation.h"
#include "games/common/ui/ui.h"
#include "render/two_plane_renderer.h"

namespace starspeed::games {

session::session(content::font font, input::bindings bindings, content::font cockpit_font,
                 present::presentation* drawing)
    : font_(std::move(font)), cockpit_font_(std::move(cockpit_font)),
      bindings_(std::move(bindings)), state_(bindings_), drawing_(drawing),
      renderer_(drawing ? drawing->make_renderer()
                        : present::make_original_presentation()->make_renderer()) {
    ui::install_ui_palette(*renderer_);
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
    if (quit_prompt_ && state_.code_pressed("key:q") &&
        (state_.code_down("key:left_alt") || state_.code_down("key:right_alt")) && stack_.top() &&
        stack_.top()->name() != "quit_prompt") {
        if (auto prompt = quit_prompt_(screen_holds_mouse())) {
            stack_.push(std::move(prompt));
            state_.end_tick();
            note_screen(before);
            return true;
        }
    }
    ui::screen_context ctx{*renderer_, state_, font_, theme_};
    ctx.cockpit_font = cockpit_font_.glyphs.empty() ? &font_ : &cockpit_font_;
    ctx.sound = sound_on_ ? sound_ : nullptr;
    ctx.layout = layout_;
    ctx.tick = ticks_;
    // A key may open a page over the screen, which does not see the key then.
    if (auto* const top = stack_.top(); page_keys_ && top && top->takes_pages())
        if (auto page = page_keys_(state_)) {
            const bool running = stack_.apply(top->open_page(ctx, std::move(page)));
            state_.end_tick();
            note_screen(before);
            return running;
        }
    const bool running = stack_.update(ctx);
    state_.end_tick();
    note_screen(before);
    return running;
}

void session::note_screen(std::uint64_t before) {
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
