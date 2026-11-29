#pragma once

#include "content/cluster.h"
#include "core/bytes.h"
#include "core/error.h"

namespace starspeed::formats {

/// Parses a cluster data file (`CLUST1.BIN`, ...): `count:u16` followed by three
/// tables, each with `count` fixed-size records:
///
///   systems (50 bytes): x:i16 y:i16 z:i16, 4 reserved bytes, species:u8, 3 more
///                       bytes, name[30] (NUL padded with spaces), 6 trailer bytes
///   state (36 bytes):   per-system game state, saved with the game
///   deposits (11 bytes): the 11 resource deposits (0xFF none; low nibble type 0-4, +0x10 mined)
///
/// The file size must be exactly `2 + count * 97`.
core::result<content::cluster> parse_cluster(core::byte_view file);

/// Writes a cluster back in the same layout (for saved games and tests).
core::byte_vector write_cluster(const content::cluster& c);

} // namespace starspeed::formats
