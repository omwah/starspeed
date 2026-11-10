#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <entt/entt.hpp>

#include "content/content.h"
#include "games/common/dialog/dialog.h"
#include "games/common/ui/screen.h"

namespace starspeed::games {
struct star_system_info;
}

namespace starspeed::games::screens {

using ui::screen;
using ui::screen_action;
using ui::screen_context;

/// What the screens need from the game: the world and its text.
struct environment {
    entt::registry& world;
    const content::string_table& strings;
};

/// The name of a race by its number (0 none, 1 the player's people, 2.. the aliens), from the
/// string table's `race.name` entries; a placeholder if unknown.
std::string race_name(const content::string_table& strings, int race);

/// A title screen: an optional backdrop, a heading, and a list of entries.
class title_screen final : public screen {
public:
    struct entry {
        std::string label;
        bool enabled = true;
        std::function<screen_action()> action;
    };
    title_screen(std::string heading, std::vector<entry> entries, std::shared_ptr<const content::image> backdrop = nullptr);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

private:
    std::string heading_;
    std::vector<entry> entries_;
    ui::menu menu_;
    std::shared_ptr<const content::image> backdrop_;
};

/// The star chart of a cluster: every system as a marker, a cursor that moves between them.
class starmap_screen final : public screen {
public:
    using open_system = std::function<std::unique_ptr<screen>(entt::entity)>;
    /// @param on_save called for the "game.save" action
    starmap_screen(environment env, std::vector<entt::entity> systems, open_system open, std::function<void()> on_save = nullptr);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

    entt::entity selected() const { return systems_.empty() ? entt::null : systems_[selected_]; }

private:
    void move_cursor(int dx, int dy);
    std::pair<int, int> project(const star_system_info& s) const;

    environment env_;
    std::vector<entt::entity> systems_;
    open_system open_;
    std::function<void()> on_save_;
    std::size_t selected_ = 0;
    int min_x_ = 0, max_x_ = 1, min_y_ = 0, max_y_ = 1;
    std::string status_;
};

/// One system: its owner, what is in orbit, and what the player can do there.
class system_screen final : public screen {
public:
    /// Makes the conversation screen for a race, or null if that race has nobody to talk to yet.
    using talk_factory = std::function<std::unique_ptr<screen>(int race)>;
    system_screen(environment env, entt::entity system, talk_factory talk);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

private:
    environment env_;
    entt::entity system_;
    talk_factory talk_;
    ui::menu menu_;
    bool can_talk_ = false;
    int owner_ = 0;
};

/// Runs a conversation: shows what is said and offers the choices that are available.
class dialog_screen final : public screen {
public:
    /// @param variables the values the conversation reads and changes (kept by the caller)
    dialog_screen(std::shared_ptr<const dialog::graph> graph, std::map<std::string, std::int64_t>& variables,
                  const content::string_table& strings, std::string speaker);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

    bool finished() const { return runner_.finished(); }

private:
    void rebuild_menu();
    std::shared_ptr<const dialog::graph> graph_;
    dialog::runner runner_;
    const content::string_table& strings_;
    std::string speaker_;
    ui::menu menu_;
    bool has_choices_ = false;
};

}  // namespace starspeed::games::screens
