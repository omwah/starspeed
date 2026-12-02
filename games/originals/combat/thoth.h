#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 22 (Hyperspeed's Thoth): a turning carrier and a slow cruiser, each with a part
/// that keeps one of its lights going; the cruiser sends out up to four fighters, which fight with
/// a bolt gun and, once the fight is running, make for the cruiser again.
class thoth final : public enemy_species {
public:
    static constexpr int species = 22;
    enum role { carrier_ship, cruiser_ship, fighter_ship, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("thoth", "carrier"), book.at("thoth", "cruiser"),
                 book.at("thoth", "fighter")}};
    }
    explicit thoth(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    /// A fighter at (x, y, z) with `heading`; counts it among those sent out. @return its index.
    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                      std::uint16_t heading) const;

private:
    stats_set stats_;
    void think_capital(world& w, int index) const;
    void think_fighter(world& w, int index) const;
};

} // namespace starspeed::games::combat
