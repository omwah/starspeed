#pragma once
// The world of a 3D scene: a wide world of the fights' own kind (`combat::wide_fight`), never
// stepped, whose bodies a script puts and moves by hand. Nothing of a fight's rules runs in it: no
// body thinks, collides, explodes or pushes another, and nothing draws on a random number. Each
// tick the bodies are put where their motions (scene3d_track.h) say they are at that tick; the
// painter of the wide view (screens/wide_view_painter.h) then draws it as a fight's world is drawn.
//
// Slots: the player's ship (a ship whose owner is "player"; the first of them) is body 0, as in a
// fight; body 1 stays empty (the turret's view in a fight); the others are from 2 on.

#include "core/error.h"
#include "games/common/animation/speech.h"
#include "games/common/combat/fight_environment.h"
#include "games/wide/combat/contact.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/scene3d/scene3d_track.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {
struct system_look;
}

namespace starspeed::games::scene3d {

/// A model found for a body: its number as a body holds it (its set's place in the painter's
/// table of catalogues in the high byte, its mesh in the low seven bits) and its radius in whole
/// units.
struct found_model {
    std::uint16_t model = 0;
    std::int32_t radius = 40;
};

/// Finds `<set>:<entry>`: an error with words where the game has no such set or mesh.
using model_finder =
    std::function<core::result<found_model>(std::string_view set, std::string_view entry)>;

/// The boxes of a body's hull, as a fight keeps ships out of them, for the body and the model
/// found for it (none: the sphere of its radius).
using hull_finder =
    std::function<std::vector<combat::hit_box>(const body_record& body, const found_model& model)>;

/// The fight a scene's bodies are in, copied with the world that holds it.
struct held_fight {
    std::unique_ptr<combat::wide_fight> of;
    held_fight() = default;
    held_fight(const held_fight& o)
        : of(o.of ? std::make_unique<combat::wide_fight>(*o.of) : nullptr) {}
    held_fight& operator=(const held_fight& o) { return *this = held_fight(o); }
    held_fight(held_fight&&) = default;
    held_fight& operator=(held_fight&&) = default;
    combat::wide_fight* operator->() const { return of.get(); }
    combat::wide_fight& operator*() const { return *of; }
};

/// (A copy of a world is the same moment again, to be stepped on alone: photo mode does.)
class world {
public:
    /// `env` gives the tables the world's maths needs (its table of bodies is made the technical
    /// ceiling's size); `ticks_per_second` turns the seconds of velocities and spins into ticks.
    /// `scenery_bodies` and `sky_bodies` are how many bodies of a star system's scenery and sky it
    /// takes, as the game's fights do (`rules/fight_world.json`).
    world(combat::environment env, int ticks_per_second, int scenery_bodies = 0,
          int sky_bodies = 0);

    combat::wide_fight& fight() { return *fight_; }
    const combat::wide_fight& fight() const { return *fight_; }
    int ticks_per_second() const { return rate_; }

    /// Where the boxes of the bodies' hulls are found (none: every body is the sphere of its
    /// radius). Taken for the bodies put in after it.
    void set_hulls(hull_finder find) { hulls_ = std::move(find); }

    /// Puts a body in the world at `now` (hidden where the record says it is not shown): its slot,
    /// or an error with words (an id already used, a model not found, the technical ceiling of
    /// bodies reached).
    core::result<int> add(const body_record& b, const model_finder& find, std::int64_t now);
    /// One more than the highest slot a body may be in.
    int slots() const { return static_cast<int>(slots_.size()); }
    /// Whether a body is a ship or a craft: what a camera is kept out of.
    bool solid(int slot) const;
    /// The shape of a body's hull (null: the sphere of its radius, or no body there), and its
    /// radius in whole units.
    const combat::wide::shape* hull(int slot) const;
    std::int32_t radius(int slot) const;
    /// The slot of the body called `id` (-1: none).
    int slot_of(std::string_view id) const;
    /// Where a pilot's eye is in the body, from its centre along its own axes, whole units (none:
    /// its record gave none, or no body is there).
    std::optional<std::array<std::int32_t, 3>> eye(int slot) const;
    /// The `<set>:<mesh>` the body in `slot` was made of (empty: none there, or one of the star
    /// system's, a blast or a shot).
    const std::string& model_of(int slot) const;
    /// The id of the body in `slot` (empty: none there).
    const std::string& id_of(int slot) const;
    /// How many bodies are in it.
    std::size_t bodies() const { return ids_.size(); }

    void show(int slot, bool shown);
    bool shown(int slot) const;
    /// Takes a body out: its id may be given again.
    void remove(int slot);

    /// Where a body is (fine units, each axis within the world's range: a motion that would take
    /// it further holds it at the edge) and how it faces.
    vec64 at(int slot) const;
    const mat& facing(int slot) const;

    // The motions, each from `now` (see scene3d_track.h). A new place motion ends the last one, a
    // new turn the last turn; `place` ends both (`turn` none: the attitude is kept).
    void place(int slot, const vec64& at, const std::optional<std::array<angle, 3>>& turn,
               std::int64_t now);
    void move(int slot, std::vector<vec64> points, bool smooth, std::int64_t ticks, ease how,
              bool nose, std::int64_t now);
    void velocity(int slot, const vec64& per_second, std::int64_t now);
    /// To `to` in `ticks` on a curve that leaves at `leaving` (none: as the body goes now) and
    /// arrives at `arriving` (fine units a second), and then goes on so.
    void curve(int slot, const vec64& to, const std::optional<vec64>& leaving,
               const vec64& arriving, std::int64_t ticks, bool nose, std::int64_t now);
    /// How fast the body goes by its motion (fine units a second).
    vec64 going(int slot, std::int64_t now) const;
    /// (With a `part`, the leader's model holds it by that part: see scene3d_hold.h.)
    void follow(int slot, int leader, const vec64& offset, std::int64_t now, std::string part = {},
                const std::array<angle, 3>& held = {});
    /// How the body follows another (null: it follows none), whether it has a turn of its own, and
    /// whether any body is held by a part.
    const place_track* following(int slot) const;
    bool turning(int slot) const;
    bool any_held() const;
    void turn(int slot, const std::array<angle, 3>& to, std::int64_t ticks, ease how,
              std::int64_t now);
    void spin(int slot, const std::array<std::int64_t, 3>& degrees_a_second, std::int64_t now);
    void face(int slot, int target, const vec64& toward, std::int64_t ticks, std::int64_t now);

    /// Whether the body's timed motions are all at their end at `now` (a velocity, a follow and a
    /// spin never end: a body with one is still moving).
    bool still(int slot, std::int64_t now) const;

    // ---- how its model stands (for the picture alone) ------------------------------------------
    /// The body's model plays a clip (one with no name: it stands as its file leaves it).
    void animate(int slot, clip_track clip);
    /// The clips its model is still coming from, the oldest first.
    const std::vector<clip_track>& fading(int slot) const;
    /// The marks the body's clip has come to since this was last asked, up to `now` (none at the
    /// tick it was begun at: those of that moment come at the next).
    std::vector<const supply::clip_mark*> reach_marks(int slot, std::int64_t now);
    /// Turns or slides a named part of its model, from where the last turn or slide of it has come
    /// to: to `to` in `ticks`, or on at `degrees_a_second`.
    void turn_part(int slot, const std::string& part, const std::array<angle, 3>& to,
                   std::int64_t ticks, ease how, std::int64_t now);
    void spin_part(int slot, const std::string& part,
                   const std::array<std::int64_t, 3>& degrees_a_second, std::int64_t now);
    void slide_part(int slot, const std::string& part, const vec64& to, std::int64_t ticks,
                    ease how, std::int64_t now);
    /// Gives a shape of its model's face a level, in per cent, from what it has come to; or gives
    /// the face an expression's: every other shape a level was given goes to none.
    void set_shape(int slot, const std::string& shape, int level, std::int64_t ticks, ease how,
                   std::int64_t now);
    void express(int slot, const supply::face_expression& look, int level, std::int64_t ticks,
                 ease how, std::int64_t now);
    const std::vector<shape_track>& shapes_of(int slot) const;
    /// What a body is saying with the mouth of its model.
    struct speech {
        animation::spoken_line line;
        supply::model_mouth mouth;
        int saying = 0; ///< tells the line from the others
    };
    /// Its mouth moves for a line, in place of the one before; and goes shut for the line `saying`
    /// (if it is that one it says still).
    void speak(int slot, speech line);
    void hush(int slot, int saying, std::int64_t now);
    /// (Null: it has said nothing.)
    const speech* speech_of(int slot) const;
    const clip_track& clip_of(int slot) const;
    const std::vector<part_track>& parts_of(int slot) const;
    /// Whether the body's clip, or what was done to its part `part`, is at its end at `now` (a loop
    /// and a spin never are; nothing always is).
    bool clip_done(int slot, std::int64_t now) const;
    bool part_done(int slot, std::string_view part, std::int64_t now) const;

    // ---- effects ------------------------------------------------------------------------------
    /// Puts a blast in the world at `now`, as a fight's `explode` makes one: at `at`, going on by
    /// `per_tick` (fine units a tick), turned as `turn` says, of a body of `radius` units, for
    /// `life` frames of four ticks; drawn as the explosion's models of the set at `set_place` in
    /// the painter's table (its next one each frame, as a fight's), or as a burst where the pack's
    /// effects have one for the radius. Its slot, or an error past the technical ceiling of
    /// blasts. It has no id, and goes by itself at its end.
    core::result<int> add_blast(const vec64& at, std::int32_t radius, const vec64& per_tick,
                                const std::array<angle, 3>& turn, std::uint16_t set_place, int life,
                                std::int64_t now);
    /// Puts a shot (of the model `model`, of the player's side or not) in the world at `at`: its
    /// slot, or an error past the technical ceiling of shots. It has no id; it is put where it
    /// goes by `place`, and taken out by `remove`.
    core::result<int> add_shot(const found_model& model, bool ours, const vec64& at,
                               std::int64_t now);
    /// Whether the body in `slot` is a blast; how many blasts and shots there are.
    bool blast(int slot) const;
    /// Whether the body in `slot` is a shot (put where it goes, a tick at a time).
    bool shot(int slot) const;
    int blasts() const { return blasts_; }
    int shots() const { return shots_; }
    /// The optional surfaces a body shows (bits 0 to 7).
    void set_lights(int slot, int bits);
    /// Lights a body up (or shows its shield, as its boxes) from `now` until the tick `until`.
    void flash(int slot, std::int64_t until, bool shield, std::int64_t now);
    /// Whether the body is lit up at the tick the world was last stepped to, and whether as its
    /// shield.
    bool lit(int slot) const;
    /// The boxes of a body's hull (empty: none, the sphere of its radius).
    const std::vector<combat::hit_box>& boxes(int slot) const;
    /// How far a body went by its motions from the tick before to the last one stepped to (fine
    /// units): a body put somewhere (`place`), or brought to a body it begins to follow, went
    /// nowhere in that tick.
    vec64 went(int slot) const;
    /// What tells the body in `slot` from those it held before and will hold after (0: none
    /// there).
    std::uint64_t serial(int slot) const;
    /// The tick the world was last stepped to.
    std::int64_t stepped() const { return stepped_; }

    /// Puts every body where its motions have it at `now`, and turns a star system's bodies that
    /// turn once for each tick gone since the last time (as a fight's step turns them once a
    /// frame).
    void step(std::int64_t now);

    // ---- a star system ------------------------------------------------------------------------
    /// Puts a star system's bodies in the world, as a fight there has them (screens/system_look.h):
    /// its scenery among the bodies, each by its id (`sys.world`...), its sky's in the sky. All or
    /// none: false where the world cannot take them all (the game's numbers), and none is put. The
    /// world takes one system only (false for a second one). A body of the system is never moved
    /// by the motions here; it may be shown and hidden.
    bool place_system(const screens::system_look& look, std::int64_t now);
    /// Whether a body is one of the star system's.
    bool of_system(int slot) const;
    /// The place in the world's sky of the star system's body of the sky called `id` (-1: none).
    int sky_of(std::string_view id) const;
    /// Where the body of the sky `index` is, whole units from the origin.
    std::array<std::int64_t, 3> sky_at(int index) const;
    /// The docking place of the star system's body in `slot` now (none: it has none).
    std::optional<combat::wide::wide_world::dock_place> dock_of(int slot) const;
    /// The index among the world's bodies of each of the system's bodies of scenery, as the
    /// painter takes them (-1: not put, or hidden now), and the place in its sky of each of its
    /// sky's.
    const std::vector<int>& scenery_shown() const { return shown_index_; }
    const std::vector<int>& sky_index() const { return sky_index_; }

private:
    struct entry {
        std::string id;
        std::string model;       ///< its record's `<set>:<mesh>` (empty: a body of the system)
        std::uint16_t state = 0; ///< as shown (category and owner)
        bool shown = true;
        /// A body of the star system: placed and turned by the world's own scenery, never by a
        /// motion, and kept out of (by cameras) where it is solid.
        bool system = false, solid = false;
        /// A blast (put where its start and its drift say, its frames counted from `made`), or
        /// a shot: neither is the scene's own, nor has an id.
        bool blast = false, shot = false;
        std::int64_t made = 0;
        int life = 0;
        vec64 drift;
        std::int64_t lit_until = -1; ///< lit up until this tick (-1: not)
        bool shield = false;         ///< lit as its shield
        bool lit_now = false;        ///< lit at the tick last stepped to
        vec64 before;                ///< where it was the tick before the last stepped to
        bool jumped = false;         ///< it is put somewhere at its next step (a new follow)
        std::uint64_t serial = 0;
        body_kind kind = body_kind::ship;
        std::vector<combat::hit_box> boxes;
        std::shared_ptr<const combat::wide::shape> hull; ///< its boxes (null: none)
        std::optional<std::array<std::int32_t, 3>> eye;  ///< its record's (whole units)
        place_track place;
        turn_track turn;
        clip_track clip;
        std::vector<clip_track> fading; ///< what the clip is being come to from
        std::vector<part_track> parts; ///< of its model, each once
        std::vector<shape_track> shapes; ///< of its model's face, each once
        std::optional<speech> says;
        vec64 at;               ///< where it is (fine units, 64 bits: the track's own)
        std::array<angle, 3> angles{}; ///< heading, pitch, roll as last set
    };
    entry* at_slot(int slot);
    /// What is done to the part `part` of the body's model, made where nothing was yet (null: no
    /// body is there).
    part_track* part_at(int slot, const std::string& part, std::int64_t now);
    const entry* at_slot(int slot) const;
    /// Writes the entry's place and attitude into the world's body.
    void put(int slot);
    /// The angles of the body's attitude now.
    std::array<angle, 3> angles_now(int slot) const;
    void place_follower(int slot, std::int64_t now, int depth);

    held_fight fight_;
    int rate_ = 70;
    hull_finder hulls_;
    std::map<std::string, int, std::less<>> ids_;
    std::vector<std::optional<entry>> slots_;
    bool system_ = false;
    int own_ = 0;                ///< bodies of the scene's own (not its star system's)
    int blasts_ = 0, shots_ = 0;
    std::uint64_t serials_ = 0;
    std::int64_t stepped_ = 0; ///< the tick last stepped to
    /// The first free slot from 2 (-1: none).
    int free_slot() const;
    std::int64_t turned_to_ = 0; ///< the tick the system's bodies have been turned to
    std::vector<int> scenery_index_, sky_index_, shown_index_;
    void count_shown();
    std::map<std::string, int, std::less<>> sky_ids_;
};

/// A body's place given in whole units, in fine ones.
vec64 fine_place(const std::array<std::int64_t, 3>& whole);

/// A place held within the world's range on each axis (a curve may go past its points, and a
/// follower's offset past its leader).
vec64 held_place(const vec64& v);

} // namespace starspeed::games::scene3d
