#pragma once

#include "core/rng.h"
#include "games/common/flight/flight_math.h"

#include <array>
#include <cstdint>

namespace starspeed::games::flight {

/// The specks of light that stream past the cockpit window and show the ship's speed and turns:
/// thirty points in a space measured in 64ths of a pixel, round the middle of the view. Flying
/// forward pushes each outward from the middle (the nearer ones faster); turning slides them
/// across the view and a roll turns them about its middle. One that leaves the view comes back in
/// the middle, and one that crosses the edge of the field wraps to the other side.
class starfield {
public:
    static constexpr int count = 30; ///< the original games' number of stars
    /// The most stars a game may have; `size()` of them are used.
    static constexpr int capacity = 64;
    /// How many stars there are (`count` unless a game says otherwise: set before `scatter`).
    int size() const { return size_; }
    void set_size(int stars) { size_ = stars < 1 ? 1 : stars > capacity ? capacity : stars; }
    /// The stars keep their places in 64ths of a unit in 16 bits: a field is at most this many
    /// units each way (a wider one is taken as this), and they are put at random over at most
    /// `most_spread` units (a wider spread is taken as this).
    static constexpr int most_field = 511, most_spread = 2 * most_field + 1;
    /// What the game keeps in its data: the colour of a star by how bright it is (five entries),
    /// and the divisor that makes a ship's speed push the stars out (by speed in tens).
    struct tables {
        std::array<std::int16_t, 5> colours{};
        std::array<std::int16_t, 25> speeds{};
        /// In VGA the game does not use the five colours: a star's colour is its brightness
        /// (0..35, by depth and a little chance) over the grey ramp that starts at colour 36.
        bool vga_ramp = false;
    };

    /// What moves the stars during one frame.
    struct motion {
        std::int16_t yaw = 0, pitch = 0, roll = 0; ///< the angles turned
        int speed = 0;                             ///< the ship's speed
        int frame_ticks = 4;
        /// How far the field reaches: the last column and row of the surface the stars are drawn
        /// on (the cockpit's view is 255 x 105, the whole screen 319 x 199).
        int field_width = 255, field_height = 105;
        /// Only every other star moves (the opening scene stops half of them when it slows down).
        bool odd_only = false;
    };

    /// Scatters the stars over a window `width` x `height` pixels, with colours and depths.
    void scatter(core::rng& rng, const tables& t, int width, int height);
    /// Moves them for one frame.
    void step(const flight_math& math, core::rng& rng, const tables& t, const motion& m,
              int window_width, int window_height);

    /// Where one star was and where it has gone (64ths of a pixel).
    struct run {
        std::int16_t from_x = 0, from_y = 0, to_x = 0, to_y = 0;
    };
    /// Moves every star out from the middle once, as `step` does but with no turning and no
    /// wrapping, and says where each went from and to. A star that is outside the field to begin
    /// with is put at random in the middle first.
    std::array<run, capacity> run_out(core::rng& rng, const tables& t, int speed, int frame_ticks,
                                      int field_width, int field_height, int window_width,
                                      int window_height);

    /// A star's place and colour on the screen, relative to the middle of the view.
    struct star {
        int x = 0, y = 0;
        int colour = 0;
    };
    star at(int i) const;
    /// What the last step drew a star as: a line from where the push began to where it ended
    /// (the same point when the ship is not pushing), in pixels from the middle of the view.
    struct streak {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    streak streak_of(int i) const;

    // The raw state, as the game keeps it (positions in 64ths of a pixel).
    std::array<std::int16_t, capacity> x{}, y{};
    std::array<std::uint16_t, capacity> depth{}; ///< 0..4: the nearer, the faster
    std::array<std::int16_t, capacity> colour{};
    /// The ends of each star's last push (64ths of a pixel); both are the star's place when it was not pushed.
    std::array<std::int16_t, capacity> from_x{}, from_y{}, to_x{}, to_y{};

private:
    int size_ = count;
};

} // namespace starspeed::games::flight
