#pragma once

#include "core/error.h"
#include "input/input.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::settings {

// clang-format off
/// User preferences, stored as TOML. This replaces the original's hardware
/// setup menu and command-line switches (/GM /AA /K ...). The file is
/// `default_settings_file()` unless another is named (see `settings_file.h`).
///
///     [video]
///     scale = 3              # window size as a multiple of 320x200
///     window_percent = 50    # 25 .. 400: a game that names its own picture size (not 320x200)
///                            # is shown at this percent of it (left out: the window's size is
///                            # `scale`; the original games always use `scale`)
///     fullscreen = false
///     vsync = true           # pictures wait for the display's refresh; false: low latency (they
///                            # do not wait, and may tear); written only when false
///     interpolation = true   # pictures in a window are drawn between the game's ticks, at the
///                            # display's own rate (a pack game's fight moves smoothly); false:
///                            # each picture shows the last tick; written only when false
///     renderer = "auto"      # the graphics path of a game that draws on the GPU: "auto" (the GPU
///                            # where one can be had, else software), "gpu" (the same, and the log
///                            # says so where it falls back) or "software"; taken at the next start
///                            # (--renderer and STARSPEED_RENDERER override it); written only when
///                            # not "auto"
///     scaling = "auto"       # how the picture is scaled to the window: "auto" (the game's own:
///                            # the nearest pixel, or a linear filter where a pack asks for a
///                            # smooth picture), "nearest", "sharp" (sharp-bilinear: whole pixels,
///                            # blended only on their seams) or "linear"; written only when not
///                            # "auto"
///     correct_aspect = false # a 320x200 picture (the original games) is shown 4:3, its pixels
///                            # taller than wide as on the displays it was made for, and the
///                            # window is sized to that; written only when true
///     gpu_models = false     # the original games' models drawn by the GPU, sharper, where there
///                            # is one (STARSPEED_GPU_MODELS overrides it); written only when true;
///                            # a pack game leaves it alone
///     antialias = 0          # the edges of the 3D scenes of a pack game smoothed: 0 (off), or 4
///                            # or 8 samples a pixel (--antialias and STARSPEED_ANTIALIAS override
///                            # it); written only when not 0; only a game with 3D scenes offers it
///     lights = "auto"       # lighting and particles in a pack game that asks for them: "auto"
///                            # (medium with a graphics card, off without), "off", "medium" or
///                            # "high" (--lights overrides it): the sun, shadows and lamps of its
///                            # 3D scenes and of its flight, and the particles of its scenes and
///                            # rooms; written only when not "auto"
///     detail = 3            # graphics detail in a fight, 1 .. 3 (3 the most)
///     field_of_view = 90     # degrees across a flown view, 30 .. 150, in a game that lets the
///                            # player choose it (left out: the game's own; the original games
///                            # have a fixed view)
///     hit_effects = true     # the flashes, sparks and what the window shows when a blow strikes,
///                            # in a game that has them (written only when false)
///     view_label = true      # the word at the top left of a fight's view that says which view it
///                            # is (FORE, PORT, TURRET ...), in a game that has it (written only
///                            # when false)
///     cinematic = "look"     # a game's cinematic views (cameras outside the ship, F2 in a fight):
///                            # "steer" (the pilot flies while one is shown), "look" (only
///                            # looks: the flying keys do nothing) or "off" (none); written
///                            # only when not "look"; only a game that has views offers it
///     cinematic_auto = true  # views that come by themselves at a moment of the fight (written
///                            # only when false)
///     free_camera = true     # the free camera (after the views of F2) and photo mode are offered
///                            # (written only when false; only a game that has views offers them)
///     talks_as_menus = false # a talk a game's room shows is on the talk's own page, not said
///                            # over the room's people with its choices in a strip (written only
///                            # when true; only a game with rooms offers it)
///     star_map_turns = true  # the star map in three dimensions turns slowly by itself (written only
///                            # when false; only a game with such a map offers it)
///
///     [audio]
///     volume = 0.8           # 0.0 .. 1.0
///     music = true
///     effects = true
///     sound = true           # all sound on or off
///     device = "adlib"       # the sound card played: "adlib" or "mt32"
///     mt32_roms = ""         # a folder with the MT-32's ROMs, searched before the usual ones
///
///     [menus]
///     new_pages = false      # the Settings and Pause pages of a pack game are pages of words,
///                            # not made of the interface's controls (--menus overrides it);
///                            # written only when false; the original games leave it alone
///
///     [simulation]
///     tick_rate = 70         # ticks per second; 70 matches the original
///
///     [controls]
///     flight = "original"    # the control layer of the fights: "original" or "quick"
///                            # (--flight-controls overrides it)
///     mouse_speed = 1.0      # 0.25 .. 4: how far the mouse turns under the "quick" layer
///     airplane = false       # up and down steering turned round
///
///     [mods]
///     enabled = ["my-mod"]   # only these (left out: every mod found); the order comes from
///                            # the manifests
///
///     [bindings]             # overrides; unlisted actions keep the game's defaults
///     "flight.fire" = ["key:f", "pad:south"]   # action names: docs/controls.md
// clang-format on
/// How a game's cinematic views (cameras outside the ship) are used in a fight: the pilot flies and
/// fights while one is shown (`steer`), the flying and fighting keys do nothing (`look`), or the
/// views are not offered at all (`off`). It decides the views whose own mode is `player`.
enum class cinematic_way { steer, look, off };

/// The word of a way in the settings file: "steer", "look" or "off".
std::string cinematic_word(cinematic_way way);

/// The graphics path asked for (`[video] renderer`): the GPU where one can be had and software
/// otherwise (`automatic`), the GPU asked for by name (`gpu`: where it cannot be had the game still
/// falls back to software, and says so), or the software painter (`software`). Only a game that
/// draws on the GPU (a pack game) takes it; it holds from the next start.
enum class renderer_choice { automatic, gpu, software };

/// The word of a choice in the settings file and on the command line: "auto", "gpu" or "software".
std::string renderer_word(renderer_choice choice);

/// The choice a word names ("auto", "gpu" or "software", in any case); none for any other word.
std::optional<renderer_choice> renderer_of(std::string_view word);

/// How the picture is scaled to the window (`[video] scaling`): the game's own way (`automatic`:
/// the nearest pixel, or a linear filter for a pack that asks for a smooth picture), the nearest
/// pixel, sharp-bilinear, or a linear filter.
enum class scaling_choice { automatic, nearest, sharp, linear };

/// The word of a choice in the settings file: "auto", "nearest", "sharp" or "linear".
std::string scaling_word(scaling_choice choice);

/// The choice a word names (one of those four, in any case); none for any other word.
std::optional<scaling_choice> scaling_of(std::string_view word);

/// The lighting and particles asked for (`[video] lights`): as the player who never chose
/// (`automatic`, see `lights_drawn`), none, or the middle or the full amount.
enum class lights_choice { automatic, off, medium, high };

/// The word of a choice in the settings file and on the command line: "auto", "off", "medium" or
/// "high".
std::string lights_word(lights_choice choice);

/// The choice a word names (one of those four, in any case); none for any other word.
std::optional<lights_choice> lights_of(std::string_view word);

/// What is drawn for `choice` where there is a graphics `card` to draw with or there is none: never
/// `automatic`. Automatic is medium with a card and off without one.
constexpr lights_choice lights_drawn(lights_choice choice, bool card) {
    if (choice != lights_choice::automatic)
        return choice;
    return card ? lights_choice::medium : lights_choice::off;
}

/// Whether the patterns and markings a pack gives its models are drawn (`[video]
/// surface_detail`), or its glass (`[video] glass`): as the player who never chose (`automatic`,
/// see `detail_drawn`), or on or off.
enum class detail_choice { automatic, on, off };

/// The word of a choice in the settings file and on the command line: "auto", "on" or "off".
std::string surface_detail_word(detail_choice choice);

/// The choice a word names (one of those three, in any case); none for any other word.
std::optional<detail_choice> surface_detail_of(std::string_view word);

/// Whether they are drawn for `choice` where there is a graphics `card` or there is none. Automatic
/// is on with a card and off without one.
constexpr bool detail_drawn(detail_choice choice, bool card) {
    return choice == detail_choice::automatic ? card : choice == detail_choice::on;
}

/// What `[video] antialias` may be: off, and the samples a pixel.
inline constexpr std::array<int, 3> antialias_choices{0, 4, 8};

struct settings {
    struct {
        int scale = 3;
        int window_percent =
            0; ///< 0: the window is `scale` times the picture's size; else that percent of it
        bool fullscreen = false;
        /// Pictures wait for the display's refresh (vsync); false: low latency (they do not, and
        /// may tear).
        bool vsync = true;
        /// Pictures in a window are drawn between the ticks, on the display's clock (what moves
        /// in a pack game's fight is drawn part of the way between where it was and is); false:
        /// each picture shows the last tick, as a run with no window always does.
        bool interpolation = true;
        int detail = 3;
        int field_of_view = 0; ///< degrees across a flown view; 0: the game's own
        bool hit_effects = true; ///< show what a blow does where it strikes (a game that has it)
        bool view_label = true;  ///< name the view at its top left (a game that has it)
        /// How the cinematic views are used (a game that has them).
        cinematic_way cinematic = cinematic_way::look;
        /// Cinematic views that come by themselves at a moment of the fight.
        bool cinematic_auto = true;
        /// The free camera and photo mode are offered (a game that has cinematic views).
        bool free_camera = true;
        /// A talk a room shows is on the talk's own page (a game that has rooms).
        bool talks_as_menus = false;
        /// The star map in three dimensions turns by itself (a game that has one).
        bool star_map_turns = true;
        /// The graphics path asked for, from the next start (a game that draws on the GPU).
        renderer_choice renderer = renderer_choice::automatic;
        /// How the picture is scaled to the window.
        scaling_choice scaling = scaling_choice::automatic;
        /// A 320x200 picture is shown 4:3 (its pixels taller than wide), the window sized to it.
        bool correct_aspect = false;
        /// The original games' models are drawn by the GPU, at the window's pixels.
        bool gpu_models = false;
        /// The samples a pixel the 3D scenes of a pack are drawn with, to smooth their edges: 4 or
        /// 8, or 0: not smoothed (`antialias_choices`).
        int antialias = 0;
        /// The lighting (3D scenes and flight) and the particles (scenes and rooms) of a pack that
        /// asks for them.
        lights_choice lights = lights_choice::automatic;
        /// The patterns and markings on the models of a pack that has them.
        detail_choice surface_detail = detail_choice::automatic;
        /// The see-through glass of the models of a pack that has any.
        detail_choice glass = detail_choice::automatic;
    } video;
    struct {
        double volume = 0.8;
        bool music = true;
        bool effects = true;
        bool sound = true;
        std::string device = "adlib";
        std::string mt32_roms;
    } audio;
    struct {
        /// The Settings and Pause pages of a pack game are made of the interface's controls.
        bool new_pages = true;
    } menus;
    struct {
        int tick_rate = 70;
    } simulation;
    struct {
        std::string flight = "original";
        double mouse_speed = 1.0;
        bool airplane = false;
    } controls;
    /// The data mods to load; unset (no `enabled` in the file) loads every one found.
    std::optional<std::vector<std::string>> enabled_mods;
    input::bindings binding_overrides;
};

/// Parses settings text. Missing keys keep their defaults; values of the
/// wrong type or out of range are an error naming the key.
core::result<settings> parse_settings(std::string_view toml_text);

/// Writes settings as TOML (parses back to an equal value).
std::string to_toml(const settings& s);

} // namespace starspeed::settings
