#pragma once

#include "core/error.h"
#include "input/input.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::settings {

/// User preferences, stored as TOML. This replaces the original's hardware
/// setup menu and command-line switches (/GM /AA /K ...).
///
///     [video]
///     scale = 3              # window size as a multiple of 320x200
///     fullscreen = false
///
///     [audio]
///     volume = 0.8           # 0.0 .. 1.0
///     music = true
///     effects = true
///
///     [simulation]
///     tick_rate = 70         # ticks per second; 70 matches the original
///
///     [controls]
///     flight = "original"    # the control layer of the fights: "original" or "quick" (--flight-controls overrides it)
///     mouse_speed = 1.0      # 0.25 .. 4: how far the mouse turns under the "quick" layer
///
///     [mods]
///     enabled = ["my-mod"]   # only these (left out: every mod found); the order comes from the manifests
///
///     [bindings]             # overrides; unlisted actions keep the game's defaults
///     "flight.fire" = ["key:f", "pad:south"]   # action names: docs/controls.md
struct settings {
    struct {
        int scale = 3;
        bool fullscreen = false;
    } video;
    struct {
        double volume = 0.8;
        bool music = true;
        bool effects = true;
    } audio;
    struct {
        int tick_rate = 70;
    } simulation;
    struct {
        std::string flight = "original";
        double mouse_speed = 1.0;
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
