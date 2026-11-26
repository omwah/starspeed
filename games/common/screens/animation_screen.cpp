#include "games/common/screens/animation_screen.h"

#include "games/common/ui/ui.h"

namespace starspeed::games::screens {

animation_screen::animation_screen(std::shared_ptr<const formats::pan_file> pan) {
    if (!pan || !pan->background) {
        finished_ = true;
        return;
    }
    scene_ = std::make_unique<animated_scene>(*pan->background, std::move(pan));
    scene_->play_once();
    next_step_ = 1; // (the first step comes on the next tick of the clock, the rest every second one)
}

ui::screen_action animation_screen::update(ui::screen_context& ctx) {
    if (finished_ || ctx.input.any_pressed()) {
        skipped_ = skipped_ || (!finished_ && ctx.input.any_pressed());
        finished_ = true;
        return ui::screen_action::pop();
    }
    ++ticks_;
    // The simulation runs at 70 Hz and the PC's clock at 18.2065 Hz: the clock's tick number now.
    const int clock = static_cast<int>(static_cast<long long>(ticks_) * 182065 / 700000);
    while (clock >= next_step_) {
        next_step_ += clock_ticks_per_step;
        scene_->step();
        ++steps_;
        if (scene_->finished()) {
            finished_ = true;
            return ui::screen_action::pop();
        }
    }
    return ui::screen_action::none();
}

void animation_screen::draw(ui::screen_context& ctx) {
    if (!scene_)
        return;
    auto& r = ctx.renderer;
    ui::install_image_palette(r, scene_->image());
    r.clear(0, 0);
    r.draw_sprite({}, 0, 0, scene_->image());
}

} // namespace starspeed::games::screens
