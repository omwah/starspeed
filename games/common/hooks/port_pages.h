#pragma once
#include "games/common/hooks/campaign_view.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/screen.h"

#include <memory>
#include <utility>

namespace starspeed::games::hooks {

/// The pages around a journey that are the program's more than a game's: the title it goes back to,
/// the pause over a cockpit, the settings and the save and load dialog. Not settled yet.
class port_pages {
public:
    /// Where the pause menu's answer goes, filled as the menu closes.
    using pause_answer = std::shared_ptr<screens::combat_screen::assets::pause_request>;
    /// Where a loaded game's first screen goes when the dialog is over another screen (null: the
    /// dialog is replaced by it).
    using screen_sink = std::shared_ptr<std::unique_ptr<ui::screen>>;

    virtual ~port_pages() = default;

    /// What the game goes back to when it is left (if this is null, it goes back to the program's
    /// own title).
    virtual std::unique_ptr<ui::screen> title(campaign_view& view) = 0;
    /// The pause over a cockpit, of a practice fight or a journey; `no_save` in a battle. Null if
    /// the game's files lack what it needs, as for the others.
    virtual std::unique_ptr<ui::screen> pause_menu(campaign_view& view, pause_answer answer,
                                                   bool practice, bool no_save) = 0;
    /// The settings (null without the player's settings).
    virtual std::unique_ptr<ui::screen> settings(campaign_view& view) = 0;
    /// The save or load dialog.
    virtual std::unique_ptr<ui::screen> file_dialog(campaign_view& view, bool saving,
                                                    screen_sink sink) = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the pages underneath.
class port_pages_forward : public port_pages {
public:
    /// `next` must not be null.
    explicit port_pages_forward(std::unique_ptr<port_pages> next) : next_(std::move(next)) {}

    std::unique_ptr<ui::screen> title(campaign_view& view) override { return next_->title(view); }
    std::unique_ptr<ui::screen> pause_menu(campaign_view& view, pause_answer answer, bool practice,
                                           bool no_save) override {
        return next_->pause_menu(view, std::move(answer), practice, no_save);
    }
    std::unique_ptr<ui::screen> settings(campaign_view& view) override {
        return next_->settings(view);
    }
    std::unique_ptr<ui::screen> file_dialog(campaign_view& view, bool saving,
                                            screen_sink sink) override {
        return next_->file_dialog(view, saving, std::move(sink));
    }

protected:
    /// The pages underneath.
    port_pages& base() const { return *next_; }

private:
    std::unique_ptr<port_pages> next_;
};

} // namespace starspeed::games::hooks
