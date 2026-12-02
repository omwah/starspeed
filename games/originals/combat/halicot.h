#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 14 (the Halicot): fast, fragile fighters that dive, break away and shoot
/// bolts when close, and (at levels 0 and 1) a carrier with a part riding on it that stands still
/// and fires bolts at whatever of the player's craft is nearest. They go for the player's
/// missiles, kamikazes and fighters when those are closer.
class halicot final : public enemy_species {
public:
    static constexpr int species = 14;
    enum role { fighter, carrier, carrier_part, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("halicot", "fighter"), book.at("halicot", "carrier"),
                 book.at("halicot", "carrier_part")}};
    }
    explicit halicot(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_carrier(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_carrier(world& w, int index) const;
};

} // namespace starspeed::games::combat
