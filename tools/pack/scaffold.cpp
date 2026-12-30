// `starspeed-pack new`: the smallest game that starts.
#include "content/content.h"
#include "core/words.h"
#include "formats/modern/png.h"
#include "games/wide/pack/pack_manifest.h"
#include "pack/pack_tool.h"

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;

namespace {

/// A pack id made from the name of its directory: lower-case letters, digits, '-' and '_'.
std::string id_from(const fs::path& dir) {
    std::string name = dir.filename().string();
    if (name.empty())
        name = dir.parent_path().filename().string();
    std::string id;
    for (const char c : name) {
        const auto ch = static_cast<unsigned char>(c);
        if (std::isalnum(ch) && ch < 0x80)
            id += static_cast<char>(std::tolower(ch));
        else if (c == '-' || c == '_')
            id += c;
        else if (!id.empty() && id.back() != '-')
            id += '-';
        if (id.size() == 40)
            break;
    }
    return id.empty() ? "my-game" : id;
}

/// Writes `text` to `path`, which must be made.
core::result<void> write_text(const fs::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out)
        return core::fail(core::errc::io, core::tr("scaffold.cannot_written", {path.string()}));
    return {};
}

/// The placeholder font's picture: every printable glyph a hollow box, in 8 by 12 cells, 16 to a
/// row, as `fonts/body.json` measures it. Ink is index 1.
core::result<void> write_font_picture(const fs::path& path) {
    constexpr int cell_w = 8, cell_h = 12, columns = 16, glyphs = 95;
    constexpr int rows = (glyphs + columns - 1) / columns;
    content::image picture;
    picture.width = cell_w * columns;
    picture.height = cell_h * rows;
    picture.format = content::pixel_format::indexed8;
    picture.pixels.assign(static_cast<std::size_t>(picture.width * picture.height), 0);
    content::palette pal{};
    pal.colors[1] = {255, 255, 255};
    picture.pal = pal;
    for (int g = 1; g < glyphs; ++g) { // (the first glyph is the space)
        const int x0 = (g % columns) * cell_w, y0 = (g / columns) * cell_h;
        for (int y = 2; y < 10; ++y)
            for (int x = 1; x < 6; ++x)
                if (y == 2 || y == 9 || x == 1 || x == 5)
                    picture.pixels[static_cast<std::size_t>((y0 + y) * picture.width + x0 + x)] = 1;
    }
    const auto bytes = formats::encode_png(picture);
    if (!bytes)
        return std::unexpected(bytes.error());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes->data()),
              static_cast<std::streamsize>(bytes->size()));
    if (!out)
        return core::fail(core::errc::io, core::tr("scaffold.cannot_written", {path.string()}));
    return {};
}

constexpr std::string_view cluster_text = R"({"systems": [
  {"name": "Home", "position": [100, 50, 10], "kind": "home"},
  {"name": "Far", "position": [220, 120, 30]},
  {"name": "Near", "position": [40, 160, 20]}
]}
)";

constexpr std::string_view font_text =
    R"([
  {"atlas": "body.png", "first_char": 32, "glyphs": 95, "cell_width": 8, "cell_height": 12, "height": 10, "descender": 2, "spacing": 1, "fixed_width": 7},
  {"atlas": "body.png", "first_char": 32, "glyphs": 95, "cell_width": 8, "cell_height": 12, "height": 10, "descender": 2, "spacing": 1, "fixed_width": 7}
]
)";

constexpr std::string_view readme_text =
    R"(A new pack: the smallest game that starts. `starspeed --data <this directory>` shows its chart.

What is here, and what to fill in:

- `game.toml`: the game's `id` (for saves and files) and `name`, and how it is shown (`[display]`).
- `clusters/1.json`: the systems of the first cluster. Add more systems, and clusters 2, 3 ... as files of their own.
- `fonts/body.json`, `fonts/body.png`: the `body` font, all the game's words are drawn in (the file lists
  two fonts: the first is for messages, the second for the game's words). The picture is a placeholder: every letter is a box. Draw the glyphs (95 of them, from the space, in 8 by 12 cells, 16 to a row, ink
  is any pixel that is not colour 0) and change the measures to fit.
- `scenes/2d/` and `scenes/3d/`, empty: the 2D scenes (a speaker's flip-book, a terrain behind a talk) and the 3D
  scenes' set files. A 3D scene is a function of the game's script (`script` in `game.toml`) with, as it likes, a set
  file here, in a game whose fights are in the wide world.
- Not here yet: `menus.json` and `sequences/` (a title and menus; with none the game starts at once), `cues.json` (the
  sounds), `pictures/` (PNG files in full colour; `starspeed-pack picture` brings one to a size), `colours.json` (names
  for the game's colours), `layouts/` (how each screen is laid out), `content/` (the game's words), and `mods/`.

Check the pack with `starspeed-pack check <this directory>`; add `--provenance <ledger.toml>` to check that each
file is listed with its hash, its licence and what made it.
)";

} // namespace

core::result<void> scaffold_pack(const fs::path& dir) {
    std::error_code error;
    if (fs::exists(dir, error)) {
        if (!fs::is_directory(dir, error))
            return core::fail(core::errc::invalid,
                              core::tr("scaffold.not_directory", {dir.string()}));
        if (fs::directory_iterator(dir, error) != fs::directory_iterator())
            return core::fail(core::errc::invalid,
                              core::tr("scaffold.not_empty_new_pack_goes", {dir.string()}));
    }
    fs::create_directories(dir / "clusters", error);
    fs::create_directories(dir / "fonts", error);
    if (!error)
        fs::create_directories(dir / "scenes" / "2d", error);
    if (!error)
        fs::create_directories(dir / "scenes" / "3d", error);
    if (error)
        return core::fail(core::errc::io,
                          core::tr("scaffold.cannot_made", {dir.string(), error.message()}));
    const std::string id = id_from(dir);
    const std::string manifest =
        "id = \"" + id + "\"\nname = \"" + id + "\"\napi = 1\n" +
        "# The pack format this game needs; an older starspeed refuses a newer one.\n"
        "format = " +
        std::to_string(games::pack::pack_format) +
        "\n\n# How the game is shown: its size in pixels, and its pictures in full colour (false: "
        "in 256 "
        "colours).\n[display]\nwidth = 640\nheight = 360\ntruecolour = true\n";
    if (auto r = write_text(dir / "game.toml", manifest); !r)
        return r;
    if (auto r = write_text(dir / "clusters" / "1.json", cluster_text); !r)
        return r;
    if (auto r = write_text(dir / "fonts" / "body.json", font_text); !r)
        return r;
    if (auto r = write_font_picture(dir / "fonts" / "body.png"); !r)
        return r;
    return write_text(dir / "README.md", readme_text);
}

} // namespace starspeed::tools::pack
