#pragma once
// What the files of commands share: how a command is written down, and how a change is held. The
// commands are listed and run by studio/core/commands.h.

#include "studio/core/commands.h"

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio {

/// The kind of an argument of a command.
enum class type { text, whole, object, list, flag, any };

struct argument {
    std::string_view name;
    type kind;
    bool required;
    std::string_view what;
};

struct command {
    std::string_view name;
    bool changes;
    std::string_view what;
    std::vector<argument> takes;
    core::result<nlohmann::ordered_json> (*run)(studio_session&, const std::string&,
                                                const nlohmann::ordered_json&);
};

/// The text of the pack's file `path` with the changes held; an error where it has none.
core::result<std::string> text_of(const project& pack, const std::string& path);

/// Holds the change of the files of `after` (path, text) as one step of `command`, and says which
/// files it changed. The checksums that the pack's ledgers have of them are brought up to date in
/// the same step, and `says` tells of it. `made_from` is as `project::stage` takes it.
core::result<nlohmann::ordered_json> hold(studio_session& on, const std::string& command,
                                          std::vector<std::pair<std::string, std::string>> after,
                                          const project::texts_before& made_from = {});

/// Holds `change` as `hold` does, without asking whether scripts still name what it takes away.
core::result<nlohmann::ordered_json> hold_step(studio_session& on, step change,
                                               const project::texts_before& made_from = {});

/// Adds the commands of timelines (timeline_commands.cpp).
void add_timeline_commands(std::vector<command>& all);

/// Adds the commands of encounters (encounter_commands.cpp).
void add_encounter_commands(std::vector<command>& all);
/// `render` with an encounter and a `view`: the encounter as the window shows it.
core::result<nlohmann::ordered_json> draw_encounter_view(studio_session& on,
                                                         const nlohmann::ordered_json& args);

/// Adds the commands of where a system's bodies stand (body_commands.cpp).
void add_body_commands(std::vector<command>& all);

/// Adds the commands of star systems (system_commands.cpp).
void add_system_commands(std::vector<command>& all);

/// Adds the commands that add, rename and remove star systems (system_list_commands.cpp).
void add_system_list_commands(std::vector<command>& all);

/// Adds the commands that move star systems and tell how far apart they are
/// (system_move_commands.cpp).
void add_system_move_commands(std::vector<command>& all);

/// Adds the commands of how the star map looks (star_map_commands.cpp).
void add_star_map_commands(std::vector<command>& all);

/// Adds the commands of prices (price_commands.cpp).
void add_price_commands(std::vector<command>& all);

/// Adds the commands of peoples and of whom a journey meets (people_commands.cpp).
void add_people_commands(std::vector<command>& all);

/// Adds the commands of the player's ship and of the craft it launches (ship_commands.cpp).
void add_ship_commands(std::vector<command>& all);

/// Adds the commands of what the parts of a ship do (part_commands.cpp).
void add_part_commands(std::vector<command>& all);

/// Adds the commands that add, rename and remove parts (part_list_commands.cpp).
void add_part_list_commands(std::vector<command>& all);

/// Adds the commands of everything a game trades in (item_commands.cpp).
void add_item_commands(std::vector<command>& all);

/// Adds the commands of the ships of other peoples and of their fleets (fleet_commands.cpp).
void add_fleet_commands(std::vector<command>& all);

/// Adds the commands that tell of behaviours (behaviour_commands.cpp).
void add_behaviour_commands(std::vector<command>& all);

/// Adds the commands that make behaviours of phases (built_commands.cpp).
void add_built_commands(std::vector<command>& all);

/// Adds the commands that compare the ships and try a fight (ship_tool_commands.cpp).
void add_ship_tool_commands(std::vector<command>& all);

/// Adds the commands of the words the player reads (word_commands.cpp).
void add_word_commands(std::vector<command>& all);

/// Adds the commands of how fights feel: their numbers in groups, and sets of them kept to be
/// compared and used again (feel_commands.cpp).
void add_feel_commands(std::vector<command>& all);

/// Adds the commands of the values of any data file (data_commands.cpp).
void add_data_commands(std::vector<command>& all);

/// Adds the commands of what models do in flight (model_commands.cpp).
void add_model_commands(std::vector<command>& all);

/// Adds the commands of lighting, lamps and shine (light_commands.cpp).
void add_light_commands(std::vector<command>& all);

/// Adds the commands of particles and emitters (particle_commands.cpp).
void add_particle_commands(std::vector<command>& all);

/// Adds the commands of everything a pack has (resource_commands.cpp).
void add_resource_commands(std::vector<command>& all);

/// Adds the command that draws a sprite from a model (sprite_commands.cpp).
void add_sprite_commands(std::vector<command>& all);

/// Adds the commands of what the sounds are (sound_commands.cpp).
void add_sound_commands(std::vector<command>& all);

/// Adds the commands of rooms (room_commands.cpp).
void add_room_commands(std::vector<command>& all);

} // namespace starspeed::studio
