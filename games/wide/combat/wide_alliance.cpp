#include "games/wide/combat/wide_alliance.h"

#include "games/wide/combat/wide_species.h"
#include "games/wide/combat/wide_world.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::combat {

namespace {

class alliance final : public wide_enemy_species {
public:
    alliance(std::vector<placed_species> species, std::size_t speaks)
        : species_(std::move(species)), speaks_(speaks) {}

    int number() const override { return species_[speaks_].rules->number(); }

    // (A fight of placed ships has no sizes of fleet: only `place_wide` of each is called.)
    void spawn_wide(wide::wide_world& w, int, int) const override {
        for (std::size_t i = 0; i < species_.size(); ++i) {
            wide_rules_of(*species_[i].rules).place_wide(w, species_[i].ships);
            take_models(w, i);
        }
    }

    void think_wide(wide::wide_world& w, int index, const senses& s) const override {
        const int owner = w.bodies[static_cast<std::size_t>(index)].owner;
        for (std::size_t i = 0; i < species_.size(); ++i)
            if (species_[i].rules->number() == owner) {
                w.thinking = owner;
                wide_rules_of(*species_[i].rules).think_wide(w, index, s);
                w.thinking = 0;
                take_models(w, i);
                return;
            }
    }

    void before_remove_wide(wide::wide_world& w, int index) const override {
        const int owner = w.bodies[static_cast<std::size_t>(index)].owner & 0x7F;
        for (const auto& one : species_)
            if (one.rules->number() == owner)
                wide_rules_of(*one.rules).before_remove_wide(w, index);
    }

private:
    /// Which file of models the ships of `species_[i]` are drawn from: a script names a model of
    /// its own fleet as file 1, which is the speaker's.
    int file_of(std::size_t i) const {
        if (i == speaks_)
            return 1;
        return 2 + static_cast<int>(i < speaks_ ? i : i - 1);
    }

    void take_models(wide::wide_world& w, std::size_t i) const {
        const int file = file_of(i);
        if (file == 1)
            return;
        const int owner = species_[i].rules->number();
        for (int k = 2; k < w.count; ++k) {
            auto& body = w.bodies[static_cast<std::size_t>(k)];
            if (body.category >= 3 && body.category <= 7 && (body.owner & 0x7F) == owner &&
                (body.model >> 8) == 1)
                body.model = static_cast<std::uint16_t>(file << 8 | (body.model & 0xFF));
        }
    }

    std::vector<placed_species> species_;
    std::size_t speaks_;
};

} // namespace

std::shared_ptr<const enemy_species> make_alliance(std::vector<placed_species> species,
                                                   std::size_t speaks) {
    if (speaks >= species.size())
        return nullptr;
    for (const auto& one : species) {
        const auto* const rules = one.rules ? one.rules->wide() : nullptr;
        if (!rules || !rules->places())
            return nullptr;
        for (const auto& ship : one.ships)
            if (std::ranges::find(rules->kinds(), ship.kind, &fleet_kind::name) ==
                rules->kinds().end())
                return nullptr;
    }
    return std::make_shared<alliance>(std::move(species), speaks);
}

} // namespace starspeed::games::combat
