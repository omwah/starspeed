#pragma once

#include "games/common/combat/wide/wide_fight.h"
#include "games/common/screens/render_clock.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/wide_view_painter.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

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
    /// The bursts shown of the ship as it breaks up.
    const burst_effects& death_bursts() const { return death_burst_; }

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
    const std::vector<flight::sky::mark>& drawn_stars() const override {
        return wide_view_.drawn_stars();
    }
    const std::vector<flight::dust::speck>& drawn_dust() const override {
        return wide_view_.drawn_dust();
    }
    /// What the last view drew (the bodies, the sky and the scenery), each as it was placed and
    /// turned (for tests).
    const std::vector<seen_wide>& drawn_things() const { return wide_view_.drawn_things(); }
    /// What the radar marks seen from `eye` (the bodies of the fight's table but the viewer's own,
    /// and where the radar marks bodies, those of the system), as `draw_radar` puts them on the
    /// field.
    std::vector<flight::radar::contact_wide> radar_marks(int eye) const;

private:
    // How the wide world is flown and seen (in combat_screen_wide.cpp).
    controls::flight_situation situation() const override;
    /// Gives the wide view's painter what it draws the fight with.
    void bind_view() override;
    void steer() override;
    void move_flown() override;
    void move_dust(bool glide) override;
    /// `trail_of` over `trail_per` is how many frames' length the dust's trails have of the move.
    void move_dust_wide(bool glide, int trail_of, int trail_per) override;
    void draw_sky_of_world(const flight::attitude& look, flight::dust& dust, int left, int top,
                           int w, int h, int focal) override;
    view_of_frame look_out_now(const scene_eye& from) override;
    /// `advance` false looks without counting anything down in the fight (see `look_from_wide`).
    view_of_frame look_out_wide(combat::wide_fight& fight, const scene_eye& eye, bool rays,
                                bool advance = true);
    void keep_frames_lights(view_of_frame& now) const;
    void draw_objects_into(std::uint8_t* pixels, int stride, int eye, const flight::attitude& look,
                           const space3d::view_window& window) override;
    void draw_radar_contacts(flight::radar_canvas& canvas, int eye) override;
    void draw_target_bracket(render::renderer& r, const render::view& window, int cx,
                             int cy) override;
    void draw_turret_mark(render::renderer& r, const render::view& window,
                          const space3d::view_window& scene, int focal) override;
    /// The layout's own mark (or arrow) on the chosen target, as the view of `eye` through
    /// `scene` with the focal length `focal` has it, drawn in `window`.
    void draw_target_mark_wide(render::renderer& r, const render::view& window, int eye,
                               const space3d::view_window& scene, int focal);
    std::array<std::int32_t, 3> target_from_view_wide(int eye) const;
    std::optional<present::seen_extent> target_extent_wide(int eye,
                                                           const space3d::view_window& scene) const;
    shown_target target_now(bool settled) override;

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
    int speed_percent() const override;
    bool thrust_fight() const override;
    void turn_percent_set(int percent) override;
    void drive_percent_set(int percent) override;
    bool world_blows_shake() const override;
    bool has_attitude_hold() const override;
    int thruster_use() const override;
    bool seen_from_free_eye() const override;
    std::array<std::int32_t, 3>
    felt_in_view(const std::array<std::int32_t, 3>& ship_axes) const override;
    bool mark_under_sight() const override;
    void clock_ticks() override;
    void stepped() override;
    std::string docked_line(int body) const override;
    void explosion_begins() override;
    void death_bursts_step() override;
    void draw_death(render::renderer& r, const space3d::view_window& window) const override;
    void draw_view(screen_context& ctx) override;
    /// Whether the blows are shown now: the fight keeps them, the pack has effects, and the
    /// player has not switched them off in the settings.
    bool hit_effects_shown() const;
    /// The fight: in the wide world, which the species met must fly.
    static std::unique_ptr<combat::fight_sim> make_fight(const assets& a, core::rng* rng);
    /// Draws the view of the fight (with `painter_` and `compositor_`).
    wide_view_painter wide_view_;
};

} // namespace starspeed::games::screens
