#pragma once
// What the Parts and Items workspaces show alike: the trade page's pictures of items, where an item
// is mentioned with the button that removes it, and the question asked before a change that keeps
// saved games from loading.

#include "studio/core/held_game.h"
#include "studio/core/plain_outlines.h"
#include "studio/core/socket_edit.h"

#include <imgui.h>
#include <map>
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
    /// The page's picture number `cut` (`trade_page::plain`, the plain one), likewise.
    void draw_cut(app& owner, const project& pack, const held_game& game, int cut, float side);

private:
    /// The sheet they are cut from, as it was last read.
    SDL_Texture* sheet_ = nullptr;
    int width_ = 0, height_ = 0;
    bool read_ = false, there_ = false;
};

/// The sockets a new part is to go in, as boxes to tick under the names of the bays. They start as
/// those of the part it is like, and again as another is chosen.
class socket_boxes {
public:
    /// Has the ticks be those of the part `like` (its id; empty: none), if it is another than
    /// before. Where its sockets or the ship's have changed since, those that did are ticked anew.
    void start_as(const held_game& game, const std::string& like);
    /// Has the ticks start anew with the next part.
    void forget() { like_.reset(); }
    void tick(std::size_t bay, std::size_t socket, bool on);
    /// Draws them. Where a box is goes into `places`, as `new drive 1`.
    void draw(const held_game& game, std::map<std::string, ImVec2>& places);
    /// The ticks as `part.add` takes them.
    nlohmann::ordered_json chosen(const held_game& game) const;
    const socket_choice& ticked() const { return ticked_; }

private:
    std::optional<std::string> like_;
    socket_choice ticked_;
    socket_choice like_takes_; ///< the sockets of `like_`, as they were last looked at
    bool anew_ = false;        ///< the ticks have just been set: the bays with one are drawn open
};

/// The outlines of the plain picture side by side, `now` marked: the one clicked, if one is.
/// Where each is goes into `places`, as `from` and its name.
std::optional<std::string> outline_choice(app& owner, const project& pack, const held_game& game,
                                          trade_pictures& pictures, const plain_outlines& outlines,
                                          const std::string& now, const std::string& from,
                                          std::map<std::string, ImVec2>& places);

/// A bay's name for a heading, as the game has it.
std::string bay_title(const held_game& game, std::size_t bay);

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
