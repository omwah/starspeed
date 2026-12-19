#pragma once
// What aseprite_read.cpp asks of the vendored cute_aseprite.h (compiled in aseprite_impl.cpp):
// reading a file the walk has passed, every block it takes held by an arena that gives it back at
// once and stops it past a cap.

#include <cstddef>
#include <cstdint>
#include <cute_aseprite.h>
#include <vector>

namespace starspeed::formats::detail {

/// The memory the reader takes: each block is kept, and given back when the arena goes. A block
/// that would bring what it holds past `cap` stops the reader (it is not given).
struct aseprite_arena {
    std::vector<void*> blocks;
    std::size_t held = 0;
    std::size_t cap = 0;
    aseprite_arena() = default;
    aseprite_arena(const aseprite_arena&) = delete;
    aseprite_arena& operator=(const aseprite_arena&) = delete;
    ~aseprite_arena();
};

/// Reads `bytes` with cute_aseprite.h. Null if the reader stopped: one of its checks failed, or it
/// asked for more than the arena's cap. What it gives lives in `arena`.
const ase_t* read_with_cute_aseprite(const std::uint8_t* bytes, int size, aseprite_arena& arena);

} // namespace starspeed::formats::detail
