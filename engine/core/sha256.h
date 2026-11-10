#pragma once

#include "core/bytes.h"

#include <string>

namespace starspeed::core {

/// SHA-256 of `data` as 64 lower-case hex digits. Used to recognise the
/// supported builds of the original game files.
std::string sha256_hex(byte_view data);

} // namespace starspeed::core
