#pragma once
// The campaign's fights subsystem. The cockpit's fight, the fleets, hails and demands.
#include "content/content.h"
#include "core/bytes.h"
#include "formats/original/model.h"
#include "games/common/campaign/subsystem.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/combat/fight_environment.h"
#include "games/common/combat/hit_boxes.h"
#include "games/common/combat/ship_stats.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/palette_cycle.h"
#include "games/common/flight/radar.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/screens.h"
#include "games/common/supply/cockpit_content.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// The cockpit's fight, the fleets, hails and demands.
class fights_subsystem final : public campaign_subsystem, public cockpit_access {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::fights;
    std::string_view name() const override { return subsystem_name; }
    std::vector<std::string_view> needs() const override { return {subsystem_names::ship}; }

    // The service the others use (see `cockpit_access`).
    std::weak_ptr<screens::combat_screen* const>& cockpit_pages_show() override {
        return cockpit_pages_show_;
    }
    std::weak_ptr<screens::combat_screen* const>& cockpit_come_to() override {
        return cockpit_come_to_;
    }

    // What it keeps.
    bool fight_ready =
        false; ///< the numbers the first species fights by are there, so a fight can be made
    combat::stats_book
        ship_stats; ///< the game's book of the species' ships, with mods' changes over it
    std::map<std::string, core::byte_vector>
        species_files; ///< the numbers species are built from, by maker
    std::array<std::string, 12> combat_messages;
    std::vector<std::uint8_t> salvage_table;       ///< eight items for each species, from species 2
    std::shared_ptr<const content::image> cockpit; ///< the fight's cockpit picture
    std::shared_ptr<screens::cockpit_picture> cockpit_view; ///< the same in full colour, if any
    std::string cockpit_name, cockpit_view_name, bracket_picture_name;
    supply::cockpit_content::scenery_look
        scenery; ///< the far-off body of a system (`content/cockpit.json`)
    std::shared_ptr<const content::image> bracket; ///< the target bracket, cut from a picture
    std::shared_ptr<const combat::hit_boxes> hit_boxes;
    /// What of the models can be moved that a cockpit has asked for, by `<set>:<mesh>` (null: its
    /// file cannot be read).
    std::map<std::string, std::shared_ptr<const supply::model_moves>> model_moves;
    std::uint16_t hit_box_table =
        0; ///< where the collision boxes' table of box lists is in its block
    std::shared_ptr<const formats::model_catalog> shield_box;
    std::shared_ptr<const combat::weapon_stats> weapon_stats;
    std::shared_ptr<const flight::flight_math> flight_math;
    flight::starfield::tables star_tables;
    flight::radar::tables radar_tables;
    flight::palette_blink::tables blink_tables;
    std::array<int, 6> glow_shades{163, 163, 164, 165, 165, 164}; ///< palette entries
    std::vector<screens::combat_screen::assets::light_rect> lights;
    std::shared_ptr<const content::image> missile_panel; ///< the picture a missile is flown from
    std::shared_ptr<screens::cockpit_picture> missile_view; ///< the same in full colour, if any
    std::shared_ptr<const flight::starfield>
        carried_stars;                 ///< for the next cockpit made (see `begin_new_game_from`)
    std::string greeting;              ///< said by the next cockpit made
    std::string former_text, new_text; ///< the words of a taken system's name

private:
    std::weak_ptr<screens::combat_screen* const>
        cockpit_pages_show_; ///< the one pages draw (see `cockpit_access`)
    std::weak_ptr<screens::combat_screen* const> cockpit_come_to_; ///< (see `cockpit_access`)
};

} // namespace starspeed::games::common
