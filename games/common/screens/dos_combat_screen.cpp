#include "games/common/screens/dos_combat_screen.h"

#include "games/common/combat/dos_fight.h"

#include <memory>
#include <stdexcept>
#include <utility>

namespace starspeed::games::screens {

std::unique_ptr<combat::fight_sim> dos_combat_screen::make_fight(const assets& a, core::rng* rng) {
    return std::make_unique<combat::dos_fight>(fight_environment(a, rng));
}

dos_combat_screen::dos_combat_screen(assets a, core::shared_rng chance)
    : combat_screen(std::move(a), std::move(chance), make_fight) {
    start();
}

std::optional<std::uint64_t> dos_combat_screen::frames_made() const {
    return frames_made_;
}

namespace {
class dos_cockpits final : public cockpit_maker {
public:
    std::unique_ptr<combat_screen> make(combat_screen::assets a,
                                        core::shared_rng chance) const override {
        if (a.world_numbers.world == combat::fight_world::kind::wide)
            throw std::logic_error("the game flies no fight of the wide world");
        return std::make_unique<dos_combat_screen>(std::move(a), std::move(chance));
    }
};
} // namespace

std::unique_ptr<cockpit_maker> make_dos_cockpit_maker() {
    return std::make_unique<dos_cockpits>();
}

} // namespace starspeed::games::screens
