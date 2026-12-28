#pragma once
// What the Parts and Items workspaces show alike: the trade page's pictures of items, where an item
// is mentioned with the button that removes it, and the question asked before a change that keeps
// saved games from loading.

#include "studio/core/held_game.h"

#include <imgui.h>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

struct SDL_Texture;

namespace starspeed::studio {

class app;
class project;

/// The pictures the pack's trade page has for its items.
class trade_pictures {
public:
    trade_pictures() = default;
    ~trade_pictures();
    trade_pictures(const trade_pictures&) = delete;
    trade_pictures& operator=(const trade_pictures&) = delete;

    /// Has the sheet read again before the next picture is drawn: the pack is another.
    void read_again() { read_ = false; }
    /// The item's picture, `side` across, at the cursor (an empty place where it has none).
    void draw(app& owner, const project& pack, const held_game& game, int item, float side);

private:
    /// The sheet they are cut from, as it was last read.
    SDL_Texture* sheet_ = nullptr;
    int width_ = 0, height_ = 0;
    bool read_ = false, there_ = false;
};

/// What `part.mentions` or `item.mentions` found of the thing called `name`, and the button that
/// removes it. `checked` is the box to tick where something may mean it. Whether the button was
/// pressed: then true where the mentions were looked at, and false where there are none.
std::optional<bool> mentions_shown(const nlohmann::ordered_json& mentions, const std::string& name,
                                   bool& checked);

/// Asks, in the box `id`, whether a change is to be made after which saved games no longer load for
/// the reasons `lacks` (none: nothing is asked). The answer, once there is one.
std::optional<bool> saves_asked(const char* id, const std::optional<std::string>& lacks);

/// The middle of what was drawn last.
ImVec2 middle_of_last();

} // namespace starspeed::studio
