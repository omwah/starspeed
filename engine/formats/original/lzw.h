#pragma once

#include "core/bytes.h"
#include "core/error.h"

namespace starspeed::formats {

/// Decodes MicroProse's image stream: variable-width LZW followed by RLE.
///
/// LZW part: codes 0..255 are literal bytes, 256 is never used, and new
/// strings are numbered from 257. Codes start 9 bits wide and grow by one bit
/// every time the count of codes read since the last reset reaches 256, 512,
/// 1024, ...; when the width would exceed `max_bits`, the dictionary is
/// reset and the width returns to 9. Bits are packed least-significant first.
/// After a reset the first code is always a literal.
///
/// RLE part: the byte 0x90 is an escape. `90 00` is a literal 0x90; `90 n`
/// (n > 0) means the previous byte appears n times in total (so n - 1 more).
/// The very first byte of a stream is always taken literally (there is no
/// previous byte to repeat), so a stream cannot begin with an escape.
///
/// @param max_bits dictionary width, 9..16 (the files use 9..11)
core::result<core::byte_vector> decode_lzw_rle(core::byte_view data, int max_bits);

/// Just the LZW stage (before RLE expansion).
core::result<core::byte_vector> decode_lzw(core::byte_view data, int max_bits);

/// Just the RLE stage.
core::byte_vector expand_rle(core::byte_view data);

}  // namespace starspeed::formats
