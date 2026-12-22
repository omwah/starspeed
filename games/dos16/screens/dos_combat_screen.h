#pragma once

#include "games/common/screens/cockpit_maker.h"
#include "games/common/screens/screens.h"
#include "games/dos16/combat/world.h"
#include "games/dos16/screens/fight_view.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace starspeed::games::screens {

/// The cockpit of a fight of the original games' world (`combat::dos_fight`): how that world is
/// flown and seen, as the original games fly and draw it.
class dos_combat_screen final : public combat_screen {
public:
    explicit dos_combat_screen(assets a, core::shared_rng chance = {});

    /// The frames made so far, the frames of the fight and of the ship breaking up
    /// (`ui::screen::frames_made`).
    std::optional<std::uint64_t> frames_made() const override;
    /// The original games' world.
    const combat::world& world() const;
    const std::vector<flight::sky::mark>& drawn_stars() const override { return sky_marks_; }
    const std::vector<flight::dust::speck>& drawn_dust() const override { return dust_specks_; }

private:
    combat::world& dos_world();
    /// (While the original games' models are drawn by the GPU: their presentation says.)
    bool cockpit_over_meshes() const override;
    /// (The original games' ships go at their engines' power.)
    int speed_percent() const override { return 100; }
    controls::flight_situation situation() const override;
    void steer() override;
    void move_flown() override;
    void move_dust(bool glide) override;
    void draw_sky_of_world(const flight::attitude& look, flight::dust& dust, int left, int top,
                           int w, int h, int focal) override;
    void draw_objects_into(std::uint8_t* pixels, int stride, int eye, const flight::attitude& look,
                           const space3d::view_window& window) override;
    void draw_radar_contacts(flight::radar_canvas& canvas, int eye) override;
    void draw_target_bracket(render::renderer& r, const render::view& window, int cx,
                             int cy) override;
    /// What this game frame shows from the eye: taken when the frame has run (see `look_from`).
    struct view_of_frame {
        int eye = -1;
        std::vector<seen_object> seen;
        std::vector<beam_shape> beams;
        bool glare = false; ///< a ray did its harm: the whole view flares
        std::optional<beam_shape> ray;
    };
    view_of_frame view_;
    int frame_view_eye() const override { return view_.eye; }
    void take_frame_view(const scene_eye& from) override;
    shown_target target_now(bool settled) override;
    /// What the view of `eye` holds in this frame. Taking it counts down the flashes of the ships
    /// hit and steps the explosions on; with `rays`, a ray's shape is drawn from the game's random
    /// numbers.
    view_of_frame look_out(combat::world& world, const scene_eye& eye, bool rays);
    /// The stars and the specks the last view placed.
    std::vector<flight::sky::mark> sky_marks_;
    std::vector<flight::dust::speck> dust_specks_;
    /// The fight: in the original games' world.
    static std::unique_ptr<combat::fight_sim> make_fight(const assets& a, core::rng* rng);
};

/// What makes the cockpits of a game that flies the original games' world only. A fight whose
/// assets ask for the wide world is refused (`std::logic_error`).
std::unique_ptr<cockpit_maker> make_dos_cockpit_maker();

} // namespace starspeed::games::screens
