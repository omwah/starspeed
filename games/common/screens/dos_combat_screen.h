#pragma once

#include "games/common/screens/cockpit_maker.h"
#include "games/common/screens/screens.h"

#include <cstdint>
#include <memory>
#include <optional>

namespace starspeed::games::screens {

/// The cockpit of a fight of the original games' world (`combat::dos_fight`): how that world is
/// flown and seen, as the original games fly and draw it.
class dos_combat_screen final : public combat_screen {
public:
    explicit dos_combat_screen(assets a, core::shared_rng chance = {});

    /// The frames made so far, the frames of the fight and of the ship breaking up
    /// (`ui::screen::frames_made`).
    std::optional<std::uint64_t> frames_made() const override;

private:
    /// The fight: in the original games' world.
    static std::unique_ptr<combat::fight_sim> make_fight(const assets& a, core::rng* rng);
};

/// What makes the cockpits of a game that flies the original games' world only. A fight whose
/// assets ask for the wide world is refused (`std::logic_error`).
std::unique_ptr<cockpit_maker> make_dos_cockpit_maker();

} // namespace starspeed::games::screens
