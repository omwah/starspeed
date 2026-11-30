#pragma once
#include "games/common/campaign/campaign_view_adapter.h"

namespace starspeed::games::hyperspeed {

/// The third cluster as time passes: the Athdalde's homeworld moves, and the Automata and the Vorc
/// settle worlds.
void third_cluster_events(common::campaign_view_adapter& view);
/// The fourth cluster as time passes: what the conversations ordered is carried out.
void fourth_cluster_events(common::campaign_view_adapter& view);
/// A ship carrying the trajans leaves them where it can.
void land_trajans(common::campaign_view_adapter& view, entt::entity system);
/// What a journey's end raises: the trajans may be landed, and the species note that the ship has
/// come.
void arrival_events(common::campaign_view_adapter& view, entt::entity system);

} // namespace starspeed::games::hyperspeed
