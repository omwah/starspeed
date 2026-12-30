#pragma once
// Where everything of the cockpit goes: the view's window, the instruments on the panels, the
// radar, the target's display, the line under the view, the missile's panel and the plain view of
// a fight without a cockpit picture. Every place is in units of the cockpit's space; every colour
// is a palette entry.

#include "content/content.h"
#include "core/layout.h"
#include "games/common/flight/radar.h"
#include "games/common/screens/port_readout_layout.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// A rectangle of the cockpit's space.
struct cockpit_rect {
    int x = 0, y = 0, w = 0, h = 0;
    friend constexpr bool operator==(const cockpit_rect&, const cockpit_rect&) = default;
};

/// The palette entries a layer of the view draws in, dim to bright (or far to near), and the
/// colours to put in them where a layout gives them.
struct layer_colours {
    static constexpr int most = 8;
    int count = 0; ///< how many entries (0: the layer takes the stars' own)
    std::array<std::uint8_t, most> entries{};
    bool has_rgb = false; ///< `rgb` holds a colour for each entry
    std::array<std::array<std::uint8_t, 3>, most> rgb{};
    friend constexpr bool operator==(const layer_colours&, const layer_colours&) = default;
};

/// A sky of stars at fixed directions, in place of the stars' field.
struct sky_layout {
    int stars = 0;    ///< how many (0: no sky)
    int seed = 1;     ///< the sky's own random seed
    int bright = 4;   ///< per cent of the stars that are drawn as a plus
    int band = 0;     ///< per cent of the stars that lie along a band across the sky
    int stretch = 40; ///< per cent of the way to the middle a star is drawn out at `streak` 100
    /// In a wide fight a star is drawn out from the point the ship's real velocity heads for (its
    /// nose, its drift, gravity and recoil together), not from the view's middle.
    bool streak_from_motion = false;
    layer_colours colours;
    friend constexpr bool operator==(const sky_layout&, const sky_layout&) = default;
};

/// Specks of dust in a cube round the eye, which show how fast the ship goes.
struct dust_layout {
    int count = 0;         ///< how many (0: none)
    int box = 512;         ///< half the cube's side, in the world's units (a power of two)
    int near = 32;         ///< a speck nearer than this is not drawn
    int trail = 0;         ///< per cent of a frame's movement drawn as a line
    int drive_speed = 100; ///< per cent of the ship's speed the dust moves at in the spindrive
    layer_colours colours;
    friend constexpr bool operator==(const dust_layout&, const dust_layout&) = default;
};

/// A piece cut from a picture (at `cut_x`, `cut_y`) and put at `x` across.
struct cockpit_cut {
    int cut_x = 0, cut_y = 0, x = 0;
    friend constexpr bool operator==(const cockpit_cut&, const cockpit_cut&) = default;
};

/// One colour of a picture shown as another.
struct cockpit_swap {
    std::uint8_t from = 0, to = 0;
    friend constexpr bool operator==(const cockpit_swap&, const cockpit_swap&) = default;
};

/// What a bar on the cockpit's panel shows of the ship (see `cockpit_layout::bars`).
enum class bar_source : std::uint8_t {
    gauge,        ///< the working share of the ship's gauge `index` (a bay's, as the ship says)
    power,        ///< the power the ship's parts give
    shield_front, ///< the shield before the ship
    shield_back,  ///< the shield behind it
    drive,        ///< how much of the drive works
    plating,      ///< the ship's own plating
    fuel,         ///< what is in the tank (500 is a full one)
    item,         ///< how many of the ship's spares are of the item named
    speed,        ///< the ship's speed (a bar has no reading of it where nothing says it)
    integrity,    ///< how many of the ship's fitted parts work
    ebb_days,     ///< the day of a run that has a last day (the game's clock; 0 where it has none)
    thrusters,    ///< how much the maneuvering thrusters are used, in thousandths (0 to 1000)
    hull,         ///< how sound the ship's hull is, in percent (0 for a ship with none)
    variable      ///< the game's variable named (a story's or a script's; 0 where it is none)
};

/// One bar on the cockpit's panel: a place that fills from one end in step with a reading of the
/// ship, in a colour over a back colour, with an optional frame.
struct cockpit_bar {
    /// The most characters of an item's id, and the most bars a layout has.
    static constexpr std::size_t most_item = 31;
    static constexpr std::size_t most_variable = 63; ///< of a variable's name
    static constexpr std::size_t most = 24;
    cockpit_rect area{};
    bool upright = false; ///< filling from the bottom up (otherwise from the left)
    bar_source from = bar_source::gauge;
    int index = 0; ///< which gauge, for `gauge`
    int full = 1;  ///< the reading at which the bar is full (more than it)
    std::uint8_t colour = 0, back = 0;
    std::optional<std::uint8_t> frame;      ///< a border a unit wide, inside `area`
    std::array<char, most_item + 1> item{}; ///< the id of the item, for `item`
    /// For a shield's bar: what is turned aside over and above the shield (a percent of all hits)
    /// is laid over the bar from its start, full at `over_full` (0: not shown).
    int over_full = 0;
    std::uint8_t over_colour = 0;
    std::array<char, most_variable + 1> variable{}; ///< its name, for `variable`

    /// The variable's name.
    std::string_view variable_name() const { return std::string_view(variable.data()); }
    /// The item's id.
    std::string_view item_id() const { return std::string_view(item.data()); }
    friend constexpr bool operator==(const cockpit_bar&, const cockpit_bar&) = default;
};

/// What an indicator lamp on the cockpit's picture shows.
enum class indicator_source : std::uint8_t {
    view_window ///< whether the view looks out of the window `index` of `windows`
};

/// One lamp of the cockpit's picture that is painted in one of two colours: `on` while its reading
/// is true, `off` otherwise.
struct cockpit_indicator {
    static constexpr std::size_t most = 16;
    cockpit_rect area{};
    std::uint8_t off = 0, on = 0;
    indicator_source from = indicator_source::view_window;
    int index = 0; ///< which window, for `view_window`
    friend constexpr bool operator==(const cockpit_indicator&, const cockpit_indicator&) = default;
};

/// A window of the ship the view can look out of: where the eye is from the ship's centre (as
/// `eye`), and the way it looks from the ship's nose, `yaw` to the right and `pitch` up, 65536 to
/// the turn.
struct cockpit_window {
    static constexpr std::size_t most = 8;
    int x = 0, y = 0, z = 0;
    int yaw = 0, pitch = 0;
    friend constexpr bool operator==(const cockpit_window&, const cockpit_window&) = default;
};

/// A place in the cockpit's space, or in a picture.
struct cockpit_point {
    int x = 0, y = 0;
    friend constexpr bool operator==(const cockpit_point&, const cockpit_point&) = default;
};

/// The needle frame (of `needles`, the first at rest) that a gauge shows for a `reading` out of
/// `full`: the reading is held between 0 and `full`, and the frame is the nearest one.
constexpr int gauge_needle_frame(int reading, int full, int needles) {
    const int held = reading < 0 ? 0 : reading > full ? full : reading;
    return (held * (needles - 1) * 2 + full) / (2 * full);
}

/// A dial on the cockpit's panel: a face with a needle, drawn from frames cut from one sheet (a
/// picture of the pack's) and laid at one place, which of them being a whole number worked out
/// from a reading. Nothing is turned or scaled as it is drawn. Either the compass (the way to a
/// chosen place, as a needle and a bead for how far above or below the nose it lies), a gauge
/// (a reading of the ship, as a needle that sweeps with it) or a plate (a reading of the ship in
/// words alone, with no dial).
struct cockpit_dial {
    /// The most characters of a sheet's name, and the most dials a layout has.
    static constexpr std::size_t most_name = 31;
    static constexpr std::size_t most = 4;
    enum class kind : std::uint8_t { compass, gauge, plate };
    kind what = kind::compass;
    cockpit_point at; ///< where the frames' top left corner is laid
    std::array<char, most_name + 1>
        sheet{};                    ///< the name of the pack's picture the frames are cut from
    int frame_w = 64, frame_h = 64; ///< the size of every frame
    /// The needle frames: `needles` of them from `needle_cut`, `needle_columns` to a row of the
    /// sheet, in the order of their numbers.
    int needles = 64, needle_columns = 16;
    cockpit_point needle_cut;
    cockpit_point face;                    ///< the dial lit
    std::optional<cockpit_point> face_dim; ///< the dial with no reading (compass: no place chosen)
    std::optional<cockpit_point> stowed;   ///< the needle at rest (compass: no place chosen)
    std::optional<cockpit_point> pip; ///< the lamp lit (compass: the place is in the sight; gauge:
                                      ///< the game says so, see `instrument_readings::clock`)
    std::optional<cockpit_point> socket; ///< an empty seat (the part is not fitted)
    /// The bead, for how far above or below the nose the place lies (compass): `elevations`
    /// frames from `elevation_cut` along the sheet, one for each `elevation_step` angle units
    /// (65536 to a turn), the middle one level.
    int elevations = 0, elevation_step = 1024;
    cockpit_point elevation_cut;
    /// The item that must be fitted, and working, for the dial to work (a gauge too, which then
    /// has a `socket` and a plate as a compass has): empty is any.
    std::array<char, cockpit_bar::most_item + 1> item{};
    /// What a gauge reads: a source as the bars have, and the reading at which the needle is at its
    /// last frame (a reading of 0 is the first).
    bar_source source = bar_source::speed;
    int index = 0, full = 1;
    std::array<char, cockpit_bar::most_variable + 1> variable{}; ///< its name, for `variable`
    /// A plate for words beside a compass: where it is laid, its size, its two frames and where in
    /// it the words start, and the colours of the words of a place chosen and of none.
    struct plate_place {
        bool has = false;
        cockpit_point at, cut, cut_dim, text;
        int w = 88, h = 22;
        std::uint8_t colour = 14, dim_colour = 8;
        std::array<char, 32> idle{}; ///< the words of a compass that works with no place chosen
        /// A gauge's words: this, with "{}" put for its reading and "{full}" for its `full`
        /// (empty: the plate has `idle`, or none).
        std::array<char, 32> format{};
        /// A reading at or under `warn_at` is written in `warn_colour` (-1: none is).
        int warn_at = -1;
        std::uint8_t warn_colour = 14;
        /// Whether the plate's frames are laid. A plate with no `cut` and no `cut_dim` lays none:
        /// it is a window painted in the cockpit's own picture, and only its words are drawn.
        bool laid = true;
        /// Whether the words are centred across the plate's width (they start at `text` if not;
        /// centred, only the rows down of `text` are used).
        bool centred = false;
        friend constexpr bool operator==(const plate_place&, const plate_place&) = default;
    } plate;

    /// The variable's name.
    std::string_view variable_name() const { return std::string_view(variable.data()); }
    /// The sheet's name.
    std::string_view sheet_name() const { return std::string_view(sheet.data()); }
    /// The item's id.
    std::string_view item_id() const { return std::string_view(item.data()); }
    /// The plate's words of a gauge.
    std::string_view plate_format() const { return std::string_view(plate.format.data()); }
    /// The plate's idle words.
    std::string_view idle_words() const { return std::string_view(plate.idle.data()); }
    friend constexpr bool operator==(const cockpit_dial&, const cockpit_dial&) = default;
};

/// A light of the cockpit in full colour that glows or blinks: a picture of the pack's laid over
/// the cockpit's own, as strongly as one of the colours that change on a palette cockpit is bright.
struct cockpit_glow {
    enum class kind : std::uint8_t {
        run,   ///< the glow that runs along the panels, at `step` of its five places
        flash, ///< the alarm's flash
        pulse,
        amber,
        blue,
    };
    std::string picture; ///< a plain name
    cockpit_rect at{};   ///< with no size, the picture's own, a pixel to a unit
    kind light = kind::run;
    int step = 0;
    friend bool operator==(const cockpit_glow&, const cockpit_glow&) = default;
};

/// How many seconds the forward view's label stays before it fades (the layout's `fore_fade_seconds`).
constexpr int default_fore_fade_seconds = 10;

/// The layout record of the cockpit and its views.
struct cockpit_layout {
    /// The space the cockpit is drawn in: its pictures (the cockpit's, the missile's panel and the
    /// bay's doors) are this size.
    core::layout_space space;
    /// The 3D view out of the ship, cleared on the panel; the sight is at its middle.
    cockpit_rect window{0x20, 1, 256, 106};
    /// How far the view's picture plane is from the eye, in the window's units (256 in the original
    /// games, whose window is 256 across): the window's half-width over half of this is the tangent
    /// of half the field of view (the original's 256-wide window shows 90 degrees), so a window
    /// several times as wide wants a longer one (a flat picture of a field wider than about 100
    /// degrees stretches whatever is at its edges).
    int focal = 256;
    /// Whether the player may choose the field of view in the Settings (the original games' view is
    /// fixed). When they do, the view's picture plane is `window.w / tan(field / 2)` away, whatever
    /// `focal` says (`focal` is then what the game's own field of view is, and the setting's
    /// default).
    bool field_of_view_setting = false;
    /// Whether the models (the ships' meshes and the original models alike) are drawn for square
    /// pixels, in the cockpit's view, the craft's and the target's display. The original games'
    /// pixels are taller than wide and the models are drawn a quarter lower to make up for it, so
    /// that a ball is a little flat on a picture whose pixels are square; with this set a ball is
    /// round there. What is placed over or behind the models (hit flashes, bursts, beams, the
    /// bracket and the mark, the stars, the dust and the far-off bodies) is projected the same
    /// way. A layout of square pixels (`space.shape`) that draws its own meshes sets it.
    bool square_models = false;
    /// The mark on the chosen target, in a wide fight (off in the original games, which put the
    /// bracket of `cockpit_content::bracket_picture` on it): four corners about the middle of
    /// what is seen of the ship, framing a far one and no further apart than `most` for a near
    /// one, an arrow at the view's edge toward one that is not in the view, and the radar's box
    /// round it in the same colour, at the rim for one past the radar's range. It is on where
    /// `shown`, and then replaces the bracket's picture.
    struct target_mark_style {
        bool shown = false;
        std::uint8_t colour = 0;
        int least = 16; ///< the least distance from the mark's middle to a side of its corners
        int arrow = 14; ///< the arrow's length
        int most = 26;  ///< the most of that distance (never under `least`)
        int stroke = 5; ///< how far each arm of a corner reaches back from it
        int padding = 5; ///< what is left between the ship as seen and the corners
        bool turret = false; ///< also in the view from the ship's blaster turret
        friend constexpr bool operator==(const target_mark_style&,
                                         const target_mark_style&) = default;
    } target_mark;
    /// The flight path marker, in a wide fight (none in the original games): a ring with short
    /// wings and a fin drawn where the view has the point the ship is really going toward, by its
    /// whole velocity and through the view's own camera. It is drawn first, so that the sight and
    /// the target's mark are over it wherever they cross. Where that point is out of the view, or
    /// behind, two open chevrons near the view's edge point the way to it. Nothing is drawn for a
    /// ship slower than `least_speed`. It only shows the fight: nothing of the fight reads it.
    struct flight_path_style {
        bool shown = false;
        std::uint8_t colour = 0;
        /// The colour put in that palette entry while the cockpit is shown, where `has_rgb`.
        bool has_rgb = false;
        std::array<std::uint8_t, 3> rgb{};
        int radius = 8;      ///< the ring's
        int wing = 7;        ///< how far each wing reaches out from the ring
        int fin = 5;         ///< how far the fin reaches up from it
        int arrow = 8;       ///< how far each arm of a chevron reaches back and out from its point
        int inset = 20;      ///< how far inside the view's edge the point of the arrow is
        int least_speed = 4; ///< in the fight's speed units
        friend constexpr bool operator==(const flight_path_style&,
                                         const flight_path_style&) = default;
    } flight_path;
    /// The stars' field: the last column and row the stars of a view wrap at.
    int star_field_w = 255, star_field_h = 105;
    /// How many stars the view has (30 in the original games; at most 64).
    int stars = 30;
    /// How many times as far from the view's middle each star is drawn (1 in the original games):
    /// the field itself is at most 511 units each way, so a larger window spreads it.
    int star_spread = 1;
    /// How much of each star's push is drawn as a line, in per cent (100 in the original games,
    /// which draw all of it): at the ship's own speed (`streak_sublight`) and in the spindrive
    /// between systems
    /// (`streak_light`). At 0 a star moves as a point; coming out of the drive takes the one to the
    /// other.
    int streak_sublight = 100, streak_light = 100;
    /// Where the pilot's eye is, from the ship's centre along the ship's own axes (`x` to its
    /// right, `y` ahead, `z` up), in the units of the ship's coordinates: the view, the sight, the
    /// target's bracket, the radar, the main gun's muzzle and what the sights are on all go from
    /// there. Zero (the original games') is the ship's centre.
    struct eye_place {
        int x = 0, y = 0, z = 0;
        friend constexpr bool operator==(const eye_place&, const eye_place&) = default;
    } eye;
    /// The windows of the ship the player may look out of in turn (the first `window_count`; none
    /// in the original games): the view is then drawn from the window's place and way, and
    /// nothing else of the fight changes. Before the first is chosen the view is from `eye`.
    std::array<cockpit_window, cockpit_window::most> windows{};
    int window_count = 0;
    /// Lamps of the cockpit's picture that show how the ship is (the first `indicator_count`;
    /// none in the original games).
    std::array<cockpit_indicator, cockpit_indicator::most> indicators{};
    int indicator_count = 0;
    /// A sky in place of the stars' field, and specks of dust near the ship (neither in the
    /// original games: `stars` and `count` are 0, which leaves the field as it is).
    sky_layout sky;
    dust_layout dust;
    /// How far the radar sees at its three levels, nearest first, where the game says so; none: the
    /// ranges of the cockpit's own data (3800, 6400 and 16384 in the original games).
    std::optional<std::array<int, 3>> radar_ranges;
    /// The palette entries of the four blinking lights: the alarm's flash, a pulse, an amber sweep
    /// and a blue sweep.
    std::array<int, 4> blink{13, 16, 17, 18};
    /// The radar's field on the panel (the marks are clipped to it; its middle is the ship's).
    cockpit_rect radar{0xA1, 0x7C, 100, 75};
    /// The size the radar is drawn at before it is put on the field above (0: the field's own, so
    /// that it is drawn as it is). A larger field than this is the same drawing scaled: a mark
    /// becomes a block, and a line is drawn between the blocks its ends are. The missile's panel
    /// has the drawing's own size, never scaled.
    int radar_field_w = 0, radar_field_h = 0;
    /// The target's display, where the chosen target turns.
    cockpit_rect display{0x3C, 0x7C, 100, 75};
    /// How far the display's picture plane is from its eye, in the display's units (256 in the
    /// original games): a display larger than 100 x 75 shows the target larger with a longer one.
    int display_focal = 256;
    /// The target's hull bar: the row it is drawn on and its middle, and the part of the row that
    /// is cleared for it (`clear_from` to `clear_to`); its whole length in one colour, what is left
    /// of it in another.
    struct hull_bar_place {
        int y = 0x78, middle = 0xA0, clear_from = 0x57, clear_to = 0xE7;
        std::uint8_t whole_colour = 13, left_colour = 4;
        friend constexpr bool operator==(const hull_bar_place&, const hull_bar_place&) = default;
    } hull_bar;
    /// The bar under the view that lines are put up in: cleared, and a line set in its middle at
    /// (`text_x`, `text_y`) across `clear.w`.
    struct message_place {
        cockpit_rect clear{73, 108, 174, 7};
        int text_x = 74, text_y = 109;
        std::uint8_t colour = 2;
        /// Where a line starts, before it is centred over `clear.w`, in the view from the ship's
        /// blaster turret; none (`in_turret` false, the original games') puts none up there.
        bool in_turret = false;
        int turret_x = 0, turret_y = 0;
        friend constexpr bool operator==(const message_place&, const message_place&) = default;
    } message;
    /// The word at the top left of the view that names it (a window of the ship, the turret), in a
    /// game that has `view_label` and where the player has it on. What the record does not give
    /// is `-1`: the place is a small way inside the window's top left corner, the colour is the
    /// message's, the dim colour (the forward view's) is the palette's nearest entry that is darker
    /// than the colour. `font` 0 is the small font of the message line, 1 the game's own.
    /// The forward view's word fades out after `fore_fade_seconds` in that view (0: never), in
    /// steps of ever darker palette entries over its last second (just gone where the palette
    /// has no darker entry), and comes back, dim, each time the view is looked at again; the
    /// words of the other views stay for as long as their view is on.
    struct view_label_place {
        bool given = false; ///< the record has a `view_label` object
        int x = -1, y = -1;
        int colour = -1, dim_colour = -1;
        int font = 0;
        int fore_fade_seconds = default_fore_fade_seconds;
        friend constexpr bool operator==(const view_label_place&, const view_label_place&) = default;
    } view_label;
    /// The readout that guides the pilot into a docking port, in a wide fight (none: not shown).
    std::optional<port_readout_place> dock_readout;
    /// The hoist by which the pilot leaves the helm: its place in the cockpit's picture, which
    /// the free pointer clicks, and the room it goes to, with its entry (empty: the first).
    struct hoist_place {
        cockpit_rect area{};
        std::string room, entry;
        friend bool operator==(const hoist_place&, const hoist_place&) = default;
    };
    std::optional<hoist_place> hoist;
    /// The gun's meter: a block of the picture bright while the gun is ready and dark from the top
    /// by what it has still to wait.
    cockpit_rect meter{0x12F, 0x13, 12, 0x15};
    /// The wait that darkens the whole of the meter (0: the original games' rule, which darkens a
    /// row for each 32 frames of the wait and so ends at 780 frames). With a number the meter is
    /// drained in proportion, from the top: a row for each `meter.h / meter_full` of the wait, all
    /// of it dark at the wait given here, or at the delay of the shot when the game says it
    /// (`panel_readings::gun_delay`), and every row below the dark ones is left as the picture
    /// has it, its dark-light colour turned bright. A gun whose delay is a few dozen frames wants
    /// it.
    int meter_full = 0;
    /// Whether the gun's meter, the missiles' crosses and the fuel gauge are drawn (each `true`,
    /// as in the original games). One that is not drawn leaves its place as the picture has it:
    /// for a ship that has no gun, no missiles or no tank to show.
    bool meter_shown = true, crosses_shown = true, fuel_shown = true;
    /// The crosses that show the missiles carried: two rows of four columns to a missile, the
    /// lower row (at `y` + 6) filled first from the right.
    cockpit_rect crosses{0x127, 0x31, 0x14, 10};
    /// How many missiles stand in a row of the crosses (four units each; 5 in the original games).
    int missiles_per_row = 5;
    /// The speed slider: the piece of the cockpit picture at (`cut_x`, `cut_y`), `w` x `h`, put in
    /// its column from `top` (at full speed) down by up to `travel`, nothing below `max_y`.
    struct slider_place {
        int x = 0x127, top = 0x3D, w = 10, h = 0x27, cut_x = 0x23, cut_y = 2, max_y = 99,
            travel = 0x25;
        /// The speed at which the piece is at the top of its column (0: 64, which is where the
        /// original games' best engines take it): a ship whose best speed is another has its own.
        int full = 0;
        /// Where `shown` (not in the original games) and the fight tells the ship's whole motion
        /// (a wide fight), the piece stands at the size of the ship's velocity, whichever way it
        /// goes, and not at its speed along the nose; a mark across the column shows how much of
        /// it is along the nose: two rows of `colour` between two rows of `edge`, reaching
        /// `overhang` units past each side of the column. Going backward the mark is at the
        /// column's rest. Both stop at the top of the column.
        struct true_speed_style {
            bool shown = false;
            std::uint8_t colour = 0, edge = 0;
            int overhang = 3;
            friend constexpr bool operator==(const true_speed_style&,
                                             const true_speed_style&) = default;
        } true_speed;
        /// Where `shown` (not in the original games), a small pointer at the left of the column at
        /// the throttle's setting, on the slider's own scale. It is a triangle `length` units
        /// high and long, pointing right, its point `gap` units left of the column's side: of
        /// `colour` with a rim of `edge`, solid where the setting is a speed and hollow where it
        /// is the engines' thrust (the flight assist off).
        struct throttle_tick_style {
            bool shown = false;
            std::uint8_t colour = 0, edge = 0;
            int length = 10; ///< even
            int gap = 4;
            friend constexpr bool operator==(const throttle_tick_style&,
                                             const throttle_tick_style&) = default;
        } throttle_tick;
        friend constexpr bool operator==(const slider_place&, const slider_place&) = default;
    } slider;
    /// The fuel gauge: the piece at (`cut_x`, the slider's `cut_y`), `cut_w` x `h`, cleared over
    /// `w` and sinking by up to `travel` from the slider's top as the tank empties; a line of
    /// `line_colour` runs down column `line_x` from the top to `max_y`.
    struct fuel_place {
        int x = 0x132, w = 0xB, h = 0x28, cut_x = 0x32, cut_w = 13, line_x = 0x13E, max_y = 100,
            travel = 0x26;
        std::uint8_t line_colour = 0x81;
        friend constexpr bool operator==(const fuel_place&, const fuel_place&) = default;
    } fuel;
    /// How the panels' lights are painted: by default each pixel of a light's place that is the
    /// colour of an unlit light becomes the colour of its state; with `fill` the whole place is
    /// painted in it, which needs no cells in the picture. `colours` (palette entries) are the
    /// colours of a light that holds nothing, one that is fitted but does not work, one that
    /// works and one that was hit; none given: the cockpit's own data's.
    struct light_paint {
        bool fill = false;
        std::optional<std::array<std::uint8_t, 4>> colours;
        friend constexpr bool operator==(const light_paint&, const light_paint&) = default;
    } lights;
    /// Bars on the panel that show the ship's power, shields, drive, plating, tank and stores, the
    /// first `bar_count` of them; none in the original games' cockpit.
    std::array<cockpit_bar, cockpit_bar::most> bars{};
    int bar_count = 0;
    /// Dials on the panel, the first `dial_count` of them; none in the original games' cockpit.
    std::array<cockpit_dial, cockpit_dial::most> dials{};
    int dial_count = 0;
    /// The entries that a pack's own colours (red, green and blue, or by name) are drawn in, each
    /// with its colour: put up while the cockpit is shown.
    struct own_entry {
        int entry = 0;
        std::array<std::uint8_t, 3> rgb{};
        friend constexpr bool operator==(const own_entry&, const own_entry&) = default;
    };
    std::vector<own_entry> own;
    /// The lights in full colour that glow and blink, drawn in their order (none in the original
    /// games' cockpit, which changes colours of its palette instead).
    std::vector<cockpit_glow> glows;
    /// The first of the five palette entries of the red glow along the panels.
    int glow_first = 26;
    /// The sight's colour.
    std::uint8_t sight_colour = 7;
    /// What the view turns to when a ray has done its harm.
    std::uint8_t glare_colour = 0x10;
    /// Where the bay's doors are put: their picture's top left corner (only what falls in the
    /// window is drawn).
    int doors_x = 0, doors_y = 0;

    /// What is flown away from the ship: the view across the top of the space, `view_h` rows
    /// (the turret's is the whole space), with the missile's panel under it.
    struct missile_place {
        int view_h = 0x72;
        /// The radar's field on the missile's panel (its size is the cockpit radar's).
        int radar_x = 0x6D, radar_y = 0x7C;
        /// The white-out over the view when the missile hits.
        std::uint8_t flash_colour = 13;
        /// The room of the three instruments at the right, cleared; nothing of them below `max_y`.
        cockpit_rect gauges{0xFA, 0x8E, 0x2B, 0x27};
        int gauges_max_y = 0xB4;
        /// The bottom the pieces rise from, and each piece's size.
        int piece_base = 0xB0, piece_w = 0x10, piece_h = 0x26;
        /// The strip filled beside them, and its colour.
        cockpit_rect filler{0x125, 0x8E, 3, 0x27};
        std::uint8_t filler_colour = 8;
        /// The pieces of the panel's picture for the craft's hull, speed and blasters' charge.
        cockpit_cut hull{0x96, 0xA1, 0x118}, speed{0x85, 0xA1, 0x109}, charge{0x74, 0xA1, 0xFA};
        /// The colours of the systems' bars that go dark (each `from` shows as `to`).
        std::array<cockpit_swap, 2> dark_bar{{{10, 0x0C}, {0x49, 0x1A}}};
        /// The name of the system last hit: at (`x`, `y`), centred over `w`, in two colours a
        /// pixel apart.
        cockpit_rect system_name{31, 174, 44, 7};
        std::uint8_t name_colour = 0x1A, name_shadow = 0x0C;
        /// The size the radar's drawing is put on the panel at (0: the drawing's own size, as the
        /// cockpit's radar does with `radar_field`): each mark is the block of pixels it covers.
        int radar_w = 0, radar_h = 0;
        /// How many rows a piece rises by at a full reading (32 in the original games, whose
        /// pieces are 38 high; a larger piece wants a larger number).
        int piece_rise = 32;
        /// The speed at which the speed's piece stands at its full height, and no speed takes it
        /// higher (0: 200, and the piece of a faster craft rises past it, as in the original
        /// games).
        int speed_full = 0;
        /// What the panel shows: the radar, and the three instruments (a piece that is not shown
        /// is not laid, and the blasters' charge is only ever shown for a craft that has blasters),
        /// the ship's systems' bars (gone dark as the ship's systems are) and the name of the
        /// system last hit. All shown in the original games.
        bool show_radar = true, show_hull = true, show_speed = true, show_charge = true,
             show_bars = true, show_name = true;
        friend constexpr bool operator==(const missile_place&, const missile_place&) = default;
    } missile;

    /// What a craft of one kind is flown from, where it is not the plain missile's panel: its own
    /// places and what it shows (the keys of `missile` it leaves out are the layout's), its own
    /// panel picture and a `frame` laid over its view (a canopy's struts, an armoured shell's
    /// plates; colour 0 lets the view show). Pictures are plain names of the game's pictures, the
    /// size of the space; an empty one is the missile's panel, or none.
    struct craft_place {
        /// The kind of craft (the number of its `launch_types`, from 0).
        int craft = 0;
        missile_place place;
        std::string panel, frame;
        friend bool operator==(const craft_place&, const craft_place&) = default;
    };
    /// The most kinds of craft a layout may give a place of their own.
    static constexpr std::size_t most_crafts = 8;
    std::vector<craft_place> crafts;
    /// The place the craft of kind `craft` is flown from (-1: the turret and the plain missile).
    const craft_place* craft_of(int craft) const {
        for (const auto& c : crafts)
            if (c.craft == craft)
                return &c;
        return nullptr;
    }

    /// A fight drawn without a cockpit picture: the view, and lines of text under it.
    struct plain_place {
        int view_w = 320, view_h = 150;
        int text_x = 8, banner_y = 4;
        /// The text's lines below the view, from its bottom.
        std::array<int, 3> lines{6, 18, 30};
        friend constexpr bool operator==(const plain_place&, const plain_place&) = default;
    } plain;

    friend constexpr bool operator==(const cockpit_layout&, const cockpit_layout&) = default;
};

/// How far inside the window's top left corner the view's label stands when the layout does not
/// say.
constexpr int view_label_margin_x = 4, view_label_margin_y = 3;

/// Where the view's label starts in the cockpit's space.
constexpr int view_label_x(const cockpit_layout& l) {
    return l.view_label.x >= 0 ? l.view_label.x : l.window.x + view_label_margin_x;
}
constexpr int view_label_y(const cockpit_layout& l) {
    return l.view_label.y >= 0 ? l.view_label.y : l.window.y + view_label_margin_y;
}

/// Which way a window of the ship looks, by its yaw: the nearest of the four quarters of the turn.
enum class view_direction : std::uint8_t { fore, starboard, aft, port };
view_direction window_direction(const cockpit_window& window);

/// The words that name the views (empty: that view has no label).
struct view_label_words {
    std::string fore = "FORE", starboard = "STARBOARD", aft = "AFT", port = "PORT",
                turret = "TURRET";
    friend bool operator==(const view_label_words&, const view_label_words&) = default;
};

/// What the label says of a view. `viewpoint` is the fight's (0 the ship, 1 the blaster turret,
/// above that a launched craft) and `window` the window of the layout the ship's view looks out of
/// (-1 or past the list: from the layout's eye, which looks ahead). A craft's view has no label.
struct view_label_text {
    std::string text;
    bool dim = false; ///< in the forward view, which is told apart less loudly
};
view_label_text view_label_for(const view_label_words& words, const cockpit_layout& layout,
                               int viewpoint, int window);

/// The size the radar is drawn at: the layout's `radar_field` where it has one, the field's own
/// size where it has not.
constexpr int radar_drawing_w(const cockpit_layout& l) {
    return l.radar_field_w > 0 ? l.radar_field_w : l.radar.w;
}
constexpr int radar_drawing_h(const cockpit_layout& l) {
    return l.radar_field_h > 0 ? l.radar_field_h : l.radar.h;
}

/// The radar's tables with the ranges the layout gives (none given: `tables` as they are).
flight::radar::tables with_layout_ranges(const cockpit_layout& layout,
                                         flight::radar::tables tables);

/// The original games' cockpit.
const cockpit_layout& original_cockpit_layout();

/// The first of the entries that the ships of a fight bring their own colours for.
inline constexpr std::size_t first_ship_entry = 192;
/// The entries of the cockpit's palette a picture is not drawn in, as their colours are not the
/// palette's: the glow's, the blinking lights', those of the pack's own colours and the ships'.
std::bitset<256> changing_entries(const cockpit_layout& layout);

/// The palette entry nearest to the same colour at 55 per cent, among those darker than `entry`
/// (the glow's entries, from `glow_from` up to `glow_to`, and the blinking lights' entries, which
/// change colour, and entry 0 are left out): the dim colour of a view's label.
int nearest_darker_entry(const content::palette& palette, int entry, int glow_from, int glow_to,
                         const std::array<int, 4>& blink);

} // namespace starspeed::games::screens
