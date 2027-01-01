// `starspeed-pack sprite import`: writes the sprite an Aseprite file is, as the game reads it, as
// `<name>.json` and its sheet `<name>.png`, to be seen and added to (layers, events, hit).
#include "core/sha256.h"
#include "core/words.h"
#include "games/wide/supply/sprite_ase.h"
#include "pack/pack_tool.h"
#include "pack/palettes.h"
#include "pack/sprite_files.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
namespace supply = games::supply;
namespace anim = games::animation;

namespace {

/// Writes `bytes` to `path`, or says why not.
core::result<void> write_bytes(const fs::path& path, const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (out)
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out)
        return core::fail(core::errc::io,
                          core::tr("sprite_import.cannot_written", {path.generic_string()}));
    return {};
}

/// The pack an Aseprite file in its `sprites/` folder belongs to (the folder above, with a
/// `game.toml` or a `menus.json`), or none.
std::optional<fs::path> pack_of(const fs::path& ase) {
    const auto folder = fs::absolute(ase).lexically_normal().parent_path();
    if (folder.filename() != "sprites")
        return std::nullopt;
    const auto pack = folder.parent_path();
    std::error_code error;
    if (fs::is_regular_file(pack / "game.toml", error) ||
        fs::is_regular_file(pack / "menus.json", error))
        return pack;
    return std::nullopt;
}

/// `path` as a path in `pack` where it lies in it, else as it is given.
std::string shown(const fs::path& path, const std::optional<fs::path>& pack) {
    if (pack) {
        const auto in = fs::absolute(path).lexically_normal().lexically_relative(*pack);
        if (!in.empty() && !in.generic_string().starts_with(".."))
            return in.generic_string();
    }
    return path.generic_string();
}

/// The ledger's entry for a file the import wrote.
std::string ledger_entry(const std::string& path, const std::vector<std::uint8_t>& bytes,
                         const std::string& command, const std::string& input,
                         const std::string& licence) {
    return "[[file]]\npath = " + toml_string(path) +
           "\ngenerator = \"starspeed-pack sprite import\"\ncommand = " + toml_string(command) +
           "\ninputs = [" + toml_string(input) + "]\nsha256 = \"" + core::sha256_hex(bytes) +
           "\"\nlicence = " + toml_string(licence) + "\n";
}

} // namespace

core::result<std::string> import_sprite(const fs::path& ase, const sprite_import_options& options) {
    // (The game reads sprites/<name>.ase only: a file saved as .aseprite is renamed to be read.)
    if (ase.extension() != ".ase")
        return core::fail(core::errc::invalid, core::tr("sprite_import.not_aseprite_file_named_ase",
                                                        {ase.generic_string()}));
    const auto pack = pack_of(ase);
    const std::string from = shown(ase, pack);

    // The palette it is held to: the one asked for, else the pack's, else its own.
    std::optional<supply::game_palette> palette;
    if (!options.palette.empty()) {
        const auto pal = read_palette(options.palette);
        if (!pal)
            return std::unexpected(pal.error());
        palette = supply::game_palette{
            *pal, core::tr("sprite_import.that_of", {options.palette.generic_string()})};
    } else if (pack) {
        // (Found as the game finds it, in the pack's files; a full-colour picture behind the menus
        // gives none, and the file keeps its own palette, as in the game.)
        auto own = palette_of_pack(*pack);
        if (!own)
            return std::unexpected(own.error());
        palette = std::move(*own);
    }

    const auto bytes = sprite_file_bytes(ase, 64u * 1024 * 1024);
    if (!bytes)
        return std::unexpected(bytes.error());
    auto sprite = supply::read_aseprite_sprite(*bytes, from, palette ? &*palette : nullptr);
    if (!sprite)
        return std::unexpected(sprite.error());

    const std::string name = ase.stem().string();
    const fs::path folder = options.out.empty() ? ase.parent_path() : options.out;
    const fs::path json_path = folder / (name + ".json");
    const fs::path png_path = folder / (name + ".png");
    const auto files =
        files_of_sprite(*sprite, {name, folder, ase.parent_path(), shown(json_path, pack), palette,
                                  false, false, std::nullopt});
    if (!files)
        return std::unexpected(files.error());
    const auto& [text, png, full_colour] = *files;

    std::error_code error;
    fs::create_directories(folder, error);
    const std::vector<std::uint8_t> json_bytes(text.begin(), text.end());
    if (auto done = write_bytes(png_path, png); !done)
        return std::unexpected(done.error());
    if (auto done = write_bytes(json_path, json_bytes); !done)
        return std::unexpected(done.error());

    const auto told = [](std::size_t n, const std::string& what) {
        return std::to_string(n) + " " + what + (n == 1 ? "" : "s");
    };
    std::string out = "wrote " + shown(json_path, pack) + " and " + shown(png_path, pack) + ": " +
                      told(sprite->frames.size(), "frame") + ", " +
                      told(sprite->tags.size(), "tag") + ", " +
                      told(sprite->points.size(), "point") + ", from " + from +
                      (full_colour ? core::tr("sprite_import.full_colour")
                       : palette   ? core::tr("sprite_import.on_games_palette", {palette->from})
                                   : std::string()) +
                      "\n";
    if (options.ledger) {
        const std::string command =
            "starspeed-pack sprite import " + from +
            (options.palette.empty() ? std::string()
                                     : " --palette " + options.palette.generic_string());
        out += "\n" +
               ledger_entry(shown(json_path, pack), json_bytes, command, from, options.licence) +
               "\n" + ledger_entry(shown(png_path, pack), png, command, from, options.licence);
    }
    return out;
}

} // namespace starspeed::tools::pack
