#include "games/common/ui/screen.h"

namespace starspeed::games::ui {

bool screen_stack::update(screen_context& ctx) {
    if (screens_.empty())
        return false;
    return apply(screens_.back()->update(ctx));
}

bool screen_stack::apply(screen_action action) {
    if (screens_.empty())
        return false;
    switch (action.what) {
    case screen_action::kind::none:
        break;
    case screen_action::kind::push:
        if (action.next)
            screens_.push_back(std::move(action.next));
        break;
    case screen_action::kind::pop:
        screens_.pop_back();
        break;
    case screen_action::kind::replace:
        screens_.pop_back();
        if (action.next)
            screens_.push_back(std::move(action.next));
        break;
    case screen_action::kind::restart: {
        // (The new screen is in hand, so the old ones can go, the one that asked among them.)
        screens_.clear();
        screens_.push_back(std::move(action.next));
        break;
    }
    case screen_action::kind::quit:
        screens_.clear();
        break;
    }
    return !screens_.empty();
}

core::layout_space screen_stack::layout() const {
    for (auto it = screens_.rbegin(); it != screens_.rend(); ++it)
        if (!(*it)->keeps_layout())
            return (*it)->layout();
    return {};
}

void screen_stack::draw(screen_context& ctx) {
    if (!screens_.empty())
        screens_.back()->draw(ctx);
}

} // namespace starspeed::games::ui
