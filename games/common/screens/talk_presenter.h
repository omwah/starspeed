#pragma once
// A talk shown somewhere other than its own page: the conversation (games/common/screens/screens.h,
// `conversation_screen`) runs its graph as ever (its states, actions, effects and what it tells),
// and hands what a node shows to a presenter instead of drawing the translator or the plain page,
// taking the offer the player chose from it. A room is one (games/common/room/room_screen.h): the
// node's words over the object that speaks, its offers in the strip at the bottom.

#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::screens {

class talk_presenter {
public:
    virtual ~talk_presenter() = default;
    /// The talk shows a node: the speaker's name, the words said and the offers to choose from
    /// (the node's list, then its buttons; one "CONTINUE" where it has none). Told once each time
    /// they change, the first at the talk's first update.
    virtual void show(const std::string& speaker, const std::string& words,
                      const std::vector<std::string>& offers) = 0;
    /// The offer the player took at this tick (from 0), if one was.
    virtual std::optional<int> taken() = 0;
};

} // namespace starspeed::games::screens
