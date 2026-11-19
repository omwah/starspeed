#include "games/common/session.h"

namespace starspeed::games {

session::session(content::font font, input::bindings bindings)
    : font_(std::move(font)), bindings_(std::move(bindings)), state_(bindings_) {
    ui::install_ui_palette(renderer_);
}

void session::tap(const std::string& code) {
    // A press is seen for one tick; the release follows after it.
    state_.handle({input::input_event::kind::button, code, true, 0, 0});
    tick();
    state_.handle({input::input_event::kind::button, code, false, 0, 0});
}

bool session::tick() {
    // Alt-V turns the sound off and on (the original's keyboard poll does it wherever keys are
    // read, and the key goes no further); turning it on plays effect 0x1A, turning it off stops.
    if (state_.code_pressed("key:v") &&
        (state_.code_down("key:left_alt") || state_.code_down("key:right_alt"))) {
        sound_on_ = !sound_on_;
        if (sound_) {
            if (sound_on_)
                sound_->play(0x1A);
            else
                sound_->stop();
        }
    }
    ui::screen_context ctx{renderer_, state_, font_, theme_};
    ctx.sound = sound_on_ ? sound_ : nullptr;
    const bool running = stack_.update(ctx);
    state_.end_tick();
    return running;
}

const content::image& session::draw() {
    ui::screen_context ctx{renderer_, state_, font_, theme_};
    ctx.sound = sound_on_ ? sound_ : nullptr;
    stack_.draw(ctx);
    return renderer_.screen_image();
}

} // namespace starspeed::games
