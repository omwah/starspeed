#pragma once
// The enemy races by number: what builds each one's rules. A game asks for a race here instead of naming its
// class, and a game (or a mod) adds or replaces a race by registering its own maker.
#include "games/common/combat/enemy_race.h"
#include "games/common/combat/ship_stats.h"

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace starspeed::games::combat {

class race_registry {
public:
    using maker = std::function<std::shared_ptr<const enemy_race>()>;

    /// Registers (or replaces) the race with this number.
    void add(int number, maker make) { makers_[number] = std::move(make); }

    /// The rules of the race, or null when none is registered under that number.
    std::shared_ptr<const enemy_race> make(int number) const {
        const auto it = makers_.find(number);
        return it == makers_.end() ? nullptr : it->second();
    }

    bool has(int number) const { return makers_.contains(number); }

    /// The registered race numbers, ascending.
    std::vector<int> numbers() const {
        std::vector<int> out;
        for (const auto& [number, make] : makers_) out.push_back(number);
        return out;
    }

    /// The races that need nothing but their code. The two that are built from the player's data
    /// files (the first race's fleets and the automata) are added by the game.
    /// Their ships are built with the stats of `book`.
    static race_registry standard(const stats_book& book = stats_book::shipped());

private:
    std::map<int, maker> makers_;
};

} // namespace starspeed::games::combat
