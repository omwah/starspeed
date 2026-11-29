#pragma once
// The enemy species' rules by name: what builds each one. A module (or a mod) adds or replaces a species by
// registering a maker under a name.
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::combat {

class species_makers {
public:
    /// Builds a species' rules, its ships with the numbers of the stats book it is given.
    using maker = std::function<std::shared_ptr<const enemy_species>(const stats_book&)>;

    /// Registers (or replaces) the maker of this name.
    void add(std::string name, maker make) { makers_[std::move(name)] = std::move(make); }

    bool has(std::string_view name) const { return makers_.find(name) != makers_.end(); }

    /// The maker of this name (empty: none).
    maker find(std::string_view name) const {
        const auto it = makers_.find(name);
        return it == makers_.end() ? maker{} : it->second;
    }

    /// The rules the maker of this name builds, or null when there is none.
    std::shared_ptr<const enemy_species> make(std::string_view name,
                                              const stats_book& book = stats_book::shipped()) const {
        const auto it = makers_.find(name);
        return it == makers_.end() ? nullptr : it->second(book);
    }

    /// The registered names, sorted.
    std::vector<std::string> names() const {
        std::vector<std::string> out;
        for (const auto& [name, make] : makers_) out.push_back(name);
        return out;
    }

    /// The species that need nothing but their code. The five that are built from the player's data files are added
    /// by the game that has read them.
    static const species_makers& shipped();

    /// Whether the name is of one of those five.
    static bool is_built_from_files(std::string_view name) {
        return name == "brood" || name == "automata" || name == "vitagen" || name == "trajan" || name == "moonchi";
    }

private:
    std::map<std::string, maker, std::less<>> makers_;
};

/// The name of the maker that builds the original's species of this number (empty: no species fights under it).
std::string_view original_fight(int number);

} // namespace starspeed::games::combat
