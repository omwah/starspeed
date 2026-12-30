// `starspeed-pack picture` and `starspeed-pack palette`: bringing a picture of any kind to a size
// and, if asked, onto the palette of a pack, and telling which pictures of a pack are not on it.
#include "content/content.h"
#include "core/words.h"
#include "formats/modern/png.h"
#include "games/wide/supply/pack_palette.h"
#include "pack/pack_tool.h"
#include "pack/palettes.h"
#include "wide/formats/png_read.h"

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
        return core::tr("picture.palette_picture");
    case picture_kind::grey:
        return core::tr("picture.grey_picture_without_palette");
    case picture_kind::rgba:
        return core::tr("picture.full_colour_picture_alpha");
    case picture_kind::full_colour:
        break;
    }
    return core::tr("picture.full_colour_picture");
}

std::vector<std::pair<int, int>> differing_entries(const content::palette& a,
                                                   const content::palette& b) {
    return games::supply::differing_entries(a, b);
}

std::string runs_text(const std::vector<std::pair<int, int>>& runs) {
    return games::supply::runs_text(runs);
}

namespace {

/// The bytes of a file, or why it cannot be read.
core::result<std::vector<std::uint8_t>> read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return core::fail(core::errc::not_found,
                          core::tr("picture.cannot_read", {path.generic_string()}));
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

} // namespace

core::result<std::optional<games::supply::game_palette>> palette_of_pack(const fs::path& dir) {
    vfs::vfs files;
    if (auto source = vfs::directory_source::open(dir))
        files.mount("pack", std::move(*source));
    return games::supply::game_palette_in(files);
}

core::result<content::palette> read_palette(const fs::path& path) {
    if (path.extension() == ".json") {
        const auto bytes = read_file(path);
        if (!bytes)
            return std::unexpected(bytes.error());
        const auto list = json::parse(bytes->begin(), bytes->end(), nullptr, false);
        if (!list.is_array() && path.filename() == games::supply::colours_file) {
            const auto pal =
                palette_of_pack(path.has_parent_path() ? path.parent_path() : fs::path("."));
            if (!pal)
                return std::unexpected(pal.error());
            if (*pal)
                return (*pal)->colours;
        }
        if (list.is_discarded() || !list.is_array() || list.empty() || list.size() > 256)
            return core::fail(core::errc::bad_format,
                              core::tr("picture.palette_file_list_1_256", {path.generic_string()}));
        content::palette pal{};
        for (std::size_t i = 0; i < list.size(); ++i) {
            const auto& c = list[i];
            if (!c.is_array() || c.size() != 3 || !std::ranges::all_of(c, [](const json& v) {
                    return v.is_number_integer() && v.get<long long>() >= 0 &&
                           v.get<long long>() <= 255;
                }))
                return core::fail(core::errc::bad_format,
                                  core::tr("picture.colour_not_red_green_blue",
                                           {path.generic_string(), std::to_string(i)}));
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
                          core::tr("picture.gives_no_palette_name_palette",
                                   {path.generic_string(), kind_words(kind_of(*image))}));
    return *image->pal;
}

namespace {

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
/// (in proportion to how much of each it covers), across and then down. Making a picture larger by
/// a whole number of times repeats its pixels; by any other ratio the new pixels where two old ones
/// meet are the average of both.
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

namespace {

/// Writes `result` as the PNG `out`.
core::result<void> write_picture(const content::image& result, const fs::path& out) {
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
    // (Written beside the picture and moved over it, so that a write that fails leaves nothing new,
    // and a picture made in place is never half of one; the old picture's permissions go to the new
    // one where they can. Where the part file cannot be made, in a folder that cannot be written
    // to, the picture is written directly if it can be: nothing else is left beside it.)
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
        return core::fail(core::errc::io,
                          core::tr("picture.cannot_written", {out.generic_string()}));
    return {};
}

} // namespace

core::result<std::string> convert_picture(const fs::path& in, const fs::path& out,
                                          const picture_options& options) {
    const bool on_palette = !options.palette.empty();
    const auto pal = on_palette ? read_palette(options.palette)
                                : core::result<content::palette>(content::palette{});
    if (!pal)
        return std::unexpected(pal.error());
    const auto source = read_picture(in);
    if (!source)
        return std::unexpected(source.error());
    if (!source->valid() || source->width <= 0 || source->height <= 0)
        return core::fail(core::errc::bad_format, core::tr("picture.empty", {in.generic_string()}));

    // The entries a pixel may take.
    std::vector<int> allowed;
    for (const auto& [first, last] : options.entries)
        for (int i = std::max(first, 1); i <= last && i < 256; ++i)
            if (std::ranges::find(allowed, i) == allowed.end())
                allowed.push_back(i);
    if (allowed.empty())
        return core::fail(core::errc::invalid, core::tr("picture.entries_names_no_entry_from"));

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

    if (!on_palette) {
        content::image result;
        result.width = width, result.height = height;
        result.format = content::pixel_format::rgba8;
        const std::uint8_t solid = options.pad == picture_pad::black ? 255 : 0;
        for (int i = 0; i < width * height; ++i)
            result.pixels.insert(result.pixels.end(), {0, 0, 0, solid});
        for (int y = 0; y < inner_height; ++y)
            for (int x = 0; x < inner_width; ++x) {
                const float* p = inner.at(x, y);
                auto* to = &result.pixels[(static_cast<std::size_t>(top + y) *
                                               static_cast<std::size_t>(width) +
                                           static_cast<std::size_t>(left + x)) *
                                          4];
                const auto byte = [](float v) {
                    return static_cast<std::uint8_t>(std::clamp(std::lround(v), 0l, 255l));
                };
                for (int c = 0; c < 3; ++c)
                    to[c] = p[3] > 0 ? byte(p[c] / p[3]) : std::uint8_t{0};
                to[3] = byte(p[3] * 255.f);
            }
        if (auto ok = write_picture(result, out); !ok)
            return std::unexpected(ok.error());
        return core::tr("picture.wrote_in_full_colour",
                        {out.generic_string(), width, height, kind_words(kind_of(result))});
    }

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

    if (auto ok = write_picture(result, out); !ok)
        return std::unexpected(ok.error());

    char error_text[32];
    std::snprintf(error_text, sizeof error_text, "%.1f",
                  opaque == 0 ? 0.0 : error_sum / static_cast<double>(opaque));
    return core::tr("picture.wrote_by_palette_picture_on",
                    {out.generic_string(), width, height, options.palette.generic_string(),
                     used.size(), allowed.size(), std::string_view(error_text)});
}

// ------------------------------------------------------------------------ the pack's pictures

std::optional<menu_background> menu_background_of(const fs::path& dir) {
    std::ifstream in(dir / "menus.json", std::ios::binary);
    if (!in)
        return std::nullopt;
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto found = games::supply::menu_background_in(text);
    if (!found)
        return std::nullopt;
    return menu_background{found->path, found->said_by};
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
        return core::fail(core::errc::not_found,
                          core::tr("picture.not_directory", {dir.generic_string()}));
    const auto files = picture_files(dir);

    // The palette that is the pack's: that of the picture named, else the one the pack's colours
    // file states, else that of the menu's background, else that of the first palette picture.
    std::string reference_path, said_by;
    std::optional<games::supply::game_palette> stated; // (that of the pack's colours file)
    if (!reference.empty()) {
        reference_path = reference.is_absolute() || fs::exists(reference, error)
                             ? reference.generic_string()
                             : (dir / reference).generic_string();
        said_by = "--reference";
    } else if (fs::exists(dir / games::supply::colours_file, error)) {
        auto pal = palette_of_pack(dir);
        if (!pal)
            return std::unexpected(pal.error());
        stated = std::move(*pal);
    } else if (const auto background = menu_background_of(dir)) {
        reference_path = (dir / background->path).generic_string();
        said_by = background->said_by;
    }
    std::vector<std::pair<std::string, core::result<content::image>>> pictures;
    for (const auto& file : files)
        pictures.emplace_back(file, read_picture(dir / file));
    std::optional<content::palette> wanted;
    std::string shown_reference;
    if (stated) {
        wanted = stated->colours;
        shown_reference = games::supply::colours_file;
        said_by = core::tr("picture.packs_colours_file");
    } else if (!reference_path.empty()) {
        const auto given = read_picture(reference_path);
        if (!given)
            return core::fail(given.error().code,
                              core::tr("picture.reference_picture", {given.error().message}));
        if (!given->pal)
            return core::fail(core::errc::invalid,
                              core::tr("picture.reference_picture_gives_no_palette",
                                       {reference_path, kind_words(kind_of(*given)), said_by}));
        wanted = given->pal;
        const std::string root =
            (dir / "").generic_string(); // (one slash, with or without the one typed)
        shown_reference =
            reference_path.starts_with(root) ? reference_path.substr(root.size()) : reference_path;
    } else {
        for (const auto& [file, picture] : pictures)
            if (picture && picture->pal) {
                wanted = picture->pal;
                shown_reference = file;
                said_by = core::tr("picture.first_palette_picture_packs_menus");
                break;
            }
    }
    std::string text;
    if (!wanted)
        return core::tr("picture.no_picture_pack_has_palette");
    text += core::tr("picture.reference_palette", {shown_reference, said_by});
    int same = 0, differ = 0, other = 0;
    for (const auto& [file, picture] : pictures) {
        if (!picture) {
            text += core::tr("picture.cannot_read_2", {file, picture.error().message});
            ++other;
            continue;
        }
        const auto kind = kind_of(*picture);
        if (kind != picture_kind::palette) {
            text += core::tr("picture.not_on_reference_palette", {file, kind_words(kind)});
            ++other;
            continue;
        }
        const auto runs = stated ? games::supply::differing_entries(*picture->pal, *stated)
                                 : differing_entries(*picture->pal, *wanted);
        if (runs.empty()) {
            ++same;
            continue;
        }
        text += core::tr("picture.palette_picture_whose_palette_differs",
                         {file, shown_reference, runs_text(runs)});
        ++differ;
    }
    text += core::tr("picture.pictures_on_reference_palette_another",
                     {std::to_string(pictures.size()), std::to_string(same), std::to_string(differ),
                      std::to_string(other)});
    if (differ > 0)
        text += core::tr("picture.bring_picture_onto_palette_starspeed",
                         {(dir / shown_reference).generic_string()});
    return text;
}

} // namespace starspeed::tools::pack
