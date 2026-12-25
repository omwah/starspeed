#pragma once
// A page of controls a script opens (`starspeed.controls`): what it holds while it is up, and its
// screen. The page's values are here, in the tick; the script reads and sets them by the controls'
// ids, and is told what the player did.

#include "core/error.h"
#include "games/common/ui/controls.h"
#include "games/common/ui/screen.h"
#include "games/wide/supply/control_page_json.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace starspeed::games::screens {

/// A page that is up.
class control_page_state {
public:
    /// Reads the page's look in a colour scheme.
    using look_source = std::function<core::result<controls_look>(const std::string& scheme)>;

    control_page_state(supply::control_page_setup setup, look_source looks);
    control_page_state(const control_page_state&) = delete;
    control_page_state& operator=(const control_page_state&) = delete;

    const supply::control_page_setup& setup() const { return setup_; }
    /// The control (or the row, panel...) of that id, or null.
    supply::page_control* find(std::string_view id);
    /// Something of the page was changed: it is laid out again.
    void touch() { changed_ = true; }
    bool take_change() { return std::exchange(changed_, false); }

    /// The scheme the page is drawn in.
    const std::string& scheme() const { return scheme_; }
    core::result<void> use_scheme(const std::string& name);

    void close() { closing_ = true; }
    bool closing() const { return closing_; }

    /// Whether the player has the control before them, to work it: shown, and in the tab on show,
    /// as is all it is inside, and not greyed.
    bool offered(std::string_view id) const;
    /// The page as it now is.
    ui::control_page describe() const;

private:
    supply::control_page_setup setup_;
    look_source looks_;
    std::string scheme_;
    std::map<std::string, supply::page_control*, std::less<>> by_id_;
    bool changed_ = true, closing_ = false;
};

/// What runs a page: a script's functions.
class control_page_script {
public:
    virtual ~control_page_script() = default;
    /// The player worked the control `id`, whose new value the page holds; `row` is the row taken
    /// of a list, from 1. False: the script failed, and the page is to close.
    virtual bool worked(control_page_state& page, const std::string& id, int row) = 0;
    /// Whether the script can still be run (else the page closes).
    virtual bool usable() const = 0;
};

class control_page_screen final : public ui::screen {
public:
    control_page_screen(std::string name, std::unique_ptr<control_page_state> page,
                        std::unique_ptr<control_page_script> script)
        : name_(std::move(name)), page_(std::move(page)), script_(std::move(script)) {}

    std::string_view name() const override { return name_; }
    core::layout_space layout() const override { return page_->setup().space; }
    bool asks_player() const override { return true; }
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    control_page_state& page() { return *page_; }
    const ui::control_set& controls() const { return set_; }

private:
    void lay_out(ui::screen_context& ctx);
    bool take(const ui::control_event& event);

    std::string name_;
    std::unique_ptr<control_page_state> page_;
    std::unique_ptr<control_page_script> script_;
    ui::control_set set_;
    bool stirred_ = true; ///< the last tick had input, which may still move what is shown
};

} // namespace starspeed::games::screens
