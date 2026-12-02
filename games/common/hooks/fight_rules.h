#pragma once
#include "core/bytes.h"
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/common/combat/species_makers.h"
#include "games/common/hooks/ids.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>

namespace starspeed::games::hooks {

struct species_traits;

/// What the loaded game has for building a species' rules.
struct fight_data {
    const combat::stats_book& stats;       ///< the ships' numbers, mods' changes over the program's
    /// The numbers the player's data files give the species built from them, by the name of the
    /// maker that builds each one.
    const std::map<std::string, core::byte_vector>& files;
    /// What the game's data says of a species (null: unknown).
    std::function<const species_traits*(species_number)> traits;
};

/// Which rules fight for a species. The campaign asks the service; the common module provides one
/// that looks the maker the species' traits name up among the registered ones. Not settled yet.
class fight_rules {
public:
    virtual ~fight_rules() = default;

    /// The rules of the species of this number, or null when none fights under it. Draws nothing.
    virtual std::shared_ptr<const combat::enemy_species> species(species_number number,
                                                                 const fight_data& data) const = 0;
};

/// The base of a decorator: whatever is not overridden is asked of the rules underneath.
class fight_rules_forward : public fight_rules {
public:
    /// `next` must not be null.
    explicit fight_rules_forward(std::unique_ptr<fight_rules> next) : next_(std::move(next)) {}

    std::shared_ptr<const combat::enemy_species> species(species_number number, const fight_data& data) const override {
        return next_->species(number, data);
    }

protected:
    /// The rules underneath.
    fight_rules& base() const { return *next_; }

private:
    std::unique_ptr<fight_rules> next_;
};

} // namespace starspeed::games::hooks
