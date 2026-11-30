#pragma once
// The running campaign as rule code sees it (`hooks::campaign_view`).
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/talk_actions.h"

namespace starspeed::games::common {

class campaign;

class campaign_view_adapter final : public hooks::campaign_view {
public:
    explicit campaign_view_adapter(campaign& game) : game_(game) {}

    entt::registry& world() override;
    hooks::variable_map& vars() override;
    int cluster() const override;
    std::vector<entt::entity> systems() const override;
    int live_worlds(hooks::species_number species) const override;
    bool treaty_with(hooks::species_number species) const override;
    combat::ship_systems& player_ship() override;
    trade::holdings& cargo() override;
    core::rng& random() override;
    const content::string_table& strings() const override;
    std::uint64_t ticks() const override;
    int resource_goal() override;
    hooks::species_number species_of(std::string_view name) const override;
    const hooks::species_traits* traits(hooks::species_number species) const override;
    const hooks::game_data& data() const override;

    /// The campaign's own answer to a conversation's action (for the common module's
    /// `talk_actions`).
    hooks::talk_result original_talk_action(const hooks::talk_call& call);
    /// The campaign's own words for a conversation's text (see `hooks::talk_actions::insert`).
    std::function<std::string(int)> original_talk_insert(const std::string& handler);
    /// The campaign's own events, for the services of the world's events.
    void first_cluster_events(int time);
    void second_cluster_events();
    void third_cluster_events();
    void fourth_cluster_events();
    void arrival_events(entt::entity system);
    void land_trajans(entt::entity system);
    const std::vector<std::string>& fourth_cluster_names() const;

private:
    campaign& game_;
};

} // namespace starspeed::games::common
