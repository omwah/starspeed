// The campaign's side of the packs' 3D scenes and rooms: what it asks the maker of them for (the
// wide side's, `scenes_and_rooms`), and what it answers itself (the systems a script may name, the
// talks a room opens, whether a room may be saved in).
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
    const auto systems = systems_in_file_order(world_);
    if (!systems.empty()) {
        if (static_cast<std::size_t>(index) >= systems.size())
            return std::nullopt;
        return world_.get<star_system_info>(systems[static_cast<std::size_t>(index)]).name;
    }
    const auto found = content_->cluster(current_cluster_);
    if (!found || !*found || static_cast<std::size_t>(index) >= (**found).systems.size())
        return std::nullopt;
    return (**found).systems[static_cast<std::size_t>(index)].name;
}

std::optional<bool> campaign::system_visited_of(int index) {
    const auto systems = systems_in_file_order(world_);
    if (index < 0 || static_cast<std::size_t>(index) >= systems.size())
        return std::nullopt;
    // (The byte the conversations' `system.<n>.visited` reads and writes.)
    return world_.get<star_system_info>(systems[static_cast<std::size_t>(index)]).trailer[1] != 0;
}

std::optional<int> campaign::ship_system_index() {
    const auto systems = systems_in_file_order(world_);
    for (const auto p : world_.view<player_tag, location>()) {
        const auto at = world_.get<location>(p).system;
        for (std::size_t i = 0; i < systems.size(); ++i)
            if (systems[i] == at)
                return static_cast<int>(i);
        return -1;
    }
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
        why = "this program runs no scripts, and so no 3D scenes";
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
        return words.empty() ? std::string("not here") : words;
    };
    if (!data().saving.declared || !data().saving.allows("room") || *rooms_open_ != 1 ||
        room_shown_->unsaved)
        return no();
    // (What the checkpoint under the room is made with, the system the ship is at, leaves out a
    // journey under way (a meeting, a warning, the drive) and what a cockpit holds: a fight, a
    // fleet near or closing, the drive's rush. A load would come back without them.)
    if (travelling().journey().active)
        return no();
    if (const auto shown = cockpits().cockpit_shown().lock())
        if (const auto* const cockpit = *shown;
            cockpit && (cockpit->may_fight() || cockpit->driving() || cockpit->coming_in()))
            return no();
    return {};
}

const hooks::room_scripts* campaign::room_scripts() const {
    return services_ && services_->has<hooks::room_scripts>()
               ? &*ext::service_ref<hooks::room_scripts>(*services_)
               : nullptr;
}

std::unique_ptr<ui::screen>
campaign::make_room_talk(int species, std::shared_ptr<screens::talk_presenter> presenter,
                         std::string& why) {
    // (As a script's talk.open has it: the talk with the species at the system the ship is at.)
    if (!mod_variables()) {
        why = "no game is being played";
        return nullptr;
    }
    const entt::entity here = ship_system();
    if (here == entt::null) {
        why = "the ship is at no system";
        return nullptr;
    }
    if (!has_talk_with(species)) {
        why = "the game has no talk with species " + std::to_string(species) + " in this cluster";
        return nullptr;
    }
    if (*talks_part().talks_open > 0) {
        why = "a talk is open already (the room was entered from it): a room opens no talk over "
              "another";
        return nullptr;
    }
    auto made =
        make_conversation(species, world_.get<star_system_info>(here).kind == 2 ? 2 : 1, false);
    auto* const talk = dynamic_cast<screens::conversation_screen*>(made.get());
    if (!talk) {
        why = "no one answers";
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
        why = "this program makes no 3D scenes";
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
        why = "this program runs no scripts, and so no rooms";
        return nullptr;
    }
    const auto* const rooms = scenes_and_rooms_held();
    if (!rooms) {
        why = "this program makes no rooms";
        return nullptr;
    }
    return rooms->room(*this, name, arguments, why, how);
}

core::result<saved_room> campaign::read_room_saved(const nlohmann::json& in) const {
    const auto* const rooms = scenes_and_rooms_held();
    if (!rooms)
        return fail(errc::unsupported, "this program makes no rooms");
    return rooms->read_saved_room(in);
}

} // namespace starspeed::games::common
