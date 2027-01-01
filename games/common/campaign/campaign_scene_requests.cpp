// The campaign's side of the packs' 3D scenes and rooms: what it asks the maker of them for (the
// wide side's, `scenes_and_rooms`), and what it answers itself (the systems a script may name, the
// talks a room opens, whether a room may be saved in).
#include "core/words.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/scenes_and_rooms.h"
#include "games/common/campaign/talks_subsystem.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/hooks/scene3d_scripts.h"

#include <optional>
#include <string>
#include <utility>

namespace starspeed::games::common {

std::optional<std::string> campaign::system_name_of(int index) {
    if (index < 0)
        return std::nullopt;
    // (The game's own systems, or, with none begun, those of the cluster it would begin in.)
    if (!world_.view<star_system_info>().empty()) {
        const auto system = system_numbered(world_, index);
        if (system == entt::null)
            return std::nullopt;
        return world_.get<star_system_info>(system).name;
    }
    const auto found = content_->cluster(current_cluster_);
    if (!found || !*found || static_cast<std::size_t>(index) >= (**found).systems.size() ||
        (**found).systems[static_cast<std::size_t>(index)].retired)
        return std::nullopt;
    return (**found).systems[static_cast<std::size_t>(index)].name;
}

std::optional<std::string> campaign::system_key_of(int index) {
    if (const auto system = system_numbered(world_, index); system != entt::null)
        return world_.get<star_system_info>(system).key();
    if (index < 0 || !world_.view<star_system_info>().empty())
        return std::nullopt;
    const auto found = content_->cluster(current_cluster_);
    if (!found || !*found || static_cast<std::size_t>(index) >= (**found).systems.size())
        return std::nullopt;
    return (**found).systems[static_cast<std::size_t>(index)].key();
}

std::optional<int> campaign::system_number_called(std::string_view key) {
    for (const auto e : systems_in_file_order(world_))
        if (trade::system_key(world_.get<star_system_info>(e).key()) == trade::system_key(key))
            return number_of_system(world_, e);
    return std::nullopt;
}

std::optional<bool> campaign::system_visited_of(int index) {
    const auto system = system_numbered(world_, index);
    if (system == entt::null)
        return std::nullopt;
    // (The byte the conversations' `system.<n>.visited` reads and writes.)
    return world_.get<star_system_info>(system).trailer[1] != 0;
}

std::optional<int> campaign::ship_system_index() {
    for (const auto p : world_.view<player_tag, location>())
        return number_of_system(world_, world_.get<location>(p).system);
    return std::nullopt;
}

const hooks::scene3d_scripts* campaign::scene3d_scripts() const {
    return services_ && services_->has<hooks::scene3d_scripts>()
               ? &*ext::service_ref<hooks::scene3d_scripts>(*services_)
               : nullptr;
}

std::unique_ptr<ui::screen> campaign::make_scene3d(std::string_view name,
                                                   const std::string& arguments, std::string& why) {
    if (!services_ || !services_->has<hooks::scene3d_scripts>()) {
        why = core::tr("campaign_scene_requests.program_runs_no_scripts_no");
        return nullptr;
    }
    auto script = ext::service_ref<hooks::scene3d_scripts>(*services_)->play(name, arguments, why);
    if (!script)
        return nullptr;
    return make_scene3d(std::move(script), why);
}

std::string campaign::room_save_refusal() const {
    const auto no = [this] {
        const auto words = page_refusal();
        return words.empty() ? core::tr("campaign_scene_requests.not_here") : words;
    };
    if (!data().saving.declared || !data().saving.allows("room") || *rooms_open_ != 1 ||
        room_shown_->unsaved)
        return no();
    // (What the checkpoint under the room is made with, the system the ship is at, leaves out a
    // journey under way (a meeting, a warning, the drive) and what a cockpit holds: a fight, a
    // fleet near or closing, the drive's rush. A load would come back without them.)
    if (travelling().journey().active)
        return no();
    if (const auto* const cockpit = cockpit_in_hand();
        cockpit && (cockpit->may_fight() || cockpit->driving() || cockpit->coming_in()))
        return no();
    return {};
}

std::string campaign::room_over_refusal() const {
    return *rooms_open_ < most_rooms_open
               ? std::string()
               : core::tr("campaign_scene_requests.rooms_open_over_rooms",
                          {std::to_string(most_rooms_open)});
}

void campaign::room_shown::enter(room_shown next) {
    auto below = std::exchange(under, {});
    if (room)
        below.push_back(std::move(*this));
    *this = std::move(next);
    under = std::move(below);
}

void campaign::room_shown::leave(const room::director* gone) {
    if (room != gone) {
        std::erase_if(under, [gone](const room_shown& r) { return r.room == gone; });
        return;
    }
    auto below = std::exchange(under, {});
    if (below.empty()) {
        *this = {};
        return;
    }
    auto next = std::move(below.back());
    below.pop_back();
    *this = std::move(next);
    under = std::move(below);
}

const hooks::room_scripts* campaign::room_scripts() const {
    return services_ && services_->has<hooks::room_scripts>()
               ? &*ext::service_ref<hooks::room_scripts>(*services_)
               : nullptr;
}

std::unique_ptr<ui::screen>
campaign::make_room_talk(int whose, std::shared_ptr<screens::talk_presenter> presenter,
                         std::string& why, talked_with with) {
    if (!has_subsystem(subsystem_names::talks)) {
        why = core::tr("campaign_scene_requests.game_leaves_out_talks");
        return nullptr;
    }
    // (As a script's talk.open has it: the talk with the species at the system the ship is at.)
    if (!mod_variables()) {
        why = core::tr("campaign_scene_requests.no_game_being_played");
        return nullptr;
    }
    const entt::entity here = ship_system();
    if (here == entt::null && whose >= 0) {
        why = core::tr("campaign_scene_requests.ship_no_system");
        return nullptr;
    }
    if (!has_talk_with(whose)) {
        why = core::tr("campaign_scene_requests.game_has_no_talk_species", {std::to_string(whose)});
        return nullptr;
    }
    if (*talks_part().talks_open > 0) {
        why = core::tr("campaign_scene_requests.talk_open_already_room_entered");
        return nullptr;
    }
    talk_with_ = &with;
    auto made = make_conversation(
        whose, here != entt::null && world_.get<star_system_info>(here).kind == 2 ? 2 : 1, false);
    talk_with_ = nullptr;
    auto* const talk = dynamic_cast<screens::conversation_screen*>(made.get());
    if (!talk) {
        why = core::tr("campaign_scene_requests.no_one_answers");
        return nullptr;
    }
    // (No saving from a talk in a room, as from the room; shown in the room, it leaves the
    // room's tune as it is.)
    talk->set_file_dialog({}, {});
    if (presenter) {
        talk->set_presenter(std::move(presenter));
        talk->set_tunes(0, 0);
    } else {
        // (On its own page over the room, it is a talk in person still.)
        talk->set_in_person();
    }
    return made;
}

std::unique_ptr<ui::screen> campaign::make_scene3d(std::shared_ptr<scene3d::scene_script> script,
                                                   std::string& why) {
    const auto* const scenes = scenes_and_rooms_held();
    if (!scenes) {
        why = core::tr("campaign_scene_requests.program_makes_no_3d_scenes");
        return nullptr;
    }
    return scenes->scene(*this, std::move(script), why);
}

bool campaign::has_scene_model(std::string_view model) const {
    const auto* const scenes = scenes_and_rooms_held();
    return scenes && scenes->has_scene_model(*this, model);
}

std::unique_ptr<ui::screen> campaign::make_room(std::string_view name, const std::string& arguments,
                                                std::string& why, const room_entering& how) {
    if (!services_ || !services_->has<hooks::room_scripts>()) {
        why = core::tr("campaign_scene_requests.program_runs_no_scripts_no_rooms");
        return nullptr;
    }
    const auto* const rooms = scenes_and_rooms_held();
    if (!rooms) {
        why = core::tr("campaign_scene_requests.program_makes_no_rooms");
        return nullptr;
    }
    return rooms->room(*this, name, arguments, why, how);
}

core::result<saved_room> campaign::read_room_saved(const nlohmann::json& in) const {
    const auto* const rooms = scenes_and_rooms_held();
    if (!rooms)
        return fail(errc::unsupported, core::tr("campaign_scene_requests.program_makes_no_rooms"));
    return rooms->read_saved_room(in);
}

} // namespace starspeed::games::common
