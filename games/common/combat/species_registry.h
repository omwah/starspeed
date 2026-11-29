#pragma once
// The enemy species by number: what builds each one's rules. A game asks for a species here instead of naming its
// class, and a game (or a mod) adds or replaces a species by registering its own maker.
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace starspeed::games::combat {

class species_registry {
public:
    using maker = std::function<std::shared_ptr<const enemy_species>()>;

    /// Registers (or replaces) the species with this number.
    void add(int number, maker make) { makers_[number] = std::move(make); }

    /// The rules of the species, or null when none is registered under that number.
    std::shared_ptr<const enemy_species> make(int number) const {
        const auto it = makers_.find(number);
        return it == makers_.end() ? nullptr : it->second();
    }

    bool has(int number) const { return makers_.contains(number); }

    /// The registered species numbers, ascending.
    std::vector<int> numbers() const {
        std::vector<int> out;
        for (const auto& [number, make] : makers_) out.push_back(number);
        return out;
    }

    /// The species that need nothing but their code. The two that are built from the player's data
    /// files (the first species' fleets and the automata) are added by the game.
    /// Their ships are built with the stats of `book`.
    static species_registry standard(const stats_book& book = stats_book::shipped());

private:
    std::map<int, maker> makers_;
};

} // namespace starspeed::games::combat
