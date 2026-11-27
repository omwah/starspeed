#pragma once

// What the parts of the exporter share.

#include "formats/original/pic.h"
#include "import/exporter.h"

#include <string>
#include <string_view>
#include <toml++/toml.hpp>

namespace starspeed::import::detail {

/// The file name of `path` without its directory and extension.
std::string stem(const std::string& path);

/// Game text as UTF-8: a byte above 0x7F becomes the code point of the same number.
std::string to_utf8(std::string_view bytes);

/// `to_utf8`, with the original's line breaks (CR, or CR LF) written as new lines.
std::string to_lines(std::string_view bytes);

struct exporter {
    const vfs::vfs& game;
    pack_writer& out;
    export_report report;
    /// The members of the game's palette catalogs, by name in capitals.
    std::map<std::string, formats::palette_range> palettes = {};

    void put(const std::string& path, core::byte_view data);
    void put_text(const std::string& path, std::string_view text);
    /// A TOML document, under a comment that says what it is.
    void put_toml(const std::string& path, const toml::table& t, std::string_view comment = {});
    void skip(const std::string& file, const std::string& why);

    /// A `.BIN` file: a cluster, a list of texts or a race's dialogue, told apart by its layout.
    void data_file(const std::string& file, core::byte_view data);
    /// Reads `palettes` from the game's catalogs, for the models' colours.
    void load_palettes();
    /// A model catalog (`.ZDT`) as OBJ files, beside the original.
    void model(const std::string& file, core::byte_view data);
    /// A palette catalog (`.CAT`).
    void catalog(const std::string& file, core::byte_view data);
    /// The AdLib driver: tables as text and its effects as WAV files.
    void adlib_driver_file(const std::string& file, core::byte_view data,
                           const export_options& options);
    /// An Ad Lib instrument bank (`.BNK`) and song (`.ROL`).
    void instrument_bank(const std::string& file, core::byte_view data);
    void song(const std::string& file, core::byte_view data);
};

} // namespace starspeed::import::detail
