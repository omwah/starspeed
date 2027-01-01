#pragma once
// The campaign's talks subsystem. The conversation graphs, the translator and the talk actions.
#include "content/content.h"
#include "formats/original/dialog_bin.h"
#include "games/common/campaign/subsystem.h"
#include "games/common/campaign/talk_events.h"
#include "games/common/dialog/dialog.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/talk_layout.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// The conversation graphs, the translator and the talk actions.
class talks_subsystem final : public campaign_subsystem {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::talks;
    std::string_view name() const override { return subsystem_name; }

    // What it keeps.
    std::map<int, std::shared_ptr<const dialog::conversation>> conversations; // by species number
    std::map<int, std::string> talk_graph; // each conversation's name in the list of them
    /// The conversations that belong to a name of their own and to no species: the number each is
    /// kept under here, in the place of a species' (below 0, and the same in every cluster).
    std::map<std::string, int> named;
    /// Where the talk with `species` (or one of `named`) is kept here.
    static constexpr int key_of(int cluster, int species) {
        return species < 0 ? species : cluster * 100 + species;
    }
    /// The name of the conversation numbered `number` in `named` (empty: it is a species').
    std::string own_name(int number) const {
        for (const auto& [name, held] : named)
            if (held == number)
                return name;
        return {};
    }
    std::shared_ptr<const dialog::conversation>
        opening_graph; // of the talk now opening, while it asks its words
    /// The 3D scene the talk on display asked (`scene3d_after:<name>`) to have played as it ends.
    std::string scene_after;
    /// The 3D scenes the talk on display asked (`scene3d:<name>`) to put over itself, in order.
    std::vector<std::string> scenes_over;
    std::optional<screens::conversation_screen::translator> talk_view; ///< what every scene shares
    std::vector<content::font> talk_fonts; ///< the species' fonts: each species' words are set in
                                           ///< the font of its number less two
    std::optional<screens::talk_layout>
        talk_layout; ///< where the translator display puts its parts
    std::map<int, int>
        talk_font; ///< which of the species' fonts sets their words (named per conversation)
    std::map<int, std::string> talk_scenes; ///< the species' animation file
    /// A conversation's own terrain picture (a game's list of conversations names one), and the
    /// number of the terrain whose colours turn under it (the layout's `terrains`).
    std::map<int, std::string> talk_terrains;
    std::map<int, int> talk_terrain_numbers;
    /// The terrain picture of a conversation held between ships (a hail met on a journey), where a
    /// game gives one; the conversation's `terrain` is for a talk with a place.
    std::map<int, std::string> talk_ship_terrains;
    std::map<int, std::shared_ptr<const formats::dialog_bin>>
        dialog_files;                      // the species' dialogue file
    std::set<std::string> unknown_actions; ///< actions no layer knew, each told of once
    std::map<std::string, std::string>
        talk_names;               ///< by key: the names talks give systems they empty or hand over
    /// How many talks' screens live now (one under a room, one shown in a room): a room opens no
    /// talk over another.
    std::shared_ptr<int> talks_open = std::make_shared<int>(0);
    bool teleported = false;      ///< the talk now ending has moved the ship elsewhere
    std::string teleported_words; ///< what the cockpit then says, in a game that says it
    emptied_system emptied;       ///< what a system a species gives up is left as
};

} // namespace starspeed::games::common
