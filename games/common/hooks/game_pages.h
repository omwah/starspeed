#pragma once
#include "games/common/campaign/ending_report.h"
#include "games/common/hooks/campaign_view.h"
#include "games/common/ui/screen.h"

#include <memory>
#include <utility>

namespace starspeed::games::hooks {

/// The pages a game shows of how the expedition stands and how it ended. Not settled yet.
class game_pages {
public:
    virtual ~game_pages() = default;

    /// The cluster's status page, over the cockpit (null if the game's files lack what it needs).
    virtual std::unique_ptr<ui::screen> status_page(campaign_view& view) = 0;
    /// The ending's screen for an outcome (null likewise).
    virtual std::unique_ptr<ui::screen> ending(campaign_view& view,
                                               const common::ending_outcome& outcome) = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the pages underneath.
class game_pages_forward : public game_pages {
public:
    /// `next` must not be null.
    explicit game_pages_forward(std::unique_ptr<game_pages> next) : next_(std::move(next)) {}

    std::unique_ptr<ui::screen> status_page(campaign_view& view) override {
        return next_->status_page(view);
    }
    std::unique_ptr<ui::screen> ending(campaign_view& view,
                                       const common::ending_outcome& outcome) override {
        return next_->ending(view, outcome);
    }

protected:
    /// The pages underneath.
    game_pages& base() const { return *next_; }

private:
    std::unique_ptr<game_pages> next_;
};

} // namespace starspeed::games::hooks
