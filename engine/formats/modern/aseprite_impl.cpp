// The Aseprite reader (vendored, in third_party/cute_aseprite), compiled once with its code. Its
// checks stop it (they do not end the program), its blocks come from an arena, and it writes
// nothing to the console. It is only given files aseprite_read.cpp has walked and made plain.

#include "aseprite_impl.h"

#include <csetjmp>
#include <cstdlib>
#include <mutex>

namespace starspeed::formats::detail {
namespace {
std::jmp_buf* stop_here = nullptr; // (where a failed check returns to; under `reading`)
std::mutex reading;                // (the reader keeps a little state of its own, unshared)
} // namespace

[[noreturn]] void aseprite_reader_stops() {
    std::longjmp(*stop_here, 1);
}

void* aseprite_arena_take(std::size_t size, void* context) {
    auto& arena = *static_cast<aseprite_arena*>(context);
    if (size > arena.cap || arena.held > arena.cap - size)
        aseprite_reader_stops();
    if (arena.blocks.size() == arena.blocks.capacity()) // (so that keeping the block cannot fail)
        arena.blocks.reserve(arena.blocks.capacity() < 16 ? 16 : 2 * arena.blocks.capacity());
    void* block = std::malloc(size == 0 ? 1 : size);
    if (!block)
        aseprite_reader_stops();
    arena.blocks.push_back(block);
    arena.held += size;
    return block;
}

aseprite_arena::~aseprite_arena() {
    for (void* block : blocks)
        std::free(block);
}

} // namespace starspeed::formats::detail

#define CUTE_ASEPRITE_IMPLEMENTATION
#define CUTE_ASEPRITE_ALLOC(size, ctx)                                                             \
    starspeed::formats::detail::aseprite_arena_take(static_cast<std::size_t>(size), ctx)
#define CUTE_ASEPRITE_FREE(mem, ctx) ((void)(mem), (void)(ctx))
#define CUTE_ASEPRITE_ASSERT(x)                                                                    \
    ((x) ? (void)0 : starspeed::formats::detail::aseprite_reader_stops())
#define CUTE_ASEPRITE_WARNING(msg) ((void)(msg))
#include <cute_aseprite.h>

namespace starspeed::formats::detail {

namespace {
/// (Only plain values live in this frame, which a failed check leaves by a long jump.)
const ase_t* read_guarded(const std::uint8_t* bytes, int size, aseprite_arena* arena) {
    std::jmp_buf here;
    if (setjmp(here) != 0)
        return nullptr;
    stop_here = &here;
    return cute_aseprite_load_from_memory(bytes, size, arena);
}
} // namespace

const ase_t* read_with_cute_aseprite(const std::uint8_t* bytes, int size, aseprite_arena& arena) {
    const std::lock_guard lock(reading);
    // (Where the read ends, by a return, a long jump or an exception from the arena, nothing is
    // left pointing at its frame.)
    struct forget {
        ~forget() { stop_here = nullptr; }
    } forgotten;
    return read_guarded(bytes, size, &arena);
}

} // namespace starspeed::formats::detail
