#pragma once

#include "games/common/screens/cockpit_maker.h"
#include "games/common/screens/screens.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/screens/blow_art.h"
#include "games/wide/screens/burst_effects.h"
#include "games/wide/screens/cinematic_camera.h"
#include "games/wide/screens/fight_view_wide.h"
#include "games/wide/screens/film_camera.h"
#include "games/wide/screens/flight_moves.h"
#include "games/wide/screens/flight_particles.h"
#include "games/wide/screens/free_camera.h"
#include "games/wide/screens/hit_effects.h"
#include "games/wide/screens/hull_cover.h"
#include "games/wide/screens/outside_view.h"
#include "games/wide/screens/render_clock.h"
#include "games/wide/screens/smoothed_places.h"
#include "games/wide/screens/view_banner.h"
#include "games/wide/screens/view_lights.h"
#include "games/wide/screens/wide_view_painter.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// The cockpit of a fight flown in the wide world (`combat::wide_fight`): what that world adds to
/// the cockpit (its minds, its scenery, its clock between the ticks, its blows) and how it is seen.
class wide_combat_screen final : public combat_screen, public filmable {
public:
    bool dock_now(const assets::held_port& port) override;
    model_answer order_model(const model_order& order) override;
    /// (Throws `std::logic_error` where the species met has no rules for a wide fight.)
    explicit wide_combat_screen(assets a, core::shared_rng chance = {});

    compass_reading compass_reading_now() const override;
    std::optional<flight_path_place> flight_path_now() const override;
    void tell_docking(int what, int body, int port) const override;
    /// A hostile ship is within the radar's longest range (what keeps the shots away).
    bool hostile_near() const;
    // ---- the cinematic views ---------------------------------------------------------------
    //
    // A cinematic view is a camera outside what is flown (`cinematic_layout`): the screen puts the
    // wide fight's free eye where the view's camera is, each tick, and draws the world from there
    // over the whole screen with the view's field of view and nothing else (no cockpit, sight,
    // label, readout or message). It is drawing only: the fight and its hash are as they are
    // without it. A view the pilot picks (`next_cinematic`, the cinematic key) leaves the flying
    // and fighting keys unheard when it is a look-only view (its `mode` `look`, or `player` with
    // the player's choice `look`); a view shown by itself (`show_cinematic` with `automatic`) is
    // ended by the first flying or fighting key, which also acts. The turret's, the craft's and the
    // window keys (Space, V) end the view and then do what they always do; so does a change of what
    // is flown (a craft launched, lost or recalled) and everything that takes the cockpit over (the
    // drive, a meeting, the pod). The pause menu, the chart and the other pages go over the view
    // and leave it as it was.

    /// The views the cinematic key goes through from what is flown now, as indices into the
    /// layout's views, in the file's order: the views with `cycle` that are for the ship (when it
    /// is flown) or for the craft flown. Empty where the game has no views, the player has them
    /// off, the fight is not in the wide world or has no cockpit picture, or the turret is looked
    /// from.
    std::vector<int> cinematic_cycle() const override;
    /// The view shown now (an index into the layout's views), or -1: the ordinary view.
    int cinematic_shown() const override { return cinematic_now_; }
    /// The view shown was begun by `show_cinematic` with `automatic`.
    bool cinematic_automatic() const override { return cinematic_now_ >= 0 && cinematic_auto_; }
    /// A look-only view is shown: the flying and fighting keys do nothing.
    bool cinematic_looks_only() const override;
    /// Shows the view `index`, if it can be shown now (it is for what is flown, the fight allows
    /// views, the player has not turned them off, nothing has taken the cockpit over, the ship is
    /// not breaking up). `automatic` is a shot that comes by itself: a flying key ends it, and it
    /// is not shown when the player has turned automatic shots off. Returns whether it is shown.
    bool show_cinematic(int index, bool automatic = false) override;
    /// Back to the ordinary view (or what was flown). Does nothing where none is shown.
    void end_cinematic() override;
    /// What the cinematic key does: the first view of the cycle, then each next, then the ordinary
    /// view again after the last (and nothing where the cycle is empty).
    void next_cinematic() override;
    /// The eye of the camera of the view shown (none when no view is).
    std::optional<combat::wide::free_eye> cinematic_eye() const;
    // ---- the free camera and photo mode ------------------------------------------------------
    //
    // A game with cinematic views, with the player's "Free camera" on, has a free camera as the
    // last stop of the cinematic key, and photo mode in the Pause menu. Both look and do nothing
    // else: the free camera is a look-only view while the game runs, and in photo mode the fight
    // stands. Photo mode may step the frozen moment on: a copy of the fight is run, and leaving
    // photo mode throws the copy away, so the game goes on from where it was paused.

    /// The free camera is shown (flying, not in photo mode).
    bool free_camera_on() const { return free_on_; }
    /// Photo mode is up.
    bool photo_mode() const { return photo_; }
    /// The camera shown: photo mode's, or else the free camera.
    const free_camera& camera_shown() const { return photo_ ? photo_camera_ : free_; }
    bool view_outside() const override { return outside_now(); }
    bool shows_ringing_outside() const override { return free_on_ && !photo_; }
    void take_view_input(const input::input_state& in) override;
    bool photo_possible() const override;
    std::optional<ui::screen_action> hold_for_photo(screen_context& ctx) override;
    /// The picture of photo mode as it is saved: `per_unit` pixels to a unit, its meshes'
    /// edges smoothed.
    content::image photo_picture(screen_context& ctx, int per_unit);

    // ---- a recording filmed (see film_camera.h) -----------------------------------------------
    bool film_possible() const override;
    void film_start(free_camera& camera) override { start_free(camera); }
    void film_step(free_camera& camera, const free_camera_input& in) override;
    void film_show(const std::optional<film_shot>& shot) override { film_ = shot; }

    /// The name flashed over the view that has just come up (see `view_banner`).
    const view_banner& view_name_banner() const { return view_banner_; }
    /// A view from outside the ship is shown, or the cockpit's view of a wide fight (the ship's,
    /// a craft's or the turret's): it is drawn at the display's rate, between the ticks, on the
    /// render clock (see `world_on_clock`).
    bool moves_between_ticks() const override;
    /// The cockpit, and over it the docking readout where the ship is near a port.
    void draw(screen_context& ctx) override;

    // ---- the automatic shots ---------------------------------------------------------------
    //
    // A view's `auto` names the events that show it by itself: a craft launched (`launch`) or
    // taken back in (`recall_home`), the ship out of the drive in a system (`arrive`), docked
    // (`docked`) or lost (`destroyed`; `dock_approach` starts no shot: see below). An event noted
    // in a tick is answered at the end of that tick: the first view whose `auto` names it and
    // that is for what is flown shows for its seconds (whole seconds of the game's tick rate;
    // `docked`: as long as the ship stays docked), and then the view the pilot had comes back (or
    // the ordinary view). Only with the player's `automatic` choice on and the views not off. Not
    // while a hostile ship is within the radar's longest range (a loss is shown whatever is
    // near), not while another shot is shown (a loss replaces it), and one the pilot picked is
    // only covered, and comes back. It is drawing only: the fight and its hash are the same with
    // and without.
    //
    // The approach to a port is never shown by itself: the pilot picks it. Within a port's
    // `guide` the cinematic key goes first to the port's `camera` (else the first view whose
    // `auto` names `dock_approach`). So picked, it is flown through whatever its `mode`, and it
    // ends when the ship docks, goes off or a hostile ship comes near.
    /// `what` has happened (`body`: the scenery body a docking is at, where it matters).
    void note_cinematic_event(cinematic_event what, int body = -1) override;
    /// What the automatic shot shown is for (none: none is shown, or one begun by
    /// `show_cinematic`).
    std::optional<cinematic_event> cinematic_shot_event() const override;

    /// The bursts shown of the ship as it breaks up.
    const burst_effects& death_bursts() const { return death_burst_; }
    /// The particles the next picture of the view of `eye` has where nothing has moved since the
    /// last one drawn (for tests).
    std::vector<present::view_particle> particles_seen(int eye) const;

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

    /// A picture of what is outside now, as the flight stands, from `place` on the ship (`on`
    /// "ship") or on a body of the system's scenery ("sys.second"): what a room's windows show
    /// while the cockpit waits under it (see outside_view.h). Drawing only: the fight and its hash
    /// are as they were. None where there is no such body here, or no meshes are drawn.
    std::optional<content::image> outside_picture(std::string_view on, const outside_look& place);

private:
    /// What this game frame shows from the eye: taken when the frame has run (see
    /// `look_from_wide`).
    struct view_of_frame {
        int eye = -1;
        std::vector<seen_wide> wide_seen;
        std::vector<beam_shape> beams;
        bool glare = false; ///< a ray did its harm: the whole view flares
        std::optional<beam_shape> ray;
    };
    view_of_frame view_;
    // How the wide world is flown and seen (in combat_screen_wide.cpp).
    controls::flight_situation situation() const override;
    /// Gives the wide view's painter what it draws the fight with.
    void bind_view() override;
    void steer() override;
    void move_flown() override;
    void move_dust(bool glide) override;
    /// The same with trails `trail_of` over `trail_per` frames long (a camera moving at every tick
    /// moves it so).
    void move_dust_wide(bool glide, int trail_of, int trail_per);
    void draw_sky_of_world(const flight::attitude& look, flight::dust& dust, int left, int top,
                           int w, int h, int focal) override;
    /// `advance` false looks without counting anything down in the fight (see `look_from_wide`).
    view_of_frame look_out_wide(combat::wide_fight& fight, const scene_eye& eye, bool rays,
                                bool advance = true);
    void keep_frames_lights(view_of_frame& now) const;
    void draw_objects_into(std::uint8_t* pixels, int stride, int eye, const flight::attitude& look,
                           const space3d::view_window& window) override;
    void draw_radar_contacts(flight::radar_canvas& canvas, int eye) override;
    void draw_target_bracket(render::renderer& r, const render::view& window, int cx,
                             int cy) override;
    void turn_target_model(present::draw_object& model, std::uint16_t heading) const override;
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
    void before_step(combat::frame_input& in) override;
    /// A frame of the turret working by itself (`gunner_reach`, with the ship's mind part).
    void gunner_frame();
    /// A frame of a fighter craft flying by itself (`wingman_range`, with the ship's mind part).
    void wingman_frame();
    /// A frame of that mind holding the ship while the player flies a fighter
    /// (`wingman_tug_look`).
    void wingman_tug_frame();
    void track_forward_view() override;
    void next_window() override;
    bool looks_ahead() const override;
    void look_ahead() override;
    void sync_window() override;
    void show_strikes() override;
    void draw_hit_effects(render::renderer& r, int eye,
                          const space3d::view_window& window) override;
    void draw_view_label(render::renderer& r, const content::font& big, int x, int y) override;
    std::optional<true_speed_reading> true_speed_now() const override;
    void note_frame_begins() override;
    void note_frame_ran() override;
    int speed_percent() const override;
    bool thrust_fight() const override;
    void turn_percent_set(int percent) override;
    void drive_percent_set(int percent) override;
    bool world_blows_shake() const override;
    /// Whether the ship has an attitude hold to switch (a hold in the world's numbers).
    bool has_attitude_hold() const;
    int thruster_use() const override;
    void toggle_hold() override;
    void toggle_assist() override;
    bool assist_off() const override { return thrust_fight() && !assist_on_; }
    void ease_thrust_needle() override;
    int thrust_needle() const override { return thrust_needle_; }
    int window_shown() const override { return window_now_; }
    std::pair<int, int> impact_shake_offset() const override;
    void take_impact(int bits, const combat::impact* blow) override;
    void start_shake(int amplitude, int sign_x, int sign_y) override;
    void shake_ages() override;
    void scrape_ages() override;
    void explosion_shake() override;
    /// The player has the ship's attitude hold on (it is, at the start of each fight; Alt-H turns
    /// it off and on again for the rest of the fight, and it is not saved).
    bool hold_on_ = true;
    /// The player has the flight assist on (it is, at the start of each fight; Alt-B turns it off
    /// and on again for the rest of the fight, and it is not saved).
    bool assist_on_ = true;
    int thrust_needle_ = 0; ///< what the thrusters' dial shows: it rises with the use, eases back
    int window_now_ = -1;   ///< the window the view looks out of (-1: from the layout's eye)
    /// What is left of the shake a blow gave: `left` frames of `total`, from an amplitude of
    /// `amplitude` pixels; the signs follow the side the blow came from and `step` counts the
    /// frames so that the pattern moves on without any random number.
    struct impact_shake {
        int left = 0, total = 0, amplitude = 0, step = 0, sign_x = 1, sign_y = 1;
    };
    impact_shake impact_shake_;
    int scrape_gap_ = 0; ///< frames until a scrape may sound again
    bool seen_from_free_eye() const override;
    std::array<std::int32_t, 3>
    felt_in_view(const std::array<std::int32_t, 3>& ship_axes) const override;
    bool mark_under_sight() const override;
    void clock_ticks() override;
    void stepped() override;
    std::string docked_line(int body, int port) const override;
    std::optional<long long> distance_to_port(std::string_view port) const override;
    std::optional<assets::held_port> held_now() const override;
    bool release_port() override;
    std::optional<std::pair<std::string, std::string>> boarding_room() const override;
    /// Puts the ship in the port that held it in the cockpit before this one.
    void hold_as_before();
    void explosion_begins() override;
    void death_bursts_step() override;
    void draw_death(render::renderer& r, const space3d::view_window& window) const override;
    void draw_view(screen_context& ctx) override;
    /// The docking readout at `place`, while the ship is flown within a port's `guide`.
    void draw_port_readout(screen_context& ctx, const port_readout_place& place) const;
    /// Whether the blows are shown now: the fight keeps them, the pack has effects, and the
    /// player has not switched them off in the settings.
    bool hit_effects_shown() const;
    /// The fight: in the wide world, which the species met must fly.
    static std::unique_ptr<combat::fight_sim> make_fight(const assets& a, core::rng* rng);
    /// Draws the view of the fight (with `painter_` and `compositor_`).
    wide_view_painter wide_view_;
    /// The lighting of its views, where the pack asks for one.
    flight_lights view_lights_;
    flight_lights::source lights_source() const;
    placed_bodies bodies_placed() const {
        return {&assets_.scenery_bodies, &assets_.scenery_sky, &scenery_index_, &sky_index_};
    }
    /// How the models of the flight move (see flight_moves.h), what each has to move by what it is,
    /// and the pose of the target in its display.
    flight_moves moves_;
    std::map<int, flight_moves::moves> model_moves_;
    mutable std::optional<present::model_pose> target_pose_;
    bool was_coming_in_ = false;
    /// The set and the name of the model of a body (none: nothing draws it).
    std::optional<std::pair<std::string, std::string>> model_of_body(int body) const;
    flight_moves::moves moves_of_body(int body);
    /// How the model of a body stands in the picture being made.
    std::optional<present::model_pose> pose_of_body(int body, double frames) const;
    std::unique_ptr<present::carried_parts> parts_of_body(int body, double frames) const;
    /// Goes on with them to the fight as it stands, at the end of a frame.
    void move_models();
    /// The hull damage of the ship, in per cent.
    int ship_damage() const;
    /// The particles of the flight, given off where the pack has kinds of them and the player's
    /// "Lights and particles" is on.
    flight_particles particles_;
    /// The moment the particles are drawn at in the picture being made, in frames of the fight.
    double particles_at_ = 0;
    /// The frame the particles are given off at: the fight's, those of the ship's breaking up and
    /// those photo mode has stepped on.
    std::int64_t particle_frame() const;
    /// Whether the views have particles now (and the blows' and blasts' looks that name some have
    /// them in place of their dots and lines).
    bool particles_on() const;
    /// Tells the particles of the fight as it stands, at the end of a frame.
    void note_particles();
    /// The bursts of the blow `blow`, and of the blasts that `shown` has just begun.
    void burst_of_blow(const combat::strike& blow);
    void bursts_of_blasts(const burst_effects& shown);
    /// The blasts of the fight now, as `burst_effects::step` takes them.
    std::vector<burst_effects::blast> blasts_now() const;
    /// While photo mode steps the moment on: the particles as they were at the moment paused at,
    /// the blasts shown of the copy, and the frames stepped.
    std::optional<flight_particles> photo_particles_held_;
    std::optional<flight_moves> photo_moves_held_;
    burst_effects photo_bursts_;
    int photo_frames_ = 0;
    /// Where the blows shown are drawn in the picture being made, and how old each is, for their
    /// light.
    std::vector<std::pair<std::array<std::int32_t, 3>, int>> blows_seen() const;
    /// Whether the blows' marks go with their victims as they are drawn (see `draw_hit_effects`).
    bool blows_follow() const { return (outside_now() && !photo_) || drawing_on_clock_; }
    int frame_view_eye() const override { return view_.eye; }
    void take_frame_view(const scene_eye& from) override;
    /// What the objects are drawn from has changed between two frames (a cinematic view began or
    /// ended, or the window was changed): they are drawn from a look at the fight that counts
    /// nothing down, until the next frame takes `view_` again. (`view_stale_` is for a frame that
    /// has run: it takes the look at once.)
    bool view_from_copy_ = false;
    std::optional<scene_eye> outside_eye() const override;
    void time_was_covered() override;
    void update_begins() override;
    void step_outside_views() override;
    void left_or_covered() override;
    bool loss_shot_shown() const override;
    // The cinematic views (see `show_cinematic`).
    int cinematic_now_ = -1;         ///< the view shown (an index into the layout's views), or -1
    bool cinematic_auto_ = false;    ///< it came by itself
    bool cinematic_fresh_ = false;   ///< it was begun in this tick: its first place is set
    bool cinematic_covered_ = false; ///< time went by under a page or the pause since the step
    bool cinematic_stepped_ = false; ///< the camera was stepped in the last update
    int cinematic_viewer_ = 0;       ///< the body it is of (what was flown when it began)
    int cinematic_ticks_ = 0;        ///< ticks it has run (the pause and other pages stop them)
    /// The eye has moved since the view's objects were last taken from the fight: they are drawn
    /// from a look that changes nothing of the fight.
    bool cinematic_moved_ = false;
    std::vector<cinematic_camera> cinematic_cameras_; ///< one for each of the layout's views
    // The views from outside draw the bodies between the fight's frames, on a steady clock about a
    // frame behind the newest (see `smoothed_places` and `render_clock`). The clock is read once
    // each update; its ticks are those of the fight's clock (`run_clock`), and a picture between
    // the ticks is drawn between the last two readings.
    smoothed_places smoothed_;
    render_clock outside_clock_;
    std::int64_t outside_tick_ = 0; ///< the ticks the fight's clock has run
    /// Where the views from outside draw the bodies: at the clock's reading `part` 65536ths of the
    /// way from the tick before the last to the last (65536: at the last).
    render_clock::place outside_place(std::int32_t part = render_clock::one) const;
    /// Whether the view flown from (the cockpit's, a craft's or the turret's) is drawn on the
    /// render clock in a picture between the ticks: a wide fight whose clock has a reading, and
    /// the ship not breaking up. At a tick (a run with no window, a shot, a test) it is drawn as
    /// the fight stands, as the original draws it.
    bool world_on_clock() const;
    /// How far into the tick after the last a picture is drawn: the context's `sub_tick` where
    /// this screen was updated in the game's last tick, else 65536 (one under a page is drawn as
    /// it stands).
    std::int32_t picture_part(const screen_context& ctx) const;
    /// Where on the render clock the view flown from is drawn in a picture with `ctx`: none at a
    /// tick (it is drawn as the fight stands) or where it is not on the clock.
    std::optional<render_clock::place> flown_view_place(const screen_context& ctx) const;
    /// While a picture of the view flown from is drawn on the render clock (the world's bodies
    /// are at their places on it): the view is looked at afresh, as a view from outside is.
    bool drawing_on_clock_ = false;
    /// While a picture is drawn between the ticks: the places of what is seen keep their parts of
    /// a unit (`seen_wide::part`), and the dust is seen from where the eye is drawn.
    bool drawing_between_ = false;
    /// The views are possible in this fight at all (a layout with views, the wide world, a cockpit
    /// picture, the player has not turned them off).
    bool cinematic_possible() const;
    /// The cockpit is taken over by something that has no place for a camera outside (the drive, a
    /// meeting, the pod, a craft's hit).
    bool cinematic_blocked() const;
    /// Whether the view `v` is for what is flown now.
    bool cinematic_fits(const cinematic_view& v) const;
    /// Whether the flying keys of the view shown are ignored (see `cinematic_looks_only`).
    bool cinematic_mode_look(const cinematic_view& v) const;
    /// Works the view's camera out for this tick and puts the free eye there.
    void step_cinematic();
    /// Sets (or not) the blow the viewer's own body shows, from what struck it.
    void flash_cinematic_viewer(int victim, bool shield) override;
    /// The picture of the view shown: the whole screen, the world only.
    void draw_cinematic_scene(screen_context& ctx);
    /// The free camera is offered: the game's views and the player's "Free camera".
    bool free_possible() const;
    /// A camera outside what is flown is shown.
    bool outside_now() const { return cinematic_now_ >= 0 || free_on_ || photo_; }
    /// The body it is of.
    int outside_viewer() const;
    /// Where the camera outside is: the body `viewer` as it is.
    combat::wide::vec anchor_of(int viewer) const;
    /// The camera `camera` started from the view that is shown, or from beside the ship.
    void start_free(free_camera& camera);
    void begin_free();
    void end_free();
    void step_free();
    void enter_photo();
    void leave_photo();
    void step_photo_time();
    void save_photo(screen_context& ctx);
    /// Puts a name in the top right corner, over the picture.
    void show_banner(std::string_view label);
    int camera_ticks_per_second() const;
    /// The view's name in the top right corner, over the picture, while its banner is up.
    void draw_view_banner(screen_context& ctx);
    /// Puts the banner of the view `index` up (where the layout shows banners).
    void show_view_banner(int index);
    view_banner view_banner_; ///< a display only: the fight does not know of it
    free_camera free_, photo_camera_;
    /// What the pictures are seen through while a recording is filmed (set for a picture, never
    /// while the game ticks).
    std::optional<film_shot> film_;
    bool filmed() const { return film_ && film_possible(); }
    /// The body a film's camera is about: what is flown (the ship, while the turret is looked
    /// from).
    int film_viewer() const { return sim_->viewpoint() == 1 ? 0 : sim_->viewpoint(); }
    bool free_on_ = false;
    bool photo_ = false;
    free_camera_input free_in_; ///< what the player asked of the camera in this tick
    /// The eye there was as photo mode began, put back as it is left.
    std::optional<combat::wide::free_eye> photo_eye_before_;
    /// While photo mode steps the moment on: the fight as it was paused (`sim_` is then a copy of
    /// it, with a stream of numbers of its own).
    std::unique_ptr<combat::fight_sim> photo_held_;
    core::shared_rng photo_chance_;
    int photo_step_held_ = 0; ///< the ticks the step key has been held
    /// The window the view is drawn in: the whole screen, with the view's field of view.
    space3d::view_window cinematic_window() const;
    /// A flying key or order (the throttle, a launch, a turn) was given: it ends a shot that came
    /// by itself.
    void note_flying() override;
    /// The same for a turn asked for (the mouse and the stick ask in small steps): it ends a shot
    /// when what was asked since the shot began comes to more than a little.
    void note_turned(const flight::asked_turn& asked);
    std::array<int, 3> cinematic_turned_{}; ///< yaw, pitch and roll asked since a shot began
    /// What an event of the fight did to the shots (see `note_cinematic_event`).
    struct cinematic_note {
        cinematic_event what;
        int body;
    };
    std::vector<cinematic_note> cinematic_notes_; ///< noted this tick, not yet answered
    int cinematic_before_ = -1;    ///< the view the pilot had under the shot shown, or -1
    int cinematic_limit_ = 0;      ///< ticks the shot lasts (0: while the event lasts)
    bool cinematic_timed_ = false; ///< the shot shown is of an event (it has a time or a state)
    cinematic_event cinematic_event_ = cinematic_event::launch;
    int cinematic_event_body_ = -1; ///< where the docking is
    bool cinematic_loss_ = false;   ///< the shot shown is of the loss of the ship
    /// The port whose approach view the pilot has picked and is shown (none: no such view is).
    std::optional<combat::wide::wide_world::port_ref> approach_;
    /// The view that shows the approach to the port the ship is coming in to, and that port: none
    /// where the ship is near no port that could take it, a hostile ship is near, or the game has
    /// no view for it.
    struct approach_view {
        int index;
        combat::wide::wide_world::port_ref port;
    };
    std::optional<approach_view> approach_view_now() const;
    /// The approach view shown has nothing left to show.
    bool approach_over() const;
    /// Where what the ship is docking with is: the mark of the port that holds it, that it is
    /// coming in to or that it has docked at.
    std::optional<combat::wide::vec> docking_mark() const;
    /// Shows view `index` (see `show_cinematic`); `loss` allows it while the ship breaks up.
    bool begin_cinematic(int index, bool automatic, bool loss);
    /// Answers the events noted this tick, and ends a shot that is over.
    void answer_cinematic_events();
    /// Shows the first view of `n.what` that fits, if the shots may begin now.
    bool begin_shot(const cinematic_note& n);
    /// The shot shown is over (its time is up, or the event is over).
    bool shot_over() const;
    /// Ends the shot shown and brings back the view the pilot had under it.
    void end_automatic();

    int window_synced_ = -1; ///< the window the dust has followed

    /// The index in the fight of each of `assets_.scenery_bodies.items` (-1: not placed).
    std::vector<int> scenery_index_;
    /// The place in the fight's sky of each of `assets_.scenery_sky.items` (-1: not placed).
    std::vector<int> sky_index_;

    std::array<int, 3> dust_glided_{}; ///< what the speed glided it by besides, at that move
    int dust_pace_ = 100;              ///< and the drive's pace of it, in per cent
    /// In a picture of the view flown from on the render clock, how far its reading is behind the
    /// newest frame, in 65536ths of a frame (the part of the last glide not yet gone).
    std::int64_t dust_behind_ = 0;

    /// The frame (`frames_`) the forward view came on at, for the fade of its label (-1: the view
    /// looks elsewhere, at the turret or a craft). Drawing only: nothing of the fight reads it.
    int fore_since_ = -1, fore_window_ = -1;

    /// What the blows of the frame show (wide fights with `hit_effects` and a pack's
    /// `rules/fight_effects.json`) and the shake they give.
    hit_effects blow_view_;
    /// What the bodies destroyed show where they were, when the pack's effects say so
    /// (`destroyed`): drawn in place of the models of a blast, and only drawn.
    burst_effects burst_view_;

    /// The bursts of the ship breaking up.
    burst_effects death_burst_;
    /// The hulls of the picture being drawn, which hide what of those is behind them (none where
    /// the lights are off: all of it is then drawn over the ships).
    mutable hull_cover hulls_;
    /// Whether that picture has the fight's particles in it: where it has none, though there are
    /// some, blows and blasts keep their dots and lines.
    bool in_particles_ = false;
};

/// What makes the cockpits of a game that flies the wide world only (a pack). A fight whose assets
/// ask for the original games' world is refused (`std::logic_error`).
std::unique_ptr<cockpit_maker> make_wide_cockpit_maker();

} // namespace starspeed::games::screens
