#pragma once
// The motions of a 3D scene's bodies (see docs/modding/experimental/scenes-3d.md): a place that
// goes along a line or a smooth path in a number of ticks, a velocity, a place kept in a leader's
// axes, and a turn to an attitude, a spin, and a turn that faces a place. Everything is whole
// numbers (the wide world's own maths), worked out from the tick the motion began and the tick it
// is now, never from the tick before: the same motion comes out the same at any tick on every
// compiler and machine, and a motion is exactly at its end at its last tick.
//
// Units: places in fine units (256 to a whole unit) in the world's axes (x right, y ahead, z up);
// angles 2^32 to the turn; times in ticks of the game's clock; a share of a motion in Q16 (65536
// is the whole of it).

#include "games/common/supply/model_moves.h"
#include "games/wide/combat/wide_math.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::scene3d {

using combat::wide::angle;
using combat::wide::mat;
using combat::wide::vec64;

/// One whole of a motion's share (Q16).
inline constexpr std::int64_t whole_share = 65536;

/// How a timed motion goes from its start to its end: evenly (`linear`), starting slowly (`in`),
/// ending slowly (`out`), or both (`in_out`).
enum class ease { linear, in, out, in_out };

/// The easing named (`linear`, `in`, `out`, `in_out`), or none.
std::optional<ease> ease_named(std::string_view name);

/// The share of the way a motion eased by `e` has gone when `share` of its time has (both Q16, 0
/// to 65536). Exact at both ends, never going back as the time goes on.
std::int64_t eased(ease e, std::int64_t share);

/// The share of the time from `begun` over `ticks` at the tick `now`: 0 before, the whole from
/// `begun + ticks` on (a motion of 0 ticks is at its end at once).
std::int64_t share_of_time(std::int64_t begun, std::int64_t ticks, std::int64_t now);

/// A place along `points` (2 or more, fine units) `share` of the way (Q16): along straight lines
/// (`smooth` false) or along a Catmull-Rom curve through them, its ends held (`smooth`). Each
/// stretch between two points takes the same share of the time. Exactly the first point at 0 and
/// the last at the whole.
vec64 along(const std::vector<vec64>& points, bool smooth, std::int64_t share);

/// The angle that is `share` (Q16) of the short way from `from` to `to`.
angle angle_between(angle from, angle to, std::int64_t share);

/// An angle from whole degrees (any number of them; whole turns come round).
angle angle_of_degrees(std::int64_t degrees);

/// The heading and pitch that look from `from` to `to` (none where they are the same place).
std::optional<std::array<angle, 2>> facing_toward(const vec64& from, const vec64& to);

/// A place in `leader` axes (`offset`, fine units: right, ahead, up) from the leader's place.
vec64 in_axes_of(const vec64& leader_at, const mat& leader_facing, const vec64& offset);

/// What moves a body's place.
struct place_track {
    enum class kind {
        none,     ///< it stays where it is
        path,     ///< along `points` from `begun` in `ticks`
        velocity, ///< from `from` at `per_second` fine units a second, from `begun`
        follow,   ///< `offset` in the axes of the body `leader`; with a `part`, at its middle
        curve     ///< from `from` going `leaving` to `points[0]` going `arriving`, in `ticks`
                  ///< ticks from `begun` (a cubic curve), and on at `arriving` after that
    };
    kind what = kind::none;
    std::vector<vec64> points;
    bool smooth = false;
    ease how = ease::linear;
    std::int64_t begun = 0, ticks = 0;
    vec64 from, per_second, offset;
    vec64 leaving, arriving; ///< (`curve`) the velocity at each end, fine units a second
    int leader = -1;
    /// (`follow`) The part of the leader's model that holds the body (empty: none does): a picture
    /// has it there, `offset` from it and turned by `held` (scene3d_hold.h).
    std::string part;
    std::array<angle, 3> held{};
    bool nose = false; ///< the body faces the way it goes (`path` only)

    /// Whether a timed motion is at its end at `now` (a velocity or a follow never is; nothing
    /// always is).
    bool done(std::int64_t now) const;
};

/// Where a body on a curve (`place_track::kind::curve`) is at the tick `now`, and how fast it
/// goes then (fine units a second), with `ticks_per_second` ticks to the second.
vec64 curve_at(const place_track& t, std::int64_t now, int ticks_per_second);
vec64 curve_going(const place_track& t, std::int64_t now, int ticks_per_second);

/// What turns a body.
struct turn_track {
    enum class kind {
        none,   ///< it keeps its attitude
        turn,   ///< from `from` to `to` (heading, pitch, roll) from `begun` in `ticks`
        spin,   ///< from `from` at `per_second` (whole degrees a second each) from `begun`
        face    ///< toward the body `target` or the place `toward`, from `from` in `ticks`, and
                ///< then on toward it
    };
    kind what = kind::none;
    std::array<angle, 3> from{}, to{};
    std::array<std::int64_t, 3> per_second{};
    ease how = ease::linear;
    std::int64_t begun = 0, ticks = 0;
    int target = -1;
    vec64 toward;

    bool done(std::int64_t now) const;
};

/// The angles of a spin at `now`: `from` turned by the degrees a second for the ticks gone, at
/// `ticks_per_second`.
std::array<angle, 3> spun(const turn_track& t, std::int64_t now, int ticks_per_second);

/// A clip of its model that a body plays, for the picture alone: what it was begun with. Where in
/// the clip it is at a moment is worked out when it is drawn (scene3d_poses.h). Times within the
/// clip are in millionths of a second.
struct clip_track {
    std::string clip; ///< its name (empty: none, the model stands as its file leaves it)
    std::int64_t begun = 0;
    std::int64_t length = 0, from = 0; ///< the clip's, and where in it it began
    int speed = 100;                   ///< per cent; below 0 it goes backwards (never 0)
    bool loop = false;
    /// How many ticks it takes, from `begun`, to come to it from the clips before it.
    std::int64_t blend = 0;
    /// Its named moments (null: none), and the tick they have been looked for up to (below
    /// `begun`: not yet).
    std::shared_ptr<const std::vector<supply::clip_mark>> marks;
    std::int64_t marked = -1;

    /// How many ticks it lasts from `begun` (none: a loop never ends).
    std::optional<std::int64_t> ticks(int ticks_per_second) const;
    /// Whether it is at its end at `now`, where it stays (no clip always is, a loop never).
    bool done(std::int64_t now, int ticks_per_second) const;
    /// Whether nothing is left at `now` of what it came from.
    bool come(std::int64_t now) const { return now >= begun + blend; }
};

/// The marks of a clip that it comes to after the tick `before`, up to and with the tick `now`
/// (with those at the moment it began at, where `before` is below the tick it was begun at), in the
/// order it comes to them. One it comes to several times, in a short loop, is there once.
std::vector<const supply::clip_mark*> marks_reached(const clip_track& clip, std::int64_t before,
                                                    std::int64_t now, int ticks_per_second);

/// What a script does to one named part of a body's model, over what a clip does to it: a turn
/// about its own middle and a slide, in the model's axes. For the picture alone.
struct part_track {
    std::string part;
    turn_track turn; ///< a turn or a spin (never `face`)
    vec64 from, to;  ///< the slide (right, ahead, up; fine units)
    std::int64_t begun = 0, ticks = 0;
    ease how = ease::linear;

    bool done(std::int64_t now) const { return turn.done(now) && now >= begun + ticks; }
};

/// How much more of one shape of its model's face a script gives a body than its clip does. For the
/// picture alone.
struct shape_track {
    std::string shape;
    std::int64_t from = 0, to = 0; ///< 256 to the per cent
    std::int64_t begun = 0, ticks = 0;
    ease how = ease::linear;
};
/// How much of it there is at `now` (256 to the per cent).
std::int64_t shaped_by(const shape_track& t, std::int64_t now);
/// Brings `shape` among `shapes` to `level` per cent in `ticks` from `now`, from as much of it as
/// there is then; and brings them all to `look`, each of its shapes times `level` per cent, every
/// other to none.
void set_shape(std::vector<shape_track>& shapes, const std::string& shape, int level,
               std::int64_t ticks, ease how, std::int64_t now);
void express(std::vector<shape_track>& shapes, const supply::face_expression& look, int level,
             std::int64_t ticks, ease how, std::int64_t now);

/// The angles a turn or a spin has reached at `now`.
std::array<angle, 3> turned_by(const turn_track& t, std::int64_t now, int ticks_per_second);
/// How far the part has been slid at `now`.
vec64 slid_by(const part_track& t, std::int64_t now);

} // namespace starspeed::games::scene3d
