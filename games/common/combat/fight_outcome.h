#pragma once
/// What a species' fight leaves behind, declared as data: for a fight that ends won (the enemy
/// cleared or fled), lost (left, or the ship abandoned) or paid off (a demand met), a change to the
/// species' standing and to variables of the game's. The original games declare none: what follows
/// their fights stays in their own rules.
#include <cstdint>
#include <map>
#include <string>

namespace starspeed::games::combat {

/// How a fight ended.
enum class fight_end { won, lost, paid };

/// A change a species' fight makes to the world when it ends in one way.
struct outcome_effect {
    int standing = 0;               ///< added to the species' standing (kept from 1 to 24)
    std::map<std::string, int> add; ///< added to these variables of the game
    std::map<std::string, int> set; ///< set to these values; after the additions
    bool empty() const { return standing == 0 && add.empty() && set.empty(); }
    friend bool operator==(const outcome_effect&, const outcome_effect&) = default;
};

/// What each way a species' fights end does.
struct fight_outcomes {
    outcome_effect won, lost, paid;
    /// The effect of an end of this kind.
    const outcome_effect& of(fight_end end) const {
        return end == fight_end::won ? won : end == fight_end::lost ? lost : paid;
    }
    friend bool operator==(const fight_outcomes&, const fight_outcomes&) = default;
};

} // namespace starspeed::games::combat
