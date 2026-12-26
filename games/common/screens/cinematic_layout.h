#pragma once
// The cinematic views of a game's fights: cameras outside the ship, shots that come by themselves
// and a free camera, as a pack gives them in `layouts/cinematic.json`. This is the data only: the
// records are what the file says, kept as it was read (places in the ship's units, angles in whole
// degrees, times in the units the file gives them). Nothing here moves a camera or draws.

#include "content/content.h"
#include "core/layout.h"
#include "core/error.h"
#include "games/common/screens/port_readout_layout.h"
#include "render/gpu_surface.h"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// A place or a direction in the ship's own units and axes (x to the right, y ahead, z up).
struct cinematic_point {
    int x = 0, y = 0, z = 0;
    friend constexpr bool operator==(const cinematic_point&, const cinematic_point&) = default;
};

/// What kind of ship a view is for: the game's own ship, the craft it launches and flies, or both.
enum class cinematic_for { ship, craft, both };
/// Who steers while the view is shown: the pilot (`steer`), no one (`look`: the flying and fighting
/// keys do nothing), or what the player's Settings choice says (`player`).
enum class cinematic_mode { steer, look, player };
/// What the camera aims at: the point `look_at`, or the middle between the ship and what it is
/// docking with (or, with no such thing, its target).
enum class cinematic_frame { ship, ship_and_target };
/// How the camera moves while the view is shown.
enum class cinematic_motion_kind { fixed, orbit, drift, chase, flyby };
/// The axis an orbiting camera turns about: the ship's up, or its way ahead.
enum class cinematic_orbit_axis { up, ahead };
/// What a drifting camera does when it reaches `to`.
enum class cinematic_drift_end { hold, back, loop };
/// The font a view's name banner is set in: the game's body font, or its small one.
enum class cinematic_banner_font { body, small };
/// What starts an automatic shot.
enum class cinematic_event { launch, recall_home, arrive, docked, destroyed, dock_approach };

/// The names the file uses for each of the above, in the enumerations' order.
inline constexpr std::array<std::string_view, 3> cinematic_for_names{"ship", "craft", "both"};
inline constexpr std::array<std::string_view, 3> cinematic_mode_names{"steer", "look", "player"};
inline constexpr std::array<std::string_view, 2> cinematic_frame_names{"ship", "ship_and_target"};
inline constexpr std::array<std::string_view, 5> cinematic_motion_names{"fixed", "orbit", "drift",
                                                                        "chase", "flyby"};
inline constexpr std::array<std::string_view, 2> cinematic_axis_names{"up", "ahead"};
inline constexpr std::array<std::string_view, 3> cinematic_drift_end_names{"hold", "back", "loop"};
inline constexpr std::array<std::string_view, 2> cinematic_banner_font_names{"body", "small"};
inline constexpr std::array<std::string_view, 6> cinematic_event_names{
    "launch", "recall_home", "arrive", "docked", "destroyed", "dock_approach"};

/// The turn is 65536 units; a whole number of degrees as that many units (the nearest whole unit:
/// 90 degrees is 16384, 1 degree 182).
constexpr int cinematic_turn_units(int degrees) {
    return (degrees * 65536 + (degrees < 0 ? -180 : 180)) / 360;
}

/// How a view's camera moves. Only the numbers of its own `kind` are used; the rest keep these
/// values. The camera's lags are hundredths of a second, a drift's time is whole seconds.
struct cinematic_motion {
    cinematic_motion_kind kind = cinematic_motion_kind::fixed;
    // orbit: the place turns about the ship; degrees a second, from -180 to 180 (not 0), whole.
    int degrees_per_second = 0;
    cinematic_orbit_axis axis = cinematic_orbit_axis::up;
    // drift: the camera goes in a straight line from `at` to `to` in `seconds`.
    cinematic_point to;
    int seconds = 0;
    cinematic_drift_end then = cinematic_drift_end::hold;
    // chase: the camera follows `at` and the ship's attitude late.
    int place_lag = 50, turn_lag = 30;
    // flyby: put `ahead`, `side` and `up` units from the ship (along its axes at that moment) and
    // left still in the world; put again when the ship is more than `replace_beyond` away.
    int ahead = 0, side = 0, up = 0, replace_beyond = 0;
    friend constexpr bool operator==(const cinematic_motion&, const cinematic_motion&) = default;
};

/// One thing that starts a view by itself: the event, and how long the shot lasts in whole seconds
/// (0: for as long as the event lasts; only `docked` and `dock_approach` last).
struct cinematic_trigger {
    cinematic_event on = cinematic_event::launch;
    int seconds = 4;
    friend constexpr bool operator==(const cinematic_trigger&, const cinematic_trigger&) = default;
};

/// A view: where the camera is (from the ship's centre, in the ship's axes), what it aims at, and
/// how it behaves.
struct cinematic_view {
    static constexpr std::size_t most_label = 20;

    std::string id;
    /// The name flashed in the corner when the view comes up; empty: the `id` in capitals, with
    /// spaces for the underscores (see `shown_label`).
    std::string label;
    cinematic_point at, look_at;
    cinematic_frame frame = cinematic_frame::ship;
    int roll = 0; ///< whole degrees, from -180 to 180
    int fov = 60; ///< whole degrees across the picture, from 20 to 120
    cinematic_for for_ = cinematic_for::ship;
    cinematic_mode mode = cinematic_mode::player;
    cinematic_motion motion;
    int shake = 100;                      ///< per cent of the hit shake shown, from 0 to 200
    bool cycle = true;                    ///< in the cinematic key's cycle
    std::vector<cinematic_trigger> autos; ///< the file's `auto`
    bool avoid_hulls = true;              ///< the camera is kept out of every body's hit boxes
    friend bool operator==(const cinematic_view&, const cinematic_view&) = default;

    /// The name the banner shows: `label`, or else the `id` in capitals with spaces for the `_`s
    /// ("craft_chase" is "CRAFT CHASE").
    std::string shown_label() const {
        if (!label.empty())
            return label;
        std::string out = id;
        for (char& c : out)
            c = c == '_' ? ' ' : (c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c);
        return out;
    }
};

/// How the name banner of the views looks and whether it is shown at all: a pack-wide record. A
/// colour of -1 is the program's own pick in the game's palette (the toolkit's text colour, a
/// shadow of the darkest entry).
struct cinematic_banner {
    bool show = true;
    int seconds = 5;  ///< how long it stays, whole seconds
    int colour = -1;  ///< a palette entry
    int shadow = -1;  ///< a palette entry, a pixel down and to the right
    int outline = -1; ///< a palette entry, all round the letters (used in place of the shadow)
    cinematic_banner_font font = cinematic_banner_font::body;
    int margin = 4; ///< pixels from the top and the right edge
    friend constexpr bool operator==(const cinematic_banner&, const cinematic_banner&) = default;
};

/// A glow at a point of the ship, as bright as the throttle if `throttle` (a drawn lamp, no part of
/// the fight).
struct cinematic_glow {
    cinematic_point at;
    int radius = 1;
    int colour = 0; ///< a palette entry
    bool throttle = true;
    friend constexpr bool operator==(const cinematic_glow&, const cinematic_glow&) = default;
};

/// How the lamps of the drive's burn (`drive_burn`, in the 3D scenes) glow: how strongly and how
/// far (`look`), and whether one glow is drawn to each lamp at its middle (`each_lamp`) in place
/// of one to each triangle. The default is the glow as it always was.
struct cinematic_burn_glow {
    render::glow_look look{};
    bool each_lamp = false;
    friend constexpr bool operator==(const cinematic_burn_glow&,
                                     const cinematic_burn_glow&) = default;
};

/// The free camera: moved by the pilot's thrusters, not tied to the ship.
struct cinematic_free {
    bool allowed = false;
    bool photo_mode = false;  ///< also offered with the fight paused
    int speed = 240;          ///< units a second
    int max_distance = 48000; ///< units from the ship it may go
    bool solid = true;        ///< kept out of every body's hit boxes
    friend constexpr bool operator==(const cinematic_free&, const cinematic_free&) = default;
};

/// The whole of `layouts/cinematic.json`.
struct cinematic_layout {
    static constexpr std::size_t most_views = 16, most_glows = 8;

    std::optional<cinematic_point> muzzle; ///< where the ship's lance beam starts
    std::vector<cinematic_glow> glows;     ///< the ship's glows
    cinematic_burn_glow burn_glow;         ///< how the lamps of their burn glow
    std::optional<cinematic_free> free;    ///< none: no free camera
    cinematic_banner banner;               ///< the view-name banner
    /// Where the views show the docking readout (`hud.port_readout`; none: where the cockpit's
    /// layout puts it).
    std::optional<port_readout_place> port_readout;
    std::vector<cinematic_view> views;

    /// The view named `id`, or none.
    const cinematic_view* find(std::string_view id) const {
        for (const auto& view : views)
            if (view.id == id)
                return &view;
        return nullptr;
    }
    friend bool operator==(const cinematic_layout&, const cinematic_layout&) = default;
};

/// What the player has chosen of a game's cinematic views (in Settings), kept where the fights can
/// read it as it changes: how a view whose own mode is `player` is used, whether views come by
/// themselves, and the tick rate that the views' seconds are counted in.
struct cinematic_choice {
    /// `steer`: the pilot flies and fights while a view is shown; `look`: the flying and fighting
    /// keys do nothing; `off`: no view is offered or shown.
    enum class way { steer, look, off };
    way views = way::look;
    bool automatic = true;
    int ticks_per_second = 70;
    /// The free camera and photo mode are offered (the Settings' "Free camera").
    bool free_camera = false;
    /// How fast the mouse turns a free camera (the Settings' mouse speed, 1 its own), and whether
    /// its up and down are the airplane control's.
    double mouse_speed = 1.0;
    bool airplane = false;
    /// Writes a picture of photo mode to a new file and gives its name, or says why it could not
    /// (none: no picture is saved, as in a test).
    std::function<core::result<std::string>(const content::image&)> keep_picture;
};

/// The pixels to a unit a picture of photo mode is saved at, on a screen drawn at `screen`
/// pixels to a unit of `space`: twice the screen's, and no wider than 7680.
constexpr int save_pixels_per_unit(int screen, const core::layout_space& space) {
    const int across = space.width > 0 ? space.width : 1;
    const int twice = 2 * (screen > 0 ? screen : 1);
    const int most = 7680 / across > 1 ? 7680 / across : 1;
    return twice < most ? twice : most;
}

} // namespace starspeed::games::screens
