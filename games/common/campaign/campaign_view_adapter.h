#pragma once
// The running campaign as rule code sees it (`hooks::campaign_view`).
#include "games/common/campaign/ending_report.h"
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/screens/screens.h"
#include "games/common/supply/screen_words.h"
#include "games/common/supply/world_names.h"
#include "games/common/ui/screen.h"

#include <cstdint>
#include <memory>

namespace starspeed::games::common {

class campaign;

class campaign_view_adapter final : public hooks::campaign_view {
public:
    std::function<std::unique_ptr<ui::screen>(screens::page_source)> page_maker() override;
    std::function<std::unique_ptr<ui::screen>()> room_over_system_page(std::string room,
                                                                       std::string entry) override;
    explicit campaign_view_adapter(campaign& game) : game_(game) {}

    entt::registry& world() override;
    hooks::variable_map& vars() override;
    int cluster() const override;
    std::vector<entt::entity> systems() const override;
    int live_worlds(hooks::species_number species) const override;
    bool treaty_with(hooks::species_number species) const override;
    combat::ship_systems& player_ship() override;
    combat::ship_model& player_model() override;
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
    std::function<std::string(int)> original_talk_insert(hooks::species_number species,
                                                         std::function<std::string(int)> words);
    /// The campaign's own ending and pages, for the common module's services.
    ending_outcome original_ending_outcome();
    std::unique_ptr<ui::screen> original_status_page();
    std::unique_ptr<ui::screen> original_ending(const ending_outcome& outcome);
    std::vector<hooks::menu_line> original_menu_lines(std::string_view menu);
    std::unique_ptr<ui::screen> original_title();
    std::unique_ptr<ui::screen>
    original_pause_menu(std::shared_ptr<screens::combat_screen::assets::pause_request> answer,
                        bool practice, bool no_save);
    std::unique_ptr<ui::screen> original_settings();
    std::unique_ptr<ui::screen>
    original_file_dialog(bool saving, std::shared_ptr<std::unique_ptr<ui::screen>> sink);
    /// What the game calls the worlds and systems its events make, and the words it says of some
    /// species.
    const supply::world_names& names() const;
    /// The words of the screens (a game's own ending pages are among them).
    const supply::screen_words& screen_words() const;
    /// The species take stock of what the ship has done to them (see `hooks::species_rules`).
    void take_stock(hooks::variable_map& vars);
    /// The campaign itself, for a game's pages, which draw on more of it than the view shows.
    campaign& game() { return game_; }
    /// A species is about to find the ship (see `encounter_world::forced`).
    void meet_by_force(int species);
    /// Sets the graphics detail (3, the most, to 1) the cockpits are drawn at (for a test).
    void set_detail(int level);
    /// What the second game's events read of the player's program: the names they give worlds, the
    /// mark of each species' systems, and the word before the name of a world that was taken.
    const std::vector<std::string>& third_cluster_names() const;
    const std::vector<std::string>& delivery_names() const;
    const std::vector<std::uint8_t>& species_symbols() const;
    const std::string& former_text() const;
    /// The species a ship arriving at `system` finds there.
    int species_in_sight(entt::entity system) const;
    const std::vector<std::string>& fourth_cluster_names() const;

private:
    campaign& game_;
};

} // namespace starspeed::games::common
