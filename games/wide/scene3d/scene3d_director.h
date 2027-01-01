#pragma once
// What a 3D scene is at each tick, apart from its picture: its world and the camera that looks at
// it, the words, pictures and rectangles over the picture, the fade, the sounds and the tune it
// asks for, and what its script waits for. A script (scene3d_script.h) changes it through the
// calls here, each of which takes effect at the tick it is made in; the screen (scene3d_screen.h)
// runs it a tick at a time and draws it. Whole numbers only, and its own random numbers: the same
// script and the same input give the same scene on every machine, and nothing here touches the
// game.

#include "core/rng.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/combat/fight_sim.h"
#include "games/common/supply/lighting.h"
#include "games/common/supply/model_moves.h"
#include "games/common/ui/talk_boxes.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/scene3d/scene3d_world.h"
#include "games/wide/screens/cinematic_camera.h"
#include "games/wide/screens/system_look.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::scene3d {

/// Something over the picture.
struct overlay {
    enum class kind { caption, picture, rect };
    kind what = kind::caption;
    int id = 0;
    std::string text;    ///< a caption's words, or a picture's name
    int x = 0, y = 0, w = 0, h = 0;
    int colour = 255;    ///< as a layout holds one (ui/colour_places.h)
    int align = 0;       ///< a caption's: 0 left, 1 centre, 2 right of `x`
    std::string font;    ///< a caption's: "body" or "small"
    int layer = 0;       ///< drawn in the order of their layers, then as they came
    std::int64_t until = -1; ///< the tick it goes at (-1: when it is cleared)
};

/// A fade of the whole picture: toward `colour` (`out`) or from it.
struct fade {
    enum class to { black, white, entry };
    to colour = to::black;
    int entry = 0; ///< of `to::entry`: a colour as a layout holds one
    bool out = true;
    std::int64_t begun = 0, ticks = 0;
    /// How far toward the colour the picture is at `now`, 0 (none) to 256 (all of it).
    int amount(std::int64_t now) const;
};

/// A sound or a tune the scene asks the screen to start or stop.
struct sound_order {
    enum class kind { start, stop, music };
    kind what = kind::start;
    int handle = 0;        ///< the scene's own number of the sound (start, stop)
    std::string cue;       ///< start, music ("stop": the tune ends)
    std::int64_t fade_ticks = 0; ///< stop
};

/// What the script waits for.
struct wait {
    enum class kind { none, ticks, body, key, choice, clip, part, mark };
    kind what = kind::none;
    /// ticks: the tick it is resumed at; key: the tick it is resumed at with no key (-1: none)
    std::int64_t until = 0;
    /// body, clip, part, mark: the slot whose motions, clip, part or marks it waits on
    int body = -1;
    std::string part{}; ///< part, mark: its name (empty: any mark)
};

/// Words said in a box (`s.say`).
struct saying {
    std::string box;     ///< the box's name (a script's own box: the name of the box it is over)
    ui::box_record look; ///< the box's record, laid over the scene's box of that name
    std::string speaker, text;
    std::int64_t until = -1; ///< the tick the words go at (-1: when they are taken away)
    int serial = 0;          ///< told apart from the words said before in the box
    /// The body that says them, whose mouth moves meanwhile (-1: none).
    int body = -1;
    /// How many letters a second they are typed out at (0: they are all there at once).
    int letters_per_second = 0;
    std::int64_t begun = 0; ///< the tick they were said at
    bool whole = false;     ///< they are all there, typed out or not
};

/// A choice put up (`s.choice`): the answers shown, a question in the words box over them.
struct choice_up {
    std::string name;    ///< as `scene3d_choice` tells it
    ui::box_record look; ///< the answers' or the menu's box
    std::vector<std::string> answers; ///< the words of those shown, in order
    std::vector<int> numbers;         ///< each shown answer's number in the script's list (from 1)
    int fallback = 1;                 ///< the default: a number of the script's list
    std::int64_t begun = 0, timeout = 0; ///< (0: no timeout)
    int question = 0; ///< the serial of its question in the words box (0: it asked none)
    int serial = 0;   ///< told apart from the choices before it (from 1)
    /// The shown answer `number` (of the script's list) is (-1: none).
    int shown_as(int number) const {
        for (std::size_t i = 0; i < numbers.size(); ++i)
            if (numbers[i] == number)
                return static_cast<int>(i);
        return -1;
    }
};

/// An answer taken, as `scene3d_choice` tells it.
struct answer_taken {
    std::string choice;
    int answer = 0;
};

/// What a script's wait gives back as it goes on (a key wait: whether a key came; a choice: the
/// answer's number; a mark: its name, empty where the body's clip ended without one).
struct resumed_with {
    enum class kind { nothing, flag, number, text };
    kind what = kind::nothing;
    std::int64_t value = 0;
    std::string text{};
};

/// A mark of a clip that a body came to in this tick.
struct mark_reached {
    int slot = -1;
    std::string body, clip, mark;
};

/// A blast asked for (`s.blast`, or a shot's end).
struct blast_order {
    int body = -1;                      ///< the body blown up (-1: none: at `at`)
    vec64 at;                           ///< where, without a body (fine units)
    std::optional<std::int32_t> radius; ///< whole units (none: the body's)
    bool keep_velocity = false;         ///< it goes on as the body went
    std::optional<std::string> sound;   ///< a cue (none: the game's own blast's; empty: none)
};

/// A blow asked for (`s.hit`, or a shot's end).
struct hit_order {
    int body = -1; ///< the body struck
    combat::strike::weapon how = combat::strike::weapon::bolt;
    combat::strike::result what = combat::strike::result::hull;
    /// Where it came from (fine units, the world's axes): the side struck (none: `offset`).
    std::optional<vec64> from;
    /// Where it struck, from the body's middle in its own axes (fine units; none: from `from`,
    /// on the body's sphere, or its middle).
    std::optional<vec64> offset;
    std::optional<int> damage;         ///< the harm, for the window's marks (none: one mark's)
    std::optional<std::int64_t> flash; ///< ticks the body is lit (none: as a fight lights it)
    std::string sound;                 ///< a cue (empty: none)
};

/// A burst of particles, for the screen to draw.
struct particle_burst {
    std::string effect; ///< its name among the kinds of particles
    int body = -1;      ///< the body it leaves (-1: the place `at`)
    vec64 at;           ///< fine units
    /// Where on the body, and the way it goes (fine units): in the body's axes (right, ahead, up),
    /// or the world's.
    vec64 offset, facing{0, 0, 256};
    int level = 100; ///< per cent of what the kind gives
    std::int64_t tick = 0;
    std::uint64_t serial = 0; ///< the body's
};

/// A blow struck, for the screen to show: its flash and sparks where it struck, and marks on the
/// window of a cockpit of the body struck.
struct blow_shown {
    /// `victim` the body's slot; `offset` in the world's axes and `direction` in the body's own
    /// (fine units); `damage` 0 where the order gave none.
    combat::strike strike;
    std::optional<int> damage; ///< as the order gave it (none: one mark's worth, the pack's)
};

/// A shot asked for (`s.shoot`).
struct shot_order {
    int from = -1;   ///< the body it leaves from (its place as it is fired)
    vec64 start;     ///< where it leaves from, without `from` (fine units)
    int target = -1; ///< the body it goes to, followed as it moves (-1: `to`)
    vec64 to;        ///< the place it goes to, without a target (fine units)
    found_model model;
    bool ours = false;      ///< of the player's side
    std::int64_t speed = 1; ///< whole units a second
    enum class then { none, hit, blast };
    then end = then::hit; ///< what it does at the end of its way
    hit_order hit;        ///< its end's blow (its body: the target)
    blast_order blast;    ///< its end's blast (its body: the target)
};

/// What a cockpit's layout says of where its eye is: the pilot's eye of the layout (for the
/// player's ship, whose record gives none), and the window the cockpit looks out of (if it names
/// one), from the ship's centre along its axes and turned from its nose.
struct cockpit_look {
    std::array<std::int32_t, 3> eye{};
    std::optional<combat::wide::view_window> window;
};

/// What a scene is made with.
struct director_setup {
    combat::environment env;   ///< the world's tables
    int ticks_per_second = 70;
    std::int64_t seed = 1;     ///< the scene's own random numbers
    model_finder models;
    /// What of the model `<set>:<mesh>` can be moved, or why its file cannot be read (none: nothing
    /// of any model is known, and none is moved).
    std::function<core::result<std::shared_ptr<const supply::model_moves>>(std::string_view set,
                                                                           std::string_view mesh)>
        moves;
    /// Whether the sound of that name may play until it is stopped (a source of its loops): only
    /// those are counted against the technical ceiling of sounds, as the game's data says, so that
    /// the count is the same with the sound on or off (none: no sound loops).
    std::function<bool(std::string_view)> cue_loops;
    /// The boxes of the bodies' hulls, which cameras are kept out of (none: spheres).
    hull_finder hulls;
    /// A view of the game's `layouts/cinematic.json` by its name (null: none), for the cameras
    /// made from one.
    std::function<const screens::cinematic_view*(std::string_view)> cinematic;
    /// What the cockpit's layout says of its eye, or an error with words where the game cannot
    /// show the cockpit (no cockpit of its own, a layout of layouts/cockpits/ it has not, a window
    /// the layout has not). None: a cockpit with a layout cannot be shown, one without looks out
    /// of the body's eye.
    std::function<core::result<cockpit_look>(const cockpit_record&)> look_of_cockpit;
    /// The star system a set or a script names, as a flight there shows it, with its `turned`
    /// (its `hide` and `frozen` are the scene's), or an error with words where the game has no
    /// such system. None: the game shows no star systems in scenes.
    std::function<core::result<screens::system_look>(const system_record&)> system;
    /// How many bodies of a star system's scenery and of its sky the scene's world takes (the
    /// game's fights' numbers, `rules/fight_world.json`): a system with more shows none.
    int scenery_bodies = 0, sky_bodies = 0;
    /// Where what the author should know but that does not stop the scene goes (a star system
    /// whose bodies could not be put; none: nowhere but `--log`).
    std::function<void(const std::string&)> warn;
    bool log = false; ///< keep a line for each call (`--log`)
    /// The pack's words and choice boxes (`layouts/boxes.json`); a set's lie over them.
    ui::boxes_layout boxes;
    /// Whether the game has a font of that name, for a box that names one (none: it has none).
    std::function<bool(std::string_view)> has_font;
    /// The colours the pack gives names to (null: not known, and any name is taken unseen).
    std::shared_ptr<const ui::colour_names> colour_names;
    /// The pack's effects of blows and blasts (`rules/fight_effects.json`; null: none, a blast
    /// is drawn as its models and a blow lights its body only).
    std::shared_ptr<const combat::fight_effects> effects;
    /// The cue of a fight's blast (empty: none), played by a blast that names no other.
    std::string blast_cue;
    /// The glows of the player's ship (`layouts/cinematic.json`), drawn on a body that glows.
    std::vector<screens::cinematic_glow> glows;
    /// How the lamps of their burn glow (`layouts/cinematic.json`'s `burn_glow`).
    screens::cinematic_burn_glow burn_glow;
    /// The lamps of the models (`content/model_looks.json`), where the pack asks for lighting.
    supply::model_lights looks;
    /// The kinds of particles (`content/particles.json`) and where on the models they leave from,
    /// where the pack asks for lighting.
    supply::particle_effects particles;
    supply::model_emitters emitters;
    /// The space the scene's words and pictures are placed in (the set's, or the cockpit
    /// layout's), for a script to measure them by (`s.space`).
    core::layout_space space{};
};

/// A place found at a tick (`director::where`): where, and the attitude it gives a body put there
/// (a docking place's, where it was asked for).
struct spot {
    vec64 at;
    std::optional<std::array<angle, 3>> turn;
};

/// Why the model `model` has no clip, part, shape or expression of the name, in words that list
/// those it has; or why nothing of it can be moved.
std::string not_of_model(const supply::model_moves& moves, const std::string& model,
                         const std::string& name, supply::moved_kind kind);

class director {
public:
    explicit director(director_setup setup);

    std::int64_t tick() const { return tick_; }
    world& bodies() { return world_; }
    const world& bodies() const { return world_; }

    /// Takes the set file's star system, bodies, cameras and cockpits, at tick 0. An error with
    /// words where a body cannot be made (its model, say), or the system or a body of it a camera
    /// or a place names without `optional` is not there.
    core::result<void> take_set(const set_record& set);

    // ---- the star system ------------------------------------------------------------------------
    /// Sets the scene in a star system: its bodies put as a flight there has them, those `hide`
    /// names left out, none turning where it is `frozen`. An error with words where the game has
    /// no such system or shows none, or the scene is in one already. (Where the game's fights take
    /// fewer of a system's bodies than it has, none is put, as in a fight there: `warn` and `--log`
    /// say so, and a place or a camera that names one of its bodies is refused with that cause.)
    core::result<void> set_system(const system_record& system);
    /// Whether the scene is set in a star system.
    bool in_system() const { return system_.has_value(); }
    /// The system's bodies, as the painter draws them (null: none).
    const screens::system_look* system_look() const { return look_.get(); }
    /// Where `place` is at this tick: none where it names a body the scene has not and is
    /// `optional`; an error with words where it is not.
    core::result<std::optional<spot>> where(const place_ref& place) const;
    /// What is wrong with a camera or a place naming the body `id` (empty: nothing): a star
    /// system's body where the scene is in no system or its system has not that body, or one of
    /// the system's sky, too far off to be measured from.
    std::string body_problem(std::string_view id) const;
    /// A path of the set by its name (null: none).
    const std::vector<std::array<std::int64_t, 3>>* path(std::string_view name) const {
        const auto at = paths_.find(name);
        return at == paths_.end() ? nullptr : &at->second;
    }
    bool stars() const { return stars_; }
    bool dust() const { return dust_; }
    void set_sky(std::optional<bool> stars, std::optional<bool> dust);

    // ---- the cameras ----------------------------------------------------------------------------
    /// The number of the camera called `id` (-1: none).
    int camera_of(std::string_view id) const;
    /// Adds a camera (the set's, or the script's own): its number, or an error with words (a view
    /// of `layouts/cinematic.json` the game has not, a camera wrong as `camera_problem` says, a
    /// star system's body it names that is not in the scene, unless it is `optional`).
    core::result<int> add_camera(camera_record camera);
    const camera_record* camera(int number) const;
    /// Whether the camera names a star system's body the scene has not (it is `optional`): it is
    /// not cut to.
    bool camera_absent(int number) const;
    /// Cuts to the camera: from this tick on, the picture is its view, its motion begun afresh.
    /// With `blend` ticks, the picture goes from the camera shown to it over that many ticks, as
    /// `how` eases it (both cameras moving as they do meanwhile), instead of cutting; with no
    /// camera shown yet it is a cut. A blend begun during another starts from the eye shown then.
    void view(int number, std::int64_t blend = 0, ease how = ease::in_out);
    /// The camera shown (-1: the scene's first, or, with none, a view from the world's middle
    /// looking ahead; or a cockpit is shown).
    int viewing() const { return viewing_; }
    /// Whether the picture is between two cameras at this tick (after `settle`).
    bool blending() const { return blend_.ticks > 0; }
    /// The camera that came to be shown at the last `settle`: cut to then, or the end of a blend
    /// to it reached (-1: none did).
    int camera_come() const { return come_; }
    /// The body of the scene, or of its star system, whose hull the eye is in at the last
    /// `settle` (its boxes, or with none its sphere, grown by a little as `avoid_hulls` keeps a
    /// camera out of them): its id (empty: none, or a cockpit is shown).
    std::string hull_holding_eye() const;
    /// Shakes the cameras: as a blow of `amount` (0 to 256) that dies away evenly over `ticks`,
    /// each camera by its own `shake` per cent. A new shake takes the place of the last.
    void shake(int amount, std::int64_t ticks);
    /// The shake at the tick `at`, 0 to 256.
    int blow(std::int64_t at) const;
    /// The frames of four ticks since the shake began, at the tick `at` (its beat in a cockpit).
    int shake_frames(std::int64_t at) const;

    // ---- effects --------------------------------------------------------------------------------
    /// A blast, as a fight's is made: its slot, or an error with words (the game has neither the
    /// explosion's models nor a burst for the radius, a technical ceiling). A body blown up goes:
    /// one of the scene's is taken out, one of its star system's hidden. Its attitude is from the
    /// scene's own random numbers.
    core::result<int> blast(const blast_order& order);
    /// A blow: the body lit (or its shield shown) as a fight's blow lights it, and the blow given
    /// to the screen to show.
    void hit(const hit_order& order);
    /// Lights a body up, or shows its shield (as its boxes; a body without boxes, or one of the
    /// star system's, is lit instead), for `ticks`.
    void flash(int slot, std::int64_t ticks, bool shield);
    /// A beam from one body to another for `ticks`: an error past the technical ceiling.
    core::result<void> beam(int from, int to, std::int64_t ticks);
    /// Fires a shot: the ticks it takes to come to its end, or an error with words.
    core::result<std::int64_t> shoot(shot_order order);
    /// How brightly a body's glows show, 0 (none) to 100.
    void glow(int slot, int level);
    int glow_of(int slot) const;
    /// The lamps the model of the body in `slot` carries (null: none).
    const std::vector<supply::model_light>* lamps_of(int slot) const;
    /// The lamps of the model of a body of the scene's star system (null: it has none, or the scene
    /// does not ask for them: `system_record::lamps`).
    const std::vector<supply::model_light>* system_lamps_of(int slot) const;
    /// How brightly a body's lamp `id` shines, 0 to 100: 100 until it is set.
    void light(int slot, const std::string& id, int level);
    int light_of(int slot, const std::string& id) const;
    /// What of the model of the body in `slot` can be moved, or why not.
    core::result<std::shared_ptr<const supply::model_moves>> moves_of(int slot) const;
    /// The body's model plays a clip: an error with words where the model has none of the name.
    core::result<void> animate(int slot, const clip_order& order);
    /// An error with words where the model of the body in `slot` has no part `part`.
    core::result<void> has_part(int slot, const std::string& part) const;
    /// The body's face comes to an expression of its model, `level` per cent of it, in so many
    /// ticks (no name: to none); or one shape of it does. An error with words where the model has
    /// none of the name.
    core::result<void> express(int slot, const std::string& expression, int level = 100,
                               std::int64_t ticks = 0, ease how = ease::linear);
    core::result<void> shape(int slot, const std::string& shape, int level, std::int64_t ticks = 0,
                             ease how = ease::linear);
    /// Has a part of another body's model hold the body: an error with words where there is no such
    /// body or part.
    core::result<void> hold(int slot, const hold_order& order);
    /// Finds the marks the bodies' clips have come to since the tick before, and plays the sounds
    /// they have (of a body that is shown). Once a tick, before the script goes on.
    void reach_marks();
    /// The marks come to in this tick, by the order of the bodies.
    const std::vector<mark_reached>& reached() const { return reached_; }
    /// The emitters the model of the body in `slot` carries (null: none).
    const std::vector<supply::model_emitter>* emitters_of(int slot) const;
    /// How strongly a body's emitter `id` runs, 0 to 100: until it is set, 100, or 0 for one that
    /// waits for damage.
    void emit(int slot, const std::string& id, int level);
    /// How strongly `emitter` of the body runs now: as set, and one of the drive's by its burn.
    int emitting(int slot, const supply::model_emitter& emitter) const;
    /// Lets off a burst of particles at this tick (`tick` and `serial` are filled in here). For the
    /// picture alone.
    void burst(particle_burst order);
    /// The bursts let off at this tick, and maybe some before it.
    const std::vector<particle_burst>& bursts() const { return bursts_; }
    /// The blows struck since the last time, taken.
    std::vector<blow_shown> take_blows() { return std::exchange(blows_, {}); }

    // ---- the drive ------------------------------------------------------------------------------
    /// The drive's rush, 0 (the stars still) to 100 (as the cockpit shows them in the drive): from
    /// the level it is at now to `level` over `ticks` (0: at once), as `how` eases it.
    void drive(int level, std::int64_t ticks = 0, ease how = ease::linear);
    /// The rush at the tick `at`: exactly where it began at its start and `level` from its end on,
    /// never going back between.
    int drive_level(std::int64_t at) const;
    /// The body whose way the stars stream from (-1: none: the way the view looks, or the body a
    /// cockpit shown looks out of).
    void drive_along(int slot);
    /// That body's slot while it holds the body that was given (-1: none, or it has gone).
    int drive_along() const;
    /// The pack's effects (null: none).
    const combat::fight_effects* effects() const { return setup_.effects.get(); }
    /// Whether the sound of that name plays until it is stopped (as the game's data says).
    bool loops(std::string_view cue) const;
    // ---- the cockpits ---------------------------------------------------------------------------
    /// The number of the cockpit called `id` (-1: none).
    int cockpit_of(std::string_view id) const;
    /// Adds a cockpit (the set's, or the script's own): its number, or an error with words (a body
    /// the scene has not, a layout the game cannot show, as `look_of_cockpit` says).
    core::result<int> add_cockpit(cockpit_record cockpit);
    const cockpit_record* cockpit(int number) const;
    /// Cuts to the cockpit (a cut always: a blend is between outside cameras), with `hud` in place
    /// of its own for this shot (none: its own). From this tick on the picture is the view out of
    /// its body's eye, the body not drawn.
    void view_cockpit(int number, std::optional<cockpit_record::hud_kind> hud = std::nullopt);
    /// The cockpit shown (-1: a camera is).
    int viewing_cockpit() const { return outside_ ? -1 : cockpit_viewing_; }
    /// The `hud` of the cockpit shown.
    cockpit_record::hud_kind shown_hud() const;
    /// The body the cockpit shown looks out of (-1: none, or it has been taken out).
    int cockpit_body() const { return outside_ ? -1 : cockpit_body_; }
    /// What a cockpit's instruments show from now on.
    void set_readings(int number, cockpit_readings readings);
    const cockpit_readings* readings(int number) const;

    /// The eye the picture is drawn from now, and the view's field of view across.
    const combat::wide::free_eye& eye() const { return outside_ ? *outside_ : eye_; }
    int fov() const { return outside_ ? outside_fov_ : fov_; }
    /// The eye of the scene's own camera, whatever the picture is drawn from.
    const combat::wide::free_eye& own_eye() const { return eye_; }
    /// Draws the pictures from `eye` in place of the scene's camera or cockpit (none: as the
    /// scene has it), for an editor that looks on from outside. The scene goes on as it was.
    void look_from(std::optional<combat::wide::free_eye> eye, int fov) {
        outside_ = eye;
        outside_fov_ = fov;
        if (outside_)
            world_.fight().clear_view_window();
    }

    // ---- over the picture -----------------------------------------------------------------------
    /// Puts something over the picture: its number, or an error past the technical ceiling (of
    /// those up: what has had its ticks is gone).
    core::result<int> add_overlay(overlay o);
    /// Takes one away (0: all of them).
    void clear(int id);
    /// What is over the picture at the tick `at`, in the order it is drawn.
    std::vector<const overlay*> overlays(std::int64_t at) const;
    /// The tick the picture shows: the last one settled.
    std::int64_t shown_tick() const { return tick_ > 0 ? tick_ - 1 : 0; }
    void set_fade(fade f);
    /// Takes away what has had its ticks (done each tick as the scene settles).
    void drop_expired();
    const std::optional<fade>& fading() const { return fade_; }

    // ---- sounds -----------------------------------------------------------------------------------
    /// Asks for a sound: the scene's own number of it (none past the technical ceiling of sounds
    /// that loop and have not been stopped; one that does not loop ends by itself and is not
    /// counted; an empty name plays nothing and is not counted).
    core::result<int> start_sound(std::string cue, std::int64_t fade_in_ticks = 0);
    void stop_sound(int handle, std::int64_t fade_ticks);
    /// A tune, rising over `fade_ticks` (`stop`: the tune playing fades out over them).
    void music(std::string cue, std::int64_t fade_ticks = 0);
    /// What was asked since the last time, taken.
    std::vector<sound_order> take_sounds();
    /// The sounds that loop the scene started and has not stopped.
    const std::vector<int>& sounds_playing() const { return playing_; }

    // ---- words and choices ------------------------------------------------------------------------
    /// The scene's boxes: the pack's with the set's over them.
    const ui::boxes_layout& boxes() const { return boxes_; }
    /// What is wrong with a box's font (empty: nothing, or it names none).
    std::string font_problem(const ui::box_record& box) const;
    /// Puts words in a box (in place of what it says), from this tick on. The mouth of the body
    /// that says them moves while they are typed out, or as long as they take to say, and goes shut
    /// as they end or are taken away.
    void say(saying words);
    /// How many letters of the words are there at the tick `at` (none: all of them).
    std::optional<std::int64_t> letters_shown(const saying& words, std::int64_t at) const;
    /// Takes away what the box says (nothing said there: nothing).
    void unsay(std::string_view box);
    /// What the boxes say at the tick `at`, in the order said.
    std::vector<const saying*> sayings(std::int64_t at) const;
    /// Puts up a choice, its question in the words box (`question`, if it has one), and waits for
    /// its answer.
    void put_choice(choice_up choice, std::optional<saying> question);
    /// The choice up (none: none is).
    const std::optional<choice_up>& choice() const { return choice_; }
    /// The choice is answered with `number` (of the script's list): it goes, its question with it.
    void answer(int number);
    /// Waits for a key, until the tick `until` (-1: for ever); with `box`, the words said there
    /// go as the wait ends.
    void wait_key(std::int64_t until, std::string box = {});
    /// The key the script waits for came. While words are being typed out it has them all there,
    /// and is waited for still.
    void press_key();
    /// What has had its time: a key wait or a choice whose timeout is reached ends (the choice
    /// with its default).
    void time_out();
    /// The answers taken since the last time, taken.
    std::vector<answer_taken> take_answers() { return std::exchange(answers_, {}); }
    /// What the script's wait gives back as it goes on, taken (timing out what has had its time).
    resumed_with take_resumed();
    /// The box whose words go as the key wait ends (empty: none, or no key wait).
    const std::string& key_box() const { return key_box_; }

    // ---- the script's time ------------------------------------------------------------------------
    void wait_ticks(std::int64_t ticks);
    void wait_body(int slot);
    void wait_clip(int slot);
    /// Waits until the body's clip comes to its mark `mark` (empty: to any), or can come to none:
    /// the clip is at its end, or the body gone.
    void wait_mark(int slot, std::string mark);
    void wait_part(int slot, std::string part);
    /// Whether what the script waits for has come at this tick.
    bool due() const;
    const struct wait& waiting() const { return wait_; }
    /// The script asked to end the scene now.
    void finish() { finished_ = true; }
    bool finished() const { return finished_; }

    /// The scene's own random number below `below` (from 1 to 32767).
    int random(int below);

    /// Puts the bodies and the camera where they are at this tick (after the script has run in it).
    void settle();
    /// On to the next tick.
    void advance() { ++tick_; }

    /// A line of what was called, for `--log` (kept only where the setup asked).
    void note(std::string line);
    bool logging() const { return log_; }
    std::vector<std::string> take_log() { return std::exchange(log_lines_, {}); }

    const director_setup& setup() const { return setup_; }

private:
    /// A stream for the world's own tables to hold (the world is never stepped, and nothing draws
    /// from it); the scene's numbers are `rng_`'s.
    core::msc_lcg world_rng_{1};
    director_setup setup_;
    world world_;
    std::int64_t tick_ = 0;
    bool stars_ = true, dust_ = false;
    std::map<std::string, std::vector<std::array<std::int64_t, 3>>, std::less<>> paths_;
    std::vector<camera_record> cameras_;
    std::vector<bool> absent_; ///< for each camera: it names a body that is not there
    std::optional<system_record> system_;
    std::shared_ptr<const screens::system_look> look_;
    std::string unplaced_; ///< why the star system's bodies could not be put (empty: they were)
    struct cockpit_entry {
        cockpit_record record;
        cockpit_look look;
        cockpit_readings readings;
    };
    std::vector<cockpit_entry> cockpits_;
    int cockpit_viewing_ = -1, cockpit_body_ = -1;
    std::optional<cockpit_record::hud_kind> hud_;
    /// Puts the eye in the cockpit shown (after the bodies are placed).
    void settle_cockpit();
    int viewing_ = -1;
    int shown_ = -1; ///< the camera `camera_` moved at the last settle
    int come_ = -1;  ///< (see `camera_come`)
    bool cut_ = true;
    screens::cinematic_camera camera_;
    /// A blend: from the camera `from` (moved by `camera`), or from a still eye (a blend begun
    /// during another), over `ticks` from `begun`.
    struct blend_state {
        std::int64_t begun = 0, ticks = 0;
        ease how = ease::in_out;
        int from = -1;
        screens::cinematic_camera camera;
        combat::wide::free_eye still;
        int still_fov = 60;
    } blend_;
    struct {
        int amount = 0;
        std::int64_t begun = 0, ticks = 0;
    } shake_;
    std::vector<blow_shown> blows_;
    /// The drive's rush: from `from` to `to` over `ticks` from `begun`; and the body it goes along
    /// (its slot and its serial there).
    struct {
        int from = 0, to = 0;
        std::int64_t begun = 0, ticks = 0;
        ease how = ease::linear;
    } drive_;
    int along_ = -1;
    std::uint64_t along_serial_ = 0;
    /// The beams up: between the bodies of those slots (while they are still the bodies of those
    /// ids), until the tick `until`.
    struct beam_up {
        int from = -1, to = -1;
        std::string from_id, to_id;
        std::int64_t until = 0;
    };
    std::vector<beam_up> beams_;
    /// The shots in flight, in the order fired.
    struct shot_flying {
        int slot = -1;
        vec64 start, to;
        std::string target_id;
        std::int64_t begun = 0, ticks = 1;
        shot_order order;
    };
    std::vector<shot_flying> shots_;
    /// Moves the shots on, and ends those at the end of their way.
    void fly_shots();
    /// Plays the sound of an effect (`what`, for `--log`), one that ends by itself only.
    void effect_sound(const std::string& cue, const char* what);
    /// The glows: a body's slot, its id (the glow is its while the slot holds it) and its level.
    std::map<int, std::pair<std::string, int>> glows_;
    /// The lamps set to other than 100: by a body's slot and the lamp's id, with the body's id.
    std::map<std::pair<int, std::string>, std::pair<std::string, int>> lamp_levels_;
    /// The emitters set, kept as the lamps are.
    std::map<std::pair<int, std::string>, std::pair<std::string, int>> emitter_levels_;
    std::vector<particle_burst> bursts_;
    std::vector<screens::camera_hull> hulls_;
    combat::wide::free_eye eye_;
    std::optional<combat::wide::free_eye> outside_; ///< (see `look_from`)
    int outside_fov_ = 60;
    int fov_ = 60;
    std::vector<overlay> overlays_;
    int overlays_made_ = 0;
    std::optional<fade> fade_;
    std::vector<sound_order> sound_orders_;
    std::vector<int> playing_;
    int sounds_made_ = 0;
    struct wait wait_;
    bool finished_ = false;
    ui::boxes_layout boxes_;
    std::vector<saying> sayings_;
    int sayings_made_ = 0;
    /// Takes away the words `gone` tells, and has those who said them go quiet.
    template <typename F> void take_away(F&& gone);
    std::optional<choice_up> choice_;
    int choices_made_ = 0;
    std::string key_box_; ///< the box whose words go as the key wait ends
    std::vector<answer_taken> answers_;
    resumed_with resumed_;
    std::vector<mark_reached> reached_;
    /// The one the script waits for, of those come to in this tick (null: it is not among them).
    const mark_reached* awaited_mark() const;
    core::msc_lcg rng_;
    bool log_ = false;
    std::vector<std::string> log_lines_;
};

} // namespace starspeed::games::scene3d
