#include "games/common/screens/credits_screen.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {
// The original's pages take 54 or 55 ticks of its 18.2 Hz clock: its words come up in eight steps
// of a tick, stay for 37 and go down in eight, and a tick of black ends the page. (Ours run at 70
// updates a second.)
constexpr double updates_per_tick = 70.0 / 18.2;
constexpr int steps = 8;
constexpr int fade_in_ticks = 8, hold_ticks = 38, fade_out_ticks = 8, black_ticks = 1;
int to_updates(int ticks) { return static_cast<int>(ticks * updates_per_tick + 0.5); }
} // namespace

credits_screen::credits_screen(cockpit_menu_screen::assets a, std::vector<page> pages, std::uint32_t seed)
    : pages_(std::move(pages)) {
    view_ = std::make_unique<cockpit_menu_screen>(std::move(a), "", std::vector<cockpit_menu_screen::item>{}, nullptr,
                                                  seed);
    show();
}

void credits_screen::show() {
    if (current_ >= pages_.size())
        return;
    std::vector<cockpit_menu_screen::item> items;
    for (const auto& line : pages_[current_].lines)
        items.push_back({line, false});
    view_->set_page(pages_[current_].title, std::move(items));
}

// How bright the words are, by the DAC's six bits: eight steps up (the first about a twelfth of the
// way), the full green, eight steps down, and black.
int credits_screen::level() const {
    const int up = to_updates(fade_in_ticks), hold = to_updates(hold_ticks), down = to_updates(fade_out_ticks);
    const auto step_level = [](int step) { return std::min(63, static_cast<int>((step + 0.64) * 63.0 / steps + 0.5)); };
    if (clock_ < up)
        return step_level(clock_ * steps / up);
    if (clock_ < up + hold)
        return 63;
    if (clock_ < up + hold + down)
        return 63 - step_level((clock_ - up - hold) * steps / down);
    return 0;
}

screen_action credits_screen::update(screen_context& ctx) {
    if (pages_.empty() || ctx.input.any_pressed())
        return screen_action::pop();
    view_->update(ctx);
    ++clock_;
    if (clock_ >= to_updates(fade_in_ticks + hold_ticks + fade_out_ticks + black_ticks)) {
        clock_ = 0;
        if (++current_ >= pages_.size())
            return screen_action::pop();
        show();
    }
    return screen_action::none();
}

void credits_screen::draw(screen_context& ctx) {
    if (current_ >= pages_.size())
        return;
    view_->set_green_level(level());
    view_->draw(ctx);
}

} // namespace starspeed::games::screens
