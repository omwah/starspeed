// The wide side's maker of the packs' 3D scenes and rooms: the campaign's own code of them
// (wide_campaign_scenes, the campaign's friend).
#include "games/wide/campaign/wide_campaign.h"

#include "core/words.h"
#include "games/wide/room/room_script.h"
#include "games/wide/room/room_state.h"

#include <cstdio>

namespace starspeed::games::common {

std::unique_ptr<ui::screen>
wide_campaign_scenes::scene(campaign& game, std::shared_ptr<scene3d::scene_script> script,
                            std::string& why) const {
    return scene3d_screen_of(game, std::move(script), why);
}

bool wide_campaign_scenes::has_scene_model(const campaign& game, std::string_view model) const {
    return scene_model_found(game, model);
}

std::unique_ptr<ui::screen> wide_campaign_scenes::room(campaign& game, std::string_view name,
                                                       const std::string& arguments,
                                                       std::string& why,
                                                       const room_entering& how) const {
    return room_screen_of(game, name, arguments, why, how);
}

core::result<saved_room> wide_campaign_scenes::read_saved_room(const nlohmann::json& in) const {
    return common::read_saved_room(in);
}

void wide_campaign_scenes::room_state(campaign& game, const std::string& arg,
                                      std::map<std::string, std::int64_t>* vars) const {
    auto action = room::read_room_state(arg);
    if (!action)
        std::fputs(core::tr("wide_campaign.conversations_action", {action.error().message}).c_str(),
                   stderr);
    else if (!game.room_shown_->room)
        std::fputs(core::tr("wide_campaign.conversations_action_room_state_does", {arg}).c_str(),
                   stderr);
    else if (auto done = room::apply_room_state(*action, *game.room_shown_->room,
                                                game.room_shown_->name, vars);
             !done)
        std::fputs(core::tr("wide_campaign.conversations_action_room_state_does_nothing",
                            {arg, done.error().message})
                       .c_str(),
                   stderr);
}

std::shared_ptr<void> wide_campaign_scenes::lend_room(campaign& game) const {
    const auto& shown = *game.room_shown_;
    return shown.room && shown.script ? shown.script->lend(*shown.room) : nullptr;
}

std::unique_ptr<scenes_and_rooms> make_wide_scenes_and_rooms() {
    return std::make_unique<wide_campaign_scenes>();
}

} // namespace starspeed::games::common
