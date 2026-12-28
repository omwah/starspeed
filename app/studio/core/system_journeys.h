#pragma once
// What the journeys between a game's star systems come to: how far, how many legs, the fuel a new
// game's ship burns and the days that go by; and what a change does to them.

#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"
#include "studio/core/system_file.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

struct journey_cost {
    int distance = 0; ///< in units of the chart
    int legs = 1;
    int fuel = 0;            ///< what a new game's ship burns
    std::optional<int> days; ///< none where the pack's numbers do not say how long a leg takes
};

/// The sums of one game, made once and asked as often as a view needs them.
class journey_sums {
public:
    /// `game` must last as long as this does.
    explicit journey_sums(const held_game& game);
    ~journey_sums();
    journey_sums(journey_sums&&) noexcept;
    journey_sums& operator=(journey_sums&&) noexcept;

    /// A journey as long as `distance` in the cluster `number`.
    journey_cost of(int number, int distance) const;
    /// Between two places of the chart.
    journey_cost between(int number, const std::array<int, 3>& a,
                         const std::array<int, 3>& b) const;
    /// The days a leg takes, as the pack's `numbers.lua` says (`days_a_leg = 2`).
    std::optional<int> days_a_leg() const;
    /// What a full tank holds, where the game has journeys paid for before they are made (none: it
    /// has not).
    std::optional<int> tank() const;

private:
    struct state;
    std::unique_ptr<state> state_;
};

/// Where a system is on the chart: across, down and up.
std::array<int, 3> position_of(const content::star_system& system);

/// Where a system at `at` goes along the line from `from` to be `distance` away: the place of whole
/// numbers nearest that line whose distance is the nearest to it, and one that `also` takes where
/// there is one. None where that is off the chart, or where the two are at one place.
std::optional<std::array<int, 3>> moved_to_distance(const std::array<int, 3>& at,
                                                    const std::array<int, 3>& from, int distance,
                                                    const std::function<bool(int)>& also);

/// What a change does to the fuel and the days of the journeys, a sentence for each of the two, and
/// one for each journey that a full tank no longer pays or pays again. (`journeys_changed` of
/// system_file.h tells the legs.)
std::vector<std::string> costs_changed(const held_game& before, const held_game& after);

/// Says in the answer what the move of the systems `moved` changes besides their places: the
/// journeys, and two systems at one place.
void tell_moves(data_edit& to, const held_game& before, const held_game& after,
                const std::vector<system_place>& moved);
/// Says which journeys a full tank no longer pays, where the change has made the tank smaller.
void tell_tank(data_edit& to, const held_game& before, const held_game& after);

} // namespace starspeed::studio
