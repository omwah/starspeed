#pragma once

#include "core/bytes.h"
#include "core/error.h"

namespace starspeed::formats {

/// Decompresses an LZ77 stream in the style of LZEXE 0.91. `data` starts at
/// the first control word. Decoding stops at the end marker.
///
/// The stream is a mix of 16-bit control words (bits consumed least
/// significant first; the next word is fetched as soon as the 16th bit of the
/// current one is consumed) and data bytes:
///   1            literal byte follows
///   0 0 hi lo b  short match: length = (hi lo) + 2, distance = 256 - b
///   0 1 w0 w1    long match: distance = 8192 - (13 bits), length = (w1 & 7) + 2;
///                if that length field is 0 a count byte follows: 0 = end of
///                stream, 1 = segment marker (ignored), otherwise length = n + 1
///
/// @param max_output refuse to produce more than this many bytes (corrupt-input guard)
core::result<core::byte_vector> lzexe_decompress(core::byte_view data,
                                                 std::size_t max_output = 64u << 20);

/// A game data file such as a `.ZDT` model: a 6-byte header
/// `unpacked_size:u16 packed_size:u16 packed_offset:u16` followed by the
/// packed stream. `packed_offset` is where the original loader placed the
/// stream inside its buffer for in-place decompression; zero means the
/// payload is stored uncompressed. Returns the unpacked bytes.
core::result<core::byte_vector> unpack_data_file(core::byte_view file);

}  // namespace starspeed::formats
