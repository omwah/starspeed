#pragma once

#include "core/bytes.h"
#include "core/error.h"

#include <array>
#include <string>
#include <vector>

namespace starspeed::formats {

constexpr std::uint16_t no_text = 0xFFFF;

/// One dialogue screen of a species: what the alien says and what the player can answer.
struct dialog_node {
    /// Text offsets of the options in the left list (up to six); `no_text` marks an unused slot.
    std::array<std::uint16_t, 6> left{};
    /// Text offsets of the buttons on the right: normally two. A node may declare a third, which
    /// the original reads from the word that also holds the prose offset.
    std::array<std::uint16_t, 3> right{};
    std::uint16_t prose = no_text; ///< text offset of what is said
    std::uint16_t left_count = 0;
    std::uint16_t right_count = 0;
};

/// A species' dialogue file (the original's `<NAME><cluster>.BIN`).
///
/// Layout (little-endian):
///   count:u16
///   count nodes of 11 words: left[6], right[2], prose, left_count, right_count   (right[2] is
///   `prose`) pool_size:u16 pool: the texts, NUL terminated; node offsets point into it (relative
///   to its start)
///
/// One NUL byte, the last text's terminator, follows the pool. (`ENDING.BIN` is not a dialogue
/// file.)
///
/// A node's options are numbered the way the game returns them: the left list first, then the right
/// buttons. (`ENDING.BIN` and `OPENING.BIN` are not dialogue files.) Line breaks inside a text are
/// carriage returns laid out for the original window.
struct dialog_bin {
    std::vector<dialog_node> nodes;
    core::byte_vector pool;
    /// Whether the "[" before a figure of the words is not shown: a pack's words have no glyph for
    /// it, as the original's fonts do.
    bool marks_dropped = false;
    /// Who says the words, by the name a pack's words file gives (an original's gives none).
    std::string speaker{};

    /// The NUL-terminated text at `offset`, as stored (with its line breaks); empty for `no_text`.
    std::string text_at(std::uint16_t offset) const;
    /// Where the `k`th text of the pool begins (the texts are counted from 0); `no_text` past the last.
    std::uint16_t offset_of(int k) const;
    /// Which text of the pool begins at `offset` (counted from 0); -1 if none does.
    int number_of(std::uint16_t offset) const;
    /// What node `n` says.
    std::string prose(std::size_t n) const { return text_at(nodes.at(n).prose); }
    /// The labels of node `n`'s options in return order.
    std::vector<std::string> options(std::size_t n) const;
    std::size_t option_count(std::size_t n) const {
        return nodes.at(n).left_count + nodes.at(n).right_count;
    }
};

/// How many options a node may have: the places the screen that shows the dialogue has for them.
/// The file's own limits are six on the left and three on the right; a screen with fewer places
/// gives smaller ones. (The original's files have nodes with a third button.)
struct dialog_limits {
    std::size_t left = 6;
    std::size_t right = 3;
};

/// Parses and validates a dialogue file: exact size, counts within range (`limits`, and never more
/// than the file has room for), and every offset in use inside the pool.
core::result<dialog_bin> parse_dialog_bin(core::byte_view file, dialog_limits limits = {});

/// Whether every node of `bin` is within `limits`; the error names the node.
core::result<void> check_dialog_limits(const dialog_bin& bin, dialog_limits limits);

} // namespace starspeed::formats
