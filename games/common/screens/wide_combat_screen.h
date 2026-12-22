#pragma once

#include "games/common/combat/wide/wide_fight.h"
#include "games/common/screens/render_clock.h"
#include "games/common/screens/screens.h"

#include <cstdint>
#include <memory>
#include <optional>

namespace starspeed::games::screens {

/// The cockpit of a fight flown in the wide world (`combat::wide_fight`): what that world adds to
/// the cockpit (its minds, its scenery, its clock between the ticks, its blows) and how it is seen.
class wide_combat_screen final : public combat_screen {
public:
    /// (Throws `std::logic_error` where the species met has no rules for a wide fight.)
    explicit wide_combat_screen(assets a, core::shared_rng chance = {});

    compass_reading compass_reading_now() const override;
    std::optional<flight_path_place> flight_path_now() const override;
    void tell_docking(int what, int body) const override;
    bool hostile_near() const override;

    /// Where a view from outside draws body `index` now: a body that moved in the frame is drawn
    /// that much of the way from where it stood at the frame before (see `smoothed_places`); any
    /// other where it stands. The cockpit's own view (and a craft's or the turret's) draws it so
    /// too in a picture drawn between the ticks (`part` under 65536: a window that draws on the
    /// display's clock), and where it stands at a tick. None for a number outside the table.
    /// `part` is how far into the tick after the last the picture is drawn, in 65536ths (see
    /// `ui::screen_context::sub_tick`; 65536, the default: at the last tick).
    std::optional<combat::wide::vec> drawn_at(int index,
                                              std::int32_t part = render_clock::one) const;
    /// The same for the way body `index` is turned (its `facing`).
    std::optional<combat::wide::mat> drawn_attitude(int index,
                                                    std::int32_t part = render_clock::one) const;
    /// Where body `index` is drawn in the next picture drawn with `ctx`, whatever the view: under
    /// a page (the screen not updated in the game's last tick) too.
    std::optional<combat::wide::vec> drawn_in_picture(int index, const screen_context& ctx) const;

private:
    void place_scenery_bodies() override;
    void gunner_frame() override;
    void wingman_frame() override;
    void wingman_tug_frame() override;
    void track_forward_view() override;
    void next_window() override;
    void sync_window() override;
    void show_strikes() override;
    void draw_hit_effects(render::renderer& r, int eye,
                          const space3d::view_window& window) override;
    void draw_view_label(render::renderer& r, const content::font& big, int x, int y) override;
    std::optional<true_speed_reading> true_speed_now() const override;
    bool world_on_clock() const override;
    void note_frame_begins() override;
    void note_frame_ran() override;
    /// Whether the blows are shown now: the fight keeps them, the pack has effects, and the
    /// player has not switched them off in the settings.
    bool hit_effects_shown() const;
    /// The fight: in the wide world, which the species met must fly.
    static std::unique_ptr<combat::fight_sim> make_fight(const assets& a, core::rng* rng);
};

} // namespace starspeed::games::screens
