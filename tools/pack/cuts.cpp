// `starspeed-pack cuts`: every picture cut the layouts and scenes of a pack use, written as PNG
// files (scaled up) so that a person or a model can look at what the layouts really cut.
#include "content/content.h"
#include "core/words.h"
#include "formats/modern/png.h"
#include "games/common/screens/trade_page_record.h"
#include "games/wide/supply/talk_layout_json.h"
#include "pack/pack_tool.h"
#include "render/renderer.h"
#include "vfs/vfs.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <new>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

/// How many units a cut may differ from the place it is drawn in and still agree with it.
constexpr int size_slack = 2;
/// How many times a cut is scaled up (nearest neighbour), the width a terrain is scaled to fit,
/// the width of the contact sheet and the gap between its tiles (one unit, at that scale).
constexpr int zoom = 2;
constexpr int terrain_width = 640;
constexpr int contact_width = 1280;
constexpr int contact_gap = zoom;
/// What keeps the tool's memory bounded: a source picture of more pixels than this is refused, a
/// scaled cut or terrain is made no larger than the first of these each way (a cut that would be
/// larger is scaled to fit), a tile of the contact sheet no larger than the second, and the
/// contact sheet no higher than the third.
constexpr long long most_source_pixels = 16LL * 1024 * 1024;
constexpr int most_tile = 1280;
constexpr int most_thumb = 640;
constexpr int most_contact_height = 16384;

using size2 = std::array<int, 2>;

/// One cut of a picture: where it is, and what it is drawn into.
struct cut {
    std::string file;                 ///< the PNG it is written as (without the extension)
    std::string key;                  ///< what the layout calls it
    std::string picture;              ///< the picture it is cut from, as a path in the pack
    std::optional<render::rect> rect; ///< the cut; none: the whole picture
    std::string place;                ///< where it is drawn, in words
    std::vector<size2> sizes;         ///< the sizes of the places it is drawn into (none: its own)
    std::vector<size2> at_most;       ///< sizes it must not go past (the page's space)
};

/// A picture as red, green, blue and alpha (entry 0 of a palette picture is clear).
struct rgba {
    int width = 0, height = 0;
    std::vector<std::uint8_t> pixels;
};

/// The cut `r` of `image` made `w` by `h` (nearest neighbour), computed pixel by pixel so that
/// the cut is not first made at its own size.
rgba tile_of(const content::image& image, const render::rect& r, int w, int h) {
    rgba out;
    out.width = w, out.height = h;
    out.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int sx = r.x + static_cast<int>(static_cast<long long>(x) * r.w / w);
            const int sy = r.y + static_cast<int>(static_cast<long long>(y) * r.h / h);
            auto* const to =
                &out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                             static_cast<std::size_t>(x)) *
                            4];
            if (sx < 0 || sy < 0 || sx >= image.width || sy >= image.height) {
                to[0] = to[1] = to[2] = to[3] = 0; // (what lies outside the picture is clear)
                continue;
            }
            const auto at = static_cast<std::size_t>(sy) * static_cast<std::size_t>(image.width) +
                            static_cast<std::size_t>(sx);
            if (image.format == content::pixel_format::rgba8) {
                for (std::size_t c = 0; c < 4; ++c)
                    to[c] = image.pixels[at * 4 + c];
                continue;
            }
            const auto entry = image.pixels[at];
            const auto colour =
                image.pal ? image.pal->colors[entry] : content::rgb{entry, entry, entry};
            to[0] = colour.r, to[1] = colour.g, to[2] = colour.b;
            to[3] = entry == 0 ? 0 : 255;
        }
    return out;
}

/// `w` by `h` made to fit within `most_w` by `most_h`, keeping its proportions (each at least 1);
/// as it is when it fits and `grow` is not asked for.
size2 fitted(int w, int h, int most_w, int most_h, bool grow) {
    if (!grow && w <= most_w && h <= most_h)
        return {w, h};
    const double factor =
        std::min(static_cast<double>(most_w) / w, static_cast<double>(most_h) / h);
    return {std::max(1, static_cast<int>(std::lround(w * factor))),
            std::max(1, static_cast<int>(std::lround(h * factor)))};
}

/// `from` scaled to `w` by `h`, each pixel the one of `from` it falls on (nearest).
rgba scaled(const rgba& from, int w, int h) {
    rgba out;
    out.width = w, out.height = h;
    out.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int sx = static_cast<int>(static_cast<long long>(x) * from.width / w);
            const int sy = static_cast<int>(static_cast<long long>(y) * from.height / h);
            for (std::size_t c = 0; c < 4; ++c)
                out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                            static_cast<std::size_t>(x)) *
                               4 +
                           c] = from.pixels[(static_cast<std::size_t>(sy) *
                                                 static_cast<std::size_t>(from.width) +
                                             static_cast<std::size_t>(sx)) *
                                                4 +
                                            c];
        }
    return out;
}

/// Writes `picture` as a PNG at `path`.
bool write_png(const fs::path& path, const rgba& picture) {
    content::image image;
    image.width = picture.width, image.height = picture.height;
    image.format = content::pixel_format::rgba8;
    image.pixels = picture.pixels;
    const auto bytes = formats::encode_png(image);
    if (!bytes)
        return false;
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes->data()),
              static_cast<std::streamsize>(bytes->size()));
    return static_cast<bool>(out);
}

/// A key as a file name: letters and digits, the rest as single underscores.
std::string file_name_of(const std::string& key) {
    std::string out;
    for (const char c : key) {
        if (std::isalnum(static_cast<unsigned char>(c)))
            out += c;
        else if (!out.empty() && out.back() != '_')
            out += '_';
    }
    while (!out.empty() && out.back() == '_')
        out.pop_back();
    return out;
}

std::string by(int w, int h) {
    return std::to_string(w) + " by " + std::to_string(h);
}

std::string rect_text(const render::rect& r) {
    return "[" + std::to_string(r.x) + ", " + std::to_string(r.y) + ", " + std::to_string(r.w) +
           ", " + std::to_string(r.h) + "]";
}

/// The distinct sizes, as `63 by 24, 64 by 24`.
std::string sizes_text(const std::vector<size2>& sizes) {
    std::vector<size2> distinct;
    for (const auto& s : sizes)
        if (std::ranges::find(distinct, s) == distinct.end())
            distinct.push_back(s);
    std::ranges::sort(distinct);
    std::string out;
    for (const auto& s : distinct)
        out += (out.empty() ? "" : ", ") + by(s[0], s[1]);
    return out;
}

/// Whether the cut's own size agrees with every place it is drawn into: near each of `sizes`, and
/// not past any of `at_most`.
bool agrees(int w, int h, const cut& c) {
    return std::ranges::all_of(c.sizes,
                               [&](const size2& s) {
                                   return std::abs(w - s[0]) <= size_slack &&
                                          std::abs(h - s[1]) <= size_slack;
                               }) &&
           std::ranges::all_of(c.at_most, [&](const size2& s) { return w <= s[0] && h <= s[1]; });
}

std::optional<std::string> read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

/// Whether `name` is a plain file name of a folder: letters, digits, '.', '-' and '_', not
/// beginning with '.'.
bool plain_name(const std::string& name) {
    return !name.empty() && name.size() <= 64 && name.front() != '.' &&
           std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

/// The pixels a PNG file says it has (from its header, nothing is decoded); 0 if it is not one.
long long png_pixels(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::array<std::uint8_t, 24> head{};
    in.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()));
    if (!in || head[1] != 'P' || head[2] != 'N' || head[3] != 'G')
        return 0;
    const auto word = [&](std::size_t at) {
        return (static_cast<long long>(head[at]) << 24) | (head[at + 1] << 16) |
               (head[at + 2] << 8) | head[at + 3];
    };
    return word(16) * word(20);
}

std::optional<content::image> read_picture(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                          std::istreambuf_iterator<char>());
    if (auto image = formats::decode_png(bytes); image && image->valid())
        return std::move(*image);
    return std::nullopt;
}

/// The sizes of `n` places of a talk layout, numbered from `first` (from 1).
std::vector<size2> talk_places(const games::screens::talk_layout& t, int first, int n) {
    std::vector<size2> out;
    for (int i = first; i < first + n && static_cast<std::size_t>(i) <= t.places.size(); ++i) {
        const auto& p = t.places[static_cast<std::size_t>(i - 1)];
        out.push_back({p.right - p.left, p.bottom - p.top});
    }
    return out;
}

/// The cuts of the trading page's layout.
void trade_cuts(const fs::path& dir, std::vector<cut>& cuts, std::string& told) {
    const std::string file = games::screens::trade_page_record_file;
    const auto text = read_text(dir / file);
    if (!text)
        return;
    const auto in = json::parse(*text, nullptr, false);
    const std::size_t items =
        in.is_object() && in.contains("items") && in.at("items").is_object() &&
                in.at("items").contains("pictures") && in.at("items").at("pictures").is_array()
            ? in.at("items").at("pictures").size()
            : 0;
    const auto page = games::screens::read_trade_page_record(*text, file, items);
    if (!page) {
        told += file + ": " + page.error().message + "\n";
        return;
    }
    const auto& l = page->layout;
    const std::string sheet = "pictures/" + l.sheet + ".png";
    std::vector<size2> faces, extras;
    for (std::size_t i = 0; i < std::min(l.page_buttons(), l.buttons.size()); ++i)
        faces.push_back({l.buttons[i].area.x1 - l.buttons[i].area.x0,
                         l.buttons[i].area.y1 - l.buttons[i].area.y0});
    for (const auto& e : l.extra_buttons)
        extras.push_back(
            {e.size ? e.size->x : l.pieces.button.w, e.size ? e.size->y : l.pieces.button.h});
    auto buttons = faces;
    buttons.insert(buttons.end(), extras.begin(), extras.end());
    const auto add = [&](const std::string& key, const render::rect& r, std::string place,
                         std::vector<size2> sizes) {
        cuts.push_back(
            {"trade_" + file_name_of(key), key, sheet, r, std::move(place), std::move(sizes), {}});
    };
    const std::string on_buttons = core::tr("cuts.pages_buttons_page_buttons_extra");
    add("pieces.button", l.pieces.button, on_buttons, buttons);
    add("pieces.marked_button", l.pieces.marked_button, on_buttons, buttons);
    if (l.pieces.blinked_button)
        add("pieces.blinked_button", *l.pieces.blinked_button, on_buttons, buttons);
    add("pieces.marker", l.pieces.marker, "", {});
    add("pieces.bar", l.pieces.bar, "", {});
    for (std::size_t i = 0; i < l.item_cuts.size(); ++i)
        add("items.cuts[" + std::to_string(i) + "]", l.item_cuts[i], "", {});
}

/// The cuts of the talk page's buttons.
void talk_cuts(const fs::path& dir, std::vector<cut>& cuts, std::string& told) {
    auto files = vfs::directory_source::open(dir);
    if (!files)
        return;
    vfs::vfs mounted;
    mounted.mount("pack", std::move(*files));
    const auto layout = games::supply::read_talk_layout(mounted);
    if (!layout) {
        told += core::tr("cuts.layouts_talk_json", {layout.error().message});
        return;
    }
    if (!*layout)
        return;
    const auto& t = **layout;
    const std::string sheet = "pictures/" + t.buttons_picture + ".png";
    const std::string up = core::tr("cuts.scroll_up_place"),
                      down = core::tr("cuts.scroll_down_place");
    const std::string choices = core::tr("cuts.choices_places_places"),
                      buttons = core::tr("cuts.buttons_places_places"),
                      both = core::tr("cuts.choices_buttons_places_places");
    const auto add = [&](const std::string& name, const render::rect& r, std::string place,
                         std::vector<size2> sizes) {
        cuts.push_back(
            {"talk_" + name, "sprites." + name, sheet, r, std::move(place), std::move(sizes), {}});
    };
    const int choice_at = t.first_choice(), button_at = t.first_button();
    add("scroll_up", t.scroll_up_cut, up, talk_places(t, 1, 1));
    add("scroll_down", t.scroll_down_cut, down, talk_places(t, 2, 1));
    // (Where the right-hand buttons give no sprites of their own they are drawn with these.)
    const auto shared = [&](const std::optional<render::rect>& own) {
        auto sizes = talk_places(t, choice_at, t.choice_count);
        if (!own)
            for (const auto& size : talk_places(t, button_at, t.button_count))
                sizes.push_back(size);
        return sizes;
    };
    add("button", t.button_cut, t.right_button_cut ? choices : both, shared(t.right_button_cut));
    add("scroll_up_lit", t.scroll_up_lit_cut, up, talk_places(t, 1, 1));
    add("scroll_down_lit", t.scroll_down_lit_cut, down, talk_places(t, 2, 1));
    add("button_lit", t.button_lit_cut, t.right_button_lit_cut ? choices : both,
        shared(t.right_button_lit_cut));
    if (t.right_button_cut)
        add("right_button", *t.right_button_cut, buttons,
            talk_places(t, button_at, t.button_count));
    if (t.right_button_lit_cut)
        add("right_button_lit", *t.right_button_lit_cut, buttons,
            talk_places(t, button_at, t.button_count));
}

/// The numbers of `list` when it is a list of `n` whole numbers.
std::optional<std::vector<int>> whole_numbers(const json& list, std::size_t n) {
    if (!list.is_array() || list.size() != n)
        return std::nullopt;
    std::vector<int> out;
    for (const auto& v : list) {
        if (!v.is_number_integer() || v.get<long long>() < -1000000 || v.get<long long>() > 1000000)
            return std::nullopt;
        out.push_back(v.get<int>());
    }
    return out;
}

/// The cuts of the scenes: each speaker's frames, and each terrain's picture.
void scene_cuts(const fs::path& dir, std::vector<cut>& cuts) {
    std::optional<games::screens::talk_layout> talk;
    if (auto files = vfs::directory_source::open(dir)) {
        vfs::vfs mounted;
        mounted.mount("pack", std::move(*files));
        if (auto layout = games::supply::read_talk_layout(mounted); layout && *layout)
            talk = std::move(**layout);
    }
    std::vector<std::string> names;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(dir / "scenes" / "2d", error))
        if (entry.path().extension() == ".json")
            names.push_back(entry.path().stem().string());
    std::ranges::sort(names);
    for (const auto& name : names) {
        const auto text = read_text(dir / "scenes" / "2d" / (name + ".json"));
        const auto in = text ? json::parse(*text, nullptr, false) : json();
        if (!in.is_object() || !in.contains("picture") || !in.at("picture").is_string())
            continue;
        if (!plain_name(in.at("picture").get<std::string>()))
            continue; // (a picture is a plain file name of the scenes' folder)
        const std::string picture = "scenes/2d/" + in.at("picture").get<std::string>();
        if (in.contains("kind") && in.at("kind") == "terrain") {
            cut c{"terrain_" + file_name_of(name),
                  "scene " + name,
                  picture,
                  std::nullopt,
                  "",
                  {},
                  {}};
            if (const auto note =
                    in.contains("size") ? whole_numbers(in.at("size"), 2) : std::nullopt) {
                c.place = core::tr("cuts.scenes_size_note");
                c.sizes.push_back({(*note)[0], (*note)[1]});
            }
            if (talk) {
                c.place += core::tr("cuts.talk_pages_space_from_scenes",
                                    {std::string(c.place.empty() ? "" : core::tr("cuts.and"))});
                c.at_most.push_back(
                    {talk->space.width - talk->scene.x, talk->space.height - talk->scene.y});
            }
            cuts.push_back(std::move(c));
        } else if (in.contains("frames") && in.at("frames").is_array()) {
            const auto note =
                in.contains("frame_size") ? whole_numbers(in.at("frame_size"), 2) : std::nullopt;
            for (std::size_t i = 0; i < in.at("frames").size(); ++i)
                if (const auto r = whole_numbers(in.at("frames")[i], 4);
                    r && (*r)[2] > 0 && (*r)[3] > 0) {
                    cut c{"speaker_" + file_name_of(name) + "_" + std::to_string(i),
                          core::tr("cuts.scene_frames", {name, std::to_string(i)}),
                          picture,
                          render::rect{(*r)[0], (*r)[1], (*r)[2], (*r)[3]},
                          "",
                          {},
                          {}};
                    if (note) {
                        c.place = core::tr("cuts.scenes_frame_size_note");
                        c.sizes.push_back({(*note)[0], (*note)[1]});
                    }
                    cuts.push_back(std::move(c));
                }
        }
    }
}

/// The tiles of the contact sheet laid out in rows on a ground of mid grey, as many as fit within
/// `most_contact_height` (`tiled` says how many).
rgba contact_sheet(const std::vector<rgba>& tiles, std::size_t& tiled) {
    int x = contact_gap, y = contact_gap, row = 0, wide = contact_width;
    std::vector<std::array<int, 2>> at;
    for (const auto& t : tiles) {
        int next_y = y;
        if (x > contact_gap && x + t.width + contact_gap > contact_width)
            next_y = y + row + contact_gap;
        if (next_y + t.height + contact_gap > most_contact_height)
            break;
        if (next_y != y) {
            x = contact_gap;
            y = next_y;
            row = 0;
        }
        at.push_back({x, y});
        x += t.width + contact_gap;
        row = std::max(row, t.height);
        wide = std::max(wide, x);
    }
    tiled = at.size();
    rgba out;
    out.width = wide;
    out.height = y + row + contact_gap;
    out.pixels.assign(
        static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * 4, 128);
    for (std::size_t i = 0; i < at.size(); ++i)
        for (int ty = 0; ty < tiles[i].height; ++ty)
            for (int tx = 0; tx < tiles[i].width; ++tx) {
                const auto from =
                    (static_cast<std::size_t>(ty) * static_cast<std::size_t>(tiles[i].width) +
                     static_cast<std::size_t>(tx)) *
                    4;
                const auto to =
                    (static_cast<std::size_t>(at[i][1] + ty) * static_cast<std::size_t>(out.width) +
                     static_cast<std::size_t>(at[i][0] + tx)) *
                    4;
                const int alpha = tiles[i].pixels[from + 3];
                for (std::size_t c = 0; c < 3; ++c)
                    out.pixels[to + c] = static_cast<std::uint8_t>(
                        (tiles[i].pixels[from + c] * alpha + 128 * (255 - alpha)) / 255);
                out.pixels[to + 3] = 255;
            }
    return out;
}

} // namespace

core::result<std::string> write_cuts(const fs::path& dir, const fs::path& out) {
    std::error_code error;
    if (!fs::is_directory(dir, error))
        return core::fail(core::errc::not_found,
                          core::tr("cuts.not_directory", {dir.generic_string()}));
    // (The files are written under names of their own: never over a file of the pack's folders.)
    const auto where = fs::weakly_canonical(out, error);
    for (const char* folder : {"", "pictures", "scenes", "scenes/2d", "layouts"})
        if (!error && where == fs::weakly_canonical(dir / folder, error))
            return core::fail(core::errc::invalid, core::tr("cuts.pack_one_folders_name_another",
                                                            {out.generic_string()}));
    fs::create_directories(out, error);
    if (error)
        return core::fail(core::errc::io,
                          core::tr("cuts.cannot_made", {out.generic_string(), error.message()}));
    std::vector<cut> cuts;
    std::string told;
    trade_cuts(dir, cuts, told);
    talk_cuts(dir, cuts, told);
    scene_cuts(dir, cuts);

    // The pictures the cuts are from, in the order they are first named; one too large is refused
    // before anything is written.
    std::vector<std::string> pictures;
    for (const auto& c : cuts)
        if (std::ranges::find(pictures, c.picture) == pictures.end())
            pictures.push_back(c.picture);
    for (const auto& picture : pictures)
        if (const auto pixels = png_pixels(dir / picture); pixels > most_source_pixels)
            return core::fail(core::errc::invalid, core::tr("cuts.has_pixels_more_than_cuts",
                                                            {picture, std::to_string(pixels),
                                                             std::to_string(most_source_pixels)}));

    // Each picture is decoded, its cuts written, and the picture let go before the next is read.
    std::vector<std::string> lines(cuts.size());
    std::vector<std::optional<rgba>> thumbs(cuts.size());
    std::set<std::string> used;
    for (const auto& picture : pictures) {
        const auto image = read_picture(dir / picture);
        for (std::size_t i = 0; i < cuts.size(); ++i) {
            const auto& c = cuts[i];
            if (c.picture != picture)
                continue;
            const std::string what =
                c.key + (c.rect ? " " + rect_text(*c.rect) : "") + " of " + c.picture;
            if (!image) {
                lines[i] = core::tr("cuts.not_drawn_picture_not_there", {what});
                continue;
            }
            const render::rect r = c.rect.value_or(render::rect{0, 0, image->width, image->height});
            // (A cut that misses the picture is drawn as nothing; one that reaches past it has the
            // rest drawn clear.)
            if (r.w < 1 || r.h < 1 || r.x >= image->width || r.y >= image->height ||
                r.x + r.w <= 0 || r.y + r.h <= 0) {
                lines[i] = core::tr("cuts.not_drawn_cut_outside_picture",
                                    {what, by(image->width, image->height)});
                continue;
            }
            const bool reaches =
                r.x < 0 || r.y < 0 || r.x + r.w > image->width || r.y + r.h > image->height;
            // (A terrain is scaled to fit 640 by 640, a cut made 2 times as large, or smaller to
            // fit.)
            const auto size = c.rect ? fitted(r.w * zoom, r.h * zoom, most_tile, most_tile, false)
                                     : fitted(r.w, r.h, terrain_width, terrain_width, true);
            auto tile = tile_of(*image, r, size[0], size[1]);
            // (Two keys that make the same file name are given numbers.)
            std::string name = c.file;
            for (int n = 2; !used.insert(name).second; ++n)
                name = c.file + "_" + std::to_string(n);
            const std::string file = name + ".png";
            if (!write_png(out / file, tile))
                return core::fail(core::errc::io,
                                  core::tr("cuts.cannot_written", {(out / file).generic_string()}));
            const auto thumb = fitted(tile.width, tile.height, most_thumb, most_thumb, false);
            thumbs[i] = thumb == size2{tile.width, tile.height} ? std::move(tile)
                                                                : scaled(tile, thumb[0], thumb[1]);
            lines[i] = file + ": " + what + (c.rect ? "" : " (" + by(r.w, r.h) + ")") +
                       (reaches ? core::tr("cuts.reaching_past_picture_part_outside",
                                           {by(image->width, image->height)})
                                : "") +
                       ", ";
            lines[i] += c.sizes.empty() && c.at_most.empty()
                            ? core::tr("cuts.drawn_own_size_nothing_compare", {by(r.w, r.h)})
                            : core::tr("cuts.drawn_into_sizes",
                                       {by(r.w, r.h), c.place,
                                        sizes_text(c.sizes.empty() ? c.at_most : c.sizes),
                                        (c.sizes.empty() ? core::tr("cuts.most") : ""),
                                        (agrees(r.w, r.h, c) ? core::tr("cuts.agree")
                                                             : core::tr("cuts.differ"))});
        }
    }
    std::string text = told;
    std::vector<rgba> tiles;
    for (std::size_t i = 0; i < cuts.size(); ++i) {
        text += lines[i];
        if (thumbs[i])
            tiles.push_back(std::move(*thumbs[i]));
    }
    if (!tiles.empty()) {
        std::size_t tiled = 0;
        const auto sheet = contact_sheet(tiles, tiled);
        if (!write_png(out / "contact.png", sheet))
            return core::fail(core::errc::io, core::tr("cuts.cannot_written",
                                                       {(out / "contact.png").generic_string()}));
        text += core::tr("cuts.contact_png_cuts_tiled",
                         {std::to_string(tiled),
                          (tiled < tiles.size() ? core::tr("cuts.first_sheet_no_higher_than",
                                                           {std::to_string(tiles.size()),
                                                            std::to_string(most_contact_height)})
                                                : "")});
    } else {
        text += core::tr("cuts.no_cut_write_packs_layouts");
    }
    return text;
}

} // namespace starspeed::tools::pack
