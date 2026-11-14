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
    ui::screen_context ctx{renderer_, state_, font_, theme_};
    ctx.sound = sound_;
    const bool running = stack_.update(ctx);
    state_.end_tick();
    return running;
}

const content::image& session::draw() {
    ui::screen_context ctx{renderer_, state_, font_, theme_};
    ctx.sound = sound_;
    stack_.draw(ctx);
    return renderer_.screen_image();
}

} // namespace starspeed::games
