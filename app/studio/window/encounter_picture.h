#pragma once
// An encounter as the layout views show it, from what the commands answer of it; and the views'
// pictures for the commands (`studio_session::look_at_encounter`).

#include "core/error.h"
#include "studio/core/encounter_look.h"
#include "studio/core/project.h"
#include "studio/window/layout_view.h"

#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::studio {

/// One colour for each enemy species, in the order `options` (`encounter.options`) lists them.
unsigned species_colour(const nlohmann::ordered_json& options, const std::string& name);
/// The radius of the ship `ship` of an encounter (0: its kind is not known).
long long ship_size(const nlohmann::ordered_json& options, const nlohmann::ordered_json& ship);
/// Whether the checker says something is wrong of ship `who`, in the answer of `encounter.show`.
bool ship_wrong(const nlohmann::ordered_json& shown, int who);
/// The player's ship and the encounter's, from the answers of `encounter.show` and
/// `encounter.options`.
std::vector<layout_item> encounter_items(const nlohmann::ordered_json& shown,
                                         const nlohmann::ordered_json& options);
/// The star system the encounter `doc` is shown at: the first it can happen at.
std::string encounter_system(const nlohmann::ordered_json& doc);

/// The bodies that `list`, an answer of `body.list`, has at another place than the scenery's.
games::supply::body_places moved_bodies(const nlohmann::ordered_json& list);

/// Draws what `look` asks for into the .png file `out`, or with none tells where each ship and
/// body is in the composed view.
core::result<nlohmann::ordered_json> look_at_encounter(const project& pack,
                                                       const encounter_look& look,
                                                       const std::filesystem::path& out);

} // namespace starspeed::studio
