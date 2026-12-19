// `starspeed-pack picture` and `starspeed-pack palette`: bringing a picture of any kind onto the
// palette of a pack, and telling which pictures of a pack are not on it.
#include "content/content.h"
#include "formats/modern/png.h"
#include "formats/modern/png_read.h"
#include "pack/pack_tool.h"
#include "pack/palettes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
using nlohmann::json;

// ------------------------------------------------------------------------ the palette of a picture

picture_kind kind_of(const content::image& image) {
    if (image.format == content::pixel_format::rgba8) {
        // (The reader gives every full-colour picture as RGBA; one whose pixels are all opaque
        // is told as plain full colour.)
        for (std::size_t i = 3; i < image.pixels.size(); i += 4)
            if (image.pixels[i] != 255)
                return picture_kind::rgba;
        return picture_kind::full_colour;
    }
    return image.pal ? picture_kind::palette : picture_kind::grey;
}

std::string kind_words(picture_kind kind) {
    switch (kind) {
    case picture_kind::palette:
        return "a palette picture";
    case picture_kind::grey:
        return "a grey picture without a palette";
    case picture_kind::rgba:
        return "a full-colour picture with alpha";
    case picture_kind::full_colour:
        break;
    }
    return "a full-colour picture";
}

std::vector<std::pair<int, int>> differing_entries(const content::palette& a,
                                                   const content::palette& b) {
    std::vector<std::pair<int, int>> runs;
    for (int i = 0; i < 256; ++i) {
        const auto& x = a.colors[static_cast<std::size_t>(i)];
        const auto& y = b.colors[static_cast<std::size_t>(i)];
        if (x.r == y.r && x.g == y.g && x.b == y.b)
            continue;
        if (!runs.empty() && runs.back().second == i - 1)
            runs.back().second = i;
        else
            runs.emplace_back(i, i);
    }
    return runs;
}

std::string runs_text(const std::vector<std::pair<int, int>>& runs) {
    std::string out;
    for (const auto& [first, last] : runs) {
        if (!out.empty())
            out += ", ";
        out += std::to_string(first);
        if (last != first)
            out += "-" + std::to_string(last);
    }
    return out;
}

namespace {

/// The bytes of a file, or why it cannot be read.
core::result<std::vector<std::uint8_t>> read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return core::fail(core::errc::not_found, path.generic_string() + ": cannot be read");
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>());
}

/// A PNG file, read as the game reads it.
core::result<content::image> read_picture(const fs::path& path) {
    const auto bytes = read_file(path);
    if (!bytes)
        return std::unexpected(bytes.error());
    auto image = formats::decode_png(*bytes);
    if (!image)
        return core::fail(image.error().code, path.generic_string() + ": " + image.error().message);
    return image;
}

/// The 256 colours the file `path` gives: those of a palette picture, or the list of
/// `[red, green, blue]` a `.json` file holds (entry 0 first; entries it does not list are black).
core::result<content::palette> read_palette(const fs::path& path) {
    if (path.extension() == ".json") {
        const auto bytes = read_file(path);
        if (!bytes)
            return std::unexpected(bytes.error());
        const auto list = json::parse(bytes->begin(), bytes->end(), nullptr, false);
        if (list.is_discarded() || !list.is_array() || list.empty() || list.size() > 256)
            return core::fail(core::errc::bad_format,
                              path.generic_string() +
                                  ": a palette file is a list of 1 to 256 colours, each "
                                  "[red, green, blue] with 0 to 255 for each");
        content::palette pal{};
        for (std::size_t i = 0; i < list.size(); ++i) {
            const auto& c = list[i];
            if (!c.is_array() || c.size() != 3 || !std::ranges::all_of(c, [](const json& v) {
                    return v.is_number_integer() && v.get<long long>() >= 0 &&
                           v.get<long long>() <= 255;
                }))
                return core::fail(core::errc::bad_format,
                                  path.generic_string() + ": colour " + std::to_string(i) +
                                      " is not [red, green, blue] with 0 to 255 for each");
            pal.colors[i] = {c[0].get<std::uint8_t>(), c[1].get<std::uint8_t>(),
                             c[2].get<std::uint8_t>()};
        }
        return pal;
    }
    const auto image = read_picture(path);
    if (!image)
        return std::unexpected(image.error());
    if (!image->pal)
        return core::fail(core::errc::invalid,
                          path.generic_string() + ": is " + kind_words(kind_of(*image)) +
                              ", and gives no palette; name a palette picture of the pack, or a "
                              ".json list of colours");
    return *image->pal;
}

/// A picture as float planes of premultiplied red, green, blue and alpha (0 to 1 for alpha).
struct planes {
    int width = 0, height = 0;
    std::vector<float> data; ///< 4 floats for each pixel: r * a, g * a, b * a, a

    float* at(int x, int y) { return &data[offset(x, y)]; }
    const float* at(int x, int y) const { return &data[offset(x, y)]; }

private:
    std::size_t offset(int x, int y) const {
        return (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                static_cast<std::size_t>(x)) *
               4;
    }
};

/// The picture `image` as planes. In a palette picture entry 0 is clear, as the game draws it;
/// in an RGBA picture the alpha is its own.
planes planes_of(const content::image& image) {
    planes out;
    out.width = image.width;
    out.height = image.height;
    out.data.resize(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height) *
                    4);
    const std::size_t count =
        static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height);
    for (std::size_t i = 0; i < count; ++i) {
        float r, g, b, a = 1;
        if (image.format == content::pixel_format::rgba8) {
            r = image.pixels[i * 4], g = image.pixels[i * 4 + 1], b = image.pixels[i * 4 + 2];
            a = static_cast<float>(image.pixels[i * 4 + 3]) / 255.f;
        } else if (image.pal) {
            const auto& c = image.pal->colors[image.pixels[i]];
            r = c.r, g = c.g, b = c.b;
            a = image.pixels[i] == 0 ? 0.f : 1.f;
        } else {
            r = g = b = image.pixels[i];
        }
        out.data[i * 4] = r * a;
        out.data[i * 4 + 1] = g * a;
        out.data[i * 4 + 2] = b * a;
        out.data[i * 4 + 3] = a;
    }
    return out;
}

/// For each of `to` pixels, the pixels of a line of `size` it covers and how much of each.
std::vector<std::vector<std::pair<int, float>>> spans(int size, int to) {
    std::vector<std::vector<std::pair<int, float>>> out(static_cast<std::size_t>(to));
    for (int i = 0; i < to; ++i) {
        const double low = static_cast<double>(i) * size / to,
                     high = static_cast<double>(i + 1) * size / to;
        const int first = static_cast<int>(low),
                  last = std::min(size - 1, static_cast<int>(high - 1e-9));
        for (int k = first; k <= last; ++k)
            out[static_cast<std::size_t>(i)].emplace_back(
                k, static_cast<float>(std::min(high, k + 1.0) -
                                      std::max(low, static_cast<double>(k))));
    }
    return out;
}

/// `from` made `to_width` by `to_height` pixels by averaging the pixels each new pixel covers
/// (in proportion to how much of each it covers), across and then down. Making a picture larger by a
/// whole number of times repeats its pixels; by any other ratio the new pixels where two old ones meet are
/// the average of both.
planes scaled(const planes& from, int to_width, int to_height) {
    const auto across = spans(from.width, to_width);
    planes wide;
    wide.width = to_width;
    wide.height = from.height;
    wide.data.assign(static_cast<std::size_t>(to_width) * static_cast<std::size_t>(from.height) * 4,
                     0.f);
    for (int y = 0; y < from.height; ++y)
        for (int x = 0; x < to_width; ++x) {
            float* out = wide.at(x, y);
            float total = 0;
            for (const auto& [k, w] : across[static_cast<std::size_t>(x)]) {
                const float* in = from.at(k, y);
                for (int c = 0; c < 4; ++c)
                    out[c] += in[c] * w;
                total += w;
            }
            for (int c = 0; c < 4; ++c)
                out[c] /= total;
        }
    const auto down = spans(from.height, to_height);
    planes out;
    out.width = to_width;
    out.height = to_height;
    out.data.assign(static_cast<std::size_t>(to_width) * static_cast<std::size_t>(to_height) * 4,
                    0.f);
    for (int y = 0; y < to_height; ++y)
        for (int x = 0; x < to_width; ++x) {
            float* o = out.at(x, y);
            float total = 0;
            for (const auto& [k, w] : down[static_cast<std::size_t>(y)]) {
                const float* in = wide.at(x, k);
                for (int c = 0; c < 4; ++c)
                    o[c] += in[c] * w;
                total += w;
            }
            for (int c = 0; c < 4; ++c)
                o[c] /= total;
        }
    return out;
}

/// The picture's alpha below which a pixel is clear (entry 0).
constexpr float clear_below = 0.5f;

/// The 4 by 4 ordered-dither thresholds, 0 to 15.
constexpr std::array<std::array<int, 4>, 4> bayer{
    {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}}};

} // namespace

std::optional<std::vector<std::pair<int, int>>> parse_entry_runs(const std::string& text) {
    std::vector<std::pair<int, int>> runs;
    std::size_t at = 0;
    const auto number = [&]() -> std::optional<int> {
        const std::size_t start = at;
        int value = 0;
        while (at < text.size() && text[at] >= '0' && text[at] <= '9' && at - start < 4)
            value = value * 10 + (text[at++] - '0');
        return at == start ? std::nullopt : std::optional<int>(value);
    };
    while (at < text.size()) {
        const auto first = number();
        if (!first)
            return std::nullopt;
        auto last = first;
        if (at < text.size() && text[at] == '-') {
            ++at;
            last = number();
            if (!last)
                return std::nullopt;
        }
        if (*first < 1 || *last > 255 || *last < *first)
            return std::nullopt;
        runs.emplace_back(*first, *last);
        if (at < text.size()) {
            if (text[at] != ',')
                return std::nullopt;
            ++at;
            if (at == text.size())
                return std::nullopt;
        }
    }
    if (runs.empty())
        return std::nullopt;
    return runs;
}

core::result<std::string> convert_picture(const fs::path& in, const fs::path& out,
                                          const picture_options& options) {
    const auto pal = read_palette(options.palette);
    if (!pal)
        return std::unexpected(pal.error());
    const auto source = read_picture(in);
    if (!source)
        return std::unexpected(source.error());
    if (!source->valid() || source->width <= 0 || source->height <= 0)
        return core::fail(core::errc::bad_format, in.generic_string() + ": is empty");

    // The entries a pixel may take.
    std::vector<int> allowed;
    for (const auto& [first, last] : options.entries)
        for (int i = std::max(first, 1); i <= last && i < 256; ++i)
            if (std::ranges::find(allowed, i) == allowed.end())
                allowed.push_back(i);
    if (allowed.empty())
        return core::fail(core::errc::invalid, "--entries names no entry from 1 to 255");

    // The size of the new picture, and where the old one goes in it.
    const int width = options.width > 0 ? options.width : source->width;
    const int height = options.height > 0 ? options.height : source->height;
    int inner_width = width, inner_height = height;
    if (options.fit == picture_fit::contain) {
        const double scale = std::min(static_cast<double>(width) / source->width,
                                      static_cast<double>(height) / source->height);
        inner_width = std::clamp(static_cast<int>(std::lround(source->width * scale)), 1, width);
        inner_height = std::clamp(static_cast<int>(std::lround(source->height * scale)), 1, height);
    }
    const int left = (width - inner_width) / 2, top = (height - inner_height) / 2;

    auto start = planes_of(*source);
    const planes inner = (inner_width == source->width && inner_height == source->height)
                             ? std::move(start)
                             : scaled(start, inner_width, inner_height);

    content::image result;
    result.width = width;
    result.height = height;
    result.format = content::pixel_format::indexed8;
    result.pal = *pal;
    result.pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0);

    // The padding: clear (entry 0), or black, which is the nearest allowed entry to black.
    const auto nearest = [&](float r, float g, float b) {
        int best = allowed.front();
        float best_distance = 1e30f;
        for (const int i : allowed) {
            const auto& c = pal->colors[static_cast<std::size_t>(i)];
            const float dr = r - c.r, dg = g - c.g, db = b - c.b;
            const float d = 2 * dr * dr + 3 * dg * dg + db * db;
            if (d < best_distance) {
                best_distance = d;
                best = i;
            }
        }
        return best;
    };
    std::uint8_t black = 0;
    if (options.pad == picture_pad::black)
        black = static_cast<std::uint8_t>(nearest(0, 0, 0));
    for (auto& p : result.pixels)
        p = black;

    std::unordered_map<std::uint32_t, std::uint8_t> cache;
    std::set<int> used;
    double error_sum = 0;
    std::size_t opaque = 0;
    for (int y = 0; y < inner_height; ++y)
        for (int x = 0; x < inner_width; ++x) {
            const float* p = inner.at(x, y);
            const float alpha = p[3];
            std::uint8_t index = 0;
            if (alpha >= clear_below) {
                float r = p[0] / alpha, g = p[1] / alpha, b = p[2] / alpha;
                if (options.dither) {
                    const float shift =
                        (static_cast<float>(bayer[static_cast<std::size_t>(y % 4)]
                                                 [static_cast<std::size_t>(x % 4)]) /
                             16.f -
                         0.5f) *
                        32.f;
                    r += shift, g += shift, b += shift;
                }
                const auto channel = [](float v) {
                    return static_cast<std::uint32_t>(std::clamp(std::lround(v), 0l, 255l));
                };
                const std::uint32_t key = channel(r) << 16 | channel(g) << 8 | channel(b);
                const auto found = cache.find(key);
                if (found != cache.end()) {
                    index = found->second;
                } else {
                    index = static_cast<std::uint8_t>(nearest(static_cast<float>(channel(r)),
                                                              static_cast<float>(channel(g)),
                                                              static_cast<float>(channel(b))));
                    cache.emplace(key, index);
                }
                const auto& c = pal->colors[index];
                const float dr = p[0] / alpha - c.r, dg = p[1] / alpha - c.g,
                            db = p[2] / alpha - c.b;
                error_sum += std::sqrt(dr * dr + dg * dg + db * db);
                ++opaque;
                used.insert(index);
            } // (a clear pixel of the picture itself stays clear, in the padding's colour or not)
            result.pixels[static_cast<std::size_t>(top + y) * static_cast<std::size_t>(width) +
                          static_cast<std::size_t>(left + x)] = index;
        }

    const auto bytes = formats::encode_png(result);
    if (!bytes)
        return core::fail(bytes.error().code, out.generic_string() + ": " + bytes.error().message);
    std::error_code ec;
    if (!out.parent_path().empty())
        fs::create_directories(out.parent_path(), ec);
    // (A link is followed, so that the picture it leads to is the one made and the link stays.)
    fs::path target = out;
    if (fs::is_symlink(fs::symlink_status(out, ec))) {
        const auto resolved = fs::weakly_canonical(out, ec);
        if (!ec)
            target = resolved;
    }
    const auto write_to = [&](const fs::path& path, std::ios::openmode mode) {
        std::ofstream file(path, std::ios::binary | mode);
        if (!file)
            return false;
        file.write(reinterpret_cast<const char*>(bytes->data()),
                   static_cast<std::streamsize>(bytes->size()));
        file.close();
        return static_cast<bool>(file);
    };
    // (Written beside the picture and moved over it, so that a write that fails leaves nothing new, and a
    // picture made in place is never half of one; the old picture's permissions go to the new one where
    // they can. Where the part file cannot be made, in a folder that cannot be written to, the picture
    // is written directly if it can be: nothing else is left beside it.)
    fs::path part = target;
    part += ".part";
    bool written = false;
    {
        std::ofstream probe(part, std::ios::binary | std::ios::trunc);
        if (probe) {
            probe.close();
            if (write_to(part, std::ios::trunc)) {
                std::error_code ignored;
                if (fs::exists(target, ignored))
                    fs::permissions(part, fs::status(target, ignored).permissions(),
                                    fs::perm_options::replace, ignored);
                std::error_code moved;
                fs::rename(part, target, moved);
                written = !moved;
            }
            if (!written) {
                std::error_code ignored;
                fs::remove(part, ignored);
            }
        } else if (fs::is_regular_file(target, ec)) {
            written = write_to(target, std::ios::trunc);
        }
    }
    if (!written)
        return core::fail(core::errc::io, out.generic_string() + ": cannot be written");

    char error_text[32];
    std::snprintf(error_text, sizeof error_text, "%.1f",
                  opaque == 0 ? 0.0 : error_sum / static_cast<double>(opaque));
    return "wrote " + out.generic_string() + ": " + std::to_string(width) + " by " +
           std::to_string(height) + ", palette picture on " + options.palette.generic_string() +
           ", " + std::to_string(used.size()) + " of " + std::to_string(allowed.size()) +
           " entries used, mean error " + error_text;
}

// ------------------------------------------------------------------------ the pack's pictures

std::optional<menu_background> menu_background_of(const fs::path& dir) {
    std::ifstream in(dir / "menus.json", std::ios::binary);
    if (!in)
        return std::nullopt;
    const auto menus = json::parse(in, nullptr, false);
    if (menus.is_discarded() || !menus.is_object() || !menus.contains("pages") ||
        !menus.at("pages").is_object())
        return std::nullopt;
    const auto& pages = menus.at("pages");
    const auto background_of = [&](const std::string& page) -> std::optional<menu_background> {
        const auto it = pages.find(page);
        if (it == pages.end() || !it->is_object() || !it->contains("background") ||
            !it->at("background").is_string() || it->at("background").get<std::string>().empty())
            return std::nullopt;
        return menu_background{"pictures/" + it->at("background").get<std::string>() + ".png",
                               "menus.json: page '" + page + "' background"};
    };
    if (menus.contains("first") && menus.at("first").is_string())
        if (auto first = background_of(menus.at("first").get<std::string>()))
            return first;
    for (const auto& [name, page] : pages.items())
        if (auto any = background_of(name))
            return any;
    return std::nullopt;
}

std::vector<std::string> picture_files(const fs::path& dir) {
    std::vector<std::string> out;
    for (const char* folder : {"pictures", "scenes", "sprites"}) {
        std::error_code error;
        for (fs::recursive_directory_iterator it(dir / folder, error), end; !error && it != end;
             it.increment(error)) {
            std::error_code ignored;
            if (it->is_regular_file(ignored) && it->path().extension() == ".png")
                out.push_back(fs::relative(it->path(), dir, ignored).generic_string());
        }
    }
    std::ranges::sort(out);
    return out;
}

core::result<std::string> palette_report(const fs::path& dir, const fs::path& reference) {
    std::error_code error;
    if (!fs::is_directory(dir, error))
        return core::fail(core::errc::not_found, dir.generic_string() + ": is not a directory");
    const auto files = picture_files(dir);

    // The picture whose palette is the pack's: the one named, else the menu's background, else
    // the first palette picture there is.
    std::string reference_path, said_by;
    if (!reference.empty()) {
        reference_path = reference.is_absolute() || fs::exists(reference, error)
                             ? reference.generic_string()
                             : (dir / reference).generic_string();
        said_by = "--reference";
    } else if (const auto background = menu_background_of(dir)) {
        reference_path = (dir / background->path).generic_string();
        said_by = background->said_by;
    }
    std::vector<std::pair<std::string, core::result<content::image>>> pictures;
    for (const auto& file : files)
        pictures.emplace_back(file, read_picture(dir / file));
    std::optional<content::palette> wanted;
    std::string shown_reference;
    if (!reference_path.empty()) {
        const auto given = read_picture(reference_path);
        if (!given)
            return core::fail(given.error().code,
                              "the reference picture: " + given.error().message);
        if (!given->pal)
            return core::fail(core::errc::invalid, "the reference picture " + reference_path +
                                                       " is " + kind_words(kind_of(*given)) +
                                                       ", and gives no palette (" + said_by + ")");
        wanted = given->pal;
        const std::string root = (dir / "").generic_string(); // (one slash, with or without the one typed)
        shown_reference =
            reference_path.starts_with(root) ? reference_path.substr(root.size()) : reference_path;
    } else {
        for (const auto& [file, picture] : pictures)
            if (picture && picture->pal) {
                wanted = picture->pal;
                shown_reference = file;
                said_by = "the first palette picture, the pack's menus give no background";
                break;
            }
    }
    std::string text;
    if (!wanted)
        return std::string("no picture of the pack has a palette: nothing to compare\n");
    text += "reference palette: " + shown_reference + " (" + said_by + ")\n";
    int same = 0, differ = 0, other = 0;
    for (const auto& [file, picture] : pictures) {
        if (!picture) {
            text += file + ": cannot be read: " + picture.error().message + "\n";
            ++other;
            continue;
        }
        const auto kind = kind_of(*picture);
        if (kind != picture_kind::palette) {
            text += file + ": " + kind_words(kind) + ", not on the reference palette\n";
            ++other;
            continue;
        }
        const auto runs = differing_entries(*picture->pal, *wanted);
        if (runs.empty()) {
            ++same;
            continue;
        }
        text += file + ": a palette picture whose palette differs from " + shown_reference +
                " in entries " + runs_text(runs) + "\n";
        ++differ;
    }
    text += std::to_string(pictures.size()) + " pictures: " + std::to_string(same) +
            " on the reference palette, " + std::to_string(differ) + " with another palette, " +
            std::to_string(other) + " not palette pictures\n";
    if (other > 0 || differ > 0)
        text += "bring a picture onto the palette with: starspeed-pack picture <in.png> <out.png> "
                "--palette " +
                (dir / shown_reference).generic_string() + " [--size WxH]\n";
    return text;
}

} // namespace starspeed::tools::pack
