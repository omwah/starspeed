#pragma once
// The angle arithmetic's tables, worked out in code: a game with no original to read them from
// gives these.

#include "core/bytes.h"

#include <array>
#include <cstdint>

namespace starspeed::games::space3d {

/// What `trig` is made from.
struct trig_tables {
    core::byte_vector tables;                ///< the block `trig` reads
    std::array<std::uint16_t, 16> octants{}; ///< the octants' base angles
};

/// The tables of `trig`. Worked out with additions, products, quotients and roots only, each of
/// which every platform rounds the same way, so a game that runs on them runs the same everywhere.
trig_tables computed_trig_tables();

/// The 257 words of `flight::flight_math`'s sine: the sine at every 256th of a turn, then the
/// first again. Worked out as the above.
core::byte_vector computed_sine_table();

} // namespace starspeed::games::space3d
