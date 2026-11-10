#pragma once

#include "core/bytes.h"
#include "core/error.h"

#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::formats {

/// A DOS executable's load module and entry registers. All segment values are
/// relative to the module's load address, as in the file.
struct exe_image {
    core::byte_vector module; ///< the load module (decompressed if the file was LZEXE-packed)
    std::vector<std::pair<std::uint16_t, std::uint16_t>> relocations; ///< (segment, offset) sites
    std::uint16_t cs = 0, ip = 0, ss = 0, sp = 0;
    std::uint16_t min_alloc = 0;  ///< extra paragraphs needed past the module
    bool lzexe = false;           ///< the file was packed with LZEXE 0.91
    std::size_t header_bytes = 0; ///< size of the EXE header in the file
};

/// Parses a DOS MZ executable, unpacking LZEXE 0.91 if the file is packed
/// (Hyperspeed's is). Plain files must be internally consistent.
core::result<exe_image> parse_exe(core::byte_view file);

/// Flags in the overlay manager's table.
inline constexpr std::uint16_t overlay_in_ovl_file = 0x400; ///< code is in the .OVL file
inline constexpr std::uint16_t overlay_in_exe_tail =
    0x100; ///< with 0x400: a block appended to the EXE

/// One record of the Microsoft overlay manager's table.
struct overlay_record {
    std::uint16_t segment = 0;   ///< where the code is linked to run (module-relative)
    std::uint16_t file_para = 0; ///< paragraph of the record's relocations in the file
    std::uint16_t flags = 0;
    std::uint16_t paragraphs = 0; ///< size of the code
    std::uint16_t relocation_count = 0;

    /// Offset in the file of the first byte of code: the relocation records
    /// come first, padded to a paragraph.
    std::size_t code_offset() const {
        return file_para * 16u + ((relocation_count * 4u + 15u) & ~15u);
    }
};

/// Reads the overlay table, which lives in the entry segment: a count word
/// at +0xC24 and 16-byte records from +0xC2C. A program with no overlay
/// manager yields an error.
core::result<std::vector<overlay_record>> read_overlay_table(const exe_image& exe);

/// The code bytes of an overlay record that lives in an overlay file.
core::result<core::byte_view> overlay_code(core::byte_view ovl_file, const overlay_record& r);

/// The program as it sits in memory at segment 0 (no relocations applied),
/// for reading its data tables and strings.
struct program_image {
    core::byte_vector bytes;  ///< module, plus any block appended to the EXE, in place
    std::uint16_t dgroup = 0; ///< segment of the default data segment
    std::vector<overlay_record> overlays;

    /// A byte range in the default data segment; empty if outside the image.
    core::byte_view data(std::uint16_t offset, std::size_t length) const;
    /// A byte range in any segment of the image (a far data table); empty if outside.
    core::byte_view far_data(std::uint16_t segment, std::uint16_t offset, std::size_t length) const;
    /// The NUL-terminated string at `offset` in the data segment.
    std::string_view cstring(std::uint16_t offset) const;
};

/// Builds the program image from an EXE file.
core::result<program_image> build_program_image(core::byte_view exe_file);

} // namespace starspeed::formats
