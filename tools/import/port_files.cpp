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
    const auto& sound = games::sound_data::shipped(profile->sound_description);
    if (!sound.scripts.effects.empty()) {
        out.adlib = {sound.layout, sound.scripts};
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
