#pragma once
// What the game calls the worlds and systems that its events make, and the words it says of some
// species.

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// A name an event gives a system, with the byte of the system's header that marks whose it is
/// (without a value where the game keeps none).
struct system_naming {
    std::string name;
    std::optional<std::uint8_t> mark;
};

/// Content a game does not have is empty.
struct world_names {
    system_naming emptied;        ///< what a system a species gives up is left as
    system_naming founded;        ///< what a colony founded by an event is
    system_naming gift_base;      ///< what a base given to the player makes of a system
    std::string settled_colony;   ///< what a colony settled through a talk is called
    std::string reclaimed_colony; ///< what a system the Broodmasters settle again is called
    /// The names talks give systems they empty or hand over, by what asks for them.
    std::map<std::string, std::string> given_in_talks;
    /// What the second cluster's species call worlds they leave and take.
    std::vector<std::string> second_cluster;
    std::vector<std::string> third_cluster;  ///< husk, homeworld, two new colonies
    std::vector<std::string> fourth_cluster; ///< the worlds that cluster's fights are told apart by
    std::vector<std::string> delivery; ///< the world of the delivery, a colony and a homeworld
    std::vector<std::uint8_t> symbols; ///< the header byte of each species' systems
    std::vector<std::string> talk_words, cicis_words, dignee_titles, dignee_world;
};

} // namespace starspeed::games::supply
