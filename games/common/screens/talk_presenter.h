#pragma once
// A talk shown somewhere other than its own page: the conversation (games/common/screens/screens.h,
// `conversation_screen`) runs its graph as ever (its states, actions, effects and what it tells),
// and hands what a node shows to a presenter instead of drawing the translator or the plain page,
// taking the offer the player chose from it. A room is one (games/wide/room/room_screen.h): the
// node's words over the object that speaks, its offers in the strip at the bottom.

#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::screens {

class talk_presenter {
public:
    virtual ~talk_presenter() = default;
    /// What a node shows.
    struct spoken {
        std::string speaker; ///< the name of the one talked to
        std::string words;
        /// The offers to choose from: the node's list, then its buttons; one "CONTINUE" where it
        /// has none.
        std::vector<std::string> offers;
        /// Who says the words, by object id, and the name given (empty: the one talked to; no name
        /// given).
        std::string by{}, name{};
        /// The look of who says them, where that is a 3D model (empty: none of the state's).
        std::string expression{};
        /// The node goes on by itself after so many ticks (0: the time the words take to read).
        std::optional<int> goes_on{};
        /// The offer lit first (from 0).
        int first = 0;
    };
    /// The talk shows a node. Told once each time it changes, the first at the talk's first update.
    virtual void show(const spoken& said) = 0;
    /// The offer the player took at this tick (from 0), if one was.
    virtual std::optional<int> taken() = 0;
};

} // namespace starspeed::games::screens
