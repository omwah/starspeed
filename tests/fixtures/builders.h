#pragma once

// Builders for synthetic files in the original formats.

#include "fixtures/encoders.h"

#include <array>
#include <cstring>
#include <string>

namespace starspeed::fixtures {

inline void put16(bytes& b, std::uint32_t v) {
    b.push_back(static_cast<std::uint8_t>(v));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}
inline void put32(bytes& b, std::uint32_t v) {
    put16(b, v & 0xFFFF);
    put16(b, v >> 16);
}
inline void put_text(bytes& b, const std::string& s, std::size_t field = 0) {
    b.insert(b.end(), s.begin(), s.end());
    if (field > s.size())
        b.insert(b.end(), field - s.size(), 0);
}
inline void pad_even(bytes& b) {
    if (b.size() & 1)
        b.push_back(0xAA); // the pad byte's value is arbitrary in the originals
}

/// A tagged block: tag, length word, body, padded to an even size.
inline void tagged_block(bytes& file, const char* tag, const bytes& body) {
    file.push_back(static_cast<std::uint8_t>(tag[0]));
    file.push_back(static_cast<std::uint8_t>(tag[1]));
    put16(file, static_cast<std::uint32_t>(body.size()));
    file.insert(file.end(), body.begin(), body.end());
    pad_even(file);
}

/// Body of an X0 / X1 block for a picture of palette indices.
inline bytes image_block_body(int w, int h, const bytes& pixels, int max_bits,
                              bool four_bit = false) {
    bytes body;
    put16(body, static_cast<std::uint32_t>(w));
    put16(body, static_cast<std::uint32_t>(h));
    body.push_back(static_cast<std::uint8_t>(max_bits));
    bytes raw = pixels;
    if (four_bit) { // two pixels per byte, low nibble first
        raw.clear();
        for (std::size_t i = 0; i < pixels.size(); i += 2) {
            raw.push_back(static_cast<std::uint8_t>(
                (pixels[i] & 15) | ((i + 1 < pixels.size() ? pixels[i + 1] : 0) << 4)));
        }
    }
    const bytes packed = image_stream_encode(raw, max_bits);
    body.insert(body.end(), packed.begin(), packed.end());
    return body;
}

/// M0 palette block body: colours first..last, six-bit values.
inline bytes palette_block_body(int first, int last,
                                const std::array<std::array<std::uint8_t, 3>, 256>& rgb6) {
    bytes body{static_cast<std::uint8_t>(first), static_cast<std::uint8_t>(last)};
    for (int i = first; i <= last; ++i)
        body.insert(body.end(), rgb6[i].begin(), rgb6[i].end());
    return body;
}

inline bytes identity_remap_body() {
    bytes body{0, 0};
    for (int i = 0; i < 256; ++i)
        body.push_back(static_cast<std::uint8_t>(i));
    return body;
}

/// A .PIC file with a palette and one image.
inline bytes make_pic(int w, int h, const bytes& pixels, int max_bits = 9, bool four_bit = false) {
    std::array<std::array<std::uint8_t, 3>, 256> pal{};
    for (int i = 0; i < 256; ++i)
        pal[i] = {static_cast<std::uint8_t>(i & 63), static_cast<std::uint8_t>((i * 2) & 63), 63};
    bytes f;
    tagged_block(f, "M0", palette_block_body(0, 255, pal));
    tagged_block(f, four_bit ? "X1" : "X0", image_block_body(w, h, pixels, max_bits, four_bit));
    return f;
}

/// A .PAN file: palette, info, optional background, cel table, extra blocks, sprites, control data.
struct pan_spec {
    int bg_type = 0;
    bytes bg_pixels;            // 8x8 when bg_type == 1
    std::vector<bytes> sprites; // each 4x4, 8-bit unless listed in four_bit
    std::vector<bool> four_bit;
    bytes control_paragraphs; // multiple of 16 bytes
};
inline bytes make_pan(const pan_spec& s) {
    bytes f;
    put_text(f, "PANI");
    f.insert(f.end(), {4, 1, 1, 2});
    std::array<std::array<std::uint8_t, 3>, 256> pal{};
    for (int i = 0; i < 128; ++i)
        pal[i] = {static_cast<std::uint8_t>(i % 64), 1, 2};
    tagged_block(f, "M0", palette_block_body(0, 127, pal));
    bytes e1(22, 7);
    tagged_block(f, "E1", e1);
    put16(f, 0), put16(f, 0), put16(f, 319), put16(f, 199), put16(f, 1);
    f.push_back(static_cast<std::uint8_t>(s.bg_type));
    if (s.bg_type == 1) {
        pad_even(f);
        tagged_block(f, "E0", identity_remap_body());
        tagged_block(f, "X0", image_block_body(8, 8, s.bg_pixels, 9));
    } else if (s.bg_type == 2) {
        put16(f, 0x1234);
    }
    for (int i = 0; i < 250; ++i)
        put16(f, i < static_cast<int>(s.sprites.size()) ? 0x6000 + 8 * i : 0);
    pad_even(f); // 500 bytes after an odd offset leaves the next tag odd
    tagged_block(f, "E0", identity_remap_body());
    for (std::size_t i = 0; i < s.sprites.size(); ++i) {
        const bool four = i < s.four_bit.size() && s.four_bit[i];
        tagged_block(f, four ? "X1" : "X0", image_block_body(4, 4, s.sprites[i], 9, four));
    }
    put16(f, static_cast<std::uint32_t>(s.control_paragraphs.size() / 16));
    f.insert(f.end(), s.control_paragraphs.begin(), s.control_paragraphs.end());
    return f;
}

/// A font file with one proportional font ('A'..'C', 1 byte per row) and one empty slot.
inline bytes make_fnt() {
    bytes f;
    put16(f, 2);
    const std::size_t dir_end = 2 + 2 * 2;
    const int span = 3, rows = 3; // height 2 + descender 1
    const std::size_t widths_at = dir_end;
    const std::size_t header_at = widths_at + span;
    const std::size_t glyph_at = header_at + 8;
    put16(f, static_cast<std::uint32_t>(glyph_at));
    put16(f, static_cast<std::uint32_t>(glyph_at + rows * span +
                                        8));         // empty slot header after the glyphs
    f.insert(f.end(), {3, 4, 5});                    // widths of A, B, C
    f.insert(f.end(), {'A', 'C', 1, 0, 2, 1, 1, 0}); // header
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < span; ++c)
            f.push_back(static_cast<std::uint8_t>(0x80 >> c | r));
    }
    f.insert(f.end(), 8, 0); // empty slot header
    return f;
}

/// A .CAT catalog with members "A.PAL" and "B.PAL".
inline bytes make_cat() {
    bytes f;
    put16(f, 2);
    const std::string a = "aaaa", b = "bbbbbb";
    const std::uint32_t data_at = 2 + 24 * 2;
    auto entry = [&](const char* name, std::size_t size, std::size_t offset) {
        put_text(f, name, 12);
        put32(f, 0xDEADBEEF);
        put32(f, static_cast<std::uint32_t>(size));
        put32(f, static_cast<std::uint32_t>(offset));
    };
    entry("A.PAL", a.size(), data_at);
    entry("B.PAL", b.size(), data_at + a.size());
    put_text(f, a), put_text(f, b);
    return f;
}

/// A packed data file: header then LZEXE-style stream.
inline bytes make_packed_file(const bytes& content, bool packed = true) {
    bytes f;
    if (!packed) {
        put16(f, static_cast<std::uint32_t>(content.size())),
            put16(f, static_cast<std::uint32_t>(content.size())), put16(f, 0);
        f.insert(f.end(), content.begin(), content.end());
        return f;
    }
    const bytes stream = lzexe_encode(content);
    put16(f, static_cast<std::uint32_t>(content.size()));
    put16(f, static_cast<std::uint32_t>(stream.size()));
    put16(f, 16); // the original loader's in-place offset; only its presence matters here
    f.insert(f.end(), stream.begin(), stream.end());
    return f;
}

/// A model catalog with one object of two details: a triangle with one face (so its drawing list is
/// found through the face table), three edges and a polygon command of colour 7. The face's normal
/// points along -z.
inline bytes make_model_catalog() {
    bytes d;
    auto w16 = [&](int v) { put16(d, static_cast<std::uint32_t>(v)); };
    w16(1);               // one object
    w16(4);               // its detail table is at 4
    w16(100), w16(12);    // near detail, model at 12
    w16(0x8001), w16(12); // far detail uses the same model
    // model at 12
    w16(50);                              // radius
    w16(1);                               // one part
    w16(3);                               // three vertices
    w16(1);                               // one face
    w16(0), w16(0), w16(-32), put32(d, static_cast<std::uint32_t>(-1000)); // normal, plane constant
    d.insert(d.end(), {3, 0, 1, 2});      // the face needs vertices 0, 1, 2
    w16(10), w16(0), w16(0);
    w16(0), w16(10), w16(0);
    w16(-10), w16(-10), w16(0);
    w16(3); // three edges
    w16(0 | 1 << 8), w16(1 | 2 << 8), w16(2 | 0 << 8);
    const int table = static_cast<int>(d.size());
    w16(table + 2); // the face's list is right after the table
    d.insert(d.end(), {3, 0, 1, 2, 7, 0xFF});
    return d;
}

/// A plain MZ executable. `module` is the load module; `relocs` are (offset, segment) pairs,
/// as stored in the file. `tail` is appended after the module (like Lightspeed's extra block).
inline bytes make_mz(const bytes& module,
                     const std::vector<std::pair<std::uint16_t, std::uint16_t>>& relocs,
                     std::uint16_t cs, std::uint16_t ip, std::uint16_t ss, std::uint16_t sp,
                     const bytes& tail = {}) {
    bytes f;
    const std::size_t reloc_at = 0x1C;
    const std::size_t header = (reloc_at + 4 * relocs.size() + 15) / 16 * 16;
    const std::size_t image = header + module.size();
    put_text(f, "MZ");
    put16(f, image % 512);
    put16(f, static_cast<std::uint32_t>((image + 511) / 512));
    put16(f, static_cast<std::uint32_t>(relocs.size()));
    put16(f, static_cast<std::uint32_t>(header / 16));
    put16(f, 3);      // min alloc
    put16(f, 0xFFFF); // max alloc
    put16(f, ss), put16(f, sp), put16(f, 0), put16(f, ip), put16(f, cs);
    put16(f, static_cast<std::uint32_t>(reloc_at));
    put16(f, 0);
    for (auto [off, seg] : relocs)
        put16(f, off), put16(f, seg);
    f.resize(header, 0);
    f.insert(f.end(), module.begin(), module.end());
    f.insert(f.end(), tail.begin(), tail.end());
    return f;
}

/// An LZEXE 0.91-packed executable around `module`. `relocs` are (segment, offset) pairs
/// with offset < 16 (the packer stores positions in normalised form).
inline bytes make_lzexe(const bytes& module,
                        const std::vector<std::pair<std::uint16_t, std::uint16_t>>& relocs,
                        std::uint16_t cs, std::uint16_t ip, std::uint16_t ss, std::uint16_t sp) {
    bytes stream = lzexe_encode(module);
    while (stream.size() % 16)
        stream.push_back(0);
    const std::size_t header = 0x20; // 2 paragraphs
    const std::size_t stub = header + stream.size();
    bytes f;
    put_text(f, "MZ");
    put16(f, 0), put16(f, 0), put16(f, 0);
    put16(f, static_cast<std::uint32_t>(header / 16));
    put16(f, 0), put16(f, 0xFFFF);
    put16(f, 0), put16(f, 0), put16(f, 0), put16(f, 0);
    put16(f,
          static_cast<std::uint32_t>(stream.size() / 16)); // packed CS: the stub follows the stream
    put16(f, 0x1C);
    put16(f, 0);
    put_text(f, "LZ91");
    f.resize(header, 0);
    f.insert(f.end(), stream.begin(), stream.end());
    // Stub: the original IP, CS, SP, SS, then filler up to the relocation table at +0x158.
    put16(f, ip), put16(f, cs), put16(f, sp), put16(f, ss);
    f.resize(stub + 0x158, 0);
    // Relocations as byte deltas between paragraph-normalised positions.
    std::uint32_t seg = 0, off = 0;
    for (auto [rseg, roff] : relocs) {
        const std::uint32_t lin = rseg * 16u + roff;
        const std::uint32_t cur = seg * 16u + off;
        std::uint32_t delta = lin - cur;
        while (delta > 0xFFFF) { // skip 0xFFF paragraphs at a time
            f.push_back(0), put16(f, 0);
            seg += 0xFFF;
            delta = lin - (seg * 16u + off);
        }
        if (delta >= 1 && delta <= 255) {
            f.push_back(static_cast<std::uint8_t>(delta));
        } else {
            f.push_back(0), put16(f, delta);
        }
        seg = rseg, off = roff;
    }
    f.push_back(0), put16(f, 1); // end of relocations
    return f;
}

} // namespace starspeed::fixtures
