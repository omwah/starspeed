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
constexpr int door_ticks = 58; ///< from the doors' appearing to the first page
int to_updates(int ticks) { return static_cast<int>(ticks * updates_per_tick + 0.5); }
} // namespace

credits_screen::credits_screen(cockpit_menu_screen::assets a, std::vector<page> pages, core::shared_rng chance)
    : pages_(std::move(pages)) {
    view_ = std::make_unique<cockpit_menu_screen>("credits", std::move(a), "", std::vector<cockpit_menu_screen::item>{}, nullptr,
                                                  std::move(chance));
    show();
}

void credits_screen::open_with(lead_in lead) {
    lead_ = std::move(lead);
    doors_up_ = lead_.doors != nullptr;
    clock_ = 0;
    if (doors_up_) {
        view_->set_page("", {});
        view_->set_doors(lead_.doors, 0, lead_.doors_full);
    }
}

screen_action credits_screen::leave(screen_context& ctx) {
    if (lead_.doors)
        ctx.play(lead_.end);
    return screen_action::pop();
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
    if (pages_.empty())
        return screen_action::pop();
    if (ctx.input.any_pressed()) {
        if (!lead_.doors)
            return screen_action::pop();
        leaving_ = true;
    }
    view_->update(ctx);
    if (doors_up_) {
        if (clock_ == 0)
            for (const auto cue : lead_.start)
                ctx.play(cue);
        const int tick = static_cast<int>(++clock_ * 182065LL / 700000);
        if (tick < door_ticks) {
            view_->set_doors(lead_.doors, tick, lead_.doors_full);
            return screen_action::none();
        }
        doors_up_ = false;
        clock_ = 0;
        view_->set_doors(nullptr, 0);
        ctx.play(lead_.page);
        if (leaving_)
            return leave(ctx);
        show();
        return screen_action::none();
    }
    ++clock_;
    if (clock_ >= to_updates(fade_in_ticks + hold_ticks + fade_out_ticks + black_ticks)) {
        clock_ = 0;
        if (++current_ >= pages_.size())
            return leave(ctx);
        if (lead_.doors) {
            ctx.play(lead_.page);
            if (leaving_)
                return leave(ctx);
        }
        show();
    }
    return screen_action::none();
}

void credits_screen::draw(screen_context& ctx) {
    if (current_ >= pages_.size())
        return;
    view_->set_green_level(doors_up_ ? -1 : level());
    view_->draw(ctx);
}

std::vector<std::vector<std::string>> word_pages(std::span<const std::uint8_t> words,
                                                 std::span<const std::uint8_t> table) {
    constexpr std::size_t row = 0x16, most = 10;
    std::vector<std::vector<std::string>> pages;
    if (table.size() < 4)
        return pages;
    const auto word = [&](std::size_t at) { return static_cast<std::size_t>(table[at] | table[at + 1] << 8); };
    const std::size_t run_start = word(2);
    for (std::size_t page = 0; (page + 1) * row <= table.size(); ++page) {
        const std::size_t count = word(page * row);
        if (count == 0 || count > most)
            break;
        std::vector<std::string> lines;
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t at = word(page * row + 2 + 2 * i) - run_start;
            if (at >= words.size())
                return pages;
            std::string line;
            for (auto k = at; k < words.size() && words[k] != 0; ++k)
                line.push_back(static_cast<char>(words[k]));
            lines.push_back(std::move(line));
        }
        pages.push_back(std::move(lines));
    }
    return pages;
}

} // namespace starspeed::games::screens
