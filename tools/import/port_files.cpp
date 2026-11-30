#include "import/port_files.h"

#include "games/common/audio/embedded_sound.h"
#include "games/common/audio/sound_data.h"
#include "games/common/dialog/shipped_dialogs.h"
#include "games/common/game_profile.h"

#include <nlohmann/json.hpp>

namespace starspeed::tools {

import::export_options port_files(const vfs::vfs& game, const import::known_build& build) {
    import::export_options out;
    const auto profile = games::game_profile::for_build(build.id);
    if (!profile)
        return out;
    const auto sound =
        games::sound_data::parse(games::sound_data::embedded(profile->sound_description));
    if (sound && !sound->scripts.effects.empty()) {
        out.adlib = {sound->layout, sound->scripts};
        // The cues the engine's screens send to move a tune on.
        using profile_t = games::game_profile;
        if (profile->opening_next_cue)
            out.later_cues.push_back({profile_t::opening_tune, {profile->opening_next_cue}});
        import::tune_cues ending{profile->ending_cue, {}};
        for (int i = 1; i <= profile_t::ending_scene_cues; ++i)
            ending.cues.push_back(profile->ending_cue + i);
        ending.cues.push_back(profile->ending_cue + profile_t::ending_page_after);
        for (int outcome = 0; outcome < 3; ++outcome)
            ending.cues.push_back(profile->ending_cue + profile_t::ending_outcome_after + outcome);
        out.later_cues.push_back(std::move(ending));
        out.files.push_back(
            {"sound.json", std::string(games::sound_data::embedded(profile->sound_description))});
    }
    auto add = [&](const std::string& name) {
        const auto text = games::dialogs::shipped(name);
        if (!text.empty())
            out.files.push_back({"dialog/" + name + ".json", std::string(text)});
    };
    const auto table =
        nlohmann::json::parse(games::dialogs::shipped(profile->dialog_set), nullptr, false);
    if (!table.is_array())
        return out;
    add(profile->dialog_set);
    for (const auto& entry : table)
        if (game.exists(entry.value("bin", "")))
            add(entry.value("graph", ""));
    return out;
}

} // namespace starspeed::tools
