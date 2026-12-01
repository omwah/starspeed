#pragma once
#include <nlohmann/json.hpp>

namespace starspeed::games::hooks {

/// What the loaded mods keep with a game, which a saved game holds as `mod_state`: for each mod's
/// id, an object with the mod's `version` and its `store`.
class mod_states {
public:
    virtual ~mod_states() = default;
    /// Every mod's store is as it was when the mod had loaded.
    virtual void new_game() = 0;
    /// Gives each loaded mod its store from a saved game's `mod_state`, and answers with the
    /// records of the mods that are not loaded.
    virtual nlohmann::json restore(const nlohmann::json& saved) = 0;
    /// Whether a loaded mod has anything in its store. It changes nothing.
    virtual bool holds_state() = 0;
    /// The `mod_state` of a game being saved: nothing for a mod whose store is empty or cannot be
    /// written.
    virtual nlohmann::json collect() = 0;
};

} // namespace starspeed::games::hooks
