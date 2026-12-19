// `starspeed-pack room preview`: a picture of a room for its author, its backdrop with what the
// set file says drawn over it (walkable areas and holes, objects' areas, hotspots, exits, entries,
// walk-behinds, baselines and the scale line), each in a colour of its own with a small label.
// It is a developer's picture, not the game's: full colour, in a tiny font of its own, and the same
// bytes every time for the same files.
#include "formats/modern/png.h"
#include "formats/modern/png_read.h"
#include "games/common/animation/sprite.h"
#include "games/common/room/room_set.h"
#include "games/common/room/walkable.h"
#include "games/common/sequence/front_json.h"
#include "games/common/supply/pack_palette.h"
#include "games/common/supply/sprite_ase.h"
#include "games/common/supply/sprite_json.h"
#include "pack/pack_tool.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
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
        pixels_.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), no_backdrop);
    }

    int scale() const { return s_; }

    void put(int x, int y, rgb c) {
        if (x >= 0 && y >= 0 && x < w_ && y < h_)
            pixels_[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) +
                    static_cast<std::size_t>(x)] = c;
    }

    /// `c` laid over the pixel at `alpha` 256ths.
    void blend(int x, int y, rgb c, int alpha) {
        if (x < 0 || y < 0 || x >= w_ || y >= h_)
            return;
        auto& p = pixels_[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) +
                          static_cast<std::size_t>(x)];
        const auto mix = [alpha](std::uint8_t under, std::uint8_t over) {
            return static_cast<std::uint8_t>((under * (256 - alpha) + over * alpha) >> 8);
        };
        p = {mix(p.r, c.r), mix(p.g, c.g), mix(p.b, c.b)};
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

    content::image image() const {
        content::image out;
        out.width = w_, out.height = h_;
        out.format = content::pixel_format::rgba8;
        out.pixels.reserve(pixels_.size() * 4);
        for (const auto& p : pixels_) {
            out.pixels.push_back(p.r);
            out.pixels.push_back(p.g);
            out.pixels.push_back(p.b);
            out.pixels.push_back(255);
        }
        return out;
    }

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

    int width() const { return w_; }

private:
    int w_, h_, s_;
    std::vector<rgb> pixels_;
};

core::result<std::string> read_text(const fs::path& path, std::uintmax_t most) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error)
        return core::fail(core::errc::not_found, path.generic_string() + ": cannot be read");
    if (size > most)
        return core::fail(core::errc::invalid, path.generic_string() + ": is larger than " +
                                                   std::to_string(most >> 20) + " MiB");
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return core::fail(core::errc::not_found, path.generic_string() + ": cannot be read");
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

core::result<content::image> read_png(const fs::path& path) {
    const auto text = read_text(path, 64u << 20);
    if (!text)
        return std::unexpected(text.error());
    return formats::decode_png(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(text->data()), text->size()));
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
            return core::fail(core::errc::invalid, "--scale is 1 to 4 pixels to a unit");
        const auto pack = pack_of(room);
        const auto text = read_text(room, rm::ceilings::file_bytes);
        if (!text)
            return std::unexpected(text.error());
        std::optional<games::supply::game_palette> palette;
        if (pack) {
            vfs::vfs files;
            if (auto source = vfs::directory_source::open(*pack))
                files.mount("pack", std::move(*source));
            palette = games::supply::game_palette_in(files);
        }
        std::string set_text = *text;
        const std::string name = room.stem().string();
        if (room.extension() == ".tmj" || is_tiled_map(*text)) {
            tiled_context context;
            context.file = room;
            context.pack = pack;
            context.shown = room.generic_string();
            if (palette) {
                context.palette = palette->colours;
                context.palette_from = palette->from;
            }
            auto made = room_from_tiled(*text, context);
            if (!made)
                return std::unexpected(made.error());
            set_text = made->text;
        }
        const auto set = rm::read_set(set_text, "rooms/" + name + ".json");
        if (!set)
            return std::unexpected(set.error());

        const int across = set->space_given ? set->space.width : 0;
        const int down = set->space_given ? set->space.height : 0;
        std::optional<content::image> backdrop;
        if (!set->backdrop.empty() && pack)
            if (auto picture = read_png(*pack / "pictures" / (set->backdrop + ".png")))
                backdrop = std::move(*picture);
        const int w = across ? across : backdrop ? backdrop->width : 320;
        const int h = down ? down : backdrop ? backdrop->height : 200;
        canvas c(w * options.scale, h * options.scale, options.scale);

        // The backdrop: its own colours (index 0, clear, shows the room's colour).
        const content::palette* pal = backdrop && backdrop->pal ? &*backdrop->pal
                                      : palette                 ? &palette->colours
                                                                : nullptr;
        if (pal) {
            const auto& under = pal->colors[static_cast<std::size_t>(set->colour)];
            for (int y = 0; y < h * options.scale; ++y)
                for (int x = 0; x < w * options.scale; ++x)
                    c.put(x, y, {under.r, under.g, under.b});
        }
        if (backdrop && pal)
            c.draw_indexed(*backdrop, *pal, 0, 0, 100, false);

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
                                     return core::fail(core::errc::invalid, "no layer");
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
                if (!backdrop || !pal || backdrop->format != content::pixel_format::indexed8)
                    continue;
                for (int y = 0; y < std::min(h, backdrop->height); ++y)
                    for (const auto& [from, to] : rm::polygon_row(d.wb->points, y))
                        for (long long x = std::max<long long>(from, 0);
                             x < std::min<long long>(to, backdrop->width); ++x) {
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
            const auto sheet = sheet_of(o->sprite, true);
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
            if (o->shown) {
                const auto* sheet_pal = sheet->palette ? &*sheet->palette : pal;
                if (sheet_pal)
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
                c.label(top->first + 2, top->second + 2, "WALK " + std::to_string(k++),
                        walkable_colour);
                int n = 0;
                for (const auto& hole : area.holes) {
                    const auto ht = std::ranges::min_element(hole, [](auto a, auto b) {
                        return std::pair{a.second, a.first} < std::pair{b.second, b.first};
                    });
                    c.label(ht->first + 2, ht->second + 2, "HOLE " + std::to_string(n++),
                            hole_colour);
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
                    "BEHIND " + std::to_string(k) + " BASE " + std::to_string(wb.baseline),
                    behind_colour);
        }
        // The scale line.
        if (set->scale) {
            c.line(0, set->scale->far_y, w, set->scale->far_y, scale_colour, 2 * s);
            c.line(0, set->scale->near_y, w, set->scale->near_y, scale_colour, 2 * s);
            c.label(2, set->scale->far_y - 9, "FAR " + std::to_string(set->scale->far) + "%",
                    scale_colour);
            c.label(2, set->scale->near_y - 9, "NEAR " + std::to_string(set->scale->near) + "%",
                    scale_colour);
        }
        // The objects: their areas, exits, baselines and walk_to.
        for (const auto& o : set->objects) {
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
                c.label(right + 2, *o.baseline - 9, "BASE " + std::to_string(*o.baseline), colour);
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
            c.label(e.x + 6, e.y + 4, "ENTRY " + e.id, entry_colour);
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

        const auto png = formats::encode_png(c.image());
        if (!png)
            return std::unexpected(png.error());
        const fs::path out = options.out.empty() ? fs::path(name + "_preview.png") : options.out;
        std::ofstream file(out, std::ios::binary | std::ios::trunc);
        if (file)
            file.write(reinterpret_cast<const char*>(png->data()),
                       static_cast<std::streamsize>(png->size()));
        file.close();
        if (!file)
            return core::fail(core::errc::io, out.generic_string() + ": cannot be written");
        return "wrote " + out.generic_string() + ": " + std::to_string(w * s) + " by " +
               std::to_string(h * s) + " pixels, the room " + name + " at " + std::to_string(s) +
               " pixels to a unit" + (backdrop ? " over its backdrop" : ", without a backdrop") +
               "\n";
    } catch (const std::bad_alloc&) {
        return core::fail(core::errc::invalid, "starspeed-pack room preview: ran out of memory");
    }
}

} // namespace starspeed::tools::pack
