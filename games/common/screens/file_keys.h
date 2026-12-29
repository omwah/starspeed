#pragma once

#include "games/common/ui/screen.h"

#include <entt/entt.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace starspeed::games::screens {

/// The keys that open the save and load dialog on a screen that is not the cockpit: Alt with the
/// cockpit's save key (guided missile) or load key, as the original's cockpit has them. A screen
/// that has them is given a way to open the dialog; it asks `poll` in each update and does what it
/// answers. The game that loaded from the dialog takes the place of every screen on display (the
/// chart may lie over the old game's cockpit, which must not stay below).
class file_keys {
public:
    /// Opens the dialog for saving or loading from the screen named, at `system` (null: none). It
    /// puts a loaded game's first screen in `sink`. Null if no dialog can be made.
    using opener = std::function<std::unique_ptr<ui::screen>(
        bool saving, std::string_view screen, entt::entity system,
        std::shared_ptr<std::unique_ptr<ui::screen>> sink)>;

    /// Gives the screen its dialog (without one the keys do nothing). `refusal` is the line a save
    /// asked for where the screen is no place to save is answered with (empty: none).
    void set(opener open, std::string refusal = {}) {
        open_ = std::move(open);
        refusal_ = std::move(refusal);
    }
    bool active() const { return static_cast<bool>(open_); }

    /// What the screen named, at `system`, does with this tick's keys: a dialog to put over it, or
    /// the game a dialog loaded in its place. Nothing when neither.
    /// A save the screen is no place for (no dialog is made) leaves the refusal line in `said`, if
    /// one is given.
    std::optional<ui::screen_action> poll(const input::input_state& in, std::string_view screen,
                                          entt::entity system, std::string* said = nullptr) {
        if (!open_)
            return std::nullopt;
        if (*loaded_)
            return ui::screen_action::restart(std::move(*loaded_));
        const bool alt = in.down("flight.alt");
        const bool saving = alt && in.pressed("flight.guided_missile");
        if (!saving && !(alt && in.pressed("flight.load")))
            return std::nullopt;
        if (auto dialog = open_(saving, screen, system, loaded_))
            return ui::screen_action::push(std::move(dialog));
        if (saving && said)
            *said = refusal_;
        return std::nullopt;
    }

    /// The save key's asking, with no key pressed (see `ui::screen::ask_to_save`).
    void ask_to_save(std::string_view screen, entt::entity system) const {
        if (open_)
            open_(true, screen, system, nullptr);
    }

private:
    opener open_;
    std::string refusal_;
    std::shared_ptr<std::unique_ptr<ui::screen>> loaded_ =
        std::make_shared<std::unique_ptr<ui::screen>>();
};

} // namespace starspeed::games::screens
