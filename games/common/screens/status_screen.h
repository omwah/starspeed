#pragma once

#include "core/rng.h"
#include "games/common/screens/chart_view.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/screens.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// The cluster's status page (the C key of the cockpit): over the cockpit's view, how many of each
/// resource the ship has found of the goal and the planets settled, the races the player has treaties
/// with and the races gone, the time the expedition has taken, the cargo and the rating.
class status_screen final : public screen {
public:
    /// The game's random numbers, which the shading of the planet is drawn from (once: the page keeps them).
    void draw_from(core::shared_rng chance) { chance_ = std::move(chance); }
    /// What the page tells, taken from the world when it is opened.
    struct data {
        std::array<int, 4> found{}; ///< radioactives, water, organics and metals mined
        int goal = 0;               ///< what the cluster asks of each
        int colonies = 0;           ///< planets settled
        std::vector<std::string> treaties, eliminated; ///< race names
        int time = 0;               ///< the score, in the unit the page counts months from
        int pods = 0;               ///< mining pods left
        std::vector<std::string> carried; ///< what else is carried (a line each, under the pods)
        /// With nine or more races gone the names are cut to five letters and set in two columns.
        bool two_columns = false;
        int rating = 0;             ///< the performance, in hundredths
        /// When the goals are met, a page of these lines follows the first key.
        std::vector<std::string> congratulation;
        /// Called when the congratulation page has been read (the colony ship follows from then on).
        std::function<void()> congratulated;
    };
    struct assets {
        cockpit_panel::assets cockpit;
        content::palette palette;
        std::shared_ptr<const flight::flight_math> math;
        content::font font;
        /// The page's words, in the program's order (" PLANET", "S", "NO", "COLONY", "PLANET",
        /// the four labels, "TREATIES", "ELIMINATED", "TIME", " MONTHS", "CARGO", "(a line of the game)", "S",
        /// "(a line of the game)", "(a line of the game)", "%", "/").
        std::vector<std::string> words;
        std::array<content::image, 4> icons; ///< the four resources' pictures
    };
    status_screen(assets a, data d, int fuel, int missiles, const combat::ship_systems* ship);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    bool captures_mouse() const override { return true; }

private:
    std::string word(std::size_t i) const;
    assets assets_;
    data data_;
    core::shared_rng chance_;
    std::vector<int> shade_; ///< the numbers the planet was first shaded with
    int fuel_, missiles_;
    std::unique_ptr<cockpit_panel> panel_;
    int ticks_ = 0;
    bool congratulating_ = false; ///< the second page is up
};

} // namespace starspeed::games::screens
