#pragma once
#include "games/common/hooks/campaign_view.h"
#include "games/common/ui/screen.h"
#include "input/input.h"

#include <memory>
#include <utility>
#include <vector>

namespace starspeed::games::hooks {

/// The keys that open a page while a game is played. The program has none of its own; a mod adds
/// its pages'. Not settled yet.
class page_keys {
public:
    virtual ~page_keys() = default;

    /// The page this tick's keys ask for (null: none).
    virtual std::unique_ptr<ui::screen> pressed(campaign_view& view,
                                                const input::input_state& in) = 0;
    /// Every page a key opens, made as its key makes it (the tools look at each).
    virtual std::vector<std::unique_ptr<ui::screen>> all(campaign_view&) { return {}; }
};

/// The base of a decorator: whatever is not overridden is asked of the keys underneath.
class page_keys_forward : public page_keys {
public:
    /// `next` must not be null.
    explicit page_keys_forward(std::unique_ptr<page_keys> next) : next_(std::move(next)) {}

    std::unique_ptr<ui::screen> pressed(campaign_view& view,
                                        const input::input_state& in) override {
        return next_->pressed(view, in);
    }
    std::vector<std::unique_ptr<ui::screen>> all(campaign_view& view) override {
        return next_->all(view);
    }

protected:
    /// The keys underneath.
    page_keys& base() const { return *next_; }

private:
    std::unique_ptr<page_keys> next_;
};

} // namespace starspeed::games::hooks
