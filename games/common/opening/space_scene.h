#pragma once

#include "core/rng.h"
#include "games/common/combat/world.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/starfield.h"

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::games::opening {

/// The first scene of the original's opening movie: stars streaming past while ships and a few
/// bodies cross the view, all of it timed by a clock that counts quarter seconds.
///
/// The scene runs on the same objects as a fight (positions, headings, speeds, a table of 30) and
/// the same stars, with nobody in control: a script of what each object does at what time moves
/// them. The camera never moves; the scene moves the objects past it. This class is the scene's
/// state and its script; `frame` runs one frame of it without drawing.
class space_scene {
public:
    /// The objects of the scene, by the place they have in the table.
    enum object_name {
        marker = 0,  ///< a point other objects look at (never drawn)
        first = 1,   ///< the first craft to cross (model 0)
        second = 2,  ///< the second (model 0, takes over from the first)
        third = 3,   ///< a body (model 1)
        fourth = 4,  ///< a body (model 2)
        fifth = 5,   ///< a body (model 3)
        eye = 6,     ///< not an object: its speed is the speed of the camera, which moves the stars
    };
    /// What the scene needs from outside.
    struct environment {
        const flight::flight_math* math = nullptr;
        const flight::starfield::tables* star_tables = nullptr;
        core::rng* rng = nullptr;
        /// The frame as the original works it out (see `flight::measure_frame`).
        int frame_rate = 15, frame_ticks = 4;
    };

    explicit space_scene(environment env);

    /// The set-up: the objects and the stars.
    void begin();
    /// One frame: the stars move, the objects turn toward what they look at and move along, the
    /// clock runs and the script acts on the objects. (`prepare` and `advance` are its two halves:
    /// the frame is drawn between them.)
    void frame();
    void prepare();
    /// `measured_ticks` is how long the frame turned out to take (the original measures it when the
    /// frame is done: the clock counts it, and the next frame moves by it); 0 leaves the timing as
    /// `set_frame_timing` had it.
    void advance(int measured_ticks = 0);

    /// The parts of the movie the scene runs through: the space scene proper (to clock 400); the
    /// same scene with the logo's title coming in over the stars (to clock 450); and the title
    /// with the last body flying past it (until the scene ends). In the last two the original's
    /// frame times the game twice, so its clock counts two frames' ticks for each frame of motion.
    enum class part { space, logo_in, logo_out };
    part current_part() const { return part_; }
    /// The space scene is over (its clock reached 400): the logo comes in. The bodies leave and the
    /// camera slows to a crawl.
    void begin_logo();
    /// The movie's last stretch alone, as the ship's arrival at the home base plays it: the same
    /// set-up, but the clock starts at 0x1E5 (the logo part, with no title), and none of the movie's
    /// own script runs but the last body's coming and the ending.
    void begin_arrival();
    /// The second timing call of a frame of the logo parts (it comes once the frame is shown).
    void advance_second_call(int ticks);
    /// The frames the logo has been coming in for, and where the title sits once it flies (rows).
    int logo_frames = 0;
    int logo_y = 0x51;

    /// The scene's clock, in quarter seconds (it counts every 15 ticks of the game's 60 Hz clock).
    int clock = 0;

    /// The table of objects. An object with `damage_taken` set is out of sight; `target` is the
    /// index of what it looks at (-1: nothing).
    combat::world objects;
    flight::starfield stars;
    /// Whether every star moves, or only every other one.
    bool all_stars_move = true;
    /// Someone pressed a key: the script stops bringing in new things.
    bool cut_short = false;
    /// The turn the stars are given each frame (they slide sideways), and the lights of the
    /// cockpit scene that comes after (on or off), and a flag the movie's effects use.
    std::int16_t star_yaw = 0;
    std::array<bool, 3> lights{false, false, false};
    bool lights_on = true;
    /// Whether colour 13 blinks (the original's flag); while it does not, the colour is
    /// the grey the script set.
    bool flashing = true;
    /// The angles the parts of a model that turn are at (nine spin round, each faster than the
    /// last, a frame at a time), as the first of the original's animation array they start at.
    std::array<std::uint16_t, 9> spin{};
    /// How long the frame about to run is (the original measures how long the last one took: the
    /// first frame of the movie follows its set-up, which is slow).
    void set_frame_timing(int rate, int ticks);
    /// What a model's moving parts are told: the lights, then the spin and its negative.
    std::array<std::int16_t, 32> animation() const;

    /// A line the star streak draws: from where a star was to where it is, in pixels from the
    /// middle of the screen.
    struct streak {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0, colour = 0;
    };
    /// The streaks the last frame made (the next picture has them on it).
    std::vector<streak> streaks;

    /// The width and height of the screen the scene is on (the stars' field).
    static constexpr int screen_width = 320, screen_height = 200;
    /// Where the stars' positions are measured from.
    static constexpr int centre_x = 0x9F, centre_y = 99;

private:
    void run_clock();
    void script_first_crafts();  ///< the first craft turns, the second takes over and turns
    void script_fourth_body();   ///< the camera slows, the fourth body comes and goes
    void script_third_body();    ///< the third body, the marker, the camera's speeds
    void script_last_body();     ///< the last body is placed
    void script_ending();        ///< the fifth body, the end of the scene
    void script_logo();          ///< the title's flight: the bodies that fly past it
    void move_stars();
    void streak_stars();         ///< every star moves once more, leaving a line
    void place_marker(std::int16_t y, std::int16_t z);
    environment env_;
    int ticks_toward_quarter_ = 0;
    // What the script has done already.
    part part_ = part::space;
    bool logo_placed_ = false;
    bool arrival_ = false;
    void script_arrival();
    bool fourth_placed_ = false, marker_placed_ = false, camera_set_ = false, last_placed_ = false,
         last_set_ = false, ending_begun_ = false, drifting_ = false;

public:
    /// The scene has run its course (the rest is for the movie to continue with).
    bool ended = false;
};

} // namespace starspeed::games::opening
