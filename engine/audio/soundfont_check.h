#pragma once
/// @file
/// Checking a SoundFont before the synthesiser reads it.
#include "core/error.h"

#include <cstdint>
#include <span>

namespace starspeed::audio {

/// Whether `file` is a SoundFont 2 bank whose parts point only at one another and at its samples:
/// every preset's and instrument's zones and generators lie within their lists, an instrument or
/// sample a zone names exists, every sample (and its loop) lies within the sample data, and no
/// generator moves a sample's end later. (The synthesiser trusts all of this; a bank that breaks it
/// is refused rather than read.)
core::result<void> check_soundfont(std::span<const std::uint8_t> file);

} // namespace starspeed::audio
