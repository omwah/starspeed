#include "games/common/campaign/campaign_view_adapter.h"

#include "core/words.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/screens/mod_page.h"

namespace starspeed::games::common {

std::function<std::unique_ptr<ui::screen>()>
campaign_view_adapter::room_over_system_page(std::string room, std::string entry) {
    return [campaign = &game_, room = std::move(room), entry = std::move(entry)] {
        std::string why;
        auto made = campaign->make_room(room, "{}", why, {entry, 0, nullptr, false, "system_view"});
        if (!made)
            std::fputs(
                core::tr("campaign_view_adapter.room_cannot_entered_from_systems", {room, why})
                    .c_str(),
                stderr);
        return made;
    };
}

std::function<std::unique_ptr<ui::screen>(screens::page_source)>
campaign_view_adapter::page_maker() {
    return [campaign = &game_](screens::page_source source) {
        return campaign->make_mod_page(std::move(source));
    };
}

ending_outcome campaign_view_adapter::original_ending_outcome() {
    return game_.ending_reckoning().outcome(game_.expedition_of_world(),
                                            static_cast<int>(game_.ticks_));
}

std::vector<hooks::menu_line> campaign_view_adapter::original_menu_lines(std::string_view menu) {
    return game_.original_menu_lines(menu);
}

std::unique_ptr<ui::screen> campaign_view_adapter::original_title() {
    return game_.original_title();
}

std::unique_ptr<ui::screen> campaign_view_adapter::original_pause_menu(
    std::shared_ptr<screens::combat_screen::assets::pause_request> answer, bool practice,
    bool no_save) {
    return game_.make_pause_menu(std::move(answer), practice, no_save);
}

std::unique_ptr<ui::screen> campaign_view_adapter::original_settings() {
    return game_.make_settings_menu();
}

std::unique_ptr<ui::screen>
campaign_view_adapter::original_file_dialog(bool saving,
                                            std::shared_ptr<std::unique_ptr<ui::screen>> sink) {
    return game_.make_file_dialog(saving, std::move(sink));
}

std::unique_ptr<ui::screen> campaign_view_adapter::original_status_page() {
    return game_.original_status_page();
}

std::unique_ptr<ui::screen> campaign_view_adapter::original_ending(const ending_outcome& outcome) {
    return game_.ending_screen_of(game_.expedition_of_world(), outcome);
}

entt::registry& campaign_view_adapter::world() {
    return game_.world_;
}

hooks::variable_map& campaign_view_adapter::vars() {
    return game_.world_.get<variables>(ensure_player(game_.world_)).values;
}

int campaign_view_adapter::cluster() const {
    return game_.current_cluster_;
}

std::vector<entt::entity> campaign_view_adapter::systems() const {
    return systems_in_file_order(game_.world_);
}

int campaign_view_adapter::live_worlds(hooks::species_number species) const {
    return game_.live_worlds(species);
}

bool campaign_view_adapter::treaty_with(hooks::species_number species) const {
    return game_.treaty_with(species);
}

combat::ship_systems& campaign_view_adapter::player_ship() {
    return game_.ships().player_ship();
}

combat::ship_model& campaign_view_adapter::player_model() {
    return *game_.ships().player_model();
}

trade::holdings& campaign_view_adapter::cargo() {
    return game_.world_
        .get_or_emplace<trade::ship_cargo>(ensure_player(game_.world_), game_.fresh_cargo())
        .goods;
}

core::rng& campaign_view_adapter::random() {
    return game_.rng_;
}

const content::string_table& campaign_view_adapter::strings() const {
    return game_.strings_;
}

std::uint64_t campaign_view_adapter::ticks() const {
    return game_.ticks_;
}

int campaign_view_adapter::resource_goal() {
    return game_.resource_goal();
}

hooks::species_number campaign_view_adapter::species_of(std::string_view name) const {
    return game_.data().species_of(name);
}

const hooks::species_traits* campaign_view_adapter::traits(hooks::species_number species) const {
    return game_.data().traits(species);
}

const hooks::game_data& campaign_view_adapter::data() const {
    return game_.data();
}

hooks::talk_result campaign_view_adapter::original_talk_action(const hooks::talk_call& call) {
    const auto action = call.arg.empty() ? call.name : call.name + ":" + call.arg;
    return game_.original_talk_action(call.species, action, *call.vars, call.exchange_ship);
}

std::function<std::string(int)>
campaign_view_adapter::original_talk_insert(hooks::species_number species,
                                            std::function<std::string(int)> words) {
    return game_.original_talk_insert_for(species, std::move(words));
}

const supply::world_names& campaign_view_adapter::names() const {
    return game_.content_->names();
}

const supply::screen_words& campaign_view_adapter::screen_words() const {
    return game_.content_->screens();
}

void campaign_view_adapter::take_stock(hooks::variable_map& vars) {
    auto seen = game_.view();
    game_.species_service().take_stock(seen, vars);
}

void campaign_view_adapter::meet_by_force(int species) {
    game_.travel_part().forced_meeting = species;
}

void campaign_view_adapter::set_detail(int level) {
    *game_.detail_ = level;
}

const std::vector<std::string>& campaign_view_adapter::fourth_cluster_names() const {
    return game_.fourth_cluster_names();
}

const std::vector<std::string>& campaign_view_adapter::third_cluster_names() const {
    return game_.third_names_;
}

const std::vector<std::string>& campaign_view_adapter::delivery_names() const {
    return game_.delivery_names_;
}

const std::vector<std::uint8_t>& campaign_view_adapter::species_symbols() const {
    return game_.species_symbols_;
}

const std::string& campaign_view_adapter::former_text() const {
    return game_.fights_part().former_text;
}

int campaign_view_adapter::species_in_sight(entt::entity system) const {
    return game_.species_in_sight(system);
}

} // namespace starspeed::games::common
