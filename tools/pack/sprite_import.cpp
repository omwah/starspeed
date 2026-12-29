// `starspeed-pack sprite import`: writes the sprite an Aseprite file is, as the game reads it, as
// `<name>.json` and its sheet `<name>.png`, to be seen and added to (layers, events, hit).
#include "core/sha256.h"
#include "formats/modern/png.h"
#include "games/wide/supply/sprite_ase.h"
#include "games/wide/supply/sprite_json.h"
#include "pack/pack_tool.h"
#include "pack/palettes.h"
#include "vfs/vfs.h"
#include "wide/formats/png_read.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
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

/// The bytes of a file of at most `most` bytes, or why not.
core::result<std::vector<std::uint8_t>> read_bytes(const fs::path& path, std::uintmax_t most) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error)
        return core::fail(core::errc::not_found, path.generic_string() + ": cannot be read");
    if (size > most)
        return core::fail(core::errc::invalid, path.generic_string() + ": is larger than " +
                                                   std::to_string(most) + " bytes");
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return core::fail(core::errc::not_found, path.generic_string() + ": cannot be read");
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>());
}

/// Writes `bytes` to `path`, or says why not.
core::result<void> write_bytes(const fs::path& path, const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (out)
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out)
        return core::fail(core::errc::io, path.generic_string() + ": cannot be written");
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
/// `text` as a TOML string, its quotes and backslashes escaped.
std::string toml_string(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + "\"";
}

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
        return core::fail(core::errc::invalid, ase.generic_string() +
                                                   ": is not an Aseprite file named .ase (the game "
                                                   "reads sprites/<name>.ase; rename a .aseprite "
                                                   "file)");
    const auto pack = pack_of(ase);
    const std::string from = shown(ase, pack);

    // The palette it is held to: the one asked for, else the pack's, else its own.
    std::optional<supply::game_palette> palette;
    if (!options.palette.empty()) {
        const auto pal = read_palette(options.palette);
        if (!pal)
            return std::unexpected(pal.error());
        palette = supply::game_palette{*pal, "that of " + options.palette.generic_string()};
    } else if (pack) {
        // (Found as the game finds it, in the pack's files; a full-colour picture behind the menus
        // gives none, and the file keeps its own palette, as in the game.)
        vfs::vfs files;
        if (auto source = vfs::directory_source::open(*pack))
            files.mount("pack", std::move(*source));
        palette = supply::game_palette_in(files);
    }

    const auto bytes = read_bytes(ase, 64u * 1024 * 1024);
    if (!bytes)
        return std::unexpected(bytes.error());
    auto sprite = supply::read_aseprite_sprite(*bytes, from, palette ? &*palette : nullptr);
    if (!sprite)
        return std::unexpected(sprite.error());

    const std::string name = ase.stem().string();
    const fs::path folder = options.out.empty() ? ase.parent_path() : options.out;
    const fs::path json_path = folder / (name + ".json");
    const fs::path png_path = folder / (name + ".png");
    std::string kept;
    if (std::error_code error; fs::is_regular_file(json_path, error)) {
        // (What it holds by hand, its events, layers and "hit", and its tags' next and mirror_as, is kept: a file
        // there before that cannot be read would lose them, so it refuses the import, as the room import does.)
        const auto lost = [&](const std::string& why) {
            return core::fail(core::errc::invalid,
                              json_path.generic_string() + ": the sprite's JSON there before " + why +
                                  ": what it holds by hand (its events, layers and \"hit\", its tags' next "
                                  "and mirror_as) would be lost; mend it, or take it away, and import again; "
                                  "nothing is written");
        };
        const auto old = read_bytes(json_path, 16u * 1024 * 1024);
        if (!old)
            return lost("cannot be read (" + old.error().message + ")");
        kept.assign(old->begin(), old->end());
        const auto parsed = nlohmann::json::parse(kept, nullptr, false);
        if (parsed.is_discarded())
            return lost("is not JSON");
        if (!parsed.is_object())
            return lost("is not an object");
    }
    const std::string text = supply::sprite_json_text(*sprite, name + ".png", kept);
    const auto sheet = supply::sheet_of(*sprite);
    const auto png = formats::encode_png(sheet);
    if (!png)
        return core::fail(png.error().code, png_path.generic_string() + ": " + png.error().message);

    // (What is written is read first as the game reads it: a layer or an event kept from the
    // JSON there before that the new frames and tags do not allow is told, and nothing written.)
    const std::function<core::result<std::shared_ptr<const anim::sprite_sheet>>(const std::string&)>
        layer = [&](const std::string& other)
        -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
        // (In the folder written into, else beside the Aseprite file.)
        fs::path where_from = folder;
        if (std::error_code error; !fs::is_regular_file(folder / (other + ".json"), error) &&
                                   !fs::is_regular_file(folder / (other + ".ase"), error))
            where_from = ase.parent_path();
        const auto other_json = where_from / (other + ".json");
        if (std::error_code error; fs::is_regular_file(other_json, error)) {
            const auto other_text = read_bytes(other_json, 16u * 1024 * 1024);
            if (!other_text)
                return std::unexpected(other_text.error());
            auto read = supply::read_sprite(
                std::string(other_text->begin(), other_text->end()), "sprites/" + other + ".json",
                [&](const std::string& file) -> core::result<content::image> {
                    const auto picture = read_bytes(where_from / file, 64u * 1024 * 1024);
                    if (!picture)
                        return std::unexpected(picture.error());
                    return formats::decode_png(*picture);
                },
                {});
            if (!read)
                return std::unexpected(read.error());
            return std::make_shared<const anim::sprite_sheet>(std::move(*read));
        }
        const auto other_ase = read_bytes(where_from / (other + ".ase"), 64u * 1024 * 1024);
        if (!other_ase)
            return core::fail(core::errc::invalid, "sprites/" + other +
                                                       ".json: there is no such "
                                                       "file (nor sprites/" +
                                                       other + ".ase)");
        auto read = supply::read_aseprite_sprite(*other_ase, "sprites/" + other + ".ase",
                                                 palette ? &*palette : nullptr);
        if (!read)
            return std::unexpected(read.error());
        return std::make_shared<const anim::sprite_sheet>(std::move(*read));
    };
    const auto check = supply::read_sprite(
        text, shown(json_path, pack),
        [&](const std::string& file) -> core::result<content::image> {
            if (file == name + ".png")
                return sheet;
            // (The dye mask named by hand, beside the sheet.)
            const auto picture = read_bytes(folder / file, 64u * 1024 * 1024);
            if (!picture)
                return std::unexpected(picture.error());
            return formats::decode_png(*picture);
        },
        layer);
    if (!check)
        return core::fail(core::errc::invalid, check.error().message +
                                                   " (kept from the JSON there before; nothing is "
                                                   "written)");

    std::error_code error;
    fs::create_directories(folder, error);
    const std::vector<std::uint8_t> json_bytes(text.begin(), text.end());
    if (auto done = write_bytes(png_path, *png); !done)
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
                      (sheet.format == content::pixel_format::rgba8 ? " (in full colour)"
                       : palette ? " (on the game's palette, " + palette->from + ")"
                                 : std::string()) +
                      "\n";
    if (options.ledger) {
        const std::string command =
            "starspeed-pack sprite import " + from +
            (options.palette.empty() ? std::string()
                                     : " --palette " + options.palette.generic_string());
        out += "\n" +
               ledger_entry(shown(json_path, pack), json_bytes, command, from, options.licence) +
               "\n" + ledger_entry(shown(png_path, pack), *png, command, from, options.licence);
    }
    return out;
}

} // namespace starspeed::tools::pack
