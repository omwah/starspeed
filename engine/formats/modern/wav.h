#pragma once

#include "core/bytes.h"

#include <span>

namespace starspeed::formats {

/// A WAV file of 16-bit mono samples.
core::byte_vector encode_wav(std::span<const std::int16_t> samples, std::uint32_t rate);

} // namespace starspeed::formats
