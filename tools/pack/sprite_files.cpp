#include "pack/sprite_files.h"

#include "core/words.h"
#include "formats/modern/png.h"
#include "games/wide/supply/sprite_ase.h"
#include "games/wide/supply/sprite_json.h"
#include "wide/formats/png_read.h"

#include <cstddef>
#include <fstream>
#include <functional>
#include <iterator>
#include <lodepng.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <system_error>
#include <utility>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
namespace supply = games::supply;
namespace anim = games::animation;

core::result<std::vector<std::uint8_t>> sprite_file_bytes(const fs::path& path,
                                                          std::uintmax_t most) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error)
        return core::fail(core::errc::not_found,
                          core::tr("sprite_import.cannot_read", {path.generic_string()}));
    if (size > most)
        return core::fail(core::errc::invalid,
                          core::tr("sprite_import.larger_than_bytes",
                                   {path.generic_string(), std::to_string(most)}));
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return core::fail(core::errc::not_found,
                          core::tr("sprite_import.cannot_read", {path.generic_string()}));
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>());
}

std::string toml_string(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + "\"";
}

namespace {

/// A picture in full colour as a PNG, packed. (`encode_png` packs nothing, and a figure drawn many
/// ways takes tens of megabytes so.)
core::result<std::vector<std::uint8_t>> packed_png(const content::image& picture) {
    if (picture.format != content::pixel_format::rgba8)
        return formats::encode_png(picture);
    std::vector<unsigned char> out;
    if (const unsigned error =
            lodepng::encode(out, picture.pixels, static_cast<unsigned>(picture.width),
                            static_cast<unsigned>(picture.height)))
        return core::fail(core::errc::invalid, lodepng_error_text(error));
    return out;
}

} // namespace

core::result<sprite_files> files_of_sprite(const anim::sprite_sheet& sprite,
                                           const sprite_place& place) {
    const std::string& name = place.name;
    const fs::path& folder = place.folder;
    const fs::path json_path = folder / (name + ".json"), png_path = folder / (name + ".png");
    std::string kept;
    std::error_code there;
    if (place.before || fs::is_regular_file(json_path, there)) {
        // (What it holds by hand, its events, layers and "hit", and its tags' next and mirror_as,
        // is kept: a file there before that cannot be read would lose them, so it refuses the
        // import, as the room import does.)
        const auto lost = [&](const std::string& why) {
            return core::fail(core::errc::invalid,
                              core::tr("sprite_import.sprites_json_there_before_what",
                                       {json_path.generic_string(), why}));
        };
        if (place.before) {
            kept = *place.before;
        } else {
            const auto old = sprite_file_bytes(json_path, 16u * 1024 * 1024);
            if (!old)
                return lost(core::tr("sprite_import.cannot_read_2", {old.error().message}));
            kept.assign(old->begin(), old->end());
        }
        const auto parsed = nlohmann::json::parse(kept, nullptr, false);
        if (parsed.is_discarded())
            return lost(core::tr("sprite_import.not_json"));
        if (!parsed.is_object())
            return lost(core::tr("sprite_import.not_object"));
    }
    const std::string text =
        supply::sprite_json_text(sprite, name + ".png", kept, place.points_kept);
    const auto sheet = supply::sheet_of(sprite);
    const auto png = place.packed ? packed_png(sheet) : formats::encode_png(sheet);
    if (!png)
        return core::fail(png.error().code, png_path.generic_string() + ": " + png.error().message);

    // (What is written is read first as the game reads it: a layer or an event kept from the
    // JSON there before that the new frames and tags do not allow is told, and nothing written.)
    const std::function<core::result<std::shared_ptr<const anim::sprite_sheet>>(const std::string&)>
        layer = [&](const std::string& other)
        -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
        // (In the folder written into, else beside what it is made from.)
        fs::path where_from = folder;
        if (std::error_code error; !fs::is_regular_file(folder / (other + ".json"), error) &&
                                   !fs::is_regular_file(folder / (other + ".ase"), error))
            where_from = place.beside;
        const auto other_json = where_from / (other + ".json");
        if (std::error_code error; fs::is_regular_file(other_json, error)) {
            const auto other_text = sprite_file_bytes(other_json, 16u * 1024 * 1024);
            if (!other_text)
                return std::unexpected(other_text.error());
            auto read = supply::read_sprite(
                std::string(other_text->begin(), other_text->end()), "sprites/" + other + ".json",
                [&](const std::string& file) -> core::result<content::image> {
                    const auto picture = sprite_file_bytes(where_from / file, 64u * 1024 * 1024);
                    if (!picture)
                        return std::unexpected(picture.error());
                    return formats::decode_png(*picture);
                },
                {});
            if (!read)
                return std::unexpected(read.error());
            return std::make_shared<const anim::sprite_sheet>(std::move(*read));
        }
        const auto other_ase = sprite_file_bytes(where_from / (other + ".ase"), 64u * 1024 * 1024);
        if (!other_ase)
            return core::fail(core::errc::invalid,
                              core::tr("sprite_import.sprites_json_there_no_such", {other}));
        auto read = supply::read_aseprite_sprite(*other_ase, "sprites/" + other + ".ase",
                                                 place.palette ? &*place.palette : nullptr);
        if (!read)
            return std::unexpected(read.error());
        return std::make_shared<const anim::sprite_sheet>(std::move(*read));
    };
    const auto check = supply::read_sprite(
        text, place.shown,
        [&](const std::string& file) -> core::result<content::image> {
            if (file == name + ".png")
                return sheet;
            // (The dye mask named by hand, beside the sheet.)
            const auto picture = sprite_file_bytes(folder / file, 64u * 1024 * 1024);
            if (!picture)
                return std::unexpected(picture.error());
            return formats::decode_png(*picture);
        },
        layer);
    if (!check)
        return core::fail(core::errc::invalid, core::tr("sprite_import.kept_from_json_there_before",
                                                        {check.error().message}));

    return sprite_files{text, *png, sheet.format == content::pixel_format::rgba8};
}

} // namespace starspeed::tools::pack
