#include "wide/formats/aseprite_read.h"

#include "core/words.h"
#include "wide/formats/aseprite_impl.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <lodepng.h>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::formats {

namespace {

core::error bad(const std::string& why) {
    return core::error{core::errc::invalid, why};
}

/// Reads little-endian values from bytes `at` to `end` of the file, never past `end`: a read
/// that would go past it gives 0 and leaves `ok` false.
struct cursor {
    const std::uint8_t* data = nullptr;
    std::size_t at = 0, end = 0;
    bool ok = true;

    std::uint32_t take(std::size_t n) {
        if (!ok || end - at < n) {
            ok = false;
            return 0;
        }
        std::uint32_t v = 0;
        for (std::size_t i = 0; i < n; ++i)
            v |= static_cast<std::uint32_t>(data[at + i]) << (8 * i);
        at += n;
        return v;
    }
    unsigned u8() { return take(1); }
    unsigned u16() { return take(2); }
    std::uint32_t u32() { return take(4); }
    void skip(std::size_t n) {
        if (!ok || end - at < n)
            ok = false;
        else
            at += n;
    }
    /// An Aseprite string: its length, then its bytes.
    std::string text() {
        const std::size_t n = u16();
        if (!ok || end - at < n) {
            ok = false;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(data + at), n);
        at += n;
        return s;
    }
    /// Whether every read was inside and the reads came to the end exactly.
    bool whole() const { return ok && at == end; }
};

/// Writes little-endian values.
struct writer {
    std::vector<std::uint8_t> out;
    /// `v` in `n` bytes (at most 4).
    void put(std::uint32_t v, int n) {
        for (int i = 0; i < n; ++i)
            out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    }
    void zeros(std::size_t n) { out.insert(out.end(), n, 0); }
    void bytes(const std::uint8_t* from, std::size_t n) { out.insert(out.end(), from, from + n); }
    void patch(std::size_t at, std::uint32_t v, int n) {
        for (int i = 0; i < n; ++i)
            out[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i));
    }
    /// Starts a chunk of `type`: where its size is to be written.
    std::size_t chunk(unsigned type) {
        const std::size_t at = out.size();
        put(0, 4);
        put(type, 2);
        return at;
    }
    void end_chunk(std::size_t at) { patch(at, static_cast<std::uint32_t>(out.size() - at), 4); }
};

constexpr unsigned header_bytes = 128;
constexpr unsigned frame_header_bytes = 16;
constexpr unsigned file_magic = 0xA5E0, frame_magic = 0xF1FA;
constexpr unsigned old_palette = 0x0004, layer_chunk = 0x2004, cel_chunk = 0x2005,
                   tags_chunk = 0x2018, palette_chunk = 0x2019, slice_chunk = 0x2022;
constexpr std::uint32_t layer_uuids = 4; // (a flag of the header: each layer has a UUID)
// (The flags of a layer the reader knows; the others are not handed on, so that the reader's
// enumeration only ever holds its own values.)
constexpr unsigned known_layer_flags = 0x7F;
constexpr int most_layers = 64, most_tags = 255, most_slice_keys = 128, most_colours = 256;

/// What the walk found, and the file made plain for cute_aseprite.h: the header with a canvas of
/// one pixel (so that the reader composes no frames of colour, which are not used: the frames are
/// composed of indices here), only the chunks used, their cels raw (the walk has inflated them),
/// and the layers without UUIDs.
struct walked {
    std::vector<std::uint8_t> plain;
    int width = 0, height = 0, frames = 0;
    bool full_colour = false;
    std::vector<unsigned> blends; ///< each layer's blend mode (0: normal)
};

/// Walks `file`: every frame and chunk inside the file, every chunk that is read whole and no more,
/// the cels' layers and links good, sizes within `limits`.
core::result<walked> walk(std::span<const std::uint8_t> file, const aseprite_limits& limits) {
    if (file.size() > limits.bytes)
        return std::unexpected(
            bad(core::tr("aseprite_read.larger_than_bytes", {std::to_string(limits.bytes)})));
    cursor c{file.data(), 0, file.size()};
    const std::uint32_t size = c.u32();
    if (c.u16() != file_magic || !c.ok)
        return std::unexpected(bad(core::tr("aseprite_read.not_aseprite_file")));
    if (file.size() < header_bytes || size > file.size())
        return std::unexpected(bad(core::tr("aseprite_read.cut_short_header_says_bytes",
                                            {std::to_string(size), std::to_string(file.size())})));
    if (size < file.size())
        return std::unexpected(
            bad(core::tr("aseprite_read.has_bytes_after_end_header",
                         {std::to_string(file.size() - size), std::to_string(size)})));
    walked out;
    out.frames = static_cast<int>(c.u16());
    out.width = static_cast<int>(c.u16());
    out.height = static_cast<int>(c.u16());
    const unsigned depth = c.u16();
    const std::uint32_t flags = c.u32();
    if (depth == 16)
        return std::unexpected(bad(core::tr("aseprite_read.grey_sprite_must_indexed_colour")));
    if (depth != 8 && depth != 32)
        return std::unexpected(
            bad(core::tr("aseprite_read.has_bits_pixel_sprite_must", {std::to_string(depth)})));
    out.full_colour = depth == 32;
    const std::size_t pixel_bytes = depth / 8;
    if (out.frames < 1 || out.frames > limits.frames)
        return std::unexpected(
            bad(core::tr("aseprite_read.has_frames_from_1_read",
                         {std::to_string(out.frames), std::to_string(limits.frames)})));
    if (out.width < 1 || out.height < 1 || out.width > limits.side || out.height > limits.side)
        return std::unexpected(bad(core::tr(
            "aseprite_read.from_1_either_way_read",
            {std::to_string(out.width), std::to_string(out.height), std::to_string(limits.side)})));
    if (static_cast<std::uint64_t>(out.frames) * static_cast<std::uint64_t>(out.width) *
            static_cast<std::uint64_t>(out.height) >
        limits.pixels)
        return std::unexpected(
            bad(core::tr("aseprite_read.has_frames_which_come_more",
                         {std::to_string(out.frames), std::to_string(out.width),
                          std::to_string(out.height), std::to_string(limits.pixels)})));

    writer w;
    w.bytes(file.data(), header_bytes);
    w.patch(8, 1, 2); // (a canvas of one pixel: see `walked`)
    w.patch(10, 1, 2);
    w.patch(14, flags & ~layer_uuids, 4); // (the UUIDs are not written)
    c.at = header_bytes;

    int layers = 0, last_level = -1;
    bool tags_given = false;
    int slice_keys = 0;
    std::uint64_t cel_pixels = 0;
    // (Each frame's cels: their layer, and whether the cel is linked.)
    std::vector<std::map<int, bool>> cels_of(static_cast<std::size_t>(out.frames));

    for (int i = 0; i < out.frames; ++i) {
        const std::string frame_words = "frame " + std::to_string(i);
        const std::size_t frame_start = c.at;
        const std::uint32_t frame_size = c.u32();
        const unsigned magic = c.u16();
        const unsigned old_count = c.u16();
        const unsigned duration = c.u16();
        c.skip(2);
        const std::uint32_t new_count = c.u32();
        if (!c.ok)
            return std::unexpected(
                bad(core::tr("aseprite_read.cut_short_not_there", {frame_words})));
        if (magic != frame_magic || frame_size < frame_header_bytes ||
            frame_size > file.size() - frame_start)
            return std::unexpected(
                bad(core::tr("aseprite_read.not_where_file_says_runs", {frame_words})));
        const std::size_t frame_end = frame_start + frame_size;
        const std::uint32_t count = new_count != 0 ? new_count : old_count;
        if (count > (frame_size - frame_header_bytes) / 6)
            return std::unexpected(
                bad(core::tr("aseprite_read.says_has_chunks_more_than",
                             {frame_words, std::to_string(count), std::to_string(frame_size)})));
        const std::size_t plain_frame = w.out.size();
        w.put(0, 4);
        w.put(frame_magic, 2);
        w.put(0, 2);
        w.put(duration, 2);
        w.put(0, 2);
        w.put(0, 4);
        std::uint32_t written = 0;
        int cels = 0;

        for (std::uint32_t j = 0; j < count; ++j) {
            const std::size_t chunk_start = c.at;
            const std::uint32_t chunk_size = c.u32();
            const unsigned type = c.u16();
            if (!c.ok || chunk_size < 6 || chunk_size > frame_end - chunk_start)
                return std::unexpected(bad(core::tr("aseprite_read.chunk_runs_past_frame_file",
                                                    {frame_words, std::to_string(j)})));
            cursor k{file.data(), chunk_start + 6, chunk_start + chunk_size};
            const std::string where = frame_words + ", chunk " + std::to_string(j);
            const auto spoilt = [&](const std::string& what) {
                return std::unexpected(
                    bad(core::tr("aseprite_read.not_size_chunk_says_spoilt", {where, what})));
            };
            switch (type) {
            case old_palette: {
                const unsigned packets = k.u16();
                // (Aseprite writes one run; the reader takes each run's start as an entry,
                // where the format counts it on from the last run, so more are refused.)
                if (packets > 1)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.old_palette_more_than_one", {where})));
                for (unsigned p = 0; p < packets && k.ok; ++p) {
                    const unsigned skip = k.u8();
                    unsigned n = k.u8();
                    n = n == 0 ? 256 : n;
                    if (skip + n > most_colours)
                        return std::unexpected(
                            bad(core::tr("aseprite_read.palette_has_more_than_256", {where})));
                    k.skip(3 * static_cast<std::size_t>(n));
                }
                if (!k.whole())
                    return spoilt(core::tr("aseprite_read.palette"));
                w.bytes(file.data() + chunk_start, chunk_size);
                ++written;
                break;
            }
            case layer_chunk: {
                const unsigned layer_flags = k.u16();
                const unsigned layer_type = k.u16();
                const unsigned level = k.u16();
                const unsigned default_w = k.u16(), default_h = k.u16();
                const unsigned blend = k.u16();
                const unsigned opacity = k.u8();
                k.skip(3);
                const std::string name = k.text();
                if (layer_type == 2)
                    return std::unexpected(bad(core::tr(
                        "aseprite_read.layer_tilemap_sprites_layers_pixels", {where, name})));
                if (layer_type > 2)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.layer_kind_not_read",
                                     {where, name, std::to_string(layer_type)})));
                if ((flags & layer_uuids) != 0)
                    k.skip(16);
                if (!k.whole())
                    return spoilt(core::tr("aseprite_read.layer"));
                if (layers >= most_layers)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.file_has_more_than_64", {where})));
                if (static_cast<int>(level) > last_level + 1)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.layer_inside_no_group_file", {where, name})));
                last_level = static_cast<int>(level);
                out.blends.push_back(blend);
                ++layers;
                const std::size_t at = w.chunk(layer_chunk);
                for (const unsigned v : {layer_flags & known_layer_flags, layer_type, level,
                                         default_w, default_h, blend})
                    w.put(v, 2);
                w.put(opacity, 1);
                w.zeros(3);
                w.put(static_cast<std::uint32_t>(name.size()), 2);
                w.bytes(reinterpret_cast<const std::uint8_t*>(name.data()), name.size());
                w.end_chunk(at);
                ++written;
                break;
            }
            case cel_chunk: {
                const unsigned layer = k.u16();
                const unsigned x = k.u16(), y = k.u16();
                const unsigned opacity = k.u8();
                const unsigned cel_type = k.u16();
                k.skip(7);
                if (!k.ok)
                    return spoilt(core::tr("aseprite_read.cel"));
                if (static_cast<int>(layer) >= layers)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.cel_layer_file_has_layers",
                                     {where, std::to_string(layer), std::to_string(layers)})));
                if (cels >= most_layers)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.frame_has_more_than_64", {where})));
                auto& here = cels_of[static_cast<std::size_t>(i)];
                if (here.contains(static_cast<int>(layer)))
                    return std::unexpected(bad(core::tr("aseprite_read.frame_has_two_cels_layer",
                                                        {where, std::to_string(layer)})));
                ++cels;
                here[static_cast<int>(layer)] = cel_type == 1;
                const auto head = [&](unsigned kind) {
                    const std::size_t at = w.chunk(cel_chunk);
                    w.put(layer, 2);
                    w.put(x, 2);
                    w.put(y, 2);
                    w.put(opacity, 1);
                    w.put(kind, 2);
                    w.zeros(7);
                    return at;
                };
                if (cel_type == 1) {
                    const unsigned to = k.u16();
                    if (!k.whole())
                        return spoilt(core::tr("aseprite_read.linked_cel"));
                    if (static_cast<int>(to) >= i)
                        return std::unexpected(
                            bad(core::tr("aseprite_read.cel_linked_frame_which_not",
                                         {where, std::to_string(to)})));
                    // (A link is to the cel that holds the pixels, as Aseprite writes them: a
                    // chain of links would be followed hop by hop, for every frame.)
                    const auto& there = cels_of[to];
                    const auto target = there.find(static_cast<int>(layer));
                    if (target == there.end())
                        return std::unexpected(
                            bad(core::tr("aseprite_read.cel_layer_linked_frame_which",
                                         {where, std::to_string(layer), std::to_string(to)})));
                    if (target->second)
                        return std::unexpected(
                            bad(core::tr("aseprite_read.cel_layer_linked_frame_whose",
                                         {where, std::to_string(layer), std::to_string(to)})));
                    const std::size_t at = head(1);
                    w.put(to, 2);
                    w.end_chunk(at);
                    ++written;
                    break;
                }
                if (cel_type == 3)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.cel_tilemap_sprites_cels_pixels", {where})));
                if (cel_type != 0 && cel_type != 2)
                    return std::unexpected(bad(core::tr("aseprite_read.cel_kind_not_read",
                                                        {where, std::to_string(cel_type)})));
                const unsigned cw = k.u16(), ch = k.u16();
                if (!k.ok)
                    return spoilt(core::tr("aseprite_read.cel"));
                if (cw == 0 || ch == 0)
                    return std::unexpected(bad(core::tr("aseprite_read.cel_has_no_size", {where})));
                cel_pixels += static_cast<std::uint64_t>(cw) * ch;
                const std::uint64_t n = static_cast<std::uint64_t>(cw) * ch * pixel_bytes;
                if (cel_pixels > limits.pixels)
                    return std::unexpected(bad(core::tr("aseprite_read.cels_come_more_than_pixels",
                                                        {where, std::to_string(limits.pixels)})));
                const std::size_t at = head(0);
                w.put(cw, 2);
                w.put(ch, 2);
                if (cel_type == 0) {
                    if (k.end - k.at != n)
                        return spoilt(core::tr("aseprite_read.cels_pixels"));
                    w.bytes(file.data() + k.at, static_cast<std::size_t>(n));
                } else {
                    // (Inflated here, not by cute_aseprite.h, with a cap on what it comes to.)
                    LodePNGDecompressSettings settings = lodepng_default_decompress_settings;
                    settings.max_output_size = static_cast<std::size_t>(n);
                    std::vector<unsigned char> pixels;
                    const unsigned error =
                        lodepng::decompress(pixels, file.data() + k.at, k.end - k.at, settings);
                    if (pixels.size() > n || error == 109) // (lodepng's: past the most asked)
                        return std::unexpected(
                            bad(core::tr("aseprite_read.cels_compressed_pixels_come_more",
                                         {where, std::to_string(cw), std::to_string(ch)})));
                    if (error)
                        return std::unexpected(
                            bad(core::tr("aseprite_read.cels_compressed_pixels_cannot_read",
                                         {where, std::string(lodepng_error_text(error))})));
                    if (pixels.size() != n)
                        return std::unexpected(
                            bad(core::tr("aseprite_read.cel_has_pixels",
                                         {where, std::to_string(cw), std::to_string(ch),
                                          std::to_string(pixels.size() / pixel_bytes)})));
                    w.bytes(pixels.data(), pixels.size());
                }
                w.end_chunk(at);
                ++written;
                break;
            }
            case tags_chunk: {
                const unsigned n = k.u16();
                k.skip(8);
                bool ways_known = true;
                for (unsigned t = 0; t < n && k.ok; ++t) {
                    k.skip(4);
                    ways_known = ways_known && k.u8() <= 3;
                    k.skip(12);
                    k.text();
                }
                if (!k.whole())
                    return spoilt(core::tr("aseprite_read.tags"));
                if (!ways_known)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.tag_goes_way_not_read", {where})));
                if (n > most_tags)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.file_has_more_than_255", {where})));
                if (tags_given)
                    return std::unexpected(
                        bad(core::tr("aseprite_read.tags_given_twice", {where})));
                tags_given = true;
                w.bytes(file.data() + chunk_start, chunk_size);
                ++written;
                break;
            }
            case palette_chunk: {
                const std::uint32_t n = k.u32();
                const std::uint32_t first = k.u32(), last = k.u32();
                k.skip(8);
                if (!k.ok)
                    return spoilt(core::tr("aseprite_read.palette"));
                if (n < 1 || n > most_colours || first > last || last >= n)
                    return std::unexpected(bad(core::tr(
                        "aseprite_read.palette_has_entries_from_indexed",
                        {where, std::to_string(n), std::to_string(first), std::to_string(last)})));
                for (std::uint32_t e = first; e <= last && k.ok; ++e) {
                    const unsigned entry_flags = k.u16();
                    if ((entry_flags & ~1u) != 0)
                        return std::unexpected(
                            bad(core::tr("aseprite_read.palette_entry_has_flags_not",
                                         {where, std::to_string(entry_flags)})));
                    k.skip(4);
                    if ((entry_flags & 1) != 0)
                        k.text();
                }
                if (!k.whole())
                    return spoilt(core::tr("aseprite_read.palette"));
                w.bytes(file.data() + chunk_start, chunk_size);
                ++written;
                break;
            }
            case slice_chunk: {
                const std::uint32_t keys = k.u32();
                const std::uint32_t slice_flags = k.u32();
                k.skip(4);
                k.text();
                const std::uint64_t key_bytes =
                    20 + ((slice_flags & 1) != 0 ? 16 : 0) + ((slice_flags & 2) != 0 ? 8 : 0);
                if (!k.ok || static_cast<std::uint64_t>(k.end - k.at) != keys * key_bytes)
                    return spoilt(core::tr("aseprite_read.slice"));
                if (keys > static_cast<std::uint32_t>(most_slice_keys - slice_keys))
                    return std::unexpected(
                        bad(core::tr("aseprite_read.slices_have_more_than_128", {where})));
                slice_keys += static_cast<int>(keys);
                w.bytes(file.data() + chunk_start, chunk_size);
                ++written;
                break;
            }
            default: // (not used: left out)
                break;
            }
            c.at = chunk_start + chunk_size;
        }
        if (c.at != frame_end)
            return std::unexpected(
                bad(core::tr("aseprite_read.chunks_do_not_fill_file", {frame_words})));
        w.patch(plain_frame, static_cast<std::uint32_t>(w.out.size() - plain_frame), 4);
        w.patch(plain_frame + 6, written < 0xFFFF ? written : 0xFFFF, 2);
        w.patch(plain_frame + 12, written, 4);
    }
    if (c.at != file.size())
        return std::unexpected(bad(core::tr("aseprite_read.has_bytes_after_last_frame")));
    w.patch(0, static_cast<std::uint32_t>(w.out.size()), 4);
    out.plain = std::move(w.out);
    return out;
}

/// The cel of `layer` in `frame`, its link followed (the walk has checked that a link leads to a
/// cel of the layer in an earlier frame that is not linked itself).
const ase_cel_t* cel_of(const ase_t& ase, int frame, const ase_layer_t* layer) {
    for (int hops = 0; hops < 2 && frame >= 0 && frame < ase.frame_count; ++hops) {
        const ase_frame_t& f = ase.frames[frame];
        const ase_cel_t* found = nullptr;
        for (int i = 0; i < f.cel_count && i < CUTE_ASEPRITE_MAX_LAYERS; ++i)
            if (f.cels[i].layer == layer)
                found = &f.cels[i];
        if (!found || !found->is_linked)
            return found;
        frame = found->linked_frame_index;
    }
    return nullptr;
}

/// Blends the colour `s` (RGBA), its alpha times `opacity`, over `d`.
void lay_over(const std::uint8_t* s, float opacity, std::uint8_t* d) {
    const float sa = static_cast<float>(s[3]) / 255.0f * opacity;
    if (sa <= 0)
        return;
    const float da = static_cast<float>(d[3]) / 255.0f;
    const float a = sa + da * (1 - sa);
    for (int k = 0; k < 3; ++k)
        d[k] = static_cast<std::uint8_t>(
            (static_cast<float>(s[k]) * sa + static_cast<float>(d[k]) * da * (1 - sa)) / a + 0.5f);
    d[3] = static_cast<std::uint8_t>(a * 255.0f + 0.5f);
}

/// The part of `cel` that lies on a canvas `width` by `height`: its first and last-but-one
/// columns and rows, of the cel's own pixels (empty where none does).
struct on_canvas {
    int x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    std::uint64_t area() const {
        return x1 > x0 && y1 > y0
                   ? static_cast<std::uint64_t>(x1 - x0) * static_cast<std::uint64_t>(y1 - y0)
                   : 0;
    }
};
on_canvas clipped(const ase_cel_t& cel, int width, int height) {
    on_canvas c;
    c.x0 = std::max(0, -cel.x), c.x1 = std::min(cel.w, width - cel.x);
    c.y0 = std::max(0, -cel.y), c.y1 = std::min(cel.h, height - cel.y);
    return c;
}

} // namespace

core::result<aseprite_file> decode_aseprite(std::span<const std::uint8_t> file,
                                            const aseprite_limits& limits) {
    auto walked_file = walk(file, limits);
    if (!walked_file)
        return std::unexpected(walked_file.error());
    const auto& plain = walked_file->plain;
    detail::aseprite_arena arena;
    arena.cap = sizeof(ase_t) +
                static_cast<std::size_t>(walked_file->frames) * (sizeof(ase_frame_t) + 64) +
                2 * plain.size() + (1u << 20);
    const ase_t* read =
        detail::read_with_cute_aseprite(plain.data(), static_cast<int>(plain.size()), arena);
    if (!read)
        return std::unexpected(bad(core::tr("aseprite_read.cannot_read_reader_stopped_something")));
    const ase_t& ase = *read;

    aseprite_file out;
    out.width = walked_file->width, out.height = walked_file->height;
    out.full_colour = walked_file->full_colour;
    out.transparent = ase.transparent_palette_entry_index;
    out.colours = ase.palette.entry_count;
    if (out.colours < 1 && !out.full_colour)
        return std::unexpected(bad(core::tr("aseprite_read.has_no_palette")));
    if (out.colours > most_colours)
        return std::unexpected(bad(core::tr("aseprite_read.has_palette_more_than_256")));
    for (int i = 0; i < out.colours; ++i) {
        const auto& colour = ase.palette.entries[i].color;
        out.pal.colors[static_cast<std::size_t>(i)] = {colour.r, colour.g, colour.b};
    }
    for (int i = 0; i < ase.layer_count; ++i) {
        const ase_layer_t& layer = ase.layers[i];
        aseprite_layer l;
        l.name = layer.name ? layer.name : "";
        l.group = layer.type == ASE_LAYER_TYPE_GROUP;
        l.drawn =
            layer.type == ASE_LAYER_TYPE_NORMAL && (layer.flags & ASE_LAYER_FLAGS_REFERENCE) == 0;
        for (const ase_layer_t* p = &layer; p && l.drawn; p = p->parent)
            l.drawn = (p->flags & ASE_LAYER_FLAGS_VISIBLE) != 0;
        if (out.full_colour && l.drawn && walked_file->blends[static_cast<std::size_t>(i)] != 0)
            return std::unexpected(
                bad(core::tr("aseprite_read.layer_blended_another_mode_than", {l.name})));
        out.layers.push_back(std::move(l));
    }
    // What composing the frames comes to, told before any is composed: each drawn layer's cel of
    // each frame, the part of it on the canvas.
    std::uint64_t work = 0;
    for (int f = 0; f < ase.frame_count; ++f)
        for (int l = 0; l < ase.layer_count; ++l)
            if (out.layers[static_cast<std::size_t>(l)].drawn)
                if (const ase_cel_t* cel = cel_of(ase, f, &ase.layers[l]); cel && cel->pixels)
                    work += clipped(*cel, out.width, out.height).area();
    if (work > limits.work)
        return std::unexpected(bad(
            core::tr("aseprite_read.frames_drawn_cels_come_more", {std::to_string(limits.work)})));
    const auto transparent = static_cast<std::uint8_t>(out.transparent);
    for (int f = 0; f < ase.frame_count; ++f) {
        out.durations.push_back(ase.frames[f].duration_milliseconds);
        content::image frame;
        frame.width = out.width, frame.height = out.height;
        frame.pixels.assign(static_cast<std::size_t>(out.width) *
                                static_cast<std::size_t>(out.height) * (out.full_colour ? 4 : 1),
                            out.full_colour ? std::uint8_t{0} : transparent);
        if (out.full_colour)
            frame.format = content::pixel_format::rgba8;
        for (int l = 0; l < ase.layer_count; ++l) {
            if (!out.layers[static_cast<std::size_t>(l)].drawn)
                continue;
            const ase_cel_t* cel = cel_of(ase, f, &ase.layers[l]);
            if (!cel || !cel->pixels || cel->w <= 0 || cel->h <= 0)
                continue;
            const auto* pixels = static_cast<const std::uint8_t*>(cel->pixels);
            const auto part = clipped(*cel, out.width, out.height);
            for (int sy = part.y0; sy < part.y1; ++sy)
                for (int sx = part.x0; sx < part.x1; ++sx) {
                    if (out.full_colour) {
                        const auto from =
                            static_cast<std::size_t>(sy) * static_cast<std::size_t>(cel->w) +
                            static_cast<std::size_t>(sx);
                        const auto to = static_cast<std::size_t>(cel->y + sy) *
                                            static_cast<std::size_t>(out.width) +
                                        static_cast<std::size_t>(cel->x + sx);
                        lay_over(pixels + from * 4, cel->opacity * ase.layers[l].opacity,
                                 &frame.pixels[to * 4]);
                        continue;
                    }
                    const std::uint8_t v =
                        pixels[static_cast<std::size_t>(sy) * static_cast<std::size_t>(cel->w) +
                               static_cast<std::size_t>(sx)];
                    if (v == transparent)
                        continue;
                    if (v >= out.colours)
                        return std::unexpected(bad(core::tr(
                            "aseprite_read.frame_has_pixel_entry_which",
                            {std::to_string(f), std::to_string(v), std::to_string(out.colours)})));
                    frame.pixels[static_cast<std::size_t>(cel->y + sy) *
                                     static_cast<std::size_t>(out.width) +
                                 static_cast<std::size_t>(cel->x + sx)] = v;
                }
        }
        out.frames.push_back(std::move(frame));
    }
    for (int t = 0; t < ase.tag_count; ++t) {
        const ase_tag_t& tag = ase.tags[t];
        out.tags.push_back({tag.name ? tag.name : "", tag.from_frame, tag.to_frame,
                            static_cast<int>(tag.loop_animation_direction), tag.repeat});
    }
    // (cute_aseprite.h gives each key as a slice; the keys of one slice share its name.)
    const char* last_name = nullptr;
    for (int s = 0; s < ase.slice_count; ++s) {
        const ase_slice_t& slice = ase.slices[s];
        if (out.slices.empty() || slice.name != last_name)
            out.slices.push_back({slice.name ? slice.name : "", {}});
        last_name = slice.name;
        out.slices.back().keys.push_back({slice.frame_number, slice.origin_x, slice.origin_y,
                                          slice.w, slice.h, slice.has_pivot != 0, slice.pivot_x,
                                          slice.pivot_y});
    }
    return out;
}

} // namespace starspeed::formats
