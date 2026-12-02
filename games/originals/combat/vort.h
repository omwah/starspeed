#pragma once

#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"
#include "games/originals/combat/original_species.h"

#include <array>

namespace starspeed::games::combat {

/// Enemy species 18 (the Vort): small fighters that dive at the player, break away to
/// one side and shoot bolts at anything of another side that comes close, and slow gunships that
/// stop in front of the player and fire heavy unguided missiles.
class vort final : public enemy_species {
public:
    static constexpr int species = 18;
    enum role { fighter, gunship, roles };
    using stats_set = std::array<ship_stats, roles>;
    /// The stats the species is built with: those `book` names for its roles.
    static stats_set standard_stats(const stats_book& book = original_stats_book()) {
        return {{book.at("vort", "fighter"), book.at("vort", "gunship")}};
    }
    explicit vort(const stats_set& stats = standard_stats()) : stats_(stats) {}
    int number() const override { return species; }
    void spawn_encounter(world& w, int level, int stage = 0) const override;
    void think(world& w, int index, const senses& s) const override;

    int spawn_fighter(world& w, std::int16_t x, std::int16_t y, std::int16_t z) const;
    int spawn_gunship(world& w, std::int16_t x, std::int16_t y, std::int16_t z,
                      std::uint16_t heading) const;

private:
    stats_set stats_;
    void think_fighter(world& w, int index) const;
    void think_gunship(world& w, int index, const senses& s) const;
};

} // namespace starspeed::games::combat
