#include "games/originals/originals.h"

#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/world/world_fields.h"
#include "games/dos16/campaign/original_campaign.h"
#include "games/dos16/campaign/original_ending.h"
#include "games/dos16/combat/damage_unit.h"
#include "games/dos16/present/original_presentation.h"
#include "games/dos16/screens/dos_combat_screen.h"
#include "games/dos16/screens/opening_screen.h"
#include "games/dos16/supply/embedded_ship_stats.h"
#include "games/originals/combat/original_species.h"
#include "games/originals/embedded_world_fields.h"
#include "games/originals/events.h"
#include "games/originals/standing.h"
#include "games/originals/talk.h"

#include <string>
#include <utility>

namespace starspeed::games::originals {

namespace {

/// What a won fight of the second cluster does to the species' standings: each species' own sheet
/// of changes.
bool second_cluster_sheet(hooks::campaign_view& view, hooks::species_number species, int level) {
    if (view.cluster() != 2)
        return false;
    common::species_bytes bytes(view.vars());
    // (The species the Athdalde last spoke of.)
    const bool talked = bytes.get(common::world_var::named_species) == species - 2;
    return second_cluster_fight(bytes, common::species_vars_of(view), species, level, talked,
                                view.live_worlds(species - 2), view.data().last_species());
}

} // namespace

/// Gives the places their names, from the embedded text.
void install_world_fields() {
    (void)common::register_world_fields(embedded_world_fields("fields"));
}

/// Hands the module's host each maker the originals have, then their ships' book.
void register_species(hooks::mod_host& host) {
    install_world_fields();
    const auto& makers = combat::original_species_makers();
    for (const auto& name : makers.names())
        host.register_species_maker(name, makers.find(name));
    for (const auto& name : makers.names_from_files())
        host.register_species_from_files(name, makers.find_from_files(name));
    // (The text is the build's own: it cannot fail to read.)
    (void)host.register_ship_stats(supply::embedded_ship_stats("ship_stats"));
}

/// Hands the host what the original games' conversations ask for beyond the common actions.
void register_talk(hooks::mod_host& host) {
    host.register_talk_extras(talk_extras());
}

/// Hands the host the first game's stock rules and the second cluster's sheet of what a won fight
/// does.
void register_first_game_rules(hooks::mod_host& host) {
    hooks::species_handlers named;
    add_first_game_stock_rules(named);
    for (const auto& name : named.stock_rule_names())
        host.register_stock_rule(name, *named.find_stock_rule(name));
    host.register_fight_sheet(second_cluster_sheet);
    register_talk(host);
    hooks::species_handlers stories;
    add_story_events(stories);
    for (const auto& name : stories.story_event_names())
        host.register_story_event(name, *stories.find_story_event(name));
}

/// The common rules with the originals' makers, the first game's stock rules and sheet (unless
/// handlers are given).
std::shared_ptr<ext::registry> default_rules(const std::function<void(ext::context&)>& more,
                                             std::shared_ptr<hooks::species_handlers> handlers) {
    if (!handlers) {
        handlers = std::make_shared<hooks::species_handlers>();
        add_first_game_stock_rules(*handlers);
        handlers->set_fight_sheet(second_cluster_sheet);
    }
    handlers->add_talk_extras(talk_extras());
    add_story_events(*handlers);
    common::side_makers sides;
    sides.cockpits = screens::make_dos_cockpit_maker();
    sides.openings = screens::make_original_opening_maker();
    sides.saves = common::make_original_saves();
    sides.damage_unit = combat::player_damage_unit;
    sides.endings = common::make_original_ending_reckoner();
    return common::default_rules(
        more, std::move(handlers),
        std::make_shared<const combat::species_makers>(combat::original_species_makers()), false,
        present::make_original_presentation(), std::move(sides));
}

} // namespace starspeed::games::originals
