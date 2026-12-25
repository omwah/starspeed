#pragma once

#include "games/common/flight/attitude.h"
#include "games/common/space3d/matrix.h"
#include "games/wide/combat/wide_world.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

/// The wide world as the combat screen sees a fight: every `fight_sim` call forwarded to a
/// `wide_world`, the table read as copies with 16-bit angles from the attitudes, and what only a
/// wide fight can say (exact offsets, the camera from the attitude, the flown craft's turns).
namespace starspeed::games::combat {

class wide_fight final : public fight_sim {
public:
    wide_fight(environment env, fight_world numbers) : w_(env, numbers) {}

    /// The world itself, for the parts of the screen that draw from it.
    wide::wide_world& world_ref() { return w_; }
    const wide::wide_world& world_ref() const { return w_; }

    std::unique_ptr<fight_sim> clone() const override;
    wide_fight* wide() override { return this; }
    const wide_fight* wide() const override { return this; }

    void begin(const fight_setup& setup, const enemy_species* species) override;
    void place_player(const std::array<int, 3>& at, std::uint16_t heading,
                      std::uint16_t pitch) override;

    int count() const override { return w_.count; }
    int capacity() const override { return w_.capacity(); }
    sim_object at(int index) const override;
    sim_aim aim(int from, int to) const override;
    sim_aim aim_from_eye(int from, int to) const override;
    sighting in_sight(int eye) const override { return w_.in_sight(eye); }
    int next_target(int current, const fight_traits& traits, int species) const override {
        return w_.next_target(current, traits, species);
    }
    bool target_held(const fight_traits& traits, int species) const override {
        return w_.target_held(traits, species);
    }
    std::span<const int> unguided() const override { return w_.unguided; }
    fight_status status() const override;

    int viewpoint() const override { return w_.viewpoint; }
    void set_viewpoint(int index) override { w_.viewpoint = index; }
    void set_speed(int index, int speed) override;
    void set_top_speed(int index, int top) override;
    void face(int index, std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll) override {
        w_.face(index, heading, pitch, roll);
    }
    void to_origin(int index) override { w_.to_origin(index); }
    int matching_speed(int craft, int target) const override {
        return w_.matching_speed(craft, target);
    }

    void step(const frame_input& in, const enemy_species* species) override {
        w_.step(in, species);
    }
    void clear_lights() override { w_.clear_lights(); }
    std::span<const event> events() const override { return w_.events; }
    void clear_events() override { w_.events.clear(); }
    std::span<const impact> impacts() const override { return w_.impacts; }
    void clear_impacts() override { w_.impacts.clear(); }
    std::span<const strike> strikes() const override { return w_.strikes; }
    void clear_strikes() override { w_.strikes.clear(); }

    bool weapon_chosen(int weapon) override { return w_.weapon_chosen(weapon); }
    int fire_main_gun(int damage) override { return w_.fire_main_gun(damage); }
    void fire_cannon(int index, int side, int range, bool heavy) override {
        w_.fire_cannon(index, side, range, heavy);
    }
    void fire_blasters(int index, int count, int range) override {
        w_.fire_blasters(index, count, range);
    }
    int launch_missile(int type, int target) override { return w_.launch_missile(type, target); }
    int launch_pod() override { return w_.launch_pod(); }
    int launch_probe() override { return w_.launch_probe(); }
    bool give_up(int craft) override { return w_.give_up(craft); }
    int recall(int craft) override { return w_.recall(craft); }
    int surrender() override { return w_.surrender(); }
    int take_back_unguided(std::array<int, weapon_stats::types>* by_type) override {
        return w_.take_back_unguided(by_type);
    }
    void absorb(int amount) override { w_.absorbed += amount; }

    std::uint64_t hash() const override { return w_.hash(); }

    // ---- what only a wide fight has -------------------------------------------------------

    /// This frame's turn of the flown craft (what the controls asked, as `flight::turn` takes
    /// it): the world applies it in the frame's parts together with the craft's own turns, and
    /// forgets it. A positive yaw turns right, a positive pitch up, a positive roll rolls as
    /// `flight::turn` rolls.
    void steer_flown(const flight::turn_rates& rates);

    /// Where the body at `eye` points, as the screen keeps what it flies: the three 16-bit angles
    /// and the attitude's matrix in Q15 as `flight::matrix_from_angles` makes it.
    flight::attitude look(int eye) const;
    /// The camera of `eye`, as `combat_screen::view_of` makes it from the angles (Q15), turned
    /// about for a craft pitched over backwards.
    space3d::mat3 camera(int eye) const;
    /// The camera of `eye` in the form `flight::project_point` takes.
    flight::matrix projection(int eye) const;
    /// Where the body `to` is from the eye of `eye` (whole units, floored; exact, no wrap).
    std::array<std::int32_t, 3> from_eye(int eye, int to) const;

    /// Looks out of a window of the ship, or no longer: what `view_camera`, `view_projection` and
    /// `view_from_eye` give for the ship (eye 0) is then from the window's place and way, turned
    /// with the ship. Only what is drawn follows it: the fight, its hash and the readings (the
    /// radar, the compass, the sights) keep the ship's own eye and camera, and so does any other
    /// body's view. A window whose `viewer` is another body moves that body's view instead (from
    /// its centre, turned with it), and the ship's is its own.
    void set_view_window(const wide::view_window& window) { w_.window = window; }
    void clear_view_window() { w_.window.reset(); }
    const std::optional<wide::view_window>& view_window() const { return w_.window; }
    /// Looks from a free eye (`wide::free_eye`: a place outside every ship and a full attitude),
    /// or no longer. While it is set, what `view_camera`, `view_projection` and `view_from_eye`
    /// give for the body it names (`viewer`: the ship, 0, or the craft flown; the turret's view is
    /// the view 1, so an eye for the turret has `viewer` 1, and an eye of viewer 0 is not used
    /// while the turret is flown) is from the eye's place and
    /// way, in place of the body's own eye or the ship's window, and the drawing shows
    /// the viewer's own body from outside, read-only (`look_from_wide`, `beams_wide` and
    /// `ray_shape_wide` take it from here). It is render-only as a window is: the fight, its
    /// hash and the readings keep the ship's own eye, and so does every other body's view. It may
    /// be set again as often as the eye moves; with it cleared everything is drawn as it was
    /// without one. `wide_world::eye_beside` and `aimed_eye` make one.
    void set_free_eye(const wide::free_eye& eye) { w_.camera = eye; }
    void clear_free_eye() { w_.camera.reset(), w_.camera_flash = 0; }
    const std::optional<wide::free_eye>& free_eye() const { return w_.camera; }
    /// Has the view from the free eye show a blow on the body it is the view of: `flash` as a
    /// body's own (above 0 its hull bright, below 0 its shield as boxes), counted down by the
    /// drawing. Nothing counts a body's own `flash` down from its own eye, so it cannot be shown
    /// as it stands. Render-only, as the eye is.
    void show_viewer_flash(std::int8_t flash) { w_.camera_flash = flash; }
    std::int8_t viewer_flash() const { return w_.camera_flash; }
    /// Whether the view of `eye` is from the free eye.
    bool eye_is_free(int eye) const { return w_.view_is_free(eye); }
    /// Whether the view of `eye` is from anywhere but its body's own eye (the free eye, or the
    /// window): then the way the ship goes, and what is in front of it, is not the middle of the
    /// view.
    bool view_is_moved(int eye) const { return w_.view_is_moved(eye); }
    /// `camera`, `projection` and `from_eye` for the view that is drawn (the same as they are
    /// when there is no window or free eye).
    space3d::mat3 view_camera(int eye) const;
    /// The attitude `view_camera` is made from (by `camera_of`): turned about for a craft pitched
    /// over backwards.
    wide::mat view_camera_facing(int eye) const;
    flight::matrix view_projection(int eye) const;
    std::array<std::int32_t, 3> view_from_eye(int eye, int to) const;
    /// What `view_from_eye` leaves out: the part of a unit (0 to 255 fine units, 256 to a unit)
    /// past each of its whole units, so that the whole units and these give the offset exactly
    /// (0 on an axis whose whole units were held to 32 bits). For drawing between the ticks.
    std::array<std::int32_t, 3> view_from_eye_part(int eye, int to) const;
    /// A direction in the ship's own axes (right, ahead, up), given in the axes of the window the
    /// view looks out of (the same where there is none): what is to the ship's right is at the left
    /// of the view out of the aft window, and ahead of it out of the one that looks right. For
    /// what the view feels of a blow, which is felt in the ship's axes and shown in the view's.
    std::array<std::int32_t, 3> in_view(const std::array<std::int32_t, 3>& ship_axes) const;
    /// The offset from `from` to `to` in whole units (exact; no wrap).
    std::array<std::int32_t, 3> offset(int from, int to) const { return w_.offset(from, to); }
    /// The units the body moved in the last frame, per axis (what the dust follows).
    std::array<std::int32_t, 3> moved(int index) const { return w_.moved(index); }
    /// The body a ray is drawn from this frame, if any.
    std::optional<int> ray() const { return w_.ray; }
    /// Whether the ray of this frame struck the ship flown (the glare).
    bool ray_struck() const { return w_.ray == wide::wide_world::ray_struck; }

private:
    std::array<std::int32_t, 3> from_place(const wide::vec& from, int to) const;
    /// The attitude the camera of `eye` is made from (`camera`'s): turned about for a craft
    /// pitched over backwards.
    wide::mat camera_facing(int eye) const;
    wide::wide_world w_;
};

/// The attitude `m` as the camera that `combat_screen::view_of` makes from the same angles (Q15,
/// each element rounded to nearest).
space3d::mat3 camera_of(const wide::mat& m);
/// The attitude `m` as the matrix `flight::project_point` takes (what
/// `flight::matrix_from_angles(heading, -pitch, -roll)` makes for the same angles).
flight::matrix projection_of(const wide::mat& m);
/// The attitude `m` as the matrix `flight::matrix_from_angles(heading, pitch, roll)` makes.
flight::matrix flown_of(const wide::mat& m);
/// The attitude `m` of a thing drawn, as `space3d::object_orientation` makes it from the same
/// angles (Q15).
space3d::mat3 orientation_of(const wide::mat& m);

} // namespace starspeed::games::combat
