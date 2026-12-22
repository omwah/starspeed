#pragma once

#include "content/cluster.h"
#include "core/bytes.h"
#include "core/error.h"

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::formats {

/// A saved game of the original (`*.SAV`): the game writes its state as a run of raw blocks, each a
/// size and a count, in a fixed order. The first is a version (1 for Lightspeed, 3 for Hyperspeed), the second the number of systems
/// of the cluster, and then come the cluster's three tables (the same records as the cluster data
/// file: systems, per-system state, deposits). The rest are the player's variables and the ship.
///
/// `parse_sav` keeps every block's bytes in order (`blocks`), and decodes the ones whose meaning is
/// known. The blocks not decoded are kept as they are so they can be looked at (and so a file can
/// be written back).
struct original_save {
    /// One block as it is in the file: `size` bytes, `count` times over.
    struct block {
        std::uint16_t size = 0, count = 0;
        std::vector<std::uint8_t> bytes; ///< size * count of them
    };

    /// The blocks after the cluster, in the order they are in the file.
    enum field : std::size_t {
        first_unknown,    ///< 2 bytes
        second_unknown,   ///< 2
        third_unknown,    ///< 2
        current_system,   ///< 1: the index of the system the ship is at
        destination,      ///< 1: the index of the system it is going to
        fuel,             ///< 2: fuel in the tanks (500 is full)
        engine_class,     ///< 2: the mining pods carried (3 for a new ship)
        score,            ///< 4: the player's score
        score_pending,    ///< 2: score gained and not yet added in
        stage,            ///< 2
        missiles,         ///< 2: missiles in the ship's one store
        unknown_d,       ///< 2
        unknown_e,       ///< 2
        unknown_f,       ///< 2
        unknown_g,        ///< 2
        triple,           ///< 3 words
        prices,           ///< 17 rows of 46 bytes: what each species sells and buys (see trade::price_row)
        words_14,         ///< 14 words
        resource_counts,  ///< 4 words: what the hold has of each resource
        kind_group,       ///< 11 bytes
        kind_counts,      ///< 11 bytes: how many items of each kind the ship carries
        spares,           ///< 33 words: three rows of eleven spares (and the armour reserve)
        species_records,     ///< 17 records of 29 bytes
        species_records_b,   ///< 17 records of 23 bytes
        byte_a, byte_b, byte_c, byte_d, byte_e, byte_f,
        ship_group_0,     ///< the five groups of the ship (30, 36, 39, 39 and 21 bytes)
        ship_group_1,
        ship_group_2,
        ship_group_3,
        ship_group_4,
        eight_words,
        hold_a, hold_b, hold_c, hold_d, hold_e, ///< what is in the hold, by kind (16-byte records)
        last_system_state,
        long_a, long_b, word_c, long_d, word_e, long_f, word_g, long_h, long_i, byte_j,
        congratulated,    ///< 2: set once the page of the goals met has been read
        field_count
    };
    /// A Hyperspeed save (version 3) has this many blocks more after those of `field`.
    static constexpr std::size_t extra_blocks = 10;

    content::cluster cluster;
    std::uint16_t version = 0;
    /// The blocks after the cluster's tables, indexed by `field`.
    std::vector<block> blocks;

    std::uint16_t word(field f, std::size_t index = 0) const;
    std::uint8_t byte(field f, std::size_t index = 0) const;
    std::uint32_t dword(field f) const;
    /// The five ship groups as the ship's state lays them out (167 bytes; two spare bytes between
    /// groups are not saved, and are zero here).
    std::vector<std::uint8_t> ship_bytes() const;
};

/// The (size, count) of the blocks after the cluster's tables, for `field`.
std::array<std::uint16_t, 2> sav_field_shape(original_save::field f, std::uint16_t version = 1);

core::result<original_save> parse_sav(core::byte_view file);

/// The bytes of a saved game: its version, the cluster, then the blocks in the order of `field` (those of
/// Hyperspeed's version 3 included). Fails if the blocks are not the sizes the version has. What `parse_sav`
/// read, this writes back byte for byte.
core::result<core::byte_vector> write_sav(const original_save& save);

/// A save of the given version (1 or 3) with every block zeroed, for a caller to fill in.
original_save blank_sav(std::uint16_t version);
/// Puts a little-endian number into a block of `save` (a word is 2 bytes, a dword 4).
void set_sav_word(original_save& save, original_save::field f, std::size_t index, std::uint16_t value);
void set_sav_dword(original_save& save, original_save::field f, std::uint32_t value);

} // namespace starspeed::formats
