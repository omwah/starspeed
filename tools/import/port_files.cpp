#include "import/port_files.h"

#include "games/common/audio/cue_names.h"
#include "games/common/audio/embedded_sound.h"
#include "games/common/audio/sound_data.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/dialog/shipped_dialogs.h"

#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::tools {

import::export_options port_files(const vfs::vfs& game, const import::known_build& build) {
    import::export_options out;
    const auto data = games::common::shipped_game_data(build.module_id);
    if (!data)
        return out;
    // (A game's sound description goes by the name its module's id ends in.)
    const std::string key = build.module_id.substr(build.module_id.find('.') + 1);
    const auto sound = games::sound_data::parse(games::sound_data::embedded(key));
    if (sound && !sound->scripts.effects.empty()) {
        out.adlib = {sound->layout, sound->scripts};
        // The cues the engine's screens send to move a tune on.
        namespace cues = games::cues;
        const auto effect = [&](cues::name name) {
            const auto* const cue = data->cues.find(name);
            return cue ? cue->effect : 0;
        };
        if (data->cues.find(cues::opening_next))
            out.later_cues.push_back({effect(cues::title), {effect(cues::opening_next)}});
        import::tune_cues ending{effect(cues::ending_start), {}};
        for (const auto name : cues::ending_scene)
            ending.cues.push_back(effect(name));
        ending.cues.push_back(effect(cues::ending_page));
        for (const auto name : cues::ending_outcome)
            ending.cues.push_back(effect(name));
        out.later_cues.push_back(std::move(ending));
        out.files.push_back({"sound.json", std::string(games::sound_data::embedded(key))});
    }
    auto add = [&](const std::string& name) {
        const auto text = games::dialogs::shipped(name);
        if (!text.empty())
            out.files.push_back({"dialog/" + name + ".json", std::string(text)});
    };
    const auto table =
        nlohmann::json::parse(games::dialogs::shipped(data->program.conversations), nullptr, false);
    if (!table.is_array())
        return out;
    add(data->program.conversations);
    for (const auto& entry : table)
        if (game.exists(entry.value("bin", "")))
            add(entry.value("graph", ""));
    return out;
}

} // namespace starspeed::tools
