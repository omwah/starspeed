// The wide side's maker of the packs' 3D scenes and rooms: the campaign's own code of them, which it
// reaches as the campaign's friend.
#include "games/common/campaign/wide_campaign.h"

#include "games/common/room/room_state.h"

#include <cstdio>

namespace starspeed::games::common {

class wide_campaign_scenes final : public scenes_and_rooms {
public:
    std::unique_ptr<ui::screen> scene(campaign& game, std::shared_ptr<scene3d::scene_script> script,
                                      std::string& why) const override {
        return game.scene3d_screen_of(std::move(script), why);
    }
    bool has_scene_model(const campaign& game, std::string_view model) const override {
        return game.scene_model_found(model);
    }
    std::unique_ptr<ui::screen> room(campaign& game, std::string_view name,
                                     const std::string& arguments, std::string& why,
                                     const room_entering& how) const override {
        return game.room_screen_of(name, arguments, why, how);
    }
    core::result<saved_room> read_saved_room(const nlohmann::json& in) const override {
        return common::read_saved_room(in);
    }
    void room_state(campaign& game, const std::string& arg,
                    std::map<std::string, std::int64_t>* vars) const override {
        auto action = room::read_room_state(arg);
        if (!action)
            std::fprintf(stderr, "a conversation's action %s\n", action.error().message.c_str());
        else if (!game.room_shown_->room)
            std::fprintf(stderr,
                         "a conversation's action room_state:%s does nothing: no room is shown\n",
                         arg.c_str());
        else if (auto done = room::apply_room_state(*action, *game.room_shown_->room,
                                                    game.room_shown_->name, vars);
                 !done)
            std::fprintf(stderr, "a conversation's action room_state:%s does nothing: %s\n",
                         arg.c_str(), done.error().message.c_str());
    }
};

std::unique_ptr<scenes_and_rooms> make_wide_scenes_and_rooms() {
    return std::make_unique<wide_campaign_scenes>();
}

} // namespace starspeed::games::common
