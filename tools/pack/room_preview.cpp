// `starspeed-pack room preview`: a picture of a room for its author, its backdrop with what the
// set file says drawn over it (walkable areas and holes, objects' areas, hotspots, exits, entries,
// walk-behinds, emitters, baselines and the scale line), each in a colour of its own with a small
// label. It is a developer's picture, not the game's: full colour, in a tiny font of its own, and
// the same bytes every time for the same files.
#include "core/words.h"
#include "formats/modern/png.h"
#include "games/common/animation/sprite.h"
#include "games/common/screens/sprite_colour.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/colour_places.h"
#include "games/wide/room/full_colour.h"
#include "games/wide/room/live_pictures.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_figure.h"
#include "games/wide/room/room_set.h"
#include "games/wide/room/walkable.h"
#include "games/wide/supply/pack_colours.h"
#include "games/wide/supply/pack_palette.h"
#include "games/wide/supply/sprite_ase.h"
#include "games/wide/supply/sprite_json.h"
#include "pack/pack_tool.h"
#include "pack/palettes.h"
#include "pack/tiled_tiles.h"
#include "vfs/vfs.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <new>
#include <nlohmann/json.hpp>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
namespace rm = games::room;
namespace anim = games::animation;

namespace {

struct rgb {
    std::uint8_t r = 0, g = 0, b = 0;
};

// The colours of the picture: each kind of thing its own.
constexpr rgb walkable_colour{64, 230, 96};
constexpr rgb hole_colour{255, 64, 64};
constexpr rgb behind_colour{80, 160, 255};
constexpr rgb object_colour{255, 214, 0};
constexpr rgb exit_colour{255, 140, 0};
constexpr rgb walk_to_colour{0, 236, 236};
constexpr rgb entry_colour{255, 96, 208};
constexpr rgb actor_colour{200, 110, 255};
constexpr rgb scale_colour{255, 255, 255};
constexpr rgb window_colour{120, 230, 230};
constexpr rgb emitter_colour{190, 200, 215};
constexpr rgb label_ground{16, 16, 24};
constexpr rgb no_backdrop{40, 40, 48};

/// A tiny font of 3 by 5 dots, capitals, digits and a few marks: each glyph five rows of three
/// dots, `#` drawn. Letters are drawn as capitals.
const std::map<char, std::array<const char*, 5>>& glyphs() {
    static const std::map<char, std::array<const char*, 5>> font{
        {'A', {".#.", "#.#", "###", "#.#", "#.#"}},  {'B', {"##.", "#.#", "##.", "#.#", "##."}},
        {'C', {".##", "#..", "#..", "#..", ".##"}},  {'D', {"##.", "#.#", "#.#", "#.#", "##."}},
        {'E', {"###", "#..", "##.", "#..", "###"}},  {'F', {"###", "#..", "##.", "#..", "#.."}},
        {'G', {".##", "#..", "#.#", "#.#", ".##"}},  {'H', {"#.#", "#.#", "###", "#.#", "#.#"}},
        {'I', {"###", ".#.", ".#.", ".#.", "###"}},  {'J', {"..#", "..#", "..#", "#.#", ".#."}},
        {'K', {"#.#", "#.#", "##.", "#.#", "#.#"}},  {'L', {"#..", "#..", "#..", "#..", "###"}},
        {'M', {"#.#", "###", "#.#", "#.#", "#.#"}},  {'N', {"##.", "#.#", "#.#", "#.#", "#.#"}},
        {'O', {".#.", "#.#", "#.#", "#.#", ".#."}},  {'P', {"##.", "#.#", "##.", "#..", "#.."}},
        {'Q', {".#.", "#.#", "#.#", "##.", ".##"}},  {'R', {"##.", "#.#", "##.", "#.#", "#.#"}},
        {'S', {".##", "#..", ".#.", "..#", "##."}},  {'T', {"###", ".#.", ".#.", ".#.", ".#."}},
        {'U', {"#.#", "#.#", "#.#", "#.#", "###"}},  {'V', {"#.#", "#.#", "#.#", "#.#", ".#."}},
        {'W', {"#.#", "#.#", "#.#", "###", "#.#"}},  {'X', {"#.#", "#.#", ".#.", "#.#", "#.#"}},
        {'Y', {"#.#", "#.#", ".#.", ".#.", ".#."}},  {'Z', {"###", "..#", ".#.", "#..", "###"}},
        {'0', {"###", "#.#", "#.#", "#.#", "###"}},  {'1', {".#.", "##.", ".#.", ".#.", "###"}},
        {'2', {"##.", "..#", ".#.", "#..", "###"}},  {'3', {"##.", "..#", ".#.", "..#", "##."}},
        {'4', {"#.#", "#.#", "###", "..#", "..#"}},  {'5', {"###", "#..", "##.", "..#", "##."}},
        {'6', {".##", "#..", "###", "#.#", "###"}},  {'7', {"###", "..#", ".#.", ".#.", ".#."}},
        {'8', {"###", "#.#", "###", "#.#", "###"}},  {'9', {"###", "#.#", "###", "..#", "##."}},
        {' ', {"...", "...", "...", "...", "..."}},  {'_', {"...", "...", "...", "...", "###"}},
        {'-', {"...", "...", "###", "...", "..."}},  {':', {"...", ".#.", "...", ".#.", "..."}},
        {'>', {"#..", ".#.", "..#", ".#.", "#.."}},  {'%', {"#..", "..#", ".#.", "#..", "..#"}},
        {'.', {"...", "...", "...", "...", ".#."}},  {',', {"...", "...", "...", ".#.", "#.."}},
        {'(', {".#.", "#..", "#..", "#..", ".#."}},  {')', {".#.", "..#", "..#", "..#", ".#."}},
        {'\'', {".#.", ".#.", "...", "...", "..."}}, {'/', {"..#", "..#", ".#.", "#..", "#.."}},
        {'?', {"##.", "..#", ".#.", "...", ".#."}},  {'+', {"...", ".#.", "###", ".#.", "..."}},
    };
    return font;
}

/// The picture being drawn, in output pixels; the room's units are `scale` pixels each.
class canvas {
public:
    canvas(int w, int h, int scale) : w_(w), h_(h), s_(scale) {
        // (Held as the picture written, red, green, blue and alpha, so that it is not copied.)
        image_.width = w, image_.height = h;
        image_.format = content::pixel_format::rgba8;
        image_.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
        for (std::size_t i = 0; i < image_.pixels.size(); i += 4) {
            image_.pixels[i] = no_backdrop.r, image_.pixels[i + 1] = no_backdrop.g;
            image_.pixels[i + 2] = no_backdrop.b, image_.pixels[i + 3] = 255;
        }
    }

    int scale() const { return s_; }

    void put(int x, int y, rgb c) {
        if (x >= 0 && y >= 0 && x < w_ && y < h_) {
            auto* p = at(x, y);
            p[0] = c.r, p[1] = c.g, p[2] = c.b;
        }
    }

    /// `c` laid over the pixel at `alpha` 256ths.
    void blend(int x, int y, rgb c, int alpha) {
        if (x < 0 || y < 0 || x >= w_ || y >= h_)
            return;
        auto* p = at(x, y);
        const auto mix = [alpha](std::uint8_t under, std::uint8_t over) {
            return static_cast<std::uint8_t>((under * (256 - alpha) + over * alpha) >> 8);
        };
        p[0] = mix(p[0], c.r), p[1] = mix(p[1], c.g), p[2] = mix(p[2], c.b);
    }

    /// A dot of the line's thickness (two pixels from a scale of 2 up).
    void dot(int x, int y, rgb c) {
        const int t = s_ >= 2 ? 2 : 1;
        for (int dy = 0; dy < t; ++dy)
            for (int dx = 0; dx < t; ++dx)
                put(x + dx, y + dy, c);
    }

    /// A line between two points of the room (in units), drawn whole, or in dashes of `dash`
    /// pixels on and off (0: whole).
    void line(int x0, int y0, int x1, int y1, rgb c, int dash = 0) {
        long long ax = static_cast<long long>(x0) * s_, ay = static_cast<long long>(y0) * s_;
        const long long bx = static_cast<long long>(x1) * s_, by = static_cast<long long>(y1) * s_;
        const long long dx = bx > ax ? bx - ax : ax - bx, dy = by > ay ? ay - by : by - ay;
        const int sx = ax < bx ? 1 : -1, sy = ay < by ? 1 : -1;
        long long err = dx + dy;
        // (Nothing further than the picture is walked: a line is at most its two sides long.)
        long long steps = 0, most = 4LL * (w_ + h_) + dx - dy + 4;
        for (int n = 0;; ++n) {
            if (dash == 0 || (n / dash) % 2 == 0)
                dot(static_cast<int>(std::clamp<long long>(ax, -2, w_ + 2)),
                    static_cast<int>(std::clamp<long long>(ay, -2, h_ + 2)), c);
            if ((ax == bx && ay == by) || ++steps > most)
                break;
            const long long e2 = 2 * err;
            if (e2 >= dy)
                err += dy, ax += sx;
            if (e2 <= dx)
                err += dx, ay += sy;
        }
    }

    void polygon(const std::vector<std::pair<int, int>>& corners, rgb c, int dash = 0) {
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const auto& a = corners[i];
            const auto& b = corners[(i + 1) % corners.size()];
            line(a.first, a.second, b.first, b.second, c, dash);
        }
    }

    /// The units inside the polygon, tinted with `c` at `alpha` 256ths.
    void tint(const std::vector<std::pair<int, int>>& corners, rgb c, int alpha, int rows) {
        int top = rows, bottom = 0;
        for (const auto& [x, y] : corners)
            top = std::min(top, y), bottom = std::max(bottom, y);
        top = std::max(top, 0), bottom = std::min(bottom, rows);
        for (int y = top; y < bottom; ++y)
            for (const auto& [from, to] : rm::polygon_row(corners, y))
                for (long long x = std::max<long long>(from, 0);
                     x < std::min<long long>(to, w_ / s_ + 1); ++x)
                    for (int py = 0; py < s_; ++py)
                        for (int px = 0; px < s_; ++px)
                            blend(static_cast<int>(x) * s_ + px, y * s_ + py, c, alpha);
    }

    /// Words at a point of the room (their top left corner), on a dark ground.
    void label(int x, int y, const std::string& words, rgb c) {
        const int px = s_;
        const int wide = static_cast<int>(words.size()) * 4 * px + px, high = 7 * px;
        // (Kept inside the picture: a label at its edge is moved in.)
        const int at_x = std::max(0, std::min(x * s_, w_ - wide)),
                  at_y = std::max(0, std::min(y * s_, h_ - high));
        for (int dy = 0; dy < high; ++dy)
            for (int dx = 0; dx < wide; ++dx)
                blend(at_x + dx, at_y + dy, label_ground, 200);
        const auto& font = glyphs();
        for (std::size_t i = 0; i < words.size(); ++i) {
            char ch = words[i];
            if (ch >= 'a' && ch <= 'z')
                ch = static_cast<char>(ch - 'a' + 'A');
            auto g = font.find(ch);
            if (g == font.end())
                g = font.find('?');
            for (int row = 0; row < 5; ++row)
                for (int col = 0; col < 3; ++col)
                    if (g->second[static_cast<std::size_t>(row)][col] == '#')
                        for (int dy = 0; dy < px; ++dy)
                            for (int dx = 0; dx < px; ++dx)
                                put(at_x + px + static_cast<int>(i) * 4 * px + col * px + dx,
                                    at_y + px + row * px + dy, c);
        }
    }

    /// A cross of `r` units about a point of the room.
    void cross(int x, int y, int r, rgb c) {
        line(x - r, y, x + r, y, c);
        line(x, y - r, x, y + r, c);
    }

    /// A picture in full colour, from the top left corner, its half-clear pixels blended.
    void draw_full(const content::image& picture) {
        for (int y = 0; y < std::min(picture.height, h_ / s_); ++y)
            for (int x = 0; x < std::min(picture.width, w_ / s_); ++x)
                put_unit(x, y, full_at(picture, x, y));
    }

    /// The pixel (x, y) of a picture in full colour: red, green, blue, alpha.
    static const std::uint8_t* full_at(const content::image& picture, int x, int y) {
        return &picture
                    .pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
                             static_cast<std::size_t>(x)) *
                            4];
    }

    /// The unit (x, y) of the room in the colour `c` (red, green, blue, alpha), left where that is
    /// clear.
    void put_unit(int x, int y, const std::uint8_t* c) {
        if (c[3] == 0)
            return;
        for (int py = y * s_; py < (y + 1) * s_; ++py)
            for (int px = x * s_; px < (x + 1) * s_; ++px)
                lay(px, py, c);
    }

    /// The output pixel (px, py) with the colour `c` (red, green, blue, alpha) laid over it.
    void lay(int px, int py, const std::uint8_t* c) {
        if (px < 0 || py < 0 || px >= w_ || py >= h_ || c[3] == 0)
            return;
        auto* const p = at(px, py);
        for (int i = 0; i < 3; ++i)
            p[i] = static_cast<std::uint8_t>((c[i] * c[3] + p[i] * (255 - c[3]) + 127) / 255);
    }

    /// The picture, given up (the canvas is empty after).
    content::image take() { return std::move(image_); }

    /// An indexed picture drawn in its palette's colours, its entry 0 left clear (the backdrop,
    /// and the sprites).
    void draw_indexed(const content::image& picture, const content::palette& pal, int left, int top,
                      int percent, bool flipped) {
        // (`left`, `top`: where the picture's top left corner goes, in output pixels; drawn at
        // `percent` of its size, nearest pixel, flipped left to right where asked.)
        if (picture.format != content::pixel_format::indexed8 || !picture.valid())
            return;
        const long long step = static_cast<long long>(percent) * s_; // per 100 source pixels
        if (step <= 0)
            return;
        const long long wide = picture.width * step / 100, high = picture.height * step / 100;
        for (long long dy = 0; dy < high; ++dy) {
            const int y = static_cast<int>(top + dy);
            if (y < 0 || y >= h_)
                continue;
            const auto sy = static_cast<std::size_t>(dy * 100 / step);
            for (long long dx = 0; dx < wide; ++dx) {
                const int x = static_cast<int>(left + dx);
                if (x < 0 || x >= w_)
                    continue;
                long long sx = dx * 100 / step;
                if (flipped)
                    sx = picture.width - 1 - sx;
                if (sx < 0 || sx >= picture.width)
                    continue;
                const auto index = picture.pixels[sy * static_cast<std::size_t>(picture.width) +
                                                  static_cast<std::size_t>(sx)];
                if (index == 0)
                    continue;
                const auto& col = pal.colors[index];
                put(x, y, {col.r, col.g, col.b});
            }
        }
    }

    /// A sprite's frame in full colour, blended; (`x`, `y`) is where its origin goes, in units.
    void draw_full_frame(const anim::sprite_frame& frame, int x, int y, int percent, bool flipped) {
        const auto& part = frame.picture;
        const int left = flipped
                             ? -(frame.w - 1 - frame.origin_x) + frame.w - frame.part_x - part.width
                             : frame.part_x - frame.origin_x;
        const auto drawn = games::screens::resized(part, left, frame.part_y - frame.origin_y,
                                                   percent * s_, 100, flipped);
        for (int dy = 0; dy < drawn.picture.height; ++dy)
            for (int dx = 0; dx < drawn.picture.width; ++dx)
                lay(x * s_ + drawn.x + dx, y * s_ + drawn.y + dy, full_at(drawn.picture, dx, dy));
    }

    /// A picture in full colour over the `w` by `h` units from (`x`, `y`) on, blended.
    void draw_fitted(const content::image& picture, int x, int y, int w, int h) {
        const long long wide = static_cast<long long>(w) * s_,
                        high = static_cast<long long>(h) * s_;
        for (long long dy = 0; dy < high; ++dy)
            for (long long dx = 0; dx < wide; ++dx)
                lay(static_cast<int>(x * s_ + dx), static_cast<int>(y * s_ + dy),
                    full_at(picture, static_cast<int>(dx * picture.width / wide),
                            static_cast<int>(dy * picture.height / high)));
    }

    int width() const { return w_; }

private:
    std::uint8_t* at(int x, int y) {
        return &image_.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) +
                               static_cast<std::size_t>(x)) *
                              4];
    }

    int w_, h_, s_;
    content::image image_;
};

core::result<std::string> read_text(const fs::path& path, std::uintmax_t most) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error)
        return core::fail(core::errc::not_found,
                          core::tr("room_preview.cannot_read", {utf8_of_path(path)}));
    if (size > most)
        return core::fail(core::errc::invalid,
                          core::tr("room_preview.larger_than_mib",
                                   {utf8_of_path(path), std::to_string(most >> 20)}));
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return core::fail(core::errc::not_found,
                          core::tr("room_preview.cannot_read", {utf8_of_path(path)}));
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

core::result<content::image> read_png(const fs::path& path) {
    const auto text = read_text(path, 64u << 20);
    if (!text)
        return std::unexpected(text.error());
    return formats::decode_png(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(text->data()), text->size()));
}

/// The most pixels a preview is (4096 by 4096): a technical ceiling, kept so that a large room
/// at a large scale cannot run the tool out of memory.
constexpr long long preview_pixels = 1LL << 24;

/// The width and height a PNG file says it is (its header alone, read without decoding it), or
/// none.
std::optional<std::pair<long long, long long>> png_size(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    unsigned char head[24] = {};
    if (!in.read(reinterpret_cast<char*>(head), sizeof head))
        return std::nullopt;
    if (head[1] != 'P' || head[2] != 'N' || head[3] != 'G' || head[12] != 'I' || head[13] != 'H')
        return std::nullopt;
    const auto big = [&](int at) {
        return (static_cast<long long>(head[at]) << 24) | (head[at + 1] << 16) |
               (head[at + 2] << 8) | head[at + 3];
    };
    return std::pair{big(16), big(20)};
}

/// The pack a file in its `rooms/` folder belongs to, or none.
std::optional<fs::path> pack_of(const fs::path& file) {
    const auto folder = fs::absolute(file).lexically_normal().parent_path();
    if (folder.filename() != "rooms")
        return std::nullopt;
    return folder.parent_path();
}

/// Whether `text` is a Tiled map (and not a set file).
bool is_tiled_map(std::string_view text) {
    const auto doc = nlohmann::json::parse(text, nullptr, false);
    return doc.is_object() && doc.contains("layers") && doc.contains("orientation");
}

/// The way of a facing, as a step of one unit.
std::pair<int, int> step_of(rm::facing f) {
    switch (f) {
    case rm::facing::s:
        return {0, 1};
    case rm::facing::sw:
        return {-1, 1};
    case rm::facing::w:
        return {-1, 0};
    case rm::facing::nw:
        return {-1, -1};
    case rm::facing::n:
        return {0, -1};
    case rm::facing::ne:
        return {1, -1};
    case rm::facing::e:
        return {1, 0};
    case rm::facing::se:
        return {1, 1};
    }
    return {0, 1};
}

/// The corners of an area (a box, or a polygon) at its object's place.
std::vector<std::pair<int, int>> area_corners(const rm::object_record& o) {
    if (o.area.what == rm::area_record::kind::box) {
        const int x = o.x + o.area.x, y = o.y + o.area.y;
        return {{x, y}, {x + o.area.w, y}, {x + o.area.w, y + o.area.h}, {x, y + o.area.h}};
    }
    std::vector<std::pair<int, int>> out;
    for (const auto& [x, y] : o.area.points)
        out.emplace_back(o.x + x, o.y + y);
    return out;
}

} // namespace

core::result<std::string> preview_room(const fs::path& room, const room_preview_options& options) {
    try {
        if (options.scale < 1 || options.scale > 4)
            return core::fail(core::errc::invalid, core::tr("room_preview.scale_1_4_pixels_unit"));
        const auto pack = pack_of(room);
        const auto text = read_text(room, rm::ceilings::file_bytes);
        if (!text)
            return std::unexpected(text.error());
        std::optional<games::supply::game_palette> palette;
        if (pack) {
            auto own = palette_of_pack(*pack);
            if (!own)
                return std::unexpected(own.error());
            palette = std::move(*own);
        }
        std::string set_text = *text;
        const std::string name = utf8_of_path(room.stem());
        bool tiled_backdrop =
            false; // (a map whose tiles are its backdrop, drawn here and not read)
        std::optional<tiled_context>
            map_context; // (a map's, to judge its backdrop once its size is held)
        if (room.extension() == ".tmj" || is_tiled_map(*text)) {
            tiled_context context;
            context.file = room;
            context.pack = pack;
            context.shown = utf8_of_path(room);
            // (The backdrop is not decoded to be judged: below, its size is read from its header
            // and held to the preview's ceiling first, as a set file's is.) (Nor are the map's
            // tiles drawn yet, which reads their pictures.)
            context.judge_backdrop = false;
            context.draw_tiles = false;
            context.paletted = options.paletted;
            if (palette && palette->stated.all()) {
                context.palette = palette->colours;
                context.palette_from = palette->from;
            }
            // (With the states of the set file beside it kept, as the import keeps them: the room
            // drawn is the one the import would write.)
            const fs::path beside = room.parent_path() / (name + ".json");
            context.kept_shown = utf8_of_path(beside);
            if (std::error_code error; fs::exists(beside, error)) {
                auto old = read_text(beside, rm::ceilings::file_bytes);
                if (!old)
                    return core::fail(core::errc::invalid,
                                      core::tr("room_preview.set_file_beside_cannot_read",
                                               {context.shown, old.error().message}));
                context.kept_from = std::move(*old);
            }
            auto made = room_from_tiled(*text, context);
            if (!made)
                return std::unexpected(made.error());
            set_text = made->text;
            tiled_backdrop = !made->drawn_name.empty();
            map_context = std::move(context);
        }
        // (The colours the pack names, for the room's own.)
        std::optional<games::ui::colour_names> names;
        if (pack) {
            names.emplace();
            if (const auto file = *pack / games::supply::colours_file; fs::exists(file)) {
                const auto given = read_text(file, 16u << 20);
                if (!given)
                    return std::unexpected(given.error());
                const auto read =
                    games::supply::read_pack_colours(*given, games::supply::colours_file);
                if (!read)
                    return std::unexpected(read.error());
                for (const auto& one : read->colours)
                    names->emplace(one.name, one.colour);
            }
        }
        const auto set =
            rm::read_set(set_text, "rooms/" + name + ".json", names ? &*names : nullptr);
        if (!set)
            return std::unexpected(set.error());

        const int across = set->space_given ? set->space.width : 0;
        const int down = set->space_given ? set->space.height : 0;
        // (The size is known, and held to the ceiling, before the backdrop is decoded.)
        const fs::path backdrop_path =
            pack ? *pack / "pictures" / (set->backdrop + ".png") : fs::path();
        const auto backdrop_size = !set->backdrop.empty() && pack && !tiled_backdrop
                                       ? png_size(backdrop_path)
                                       : std::optional<std::pair<long long, long long>>();
        const long long wide = across ? across : backdrop_size ? backdrop_size->first : 320;
        const long long high = down ? down : backdrop_size ? backdrop_size->second : 200;
        const long long s2 = static_cast<long long>(options.scale) * options.scale;
        if (wide <= 0 || high <= 0 || wide > preview_pixels || high > preview_pixels ||
            wide * high > preview_pixels / s2)
            return core::fail(
                core::errc::invalid,
                core::tr("room_preview.preview_would_pixels_more_than",
                         {utf8_of_path(room), std::to_string(wide * options.scale),
                          std::to_string(high * options.scale), std::to_string(preview_pixels)}));
        if (backdrop_size && (backdrop_size->first > preview_pixels ||
                              backdrop_size->first * backdrop_size->second > preview_pixels))
            return core::fail(
                core::errc::invalid,
                core::tr("room_preview.backdrop_pixels_more_than_preview",
                         {utf8_of_path(room), utf8_of_path(backdrop_path),
                          std::to_string(backdrop_size->first),
                          std::to_string(backdrop_size->second), std::to_string(preview_pixels)}));
        // (A map's backdrop, its size held to the ceiling, is judged as the import judges it: a
        // picture the import would refuse, full colour or on another palette, is refused in the
        // import's words, not drawn.)
        std::optional<content::image> backdrop;
        if (map_context) {
            map_context->judge_backdrop = true;
            map_context->draw_tiles = true;
            auto judged = room_from_tiled(*text, *map_context);
            if (!judged)
                return std::unexpected(judged.error());
            backdrop = std::move(judged->drawn);
        }
        if (backdrop_size)
            if (auto picture = read_png(backdrop_path))
                backdrop = std::move(*picture);
        const int w = static_cast<int>(wide), h = static_cast<int>(high);
        canvas c(w * options.scale, h * options.scale, options.scale);

        // The backdrop: its own colours (index 0, clear, shows the room's colour).
        const content::palette* pal = backdrop && backdrop->pal ? &*backdrop->pal
                                      : palette                 ? &palette->colours
                                                                : nullptr;
        std::optional<content::rgb> room_colour;
        if (games::ui::is_own_colour(set->colour))
            room_colour = games::ui::rgb_of_own(set->colour);
        else if (pal)
            room_colour = pal->colors[static_cast<std::size_t>(set->colour)];
        if (room_colour) {
            const auto& under = *room_colour;
            for (int y = 0; y < h * options.scale; ++y)
                for (int x = 0; x < w * options.scale; ++x)
                    c.put(x, y, {under.r, under.g, under.b});
        }
        const bool full_colour =
            backdrop && backdrop->valid() && backdrop->format == content::pixel_format::rgba8;
        if (full_colour) {
            // (Laid on the room's colour first, as the game does, so that a walk-behind drawn
            // again over it looks the same.)
            const rgb under =
                room_colour ? rgb{room_colour->r, room_colour->g, room_colour->b} : no_backdrop;
            rm::lay_on(*backdrop, {under.r, under.g, under.b});
            c.draw_full(*backdrop);
        } else if (backdrop && pal) {
            c.draw_indexed(*backdrop, *pal, 0, 0, 100, false);
        }

        // The sprites of the objects and actors, as they stand as the room is entered.
        std::map<std::string, std::shared_ptr<const anim::sprite_sheet>> sheets;
        const std::function<std::shared_ptr<const anim::sprite_sheet>(const std::string&, bool)>
            sheet_of = [&](const std::string& sprite,
                           bool layers) -> std::shared_ptr<const anim::sprite_sheet> {
            if (!pack || !games::sequence::plain_name(sprite))
                return nullptr;
            if (const auto at = sheets.find(sprite); at != sheets.end() && layers)
                return at->second;
            std::shared_ptr<const anim::sprite_sheet> out;
            const fs::path folder = *pack / "sprites";
            if (auto json_text = read_text(folder / (sprite + ".json"), 16u << 20)) {
                auto read = games::supply::read_sprite(
                    *json_text, "sprites/" + sprite + ".json",
                    [&](const std::string& file) { return read_png(folder / file); },
                    layers ? games::supply::sprite_loader(
                                 [&](const std::string& layer)
                                     -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
                                     if (auto s = sheet_of(layer, false))
                                         return s;
                                     return core::fail(core::errc::invalid,
                                                       core::tr("room_preview.no_layer"));
                                 })
                           : games::supply::sprite_loader());
                if (read)
                    out = std::make_shared<const anim::sprite_sheet>(std::move(*read));
            } else if (auto bytes = read_text(folder / (sprite + ".ase"), 64u << 20)) {
                auto read = games::supply::read_aseprite_sprite(
                    std::span<const std::uint8_t>(
                        reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()),
                    "sprites/" + sprite + ".ase", palette ? &*palette : nullptr);
                if (read)
                    out = std::make_shared<const anim::sprite_sheet>(std::move(*read));
            }
            if (layers)
                sheets.emplace(sprite, out);
            return out;
        };
        // Its 3D models, in a room of their own alone, as they stand in the game as it is entered.
        rm::figure_store figures([&](const std::string& file) -> core::result<core::byte_vector> {
            const auto bytes =
                pack ? read_text(*pack / "models" / file, 256u << 20)
                     : core::result<std::string>(core::fail(core::errc::not_found, std::string()));
            if (!bytes)
                return std::unexpected(bytes.error());
            return core::byte_vector(bytes->begin(), bytes->end());
        });
        rm::room_setup live_setup;
        live_setup.space = {w, h};
        live_setup.model = [&](const std::string& model, const rm::figure_ask& ask) {
            return figures.find(model, ask);
        };
        rm::director live(std::move(live_setup));
        rm::live_pictures live_pictures;
        rm::live_look live_look;
        {
            auto only = *set;
            const auto sprite = [&](const rm::object_record& o) {
                return !rm::names_model(o.sprite) ||
                       !figures.find(o.sprite, rm::asked_by(set->camera, o));
            };
            std::erase_if(only.objects, sprite);
            std::erase_if(only.actors, sprite);
            for (auto* const list : {&only.objects, &only.actors})
                for (auto& o : *list)
                    if (o.model.held &&
                        std::ranges::none_of(
                            only.objects,
                            [&](const auto& by) { return by.id == o.model.held->by; }) &&
                        std::ranges::none_of(
                            only.actors, [&](const auto& by) { return by.id == o.model.held->by; }))
                        o.model.held.reset();
            if (!live.take_set(only))
                live.take_set(rm::room_set{}).value();
            if (set->camera.fine)
                live_look.per_unit = options.scale;
            if (set->camera.in_palette.value_or(backdrop && !full_colour) && pal)
                live_look.entries = pal;
            std::vector<int> which;
            for (int i = 0; i < live.count(); ++i)
                if (live.holder_of(i) < 0)
                    which.push_back(i);
            live_pictures.prepare(live, which, live_look);
        }
        /// The frame a tag starts on, or the sprite's first.
        const auto first_frame = [](const anim::sprite_sheet& s, const std::string& tag,
                                    bool& flipped) -> const anim::sprite_frame* {
            flipped = false;
            if (s.frames.empty())
                return nullptr;
            const int t = s.tag_index(tag);
            if (t < 0)
                return &s.frames.front();
            const auto& found = s.tags[static_cast<std::size_t>(t)];
            flipped = found.mirrored;
            const int f =
                found.direction == anim::sprite_direction::reverse ? found.to : found.from;
            return f >= 0 && f < static_cast<int>(s.frames.size())
                       ? &s.frames[static_cast<std::size_t>(f)]
                       : &s.frames.front();
        };
        struct drawn_box {
            int x = 0, y = 0, w = 0, h = 0;
        };
        std::map<std::string, drawn_box> sprite_boxes;
        // (The sprites and the walk-behinds in the order the game draws them: by layer, then by
        // baseline, a walk-behind (of layer 0) over a sprite of the same baseline.)
        struct draw {
            int layer = 0, baseline = 0, kind = 0; ///< kind: 0 a sprite, 1 a walk-behind
            const rm::object_record* o = nullptr;
            const rm::walk_behind_record* wb = nullptr;
        };
        std::vector<draw> draws;
        for (const auto& o : set->objects)
            if (!o.sprite.empty())
                draws.push_back({o.layer, o.baseline.value_or(o.y), 0, &o, nullptr});
        for (const auto& a : set->actors)
            draws.push_back({a.layer, a.baseline.value_or(a.y), 0, &a, nullptr});
        for (const auto& wb : set->walk_behinds)
            draws.push_back({0, wb.baseline, 1, nullptr, &wb});
        std::ranges::stable_sort(draws, [](const draw& a, const draw& b) {
            return std::tuple{a.layer, a.baseline, a.kind} <
                   std::tuple{b.layer, b.baseline, b.kind};
        });
        for (const auto& d : draws) {
            if (d.wb) {
                // (The backdrop's pixels inside the polygon drawn again; its clear colour stays.)
                if (!full_colour &&
                    (!backdrop || !pal || backdrop->format != content::pixel_format::indexed8))
                    continue;
                int wb_top = d.wb->points.front().second, wb_bottom = wb_top;
                for (const auto& p : d.wb->points)
                    wb_top = std::min(wb_top, p.second), wb_bottom = std::max(wb_bottom, p.second);
                for (int y = std::max(wb_top, 0); y <= std::min(wb_bottom, backdrop->height - 1);
                     ++y)
                    for (const auto& [from, to] : rm::polygon_row(d.wb->points, y))
                        for (long long x = std::max<long long>(from, 0);
                             x < std::min<long long>(to, backdrop->width); ++x) {
                            if (full_colour) {
                                c.put_unit(static_cast<int>(x), y,
                                           canvas::full_at(*backdrop, static_cast<int>(x), y));
                                continue;
                            }
                            const auto index =
                                backdrop->pixels[static_cast<std::size_t>(y) *
                                                     static_cast<std::size_t>(backdrop->width) +
                                                 static_cast<std::size_t>(x)];
                            if (index == 0)
                                continue;
                            const auto& col = pal->colors[index];
                            for (int py = 0; py < options.scale; ++py)
                                for (int px = 0; px < options.scale; ++px)
                                    c.put(static_cast<int>(x) * options.scale + px,
                                          y * options.scale + py, {col.r, col.g, col.b});
                        }
                continue;
            }
            const auto* o = d.o;
            const int model = live.find(o->id);
            if (model >= 0 && live.holder_of(model) >= 0)
                continue; // (in the picture of the one that holds it)
            const auto sheet = model >= 0 ? live.at(model).sheet : sheet_of(o->sprite, true);
            if (!sheet)
                continue;
            std::string tag = "idle";
            int percent = 100;
            if (o->actor) {
                auto way = std::string(rm::facing_name(o->actor->faces));
                tag = "stand_" + way;
                if (sheet->tag_index(tag) < 0 && way.size() == 2)
                    tag = "stand_" + way.substr(1);
                if (sheet->tag_index(tag) < 0 && way.size() == 2)
                    tag = "stand_" + way.substr(0, 1);
                if (set->scale && o->actor->scaled)
                    percent = set->scale->at(o->y);
            } else if (const auto st = o->states.find(o->state); st != o->states.end()) {
                tag = st->second.tag;
            }
            if (set->scale && !o->actor && o->scaled)
                percent = set->scale->at(o->y);
            bool flipped = false;
            const auto* frame = first_frame(*sheet, tag, flipped);
            if (!frame)
                continue;
            const int s = options.scale;
            const long long step = static_cast<long long>(percent) * s;
            const int ox = static_cast<int>(frame->origin_x * step / 100);
            const int oy = static_cast<int>(frame->origin_y * step / 100);
            const int left =
                o->x * s - (flipped ? static_cast<int>(frame->w * step / 100) - ox : ox);
            const int top = o->y * s - oy;
            if (o->shown && model >= 0) {
                if (const auto made = live_pictures.of(live, model, {}, live_look); made.picture)
                    c.draw_fitted(*made.picture, made.x, made.y, made.w, made.h);
            } else if (o->shown) {
                const auto* sheet_pal = sheet->palette ? &*sheet->palette : pal;
                if (frame->picture.format == content::pixel_format::rgba8)
                    c.draw_full_frame(*frame, o->x, o->y, percent, flipped);
                else if (sheet_pal)
                    c.draw_indexed(frame->picture, *sheet_pal, left, top, percent, flipped);
            }
            // (The box it is found by where it gives no area: its frame, in units.)
            const int bw = frame->w * percent / 100, bh = frame->h * percent / 100;
            sprite_boxes[o->id] = {o->x - (flipped ? bw - frame->origin_x * percent / 100
                                                   : frame->origin_x * percent / 100),
                                   o->y - frame->origin_y * percent / 100, bw, bh};
        }

        const int s = options.scale;
        // Walkable areas, and their holes.
        if (set->walks)
            for (const auto& area : set->walks->areas()) {
                c.tint(area.outline, walkable_colour, 56, h);
                for (const auto& hole : area.holes)
                    c.tint(hole, hole_colour, 90, h);
                c.polygon(area.outline, walkable_colour);
                for (const auto& hole : area.holes)
                    c.polygon(hole, hole_colour);
            }
        if (set->walks) {
            int k = 0;
            for (const auto& area : set->walks->areas()) {
                const auto top = std::ranges::min_element(area.outline, [](auto a, auto b) {
                    return std::pair{a.second, a.first} < std::pair{b.second, b.first};
                });
                c.label(top->first + 2, top->second + 2,
                        core::tr("room_preview.walk", {std::to_string(k++)}), walkable_colour);
                int n = 0;
                for (const auto& hole : area.holes) {
                    const auto ht = std::ranges::min_element(hole, [](auto a, auto b) {
                        return std::pair{a.second, a.first} < std::pair{b.second, b.first};
                    });
                    c.label(ht->first + 2, ht->second + 2,
                            core::tr("room_preview.hole", {std::to_string(n++)}), hole_colour);
                }
            }
        }
        // Walk-behinds, and the baseline each is drawn in the order of.
        for (std::size_t k = 0; k < set->walk_behinds.size(); ++k) {
            const auto& wb = set->walk_behinds[k];
            c.tint(wb.points, behind_colour, 70, h);
            c.polygon(wb.points, behind_colour);
            int left = wb.points.front().first, right = left, top = wb.points.front().second;
            for (const auto& [x, y] : wb.points)
                left = std::min(left, x), right = std::max(right, x), top = std::min(top, y);
            c.line(left - 6, wb.baseline, right + 6, wb.baseline, behind_colour, 3 * s);
            c.label(left + 2, top + 2,
                    core::tr("room_preview.behind_base",
                             {std::to_string(k), std::to_string(wb.baseline)}),
                    behind_colour);
        }
        // The windows' panes.
        for (const auto& one : set->windows) {
            const std::vector<std::pair<int, int>> pane(one.corners.begin(), one.corners.end());
            c.polygon(pane, window_colour);
            c.label(pane.front().first + 2, pane.front().second + 2,
                    core::tr("room_preview.window", {one.id}), window_colour);
        }
        // What gives off particles: where they leave from, and the way.
        for (const auto& one : set->emitters) {
            if (one.area) {
                rm::object_record at;
                at.x = one.x, at.y = one.y, at.area = *one.area;
                c.polygon(area_corners(at), emitter_colour, 2 * s);
            }
            const double reach = std::hypot(one.facing[0], one.facing[1]);
            c.cross(one.x, one.y, 4, emitter_colour);
            c.line(one.x, one.y, one.x + static_cast<int>(std::lround(24 * one.facing[0] / reach)),
                   one.y + static_cast<int>(std::lround(24 * one.facing[1] / reach)),
                   emitter_colour);
            c.label(one.x + 6, one.y + 4,
                    core::tr("room_preview.emitter",
                             {one.id, (one.baseline ? core::tr("room_preview.base",
                                                               {std::to_string(*one.baseline)})
                                                    : "")}),
                    emitter_colour);
        }
        // The lamps: where each is, in the colour of its light, and how far that goes.
        for (const auto& one : set->lamps) {
            const rgb colour{one.colour[0], one.colour[1], one.colour[2]};
            std::vector<std::pair<int, int>> ring;
            for (int i = 0; i < 48; ++i) {
                const double turn = i * std::numbers::pi / 24;
                ring.emplace_back(one.x + static_cast<int>(std::lround(one.reach * std::cos(turn))),
                                  one.y +
                                      static_cast<int>(std::lround(one.reach * std::sin(turn))));
            }
            c.polygon(ring, colour, 4 * s);
            c.cross(one.x, one.y, 4, colour);
            c.label(one.x + 6, one.y + 4, core::tr("room_preview.lamp", {one.id}), colour);
        }
        // The scale line.
        if (set->scale) {
            c.line(0, set->scale->far_y, w, set->scale->far_y, scale_colour, 2 * s);
            c.line(0, set->scale->near_y, w, set->scale->near_y, scale_colour, 2 * s);
            c.label(2, set->scale->far_y - 9,
                    core::tr("room_preview.far", {std::to_string(set->scale->far)}), scale_colour);
            c.label(2, set->scale->near_y - 9,
                    core::tr("room_preview.near", {std::to_string(set->scale->near)}),
                    scale_colour);
        }
        // The objects: their areas, exits, baselines and walk_to.
        for (const auto& o : set->objects) {
            if (o.model.held)
                continue; // (it is where its holder is, and is not pointed at)
            const bool exit = o.exit.has_value();
            const rgb colour = exit ? exit_colour : object_colour;
            std::vector<std::pair<int, int>> corners;
            int dash = o.shown ? 0 : 2 * s;
            if (o.area.what != rm::area_record::kind::sprite) {
                corners = area_corners(o);
            } else if (const auto box = sprite_boxes.find(o.id); box != sprite_boxes.end()) {
                const auto& b = box->second;
                corners = {{b.x, b.y}, {b.x + b.w, b.y}, {b.x + b.w, b.y + b.h}, {b.x, b.y + b.h}};
                dash = 2 * s;
            }
            int left = o.x, top = o.y, right = o.x, bottom = o.y;
            if (!corners.empty()) {
                c.polygon(corners, colour, dash);
                left = right = corners.front().first, top = bottom = corners.front().second;
                for (const auto& [x, y] : corners)
                    left = std::min(left, x), right = std::max(right, x), top = std::min(top, y),
                    bottom = std::max(bottom, y);
            }
            if (!o.sprite.empty())
                c.cross(o.x, o.y, 3, colour);
            if (o.baseline) {
                c.line(left - 6, *o.baseline, right + 6, *o.baseline, colour, 3 * s);
                c.label(right + 2, *o.baseline - 9,
                        core::tr("room_preview.base_2", {std::to_string(*o.baseline)}), colour);
            }
            std::string words = o.id;
            if (exit)
                words += o.exit->leave ? " > LEAVE"
                                       : " > " + o.exit->room +
                                             (o.exit->entry.empty() ? "" : ":" + o.exit->entry);
            if (!o.shown)
                words += " (HIDDEN)";
            c.label(left + 2, top + 2, words, colour);
            if (o.walk_to) {
                const auto [wx, wy] = *o.walk_to;
                c.line((left + right) / 2, (top + bottom) / 2, wx, wy, walk_to_colour, 2 * s);
                c.cross(wx, wy, 3, walk_to_colour);
                if (o.walk_facing) {
                    const auto [fx, fy] = step_of(*o.walk_facing);
                    c.line(wx, wy, wx + 8 * fx, wy + 8 * fy, walk_to_colour);
                }
            }
        }
        // The entries: a diamond, the way the player's actor faces, and the name.
        for (const auto& e : set->entries) {
            c.polygon({{e.x, e.y - 4}, {e.x + 4, e.y}, {e.x, e.y + 4}, {e.x - 4, e.y}},
                      entry_colour);
            if (e.faces) {
                const auto [fx, fy] = step_of(*e.faces);
                c.line(e.x, e.y, e.x + 10 * fx, e.y + 10 * fy, entry_colour);
            }
            c.label(e.x + 6, e.y + 4, core::tr("room_preview.entry", {e.id}), entry_colour);
        }
        // The actors: where their feet are, their facing, and their names.
        for (const auto& a : set->actors) {
            c.cross(a.x, a.y, 4, actor_colour);
            const auto [fx, fy] = step_of(a.actor->faces);
            c.line(a.x, a.y, a.x + 10 * fx, a.y + 10 * fy, actor_colour);
            if (const auto box = sprite_boxes.find(a.id); box != sprite_boxes.end()) {
                const auto& b = box->second;
                c.polygon({{b.x, b.y}, {b.x + b.w, b.y}, {b.x + b.w, b.y + b.h}, {b.x, b.y + b.h}},
                          actor_colour, 2 * s);
            }
            c.label(a.x + 6, a.y - 12,
                    a.id + (a.actor->player ? " (PLAYER)" : "") + (a.shown ? "" : " (HIDDEN)"),
                    actor_colour);
        }

        const auto png = formats::encode_png(c.take());
        if (!png)
            return std::unexpected(png.error());
        const fs::path out = options.out.empty() ? fs::path(name + "_preview.png") : options.out;
        std::ofstream file(out, std::ios::binary | std::ios::trunc);
        if (file)
            file.write(reinterpret_cast<const char*>(png->data()),
                       static_cast<std::streamsize>(png->size()));
        file.close();
        if (!file)
            return core::fail(core::errc::io,
                              core::tr("room_preview.cannot_written", {utf8_of_path(out)}));
        return core::tr("room_preview.wrote_by_pixels_room_pixels",
                        {utf8_of_path(out), w * s, h * s, name, s,
                         (backdrop ? core::tr("room_preview.over_backdrop")
                                   : core::tr("room_preview.without_backdrop"))});
    } catch (const std::system_error& e) {
        return core::fail(core::errc::io,
                          core::tr("room_preview.cannot_previewed_file_folder_cannot",
                                   {utf8_of_path(room), e.what()}));
    } catch (const std::bad_alloc&) {
        return core::fail(core::errc::invalid,
                          core::tr("room_preview.starspeed_pack_room_preview_ran"));
    }
}

} // namespace starspeed::tools::pack
