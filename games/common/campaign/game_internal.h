#pragma once
// What the pieces of campaign*.cpp share: their includes and the small helpers their methods use.
#include "formats/original/bin.h"
#include "formats/original/pan.h"
#include "formats/original/pic.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/conquest.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/travel.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/dialog/shipped_dialogs.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/intro_screen.h"
#include "games/common/survey/survey.h"
#include "games/common/world/world_fields.h"
#include "games/common/world/world_save.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <utility>

namespace starspeed::games::common {

using core::errc;
using core::fail;

/// A room a saved game was saved in (its `resume`'s `room`): its name, its arguments as JSON
/// and its state.
struct saved_room {
    std::string name;
    std::string args;
    std::shared_ptr<const room::kept_room> state;
};

namespace detail {
/// The variable a species' conversation keeps its treaty in: the byte of the species' record (the
/// eighth of 29, the records starting at the first alien species) that the species' graphs write.
inline std::string treaty_variable(std::size_t species_index) {
    return species_field(static_cast<int>(species_index) + 2, 8);
}

/// The text of a conversation graph (or the list of them): a mod's `dialog/<key>.json` in the layered files, else
/// the one shipped.
inline std::string dialog_text(const vfs::vfs& files, std::string_view key) {
    const std::string path = "dialog/" + std::string(key) + ".json";
    if (files.exists(path))
        if (auto bytes = files.read(path))
            return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    return std::string(dialogs::shipped(key));
}

/// Plays one screen, and when it is done goes on to the next the factory makes (the stack then holds
/// the next in its place). Whatever the first screen pushes or replaces with is its own business.
/// A fight met on a journey: the ship stays in its cockpit when it is won.
inline std::unique_ptr<ui::screen> stays_after_win(std::unique_ptr<ui::screen> fight) {
    if (auto* cockpit = dynamic_cast<screens::combat_screen*>(fight.get()))
        cockpit->set_stays_after_win(true);
    return fight;
}

/// Sets a flag for as long as it lives, and gives it back as it was.
class untold_scope {
public:
    explicit untold_scope(bool& flag) : flag_(flag), was_(std::exchange(flag, true)) {}
    ~untold_scope() { flag_ = was_; }
    untold_scope(const untold_scope&) = delete;
    untold_scope& operator=(const untold_scope&) = delete;

private:
    bool& flag_;
    bool was_;
};

/// A screen with another put over it as it first runs: a checkpoint a saved game resumes at, with
/// the room it was saved in entered over it again (rooms.md, saving). It is the screen under in
/// all else.
class under_screen final : public ui::screen {
public:
    under_screen(std::unique_ptr<ui::screen> under, std::unique_ptr<ui::screen> over)
        : inner_(std::move(under)), over_(std::move(over)) {}
    ui::screen_action update(ui::screen_context& ctx) override {
        if (over_)
            return ui::screen_action::push(std::move(over_));
        return inner_->update(ctx);
    }
    void draw(ui::screen_context& ctx) override { inner_->draw(ctx); }
    bool captures_mouse() const override { return inner_->captures_mouse(); }
    bool take_input_break() override { return inner_->take_input_break(); }
    bool uses_escape() const override { return inner_->uses_escape(); }
    core::layout_space layout() const override { return inner_->layout(); }
    bool keeps_layout() const override { return inner_->keeps_layout(); }
    std::uint64_t screen_serial() const override { return inner_->screen_serial(); }
    std::string_view name() const override { return inner_->name(); }
    ui::screen* shown_screen() override { return inner_->shown_screen(); }
    std::uint64_t run_hash() const override { return inner_->run_hash(); }
    bool takes_requests() const override { return inner_->takes_requests(); }
    bool takes_pages() const override { return inner_->takes_pages(); }
    bool holds_a_fight() const override { return inner_->holds_a_fight(); }
    bool is_a_cockpit() const override { return inner_->is_a_cockpit(); }
    bool moves_between_ticks() const override { return inner_->moves_between_ticks(); }
    std::optional<std::uint64_t> frames_made() const override { return inner_->frames_made(); }
    bool opened_by_load() const override {
        return ui::screen::opened_by_load() || inner_->opened_by_load();
    }
    void forget_opened_by_load() override {
        ui::screen::forget_opened_by_load();
        inner_->forget_opened_by_load();
    }
    shown_tells take_shown_tells() override {
        auto mine = ui::screen::take_shown_tells();
        auto shown = inner_->take_shown_tells();
        for (auto& told : mine.opened)
            shown.opened.push_back(std::move(told));
        for (auto& told : mine.closed)
            shown.closed.push_back(std::move(told));
        return shown;
    }
    ui::screen_action open_page(ui::screen_context& ctx,
                                std::unique_ptr<ui::screen> page) override {
        return inner_->open_page(ctx, std::move(page));
    }
    std::optional<std::pair<int, int>> take_pointer_place() override {
        return inner_->take_pointer_place();
    }
    /// The screen under (for tests).
    ui::screen* inner() const { return inner_.get(); }

private:
    std::unique_ptr<ui::screen> inner_;
    std::unique_ptr<ui::screen> over_;
};

class then_screen final : public ui::screen {
public:
    then_screen(std::unique_ptr<ui::screen> first, std::function<std::unique_ptr<ui::screen>()> next)
        : inner_(std::move(first)), next_(std::move(next)) {}
    ui::screen_action update(ui::screen_context& ctx) override {
        if (skip_first_) { // (as if the first had ended)
            auto next = next_();
            return next ? ui::screen_action::replace(std::move(next)) : ui::screen_action::pop();
        }
        auto action = inner_->update(ctx);
        switch (action.what) {
        case ui::screen_action::kind::pop: {
            auto next = next_();
            return next ? ui::screen_action::replace(std::move(next)) : ui::screen_action::pop();
        }
        case ui::screen_action::kind::replace:
            inner_ = std::move(action.next);
            return ui::screen_action::none();
        default:
            return action;
        }
    }
    void draw(ui::screen_context& ctx) override {
        if (!skip_first_) // (nothing of a first not shown)
            inner_->draw(ctx);
    }
    bool captures_mouse() const override { return inner_->captures_mouse(); }
    bool take_input_break() override { return inner_->take_input_break(); }
    bool uses_escape() const override { return inner_->uses_escape(); }
    core::layout_space layout() const override { return inner_->layout(); }
    bool keeps_layout() const override { return inner_->keeps_layout(); }
    std::uint64_t screen_serial() const override { return inner_->screen_serial(); }
    std::string_view name() const override { return inner_->name(); }
    ui::screen* shown_screen() override { return inner_->shown_screen(); }
    std::uint64_t run_hash() const override { return inner_->run_hash(); }
    bool takes_requests() const override { return inner_->takes_requests(); }
    bool holds_a_fight() const override { return inner_->holds_a_fight(); }
    bool is_a_cockpit() const override { return inner_->is_a_cockpit(); }
    std::optional<std::uint64_t> frames_made() const override { return inner_->frames_made(); }
    bool opened_by_load() const override {
        return ui::screen::opened_by_load() || inner_->opened_by_load();
    }
    void forget_opened_by_load() override {
        ui::screen::forget_opened_by_load();
        inner_->forget_opened_by_load();
    }
    shown_tells take_shown_tells() override {
        // (What is told of this one, and of the screen it shows now.)
        auto mine = ui::screen::take_shown_tells();
        auto shown = inner_->take_shown_tells();
        for (auto& told : mine.opened)
            shown.opened.push_back(std::move(told));
        for (auto& told : mine.closed)
            shown.closed.push_back(std::move(told));
        return shown;
    }
    ui::screen_action open_page(ui::screen_context& ctx,
                                std::unique_ptr<ui::screen> page) override {
        return inner_->open_page(ctx, std::move(page));
    }
    /// The screen shown (for tests).
    ui::screen* inner() const { return inner_.get(); }
    /// The first screen is not shown: at its next tick the screen that follows it comes.
    void skip_first() { skip_first_ = true; }

private:
    std::unique_ptr<ui::screen> inner_;
    std::function<std::unique_ptr<ui::screen>()> next_;
    bool skip_first_ = false;
};

class handoff_screen final : public ui::screen {
public:
    std::string_view name() const override { return "handoff"; }
    /// (It draws nothing: for its one tick the picture there was stays, in the space it was drawn
    /// in, and is not blanked to be of another size.)
    bool keeps_layout() const override { return true; }
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::pop(); }
    void draw(ui::screen_context&) override {}
};
} // namespace detail

using namespace detail;

} // namespace starspeed::games::common
