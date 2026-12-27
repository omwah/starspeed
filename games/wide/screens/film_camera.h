#pragma once
// A recording filmed: the camera a second input drives over a replay of the game, kept as a file
// beside the recording, and what a screen does to be seen through it. The camera is for drawing
// alone: nothing it is or does reaches the fight or the game's state.
//
// ## The file
//
// Text, one line to a key, in the order of their ticks (a tick is a tick of the replay, 70 to a
// second unless the recording was made at another rate):
//
//     starspeed-camera 1
//     # anything after a # is left out
//     140 cut 0 -51200 17920 0 -2048 0 60 level 1073741824 0 0 0 1073741824 0 0 0 1073741824
//     400 to 12800 -38400 17920 -3000 -2048 0 40
//     900 game
//
// `cut` puts the free camera there at once. `to` has it move there evenly from the key before.
// `game` goes back to the game's own view. Before the first key, and after `game`, the picture is
// the game's own; after the last `cut` or `to` the camera stays where that put it.
//
// The numbers of `cut` and `to` are: where the camera is from the ship flown, right, ahead and up
// in the world's axes, in 256ths of a unit; its heading, pitch and roll, in 65536ths of a turn;
// and the width of its view in degrees (15 to 100). `level` (on a `cut`, and kept for the `to` keys
// after it) is the attitude the three angles are measured in, nine numbers of a rotation in Q30; a
// `cut` without it measures them in the world's own axes.

#include "core/error.h"
#include "games/wide/screens/free_camera.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// The path of the free camera over a recording.
class camera_path {
public:
    struct key {
        enum class kind { cut, to, game };
        std::uint64_t tick = 0;
        kind how = kind::game;
        free_camera::pose pose; ///< (none of it for `game`)
    };
    std::vector<key> keys; ///< in the order of their ticks

    /// The camera at `tick` (none: the game's own view).
    std::optional<free_camera::pose> at(std::uint64_t tick) const;
    /// Whether the camera jumps to where it is at `tick`, so that a picture between the tick before
    /// and this one is not drawn part of the way.
    bool jumps_at(std::uint64_t tick) const;

    std::string text() const;
    /// Reads a file (`what` names it in the message, which says the line and what is accepted).
    static core::result<camera_path> parse(std::string_view text, const std::string& what);
    static constexpr std::size_t most_bytes = 16u * 1024 * 1024;
    static constexpr std::size_t most_keys = 200'000;
};

/// The camera as it was at each tick of a take, made into a path of as few keys as hold it.
class camera_take {
public:
    /// What was on display at `tick`: the free camera at `pose`, or (none) the game's own view;
    /// with `jumped`, the camera did not move there from where it was the tick before. A tick noted
    /// again is as noted last (and has jumped if either time said so).
    void note(std::uint64_t tick, const std::optional<free_camera::pose>& pose, bool jumped);
    /// Whether the camera was used at any tick.
    bool used() const;
    camera_path path() const;

private:
    struct sample {
        std::optional<free_camera::pose> pose;
        bool jumped = false;
    };
    std::map<std::uint64_t, sample> samples_;
};

/// The camera part of the way (`part` in 65536ths) from `a` to `b`, which are in the same level.
free_camera::pose camera_between(const free_camera::pose& a, const free_camera::pose& b,
                                 std::int32_t part);

/// What a picture is seen through while a recording is filmed: the camera at the tick before and at
/// the last (the picture falls between them as its `sub_tick` says).
struct film_shot {
    free_camera::pose before, now;
};

/// A screen that can be filmed with a free camera (a flight in the wide world).
class filmable {
public:
    virtual ~filmable() = default;
    /// Whether what is on display now can be seen from a free camera.
    virtual bool film_possible() const = 0;
    /// Puts `camera` where a take begins: where the view from outside is that is shown, else
    /// beside the ship, looking at it.
    virtual void film_start(free_camera& camera) = 0;
    /// One tick of `camera` as `in` asks, kept by the ship and out of the hulls.
    virtual void film_step(free_camera& camera, const free_camera_input& in) = 0;
    /// What the pictures drawn from now on are seen through (none: the screen's own view). It
    /// changes what is drawn and nothing else.
    virtual void film_show(const std::optional<film_shot>& shot) = 0;
};

} // namespace starspeed::games::screens
