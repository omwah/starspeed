// A talk held inside another screen (see the header).
#include "games/common/screens/talk_host.h"

#include "games/common/screens/screens.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::screens {

void talk_host::hold(std::unique_ptr<ui::screen> talk) {
    talk_ = std::move(talk);
    tells_ = talk_->take_shown_tells();
    auto opened = std::exchange(tells_.opened, {});
    std::ranges::stable_sort(opened,
                             [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [order, told] : opened)
        told();
}

talk_host::step talk_host::update(ui::screen_context& ctx) {
    step out;
    auto next = talk_->update(ctx);
    switch (next.what) {
    case ui::screen_action::kind::none:
        break;
    case ui::screen_action::kind::push:
        out.page = std::move(next.next);
        break;
    case ui::screen_action::kind::replace:
        out.page = std::move(next.next);
        out.over = true;
        break;
    case ui::screen_action::kind::pop:
        out.over = true;
        break;
    case ui::screen_action::kind::quit:
    case ui::screen_action::kind::restart:
        out.through = std::move(next);
        break;
    }
    return out;
}

void talk_host::end() {
    auto talk = std::move(talk_);
    for (auto& told : std::exchange(tells_.closed, {}))
        told();
    if (auto* const conversation = dynamic_cast<conversation_screen*>(talk.get()))
        conversation->leave_unfinished();
}

} // namespace starspeed::games::screens
