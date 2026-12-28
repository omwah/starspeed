// The tilesets and tile layers of a Tiled map, drawn into one picture (see tiled_tiles.h).
#include "pack/tiled_tiles.h"

#include "core/json_fault.h"
#include "games/wide/room/room_set.h"
#include "games/wide/supply/pack_palette.h"
#include "pack/palettes.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iterator>
#include <lodepng.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <span>
#include <system_error>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
using json = nlohmann::json;

int depth_of(std::string_view text, int most) {
    int depth = 0, deepest = 0;
    bool in_string = false, escaped = false;
    for (const char c : text) {
        if (in_string) {
            if (escaped)
                escaped = false;
            else if (c == '\\')
                escaped = true;
            else if (c == '"')
                in_string = false;
            continue;
        }
        if (c == '"')
            in_string = true;
        else if (c == '{' || c == '[')
            deepest = std::max(deepest, ++depth);
        else if ((c == '}' || c == ']') && depth > 0)
            --depth;
        if (deepest > most)
            break;
    }
    return deepest;
}

fs::path path_of_utf8(std::string_view text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::string utf8_of_path(const fs::path& path) {
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

bool has_ending(const fs::path& path, std::string_view ending) {
    auto own = utf8_of_path(path.extension());
    for (char& c : own)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return own == ending;
}

core::result<std::string> read_bounded(const fs::path& path, std::uintmax_t most,
                                       const std::string& shown) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error)
        return core::fail(core::errc::not_found, shown + ": cannot be read");
    if (size > most)
        return core::fail(core::errc::invalid, shown + ": is larger than " +
                                                   std::to_string(most >> 20) +
                                                   " MiB (a technical ceiling of the import)");
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return core::fail(core::errc::not_found, shown + ": cannot be read");
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string printable(std::string_view text) {
    const bool utf8 = games::room::utf8_text(text);
    std::string out;
    for (const char c : text) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7F || (!utf8 && u >= 0x80)) {
            static constexpr char hex[] = "0123456789ABCDEF";
            out += "\\x";
            out += hex[u >> 4];
            out += hex[u & 15];
        } else {
            out += c;
        }
        if (out.size() > 80) {
            out += "...";
            break;
        }
    }
    return out;
}

namespace {

/// The marks Tiled puts in the high bits of a cell's number.
constexpr std::uint32_t flipped_across = 0x80000000u, flipped_down = 0x40000000u,
                        flipped_corner = 0x20000000u, turned_hexagon = 0x10000000u,
                        all_marks = 0xF0000000u;

std::unexpected<core::error> refuse(const std::string& where, const std::string& what) {
    return core::fail(core::errc::invalid, where + ": " + what);
}

// ---------------------------------------------------------------------------- a .tsx file

/// Reads the plain XML Tiled writes, one tag at a time, and keeps a tileset's parts of it.
class xml_reader {
public:
    explicit xml_reader(std::string_view text) : text_(text) {}

    core::result<json> run() {
        if (!games::room::utf8_text(text_))
            return fault("is not text of UTF-8, as Tiled writes it");
        while (true) {
            at_ = text_.find('<', at_);
            if (at_ == std::string_view::npos)
                break;
            core::result<void> ok;
            if (starts("<?"))
                ok = skip_to("?>");
            else if (starts("<!--"))
                ok = skip_to("-->");
            else if (starts("<![CDATA["))
                ok = skip_to("]]>");
            else if (starts("<!"))
                return fault("declares a document type, which no tileset of Tiled's does, and "
                             "which the import does not read");
            else if (starts("</"))
                ok = close();
            else
                ok = open();
            if (!ok)
                return std::unexpected(ok.error());
        }
        at_ = text_.size();
        if (!seen_)
            return fault("holds no tileset");
        if (!inside_.empty())
            return fault("ends inside its part '" + printable(inside_.back()) +
                         "' (it is cut short)");
        return std::move(out_);
    }

private:
    using attributes = std::vector<std::pair<std::string, std::string>>;

    bool starts(std::string_view with) const { return text_.substr(at_).starts_with(with); }

    std::unexpected<core::error> fault(const std::string& what) const {
        const auto line =
            1 + std::count(text_.begin(),
                           text_.begin() + static_cast<std::ptrdiff_t>(std::min(at_, text_.size())),
                           '\n');
        return core::fail(core::errc::invalid, what + " (line " + std::to_string(line) + ")");
    }

    core::result<void> skip_to(std::string_view end) {
        const auto found = text_.find(end, at_);
        if (found == std::string_view::npos)
            return fault("is not whole XML: a '" + std::string(end) + "' is missing");
        at_ = found + end.size();
        return {};
    }

    static bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

    void skip_spaces() {
        while (at_ < text_.size() && space(text_[at_]))
            ++at_;
    }

    std::string_view name() {
        const auto from = at_;
        while (at_ < text_.size() && !space(text_[at_]) &&
               std::string_view("<>/=\"'").find(text_[at_]) == std::string_view::npos)
            ++at_;
        return text_.substr(from, at_ - from);
    }

    core::result<void> close() {
        at_ += 2;
        const auto named = name();
        skip_spaces();
        if (inside_.empty() || inside_.back() != named || at_ >= text_.size() || text_[at_] != '>')
            return fault("is not whole XML: '</" + printable(named) +
                         ">' does not end the part it stands in");
        ++at_;
        inside_.pop_back();
        return {};
    }

    /// The text of an attribute with its `&...;` read.
    core::result<std::string> plain(std::string_view raw) const {
        std::string out;
        for (std::size_t i = 0; i < raw.size(); ++i) {
            if (raw[i] == '<')
                return fault("is not XML: a '<' stands in an attribute");
            if (raw[i] != '&') {
                out += raw[i];
                continue;
            }
            const auto end = raw.substr(i, 12).find(';');
            const auto word =
                end == std::string_view::npos ? std::string_view() : raw.substr(i + 1, end - 1);
            static constexpr std::pair<std::string_view, char> known[] = {
                {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}};
            const auto* const one =
                std::ranges::find(known, word, &std::pair<std::string_view, char>::first);
            if (one != std::end(known)) {
                out += one->second;
            } else {
                // (A character by its number: &#10; or &#x41;.)
                const bool hex = word.starts_with("#x");
                const auto digits = word.substr(std::min<std::size_t>(word.size(), hex ? 2 : 1));
                std::uint32_t code = 0;
                const auto read = std::from_chars(digits.data(), digits.data() + digits.size(),
                                                  code, hex ? 16 : 10);
                if (!word.starts_with("#") || digits.empty() || read.ec != std::errc() ||
                    read.ptr != digits.data() + digits.size() || code == 0 || code > 0x10FFFF ||
                    (code >= 0xD800 && code < 0xE000))
                    return fault("has an '&' that starts none of &amp; &lt; &gt; &quot; &apos; or "
                                 "a character's number, as &#38;");
                if (code < 0x80) {
                    out += static_cast<char>(code);
                } else {
                    const int more = code < 0x800 ? 1 : code < 0x10000 ? 2 : 3;
                    static constexpr unsigned lead[] = {0, 0xC0, 0xE0, 0xF0};
                    out += static_cast<char>(lead[more] | (code >> (6 * more)));
                    for (int k = more - 1; k >= 0; --k)
                        out += static_cast<char>(0x80 | ((code >> (6 * k)) & 0x3F));
                }
            }
            i += end;
        }
        return out;
    }

    core::result<void> open() {
        ++at_;
        const std::string named(name());
        if (named.empty())
            return fault("is not XML: a '<' starts no part");
        attributes has;
        bool whole = false;
        while (true) {
            skip_spaces();
            if (at_ < text_.size() && text_[at_] == '>') {
                ++at_;
                break;
            }
            if (starts("/>")) {
                at_ += 2;
                whole = true;
                break;
            }
            const std::string key(name());
            skip_spaces();
            if (key.empty() || at_ >= text_.size() || text_[at_] != '=')
                return fault("is not whole XML: its part '" + printable(named) +
                             "' is not written as <" + printable(named) + " name=\"value\">");
            ++at_;
            skip_spaces();
            const char quote = at_ < text_.size() ? text_[at_] : '\0';
            const auto end =
                quote == '"' || quote == '\'' ? text_.find(quote, at_ + 1) : std::string_view::npos;
            if (end == std::string_view::npos)
                return fault("is not whole XML: the value of '" + printable(key) +
                             "' is not between quotes");
            auto value = plain(text_.substr(at_ + 1, end - at_ - 1));
            if (!value)
                return std::unexpected(value.error());
            at_ = end + 1;
            if (has.size() >= 64 ||
                std::ranges::any_of(has, [&](const auto& a) { return a.first == key; }))
                return fault("gives '" + printable(key) +
                             "' twice in one part, or gives a part "
                             "more than 64 values");
            has.emplace_back(key, std::move(*value));
        }
        if (inside_.empty() && (seen_ || named != "tileset"))
            return fault("is not a tileset of Tiled's: its outer part is '" + printable(named) +
                         "', and must be one 'tileset'");
        if (auto ok = keep(named, has); !ok)
            return ok;
        if (!whole) {
            if (inside_.size() >= static_cast<std::size_t>(tile_ceilings::nesting))
                return fault("has parts more than " + std::to_string(tile_ceilings::nesting) +
                             " deep inside each other (a technical ceiling of the import)");
            inside_.push_back(named);
        }
        return {};
    }

    /// Puts what is needed of the part `named` into the tileset.
    core::result<void> keep(const std::string& named, const attributes& has) {
        json* into = nullptr;
        if (inside_.empty()) {
            seen_ = true;
            out_ = {{"type", "tileset"}, {"tiles", json::array()}};
            into = &out_;
        } else if (inside_.size() == 1 && named == "tileoffset") {
            into = &(out_["tileoffset"] = json::object());
        } else if (inside_.size() == 1 && named == "tile") {
            if (out_["tiles"].size() >= tile_ceilings::tiles)
                return fault("lists more than " + std::to_string(tile_ceilings::tiles) +
                             " tiles one by one (a technical ceiling of the import)");
            out_["tiles"].push_back(json::object());
            into = &out_["tiles"].back();
        } else if (named == "image" &&
                   (inside_.size() == 1 || (inside_.size() == 2 && inside_.back() == "tile"))) {
            json& of = inside_.size() == 1 ? out_ : out_["tiles"].back();
            if (of.contains("image"))
                return fault("gives two pictures where there is one");
            of["image"] = "";
            for (const auto& [key, value] : has) {
                if (key == "source")
                    of["image"] = value;
                else if (key == "trans")
                    of["transparentcolor"] = value;
            }
            return {};
        }
        if (!into)
            return {};
        static constexpr std::string_view numbers[] = {
            "tilewidth", "tileheight", "spacing", "margin", "columns", "tilecount",
            "id",        "x",          "y",       "width",  "height"};
        for (const auto& [key, value] : has) {
            if (std::ranges::find(numbers, std::string_view(key)) != std::end(numbers)) {
                long long number = 0;
                const auto* const end = value.data() + value.size();
                const auto read = std::from_chars(value.data(), end, number);
                if (value.empty() || read.ec != std::errc() || read.ptr != end)
                    return fault("its '" + key + "' is '" + printable(value) +
                                 "', which is not a whole number");
                (*into)[key] = number;
            } else if (key == "name" || key == "tilerendersize") {
                (*into)[key] = value;
            }
        }
        return {};
    }

    std::string_view text_;
    std::size_t at_ = 0;
    std::vector<std::string> inside_;
    bool seen_ = false;
    json out_;
};

// ---------------------------------------------------------------------------- the drawing

/// A tileset's picture as the backdrop is drawn: entries of its palette, or in full colour red,
/// green, blue and alpha.
struct sheet {
    int width = 0, height = 0;
    std::vector<std::uint8_t> pixels;
};

/// Lays `top` (red, green, blue, alpha), at `opacity` 255ths, over the pixel `under`, which may be
/// partly clear itself.
void lay_over(std::uint8_t* under, const std::uint8_t* top, int opacity) {
    const int alpha = (top[3] * opacity + 127) / 255;
    if (alpha == 0)
        return;
    if (alpha == 255) {
        std::copy_n(top, 3, under);
        under[3] = 255;
        return;
    }
    // (In 255ths of 255ths: what of the pixel made is the upper colour, and what the lower.)
    const int above = alpha * 255, below = under[3] * (255 - alpha), all = above + below;
    for (int c = 0; c < 3; ++c)
        under[c] = static_cast<std::uint8_t>((top[c] * above + under[c] * below + all / 2) / all);
    under[3] = static_cast<std::uint8_t>((all + 127) / 255);
}

/// A part of a sheet: one tile's picture.
struct cut {
    const sheet* from = nullptr;
    int x = 0, y = 0, w = 0, h = 0;
};

/// A tileset, read.
struct tileset {
    std::string told;
    int tile_width = 0, tile_height = 0, margin = 0, spacing = 0, columns = 0, rows = 0;
    int move_x = 0, move_y = 0;
    bool fit_to_grid = false;     ///< Tiled draws its tiles at the size of the map's cells
    const sheet* whole = nullptr; ///< its one picture; none for a collection of pictures
    std::map<std::uint32_t, const json*> listed; ///< a collection's tiles, as the file has them
    std::map<std::uint32_t, cut> tiles;          ///< those of them drawn so far
    fs::path folder;                             ///< what its pictures' paths are read from
};

/// A tileset's own data: a file's, or the map's own for one kept in the map.
struct tileset_data {
    const json* in = nullptr;
    json file;
    fs::path folder;
    std::string told;
    std::optional<fs::path> path; ///< the file's
};

class drawer {
public:
    drawer(const json& tilesets, const tile_grid& grid) : grid_(grid), palette_(grid.palette) {
        if (tilesets.is_array())
            list_ = &tilesets;
    }

    core::result<drawn_tiles> run(const std::vector<drawn_layer>& layers) {
        if (auto ok = order(); !ok)
            return std::unexpected(ok.error());
        auto& picture = out_.picture;
        picture.width = grid_.across * grid_.tile_width;
        picture.height = grid_.down * grid_.tile_height;
        if (grid_.full_colour)
            picture.format = content::pixel_format::rgba8;
        picture.pixels.assign(static_cast<std::size_t>(picture.width) *
                                  static_cast<std::size_t>(picture.height) *
                                  static_cast<std::size_t>(picture.bytes_per_pixel()),
                              0);
        for (const auto& layer : layers) {
            opacity_ = layer.opacity;
            if (auto ok = layer.picture.empty() ? tiles(layer) : image(layer); !ok)
                return std::unexpected(ok.error());
        }
        if (grid_.full_colour)
            return std::move(out_);
        if (!palette_)
            return refuse("(map)",
                          "no palette is known to draw its tiles on: name a palette picture "
                          "of the game with --palette, as --palette pictures/title.png");
        picture.pal = palette_;
        return std::move(out_);
    }

    /// Every file the map's tilesets name (see `tileset_files`).
    std::vector<fs::path> named() {
        std::set<fs::path> all;
        for (std::size_t i = 0; list_ && i < std::min(list_->size(), tile_ceilings::tilesets);
             ++i) {
            if (!(*list_)[i].is_object())
                continue;
            const auto data = read(i);
            if (!data)
                continue;
            if ((*data)->path)
                all.insert(*(*data)->path);
            const auto take = [&](const json& of) {
                const auto image = of.is_object() ? of.find("image") : of.end();
                if (!of.is_object() || image == of.end() || !image->is_string())
                    return;
                const auto path = locate(image->get<std::string>(), (*data)->folder, "");
                if (path && contained(*path, ""))
                    all.insert(*path);
            };
            take(*(*data)->in);
            if (const auto tiles = (*data)->in->find("tiles");
                tiles != (*data)->in->end() && tiles->is_array())
                for (const auto& one : *tiles)
                    take(one);
        }
        return {all.begin(), all.end()};
    }

private:
    /// The first numbers of the tilesets, in order.
    core::result<void> order() {
        if (!list_)
            return {};
        if (list_->size() > tile_ceilings::tilesets)
            return refuse("(map)", "has more than " + std::to_string(tile_ceilings::tilesets) +
                                       " tilesets (a technical ceiling of the import)");
        for (std::size_t i = 0; i < list_->size(); ++i) {
            const auto& one = (*list_)[i];
            const std::string where = "tileset [" + std::to_string(i) + "]";
            const auto first = one.is_object() ? whole_number(one, "firstgid", 0) : std::nullopt;
            if (!first || *first < 1 || *first >= static_cast<long long>(turned_hexagon))
                return refuse(where, "has no 'firstgid' (the number of its first tile, a whole "
                                     "number from 1 up, as Tiled writes it)");
            if (!first_.emplace(static_cast<std::uint32_t>(*first), i).second)
                return refuse(where, "starts at the same number as another tileset (" +
                                         std::to_string(*first) +
                                         "): open the map in Tiled and save it again");
        }
        return {};
    }

    /// The whole number of `in` at `key`, `otherwise` where there is none; none for another kind.
    static std::optional<long long> whole_number(const json& in, const char* key,
                                                 long long otherwise) {
        const auto at = in.find(key);
        if (at == in.end())
            return otherwise;
        if (at->is_number_unsigned())
            return at->get<std::uint64_t>() < (1ull << 32)
                       ? std::optional(static_cast<long long>(at->get<std::uint64_t>()))
                       : std::nullopt;
        if (at->is_number_integer())
            return at->get<long long>();
        return std::nullopt;
    }

    void take_file(const fs::path& path) {
        if (std::ranges::find(out_.files, path) == out_.files.end())
            out_.files.push_back(path);
    }

    /// The file that `named` (a path of a map's or a tileset's) is, read from `folder`.
    core::result<fs::path> locate(const std::string& named, const fs::path& folder,
                                  const std::string& told) const {
        if (named.empty() || named.size() > 4096 || !games::room::utf8_text(named) ||
            std::ranges::any_of(named, [](char c) { return static_cast<unsigned char>(c) < 0x20; }))
            return refuse(told, "names no file (its path is empty, longer than 4096 bytes, or not "
                                "plain words)");
        const fs::path path = path_of_utf8(named);
        if (path.has_root_path())
            return refuse(told, "names the file " + printable(named) +
                                    " by its whole path, which is another on every machine: keep "
                                    "it in the pack, beside the map (rooms/tiles/, say), and "
                                    "choose it there in Tiled, which then writes a path as "
                                    "tiles/harbour.png");
        return (folder / path).lexically_normal();
    }

    /// Whether the file at `path` really lies in the pack, links followed.
    core::result<void> contained(const fs::path& path, const std::string& told) const {
        if (!grid_.pack)
            return {};
        std::error_code error;
        const auto absolute_pack = fs::absolute(*grid_.pack, error);
        const auto pack = error ? fs::path() : fs::weakly_canonical(absolute_pack, error);
        const auto absolute = error ? fs::path() : fs::absolute(path, error);
        const auto real = error ? fs::path() : fs::weakly_canonical(absolute, error);
        const auto in = real.lexically_relative(pack);
        if (error || in.empty() || *in.begin() == "..")
            return refuse(told,
                          "lies outside the pack, or is a link to a file outside it: copy the "
                          "file itself into the pack (rooms/tiles/, say) and choose it there "
                          "in Tiled");
        return {};
    }

    /// A tileset's picture, read once and, but for a backdrop in full colour, brought onto the
    /// palette.
    core::result<const sheet*> picture(const std::string& named, const fs::path& folder,
                                       const std::string& of) {
        const std::string told = of + ", its picture " + printable(named);
        const auto path = locate(named, folder, of);
        if (!path)
            return std::unexpected(path.error());
        return load(*path, told);
    }

    core::result<const sheet*> load(const fs::path& path, const std::string& told) {
        if (const auto there = sheets_.find(path); there != sheets_.end())
            return there->second.get();
        if (auto ok = contained(path, told); !ok)
            return std::unexpected(ok.error());
        if (sheets_.size() >= tile_ceilings::pictures)
            return refuse(told, "is one more than the " + std::to_string(tile_ceilings::pictures) +
                                    " pictures the tilesets of a map may have together (a "
                                    "technical ceiling of the import)");
        if (!has_ending(path, ".png"))
            return refuse(told, "is not a PNG file: save it as one, and choose that in Tiled");
        const auto text = read_bounded(path, 64u << 20, told);
        if (!text)
            return std::unexpected(text.error());
        const std::span<const std::uint8_t> bytes(
            reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
        // (The size comes first, so that a huge picture is refused before its pixels are made.)
        lodepng::State state;
        unsigned width = 0, height = 0;
        if (lodepng_inspect(&width, &height, &state, bytes.data(), bytes.size()) != 0)
            return refuse(told, "is not a PNG picture (its name ends in .png, and what is in it "
                                "does not begin as one)");
        const std::uint64_t pixels = static_cast<std::uint64_t>(width) * height;
        if (pixels > tile_ceilings::sheet_pixels ||
            sheet_pixels_ + pixels > tile_ceilings::sheet_pixels)
            return refuse(told, "is " + std::to_string(width) + " by " + std::to_string(height) +
                                    " pixels, which brings the pictures of the map's tilesets to "
                                    "more than " +
                                    std::to_string(tile_ceilings::sheet_pixels) +
                                    " pixels together (a technical ceiling of the import)");
        sheet_pixels_ += pixels;
        auto image = formats::decode_png(bytes);
        if (!image)
            return refuse(told, "is not a picture the game reads (" + image.error().message + ")");
        auto made = std::make_unique<sheet>();
        made->width = image->width;
        made->height = image->height;
        if (grid_.full_colour) {
            auto rgba = rgba_of(bytes, *made, told);
            if (!rgba)
                return std::unexpected(rgba.error());
            made->pixels = std::move(*rgba);
            // (Entry 0 of a picture on the game's palette is clear, as the game draws it.)
            if (kind_of(*image) == picture_kind::palette && palette_ &&
                differing_entries(*image->pal, *palette_).empty())
                for (std::size_t i = 0; i < image->pixels.size(); ++i)
                    if (image->pixels[i] == 0)
                        made->pixels[i * 4 + 3] = 0;
            take_file(path);
            return sheets_.emplace(path, std::move(made)).first->second.get();
        }
        if (kind_of(*image) == picture_kind::palette && !palette_)
            palette_ = image->pal;
        if (!palette_)
            return refuse(told, "is " + kind_words(kind_of(*image)) +
                                    ", and no palette is known to bring it onto: name a palette "
                                    "picture of the game with --palette, as --palette "
                                    "pictures/title.png");
        if (kind_of(*image) == picture_kind::palette &&
            differing_entries(*image->pal, *palette_).empty()) {
            made->pixels = std::move(image->pixels);
        } else {
            if (auto ok = onto_palette(bytes, *made, told); !ok)
                return std::unexpected(ok.error());
            out_.notes.push_back(
                "note: " + told + " is " +
                (image->pal ? "on another palette than the game's" : kind_words(kind_of(*image))) +
                ": each colour of it is drawn in the nearest one of the game's "
                "palette (entries 1 to 239)");
        }
        take_file(path);
        return sheets_.emplace(path, std::move(made)).first->second.get();
    }

    /// The pixels of the PNG `bytes`, of the size of `of`, as red, green, blue and alpha.
    static core::result<std::vector<std::uint8_t>>
    rgba_of(std::span<const std::uint8_t> bytes, const sheet& of, const std::string& told) {
        lodepng::State state;
        state.decoder.zlibsettings.max_output_size =
            static_cast<std::size_t>(of.width) * static_cast<std::size_t>(of.height) * 8 +
            static_cast<std::size_t>(of.height) + 64;
        std::vector<unsigned char> rgba;
        unsigned width = 0, height = 0;
        if (const unsigned error =
                lodepng::decode(rgba, width, height, state, bytes.data(), bytes.size()))
            return refuse(told, std::string("is not a picture the game reads (") +
                                    lodepng_error_text(error) + ")");
        return rgba;
    }

    /// The pixels of the PNG `bytes` as entries of the palette, as `starspeed-pack picture` makes
    /// them: the nearest of the entries 1 to 239, and one less than half opaque clear.
    core::result<void> onto_palette(std::span<const std::uint8_t> bytes, sheet& into,
                                    const std::string& told) {
        const auto read = rgba_of(bytes, into, told);
        if (!read)
            return std::unexpected(read.error());
        const auto& rgba = *read;
        into.pixels.resize(rgba.size() / 4);
        for (std::size_t i = 0; i < into.pixels.size(); ++i) {
            if (rgba[i * 4 + 3] < 128)
                continue; // (clear: entry 0)
            const int r = rgba[i * 4], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2];
            const auto [at, fresh] =
                nearest_.try_emplace(static_cast<std::uint32_t>(r << 16 | g << 8 | b));
            if (fresh) {
                int best = 1 << 30;
                for (std::size_t k = 1; k <= 239; ++k) {
                    const auto& c = palette_->colors[k];
                    const int dr = r - c.r, dg = g - c.g, db = b - c.b;
                    const int far = 2 * dr * dr + 3 * dg * dg + db * db;
                    if (far < best)
                        best = far, at->second = static_cast<std::uint8_t>(k);
                }
            }
            into.pixels[i] = at->second;
        }
        return {};
    }

    /// The data of the tileset the map lists at `index`; a file is read once, however often the map
    /// names it.
    core::result<const tileset_data*> read(std::size_t index) {
        const json& entry = (*list_)[index];
        const std::string where = "tileset [" + std::to_string(index) + "]";
        auto made = std::make_unique<tileset_data>();
        made->folder = grid_.folder;
        const auto source = entry.find("source");
        if (source == entry.end()) {
            if (const auto there = own_.find(index); there != own_.end())
                return there->second.get();
            const auto name = entry.find("name");
            const bool has_name =
                name != entry.end() && name->is_string() && !name->get<std::string>().empty();
            made->told = has_name ? "tileset '" + printable(name->get<std::string>()) + "'" : where;
            made->in = &entry;
            if (auto ok = count_tiles(*made); !ok)
                return std::unexpected(ok.error());
            return own_.emplace(index, std::move(made)).first->second.get();
        }
        if (!source->is_string())
            return refuse(where, "its 'source' is not the name of a file");
        const auto named = source->get<std::string>();
        const auto path = locate(named, grid_.folder, where);
        if (!path)
            return std::unexpected(path.error());
        if (const auto there = files_.find(*path); there != files_.end())
            return there->second.get();
        made->told = "tileset " + printable(named);
        const std::string& told = made->told;
        if (auto ok = contained(*path, told); !ok)
            return std::unexpected(ok.error());
        const bool xml = has_ending(*path, ".tsx");
        if (!xml && !has_ending(*path, ".tsj"))
            return refuse(told, "is no tileset file the import reads: a tileset is a .tsx or a "
                                ".tsj file, as Tiled saves it");
        const auto text = read_bounded(*path, tile_ceilings::file_bytes, told);
        if (!text)
            return std::unexpected(text.error());
        file_bytes_ += text->size();
        if (file_bytes_ > tile_ceilings::all_file_bytes)
            return refuse(told, "brings the tileset files of the map to more than " +
                                    std::to_string(tile_ceilings::all_file_bytes >> 20) +
                                    " MiB together (a technical ceiling of the import)");
        json& file = made->file;
        if (xml) {
            auto parts = tileset_of_xml(*text);
            if (!parts)
                return refuse(told, parts.error().message);
            file = std::move(*parts);
        } else {
            if (depth_of(*text, tile_ceilings::nesting) > tile_ceilings::nesting)
                return refuse(told, "its objects and lists go more than " +
                                        std::to_string(tile_ceilings::nesting) +
                                        " deep inside each other (a technical ceiling of the "
                                        "import)");
            file = json::parse(*text, nullptr, false);
            if (file.is_discarded())
                return refuse(told,
                              "is not JSON, as a .tsj file is" + core::json_fault_note(*text));
            if (!file.is_object() || !file.contains("type") || file["type"] != "tileset")
                return refuse(told, "is not a tileset of Tiled's (its 'type' is not "
                                    "\"tileset\")");
        }
        made->in = &file;
        made->folder = path->parent_path();
        made->path = *path;
        if (auto ok = count_tiles(*made); !ok)
            return std::unexpected(ok.error());
        return files_.emplace(*path, std::move(made)).first->second.get();
    }

    /// Holds the tiles the tilesets list one by one to their ceiling.
    core::result<void> count_tiles(const tileset_data& data) {
        if (const auto tiles = data.in->find("tiles"); tiles != data.in->end() && tiles->is_array())
            listed_ += tiles->size();
        if (listed_ > tile_ceilings::tiles)
            return refuse(data.told, "brings the tiles that the map's tilesets list one by one to "
                                     "more than " +
                                         std::to_string(tile_ceilings::tiles) +
                                         " (a technical ceiling of the import)");
        return {};
    }

    /// The tileset the map lists at `index`, read as it is first drawn from.
    core::result<tileset*> set(std::size_t index) {
        if (const auto there = by_index_.find(index); there != by_index_.end())
            return there->second;
        const auto data = read(index);
        if (!data)
            return std::unexpected(data.error());
        auto there = read_.find(*data);
        if (there == read_.end()) {
            if ((*data)->path)
                take_file(*(*data)->path);
            auto made = describe(*(*data)->in, (*data)->folder, (*data)->told);
            if (!made)
                return std::unexpected(made.error());
            there = read_.emplace(*data, std::move(*made)).first;
        }
        by_index_.emplace(index, &there->second);
        return &there->second;
    }

    core::result<tileset> describe(const json& in, const fs::path& folder,
                                   const std::string& told) {
        tileset out;
        out.told = told;
        out.folder = folder;
        const auto within = [&](const json& of, const char* key, long long otherwise, long long low,
                                long long high, int& into) -> core::result<void> {
            const auto v = whole_number(of, key, otherwise);
            if (!v || *v < low || *v > high)
                return refuse(told, "its '" + std::string(key) + "' must be a whole number from " +
                                        std::to_string(low) + " to " + std::to_string(high));
            into = static_cast<int>(*v);
            return {};
        };
        constexpr auto side = tile_ceilings::tile_side;
        for (const auto& [key, otherwise, low, into] :
             {std::tuple{"tilewidth", 0LL, 1LL, &out.tile_width},
              std::tuple{"tileheight", 0LL, 1LL, &out.tile_height},
              std::tuple{"margin", 0LL, 0LL, &out.margin},
              std::tuple{"spacing", 0LL, 0LL, &out.spacing}})
            if (auto ok = within(in, key, otherwise, low, side, *into); !ok)
                return std::unexpected(ok.error());
        if (const auto move = in.find("tileoffset"); move != in.end() && move->is_object())
            for (const auto& [key, into] :
                 {std::pair{"x", &out.move_x}, std::pair{"y", &out.move_y}})
                if (auto ok = within(*move, key, 0, -side, side, *into); !ok)
                    return std::unexpected(ok.error());
        if (const auto size = in.find("tilerendersize"); size != in.end())
            out.fit_to_grid = *size == "grid";
        if (auto ok = clear_colour(in, told); !ok)
            return std::unexpected(ok.error());
        if (const auto image = in.find("image"); image != in.end()) {
            if (!image->is_string())
                return refuse(told, "its 'image' is not the name of a picture");
            const auto from = picture(image->get<std::string>(), folder, told);
            if (!from)
                return std::unexpected(from.error());
            out.whole = *from;
            const auto fit = [&](int size, int tile) {
                return size - out.margin < tile
                           ? 0
                           : (size - out.margin + out.spacing) / (tile + out.spacing);
            };
            out.columns = fit(out.whole->width, out.tile_width);
            out.rows = fit(out.whole->height, out.tile_height);
            const auto said = whole_number(in, "columns", 0);
            if (!said || (*said != 0 && *said != out.columns))
                return refuse(
                    told,
                    "says it has " + (said ? std::to_string(*said) : std::string("no number of")) +
                        " columns of tiles, and its picture, " + std::to_string(out.whole->width) +
                        " pixels wide, has " + std::to_string(out.columns) + " (tiles of " +
                        std::to_string(out.tile_width) + " pixels, spacing " +
                        std::to_string(out.spacing) + ", margin " + std::to_string(out.margin) +
                        "): open the tileset in Tiled and save it and the map again");
            return out;
        }
        const auto tiles = in.find("tiles");
        if (tiles == in.end() || !tiles->is_array())
            return refuse(told, "has no picture");
        for (const auto& one : *tiles) {
            if (!one.is_object() || !one.contains("image"))
                continue;
            const auto id = whole_number(one, "id", -1);
            if (!id || *id < 0 || !one.at("image").is_string())
                return refuse(told, "has a tile without a number ('id') or the name of a picture");
            if (!out.listed.emplace(static_cast<std::uint32_t>(*id), &one).second)
                return refuse(told + ", tile " + std::to_string(*id), "is there twice");
        }
        if (out.listed.empty())
            return refuse(told, "has no picture");
        return out;
    }

    static core::result<void> clear_colour(const json& of, const std::string& told) {
        if (!of.contains("transparentcolor"))
            return {};
        return refuse(told, "makes one colour of its picture clear (Tiled's 'Use transparent "
                            "color'), which the import does not do: untick it in Tiled, and "
                            "make those pixels clear in the picture itself");
    }

    /// The tile `id` of a collection, its picture read as it is first drawn; none where it has no
    /// such tile.
    core::result<const cut*> collected(tileset& of, std::uint32_t id) {
        if (const auto there = of.tiles.find(id); there != of.tiles.end())
            return &there->second;
        const auto listed = of.listed.find(id);
        if (listed == of.listed.end())
            return nullptr;
        const json& one = *listed->second;
        const std::string tile = of.told + ", tile " + std::to_string(id);
        if (auto ok = clear_colour(one, tile); !ok)
            return std::unexpected(ok.error());
        const auto from = picture(one.at("image").get<std::string>(), of.folder, tile);
        if (!from)
            return std::unexpected(from.error());
        cut c{*from, 0, 0, 0, 0};
        const auto x = whole_number(one, "x", 0), y = whole_number(one, "y", 0),
                   w = whole_number(one, "width", c.from->width),
                   h = whole_number(one, "height", c.from->height);
        if (!x || !y || !w || !h || *x < 0 || *y < 0 || *w < 1 || *h < 1 || *w > c.from->width ||
            *h > c.from->height || *x > c.from->width - *w || *y > c.from->height - *h)
            return refuse(tile, "is a part of its picture that does not lie inside it");
        c.x = static_cast<int>(*x), c.y = static_cast<int>(*y);
        c.w = static_cast<int>(*w), c.h = static_cast<int>(*h);
        return &of.tiles.emplace(id, c).first->second;
    }

    /// An image layer's picture, from the top left corner.
    core::result<void> image(const drawn_layer& layer) {
        const auto from = load(layer.picture, layer.told);
        if (!from)
            return std::unexpected(from.error());
        return draw({*from, 0, 0, (*from)->width, (*from)->height}, 0, 0, 0, layer.told);
    }

    core::result<void> tiles(const drawn_layer& layer) {
        const bool left = grid_.order.starts_with("left"), up = grid_.order.ends_with("up");
        for (int row = 0; row < grid_.down; ++row)
            for (int column = 0; column < grid_.across; ++column) {
                const int cx = left ? grid_.across - 1 - column : column,
                          cy = up ? grid_.down - 1 - row : row;
                const auto cell = layer.cells[static_cast<std::size_t>(cy) *
                                                  static_cast<std::size_t>(grid_.across) +
                                              static_cast<std::size_t>(cx)];
                const auto number = cell & ~all_marks;
                if (number == 0)
                    continue;
                const auto where = [&] {
                    return layer.told + ", the tile at column " + std::to_string(cx) + ", row " +
                           std::to_string(cy);
                };
                if (cell & turned_hexagon)
                    return refuse(where(), "is turned as a tile of a hexagonal map is, and a "
                                           "room's map is orthogonal");
                auto next = first_.upper_bound(number);
                if (next == first_.begin())
                    return refuse(where(), "is of no tileset of the map (its number is " +
                                               std::to_string(number) + ")");
                --next;
                const auto from = set(next->second);
                if (!from)
                    return std::unexpected(from.error());
                auto& t = **from;
                const auto id = number - next->first;
                cut c;
                if (t.whole) {
                    const auto column_count = static_cast<std::uint32_t>(t.columns);
                    if (t.columns < 1 || id / column_count >= static_cast<std::uint32_t>(t.rows))
                        return refuse(where(), "is tile " + std::to_string(id) + " of the " +
                                                   t.told + ", whose picture has " +
                                                   std::to_string(t.columns * t.rows) +
                                                   " tiles (the first is tile 0)");
                    c = {t.whole,
                         t.margin +
                             static_cast<int>(id % column_count) * (t.tile_width + t.spacing),
                         t.margin +
                             static_cast<int>(id / column_count) * (t.tile_height + t.spacing),
                         t.tile_width, t.tile_height};
                } else {
                    const auto one = collected(t, id);
                    if (!one)
                        return std::unexpected(one.error());
                    if (!*one)
                        return refuse(where(), "is tile " + std::to_string(id) + " of the " +
                                                   t.told + ", which has no such tile");
                    c = **one;
                }
                if (t.fit_to_grid && (c.w != grid_.tile_width || c.h != grid_.tile_height))
                    return refuse(t.told,
                                  "has its Tile Render Size set to Map Grid Size, which makes its "
                                  "tiles larger or smaller, and the import draws each tile at its "
                                  "own size: set it to Tile Size in Tiled");
                if ((cell & flipped_corner) && c.w != c.h)
                    return refuse(where(), "is turned, and is " + std::to_string(c.w) + " by " +
                                               std::to_string(c.h) +
                                               " pixels: the import turns only square tiles. Turn "
                                               "it in its picture, as a tile of its own (a tile "
                                               "flipped across or down is drawn as it is)");
                // (Tiled stands a tile of another size than the grid's on the bottom left corner of
                // its cell.)
                if (auto ok = draw(c, cx * grid_.tile_width + t.move_x,
                                   (cy + 1) * grid_.tile_height - c.h + t.move_y, cell & all_marks,
                                   where());
                    !ok)
                    return ok;
            }
        return {};
    }

    core::result<void> draw(const cut& c, int left, int top, std::uint32_t marks,
                            const std::string& where) {
        auto& to = out_.picture;
        const int x0 = std::max(left, 0), x1 = std::min(left + c.w, to.width),
                  y0 = std::max(top, 0), y1 = std::min(top + c.h, to.height);
        if (x0 >= x1 || y0 >= y1)
            return {};
        drawn_ += static_cast<std::uint64_t>(x1 - x0) * static_cast<std::uint64_t>(y1 - y0);
        if (drawn_ > tile_ceilings::drawn_pixels)
            return refuse(where, "brings the pixels drawn for the map's layers to more than " +
                                     std::to_string(tile_ceilings::drawn_pixels) +
                                     " (a technical ceiling of the import)");
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                // (Tiled flips a tile about its corner first, then across and down.)
                int sx = x - left, sy = y - top;
                if (marks & flipped_across)
                    sx = c.w - 1 - sx;
                if (marks & flipped_down)
                    sy = c.h - 1 - sy;
                if (marks & flipped_corner)
                    std::swap(sx, sy);
                const auto from =
                    static_cast<std::size_t>(c.y + sy) * static_cast<std::size_t>(c.from->width) +
                    static_cast<std::size_t>(c.x + sx);
                const auto into = static_cast<std::size_t>(y) * static_cast<std::size_t>(to.width) +
                                  static_cast<std::size_t>(x);
                if (grid_.full_colour)
                    lay_over(&to.pixels[into * 4], &c.from->pixels[from * 4], opacity_);
                else if (const auto entry = c.from->pixels[from]; entry != 0)
                    to.pixels[into] = entry;
            }
        return {};
    }

    const tile_grid& grid_;
    const json* list_ = nullptr;
    std::optional<content::palette> palette_;
    std::map<std::uint32_t, std::size_t> first_; ///< each tileset by its first tile's number
    std::map<std::size_t, std::unique_ptr<tileset_data>> own_; ///< those kept in the map
    std::map<fs::path, std::unique_ptr<tileset_data>> files_;
    std::map<const tileset_data*, tileset> read_;
    std::map<std::size_t, tileset*> by_index_;
    std::size_t listed_ = 0;
    std::uint64_t file_bytes_ = 0;
    std::map<fs::path, std::unique_ptr<sheet>> sheets_;
    std::unordered_map<std::uint32_t, std::uint8_t> nearest_;
    std::uint64_t sheet_pixels_ = 0, drawn_ = 0;
    int opacity_ = 255; ///< of the layer being drawn
    drawn_tiles out_;
};

} // namespace

core::result<json> tileset_of_xml(std::string_view text) {
    return xml_reader(text).run();
}

std::vector<fs::path> tileset_files(std::string_view map, const fs::path& folder,
                                    const fs::path& pack) {
    if (map.size() > tile_ceilings::file_bytes ||
        depth_of(map, tile_ceilings::nesting) > tile_ceilings::nesting)
        return {};
    const auto read = json::parse(map.begin(), map.end(), nullptr, false);
    if (!read.is_object() || !read.contains("tilesets"))
        return {};
    tile_grid grid;
    grid.folder = folder;
    grid.pack = pack;
    return drawer(read.at("tilesets"), grid).named();
}

core::result<drawn_tiles> draw_tiles(const json& tilesets, const std::vector<drawn_layer>& layers,
                                     const tile_grid& grid) {
    return drawer(tilesets, grid).run(layers);
}

} // namespace starspeed::tools::pack
