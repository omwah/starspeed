#include "fixtures/builders.h"
#include "formats/original/bin.h"
#include "formats/original/cat.h"
#include "formats/original/exe.h"
#include "formats/original/fnt.h"
#include "formats/original/lzw.h"
#include "formats/original/packed.h"
#include "formats/original/pan.h"
#include "formats/original/pic.h"

#include <gtest/gtest.h>
#include <random>

using namespace starspeed;
using namespace starspeed::fixtures;
using core::errc;

namespace {
bytes random_bytes(std::size_t n, unsigned seed, int modulo = 256) {
    std::mt19937 rng(seed);
    bytes b(n);
    for (auto& v : b)
        v = static_cast<std::uint8_t>(rng() % static_cast<unsigned>(modulo));
    return b;
}
} // namespace

// ---------------------------------------------------------------- lzw / rle

TEST(rle, expands_runs_and_escaped_marker) {
    EXPECT_EQ(formats::expand_rle(rle_encode({1, 2, 2, 2, 2, 2, 3})), (bytes{1, 2, 2, 2, 2, 2, 3}));
    EXPECT_EQ(formats::expand_rle(bytes{7, 0x90, 4}), (bytes{7, 7, 7, 7})); // 4 in total
    EXPECT_EQ(formats::expand_rle(bytes{7, 0x90, 1}), (bytes{7}));
    EXPECT_EQ(formats::expand_rle(bytes{1, 0x90, 0x00}), (bytes{1, 0x90})); // escaped marker
    EXPECT_EQ(formats::expand_rle(bytes{0x90, 0x00}),
              (bytes{0x90, 0x00})); // the first byte is always literal
    EXPECT_TRUE(formats::expand_rle({}).empty());
}

TEST(rle, round_trips) {
    for (unsigned seed = 0; seed < 20; ++seed) {
        bytes in = random_bytes(500, seed, seed % 2 ? 3 : 256); // low modulo gives long runs
        if (in[0] == 0x90)
            in[0] = 0;
        EXPECT_EQ(formats::expand_rle(rle_encode(in)), in) << "seed " << seed;
    }
    bytes marker(10, 0x90);
    marker.insert(marker.begin(), 1); // a stream cannot start with the escape byte
    EXPECT_EQ(formats::expand_rle(rle_encode(marker)), marker);
}

class lzw_round_trip : public ::testing::TestWithParam<int> {};

TEST_P(lzw_round_trip, restores_the_input) {
    const int bits = GetParam();
    for (std::size_t n : {0u, 1u, 2u, 300u, 5000u, 40000u}) {
        for (int modulo : {2, 7, 256}) {
            const bytes in = random_bytes(n, static_cast<unsigned>(n + modulo), modulo);
            auto out = formats::decode_lzw(lzw_encode(in, bits), bits);
            ASSERT_TRUE(out) << out.error().message;
            // A trailing zero code can come from the final partial byte; the data must be a
            // prefix-exact match.
            ASSERT_GE(out->size(), in.size()) << "n=" << n << " modulo=" << modulo;
            EXPECT_TRUE(std::equal(in.begin(), in.end(), out->begin()))
                << "n=" << n << " modulo=" << modulo;
        }
    }
}
INSTANTIATE_TEST_SUITE_P(widths, lzw_round_trip, ::testing::Values(9, 10, 11, 12));

TEST(lzw, handles_a_run_of_one_byte) {
    // "aaaa..." exercises the case where a code refers to the entry being defined.
    const bytes in(1000, 'a');
    auto out = formats::decode_lzw(lzw_encode(in, 9), 9);
    ASSERT_TRUE(out);
    EXPECT_EQ(bytes(out->begin(), out->begin() + 1000), in);
}

TEST(lzw, rejects_bad_streams) {
    EXPECT_FALSE(formats::decode_lzw({}, 8));
    EXPECT_FALSE(formats::decode_lzw({}, 17));
    // Second code (9 bits) = 300 refers to a string that does not exist yet.
    bit_writer w;
    w.put('x', 9), w.put(300, 9);
    EXPECT_EQ(formats::decode_lzw(w.finish(), 9).error().code, errc::bad_format);
    bit_writer z;
    z.put('x', 9), z.put(256, 9); // 256 is never a valid code
    EXPECT_FALSE(formats::decode_lzw(z.finish(), 9));
}

TEST(lzw, full_image_stream_round_trips) {
    const bytes pixels = random_bytes(2000, 5, 5);
    auto out = formats::decode_lzw_rle(image_stream_encode(pixels, 10), 10);
    ASSERT_TRUE(out);
    ASSERT_GE(out->size(), pixels.size());
    EXPECT_TRUE(std::equal(pixels.begin(), pixels.end(), out->begin()));
}

// ---------------------------------------------------------------------- pic

TEST(pic, decodes_palette_and_image) {
    const bytes px = random_bytes(8 * 6, 1, 200);
    auto pic = formats::parse_pic(make_pic(8, 6, px));
    ASSERT_TRUE(pic) << pic.error().message;
    ASSERT_TRUE(pic->image);
    EXPECT_EQ(pic->image->width, 8);
    EXPECT_EQ(pic->image->height, 6);
    EXPECT_EQ(pic->image->pixels, px);
    ASSERT_TRUE(pic->palette);
    EXPECT_EQ(pic->palette->first, 0);
    EXPECT_EQ(pic->palette->last, 255);
    // Colour 5 was written as (5, 10, 63) in six-bit values.
    EXPECT_EQ(pic->palette->colors.colors[5], content::palette::from_vga6(5, 10, 63));
}

TEST(pic, four_bit_images_unpack_low_nibble_first) {
    const bytes px = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0};
    auto pic = formats::parse_pic(make_pic(4, 4, px, 9, true));
    ASSERT_TRUE(pic) << pic.error().message;
    EXPECT_EQ(pic->image->pixels, px);
}

TEST(pic, load_pic_image_attaches_the_palette) {
    auto img = formats::load_pic_image(make_pic(2, 2, {1, 2, 3, 4}));
    ASSERT_TRUE(img);
    EXPECT_TRUE(img->valid());
    ASSERT_TRUE(img->pal);
}

TEST(pic, reads_remap_tables_and_stops_at_unknown_tags) {
    bytes f;
    tagged_block(f, "E0", identity_remap_body());
    bytes remap = identity_remap_body();
    remap[2 + 10] = 99;
    tagged_block(f, "C0", remap);
    tagged_block(f, "ZZ", {1, 2, 3}); // unknown: ends the walk
    tagged_block(f, "X0", image_block_body(2, 2, {1, 1, 1, 1}, 9));
    auto pic = formats::parse_pic(f);
    ASSERT_TRUE(pic);
    ASSERT_TRUE(pic->remap_e0 && pic->remap_c0);
    EXPECT_EQ((*pic->remap_e0)[10], 10);
    EXPECT_EQ((*pic->remap_c0)[10], 99);
    EXPECT_FALSE(pic->image);
    EXPECT_FALSE(formats::load_pic_image(f));
}

TEST(pic, palette_only_files_may_end_with_an_empty_image_block) {
    bytes f;
    bytes pal{0, 1, 63, 0, 0, 0, 63, 0}; // colours 0..1
    tagged_block(f, "M0", pal);
    tagged_block(f, "X0", {0, 0, 0, 0});
    auto pic = formats::parse_pic(f);
    ASSERT_TRUE(pic);
    ASSERT_TRUE(pic->palette);
    EXPECT_EQ(pic->palette->last, 1);
    EXPECT_FALSE(pic->image);
}

TEST(pic, tolerates_empty_and_rejects_corrupt_input) {
    auto empty = formats::parse_pic({});
    ASSERT_TRUE(empty);
    EXPECT_FALSE(empty->image);
    EXPECT_FALSE(formats::load_pic_image({}));

    bytes bad;
    tagged_block(bad, "M0", {0, 9, 1, 2, 3}); // claims 10 colours, holds one
    EXPECT_EQ(formats::parse_pic(bad).error().code, errc::bad_format);

    bytes tiny;
    tagged_block(tiny, "X0", {1, 0});
    EXPECT_FALSE(formats::parse_pic(tiny));

    bytes truncated = make_pic(8, 6, random_bytes(48, 2));
    truncated.resize(truncated.size() - 5);
    auto t = formats::parse_pic(truncated); // truncated image data: must not crash
    (void)t;
}

TEST(pic, short_pixel_streams_leave_the_rest_transparent) {
    bytes f;
    tagged_block(f, "X0", image_block_body(4, 4, {9, 9, 9, 9}, 9)); // 4 of 16 pixels
    auto pic = formats::parse_pic(f);
    ASSERT_TRUE(pic);
    ASSERT_EQ(pic->image->pixels.size(), 16u);
    EXPECT_EQ(pic->image->pixels[3], 9);
    EXPECT_EQ(pic->image->pixels[4], 0);
}

// ---------------------------------------------------------------------- pan

TEST(pan, parses_a_plain_file) {
    pan_spec s;
    s.sprites = {bytes(16, 5), bytes(16, 6)};
    s.four_bit = {false, true};
    s.control_paragraphs = bytes(32, 0x42);
    auto pan = formats::parse_pan(make_pan(s));
    ASSERT_TRUE(pan) << pan.error().message;
    EXPECT_EQ(pan->width(), 320);
    EXPECT_EQ(pan->height(), 200);
    EXPECT_EQ(pan->background_type, 0);
    ASSERT_TRUE(pan->palette);
    EXPECT_EQ(pan->palette->last, 127);
    EXPECT_EQ(pan->cel_table[0], 0x6000);
    EXPECT_EQ(pan->cel_table[1], 0x6008);
    EXPECT_EQ(pan->cel_table[2], 0);
    ASSERT_EQ(pan->sprites.size(), 2u);
    EXPECT_EQ(pan->sprites[0].pixels, bytes(16, 5));
    EXPECT_EQ(pan->sprite_four_bit, (std::vector<bool>{false, true}));
    EXPECT_EQ(pan->sprites[1].pixels, bytes(16, 6));
    EXPECT_EQ(pan->control, bytes(32, 0x42));
    ASSERT_TRUE(pan->remap_e0);
}

TEST(pan, parses_an_inline_background_before_the_cel_table) {
    pan_spec s;
    s.bg_type = 1;
    s.bg_pixels = random_bytes(64, 3, 100);
    s.sprites = {bytes(16, 1)};
    s.control_paragraphs = bytes(16, 1);
    auto pan = formats::parse_pan(make_pan(s));
    ASSERT_TRUE(pan) << pan.error().message;
    ASSERT_TRUE(pan->background);
    EXPECT_EQ(pan->background->pixels, s.bg_pixels);
    EXPECT_EQ(pan->sprites.size(), 1u); // the background is not counted as a sprite
    EXPECT_EQ(pan->cel_table[0], 0x6000);
}

TEST(pan, reads_the_fill_word_of_type_two) {
    pan_spec s;
    s.bg_type = 2;
    s.control_paragraphs = bytes(16, 1);
    auto pan = formats::parse_pan(make_pan(s));
    ASSERT_TRUE(pan) << pan.error().message;
    EXPECT_EQ(pan->background_fill, 0x1234);
}

TEST(pan, rejects_bad_files) {
    EXPECT_EQ(formats::parse_pan({}).error().code, errc::bad_format);
    EXPECT_FALSE(formats::parse_pan(bytes{'P', 'A', 'N', 'X', 0, 0, 0, 0}));
    pan_spec s;
    s.sprites = {bytes(16, 1)};
    s.control_paragraphs = bytes(32, 1);
    bytes f = make_pan(s);
    f.resize(f.size() - 10); // cut into the control data
    EXPECT_FALSE(formats::parse_pan(f));
    f.resize(100);
    EXPECT_FALSE(formats::parse_pan(f));
}

// ---------------------------------------------------------------------- fnt

TEST(fnt, parses_proportional_fonts_and_empty_slots) {
    auto fonts = formats::parse_fnt(make_fnt());
    ASSERT_TRUE(fonts) << fonts.error().message;
    ASSERT_EQ(fonts->size(), 2u);
    const auto& f = (*fonts)[0];
    EXPECT_EQ(f.first_char, 'A');
    EXPECT_EQ(f.glyph_count, 3);
    EXPECT_EQ(f.height, 2);
    EXPECT_EQ(f.descender, 1);
    EXPECT_EQ(f.rows(), 3);
    EXPECT_EQ(f.spacing, 1);
    EXPECT_EQ(f.fixed_width, 0);
    EXPECT_EQ(f.widths, (std::vector<std::uint8_t>{3, 4, 5}));
    EXPECT_EQ(f.advance('A'), 4); // width 3 + spacing 1
    EXPECT_EQ(f.advance('C'), 6);
    EXPECT_EQ(f.advance('Z'), 0);
    ASSERT_EQ(f.glyphs.size(), 3u);
    // Row r, glyph c holds 0x80 >> c | r (see the builder); rows are stored scanline by scanline.
    EXPECT_EQ(f.glyphs[1], (std::vector<std::uint8_t>{0x40, 0x41, 0x42}));
    EXPECT_TRUE((*fonts)[1].glyphs.empty());
    EXPECT_EQ((*fonts)[1].glyph_count, 0);
}

TEST(fnt, rejects_truncated_files) {
    EXPECT_FALSE(formats::parse_fnt({}));
    bytes f = make_fnt();
    f.resize(20);
    EXPECT_EQ(formats::parse_fnt(f).error().code, errc::bad_format);
}

// ---------------------------------------------------------------------- cat

TEST(cat, lists_and_extracts_members) {
    const bytes f = make_cat();
    auto cat = formats::parse_cat(f);
    ASSERT_TRUE(cat) << cat.error().message;
    ASSERT_EQ(cat->size(), 2u);
    EXPECT_EQ((*cat)[0].name, "A.PAL");
    EXPECT_EQ((*cat)[1].name, "B.PAL");
    auto a = formats::cat_member(f, (*cat)[0]);
    EXPECT_EQ(std::string(a.begin(), a.end()), "aaaa");
    auto b = formats::cat_member(f, (*cat)[1]);
    EXPECT_EQ(std::string(b.begin(), b.end()), "bbbbbb");
}

TEST(cat, rejects_members_outside_the_file) {
    bytes f = make_cat();
    f.resize(f.size() - 3);
    EXPECT_EQ(formats::parse_cat(f).error().code, errc::bad_format);
    EXPECT_FALSE(formats::parse_cat(bytes{5}));
}

// ------------------------------------------------------------------- packed

TEST(packed, round_trips_assorted_data) {
    for (unsigned seed = 0; seed < 12; ++seed) {
        const bytes in = random_bytes(1 + seed * 700, seed, seed % 3 == 0 ? 256 : 4);
        auto out = formats::lzexe_decompress(lzexe_encode(in));
        ASSERT_TRUE(out) << out.error().message;
        EXPECT_EQ(*out, in) << "seed " << seed;
    }
    auto empty = formats::lzexe_decompress(lzexe_encode({}));
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->empty());
}

TEST(packed, uses_long_matches_over_nine_bytes) {
    bytes in;
    for (int i = 0; i < 50; ++i)
        in.push_back(static_cast<std::uint8_t>(i));
    in.insert(in.end(), in.begin(), in.end()); // a 50-byte repeat
    auto out = formats::lzexe_decompress(lzexe_encode(in));
    ASSERT_TRUE(out);
    EXPECT_EQ(*out, in);
}

TEST(packed, rejects_corrupt_streams) {
    EXPECT_FALSE(formats::lzexe_decompress({}));
    bytes s = lzexe_encode(random_bytes(100, 1));
    s.resize(s.size() / 2);
    EXPECT_FALSE(formats::lzexe_decompress(s));
    // First flag 0, 0, then a match with nothing to copy from.
    EXPECT_FALSE(formats::lzexe_decompress(bytes{0x00, 0x00, 0x05, 0, 0, 0, 0}));
    EXPECT_FALSE(formats::lzexe_decompress(lzexe_encode(bytes(1000, 1)), 10)); // output limit
}

TEST(packed, data_files_unpack_and_check_the_header) {
    const bytes content = random_bytes(3000, 9, 6);
    auto out = formats::unpack_data_file(make_packed_file(content));
    ASSERT_TRUE(out) << out.error().message;
    EXPECT_EQ(*out, content);

    auto stored = formats::unpack_data_file(make_packed_file(content, false));
    ASSERT_TRUE(stored);
    EXPECT_EQ(*stored, content);

    bytes lying = make_packed_file(content);
    lying[0] ^= 1; // wrong unpacked size
    EXPECT_FALSE(formats::unpack_data_file(lying));
    bytes truncated = make_packed_file(content);
    truncated.resize(truncated.size() - 4);
    EXPECT_FALSE(formats::unpack_data_file(truncated));
    EXPECT_FALSE(formats::unpack_data_file(bytes{1, 2}));
}

// ---------------------------------------------------------------------- exe

namespace {
bytes sample_module() {
    bytes m = random_bytes(0x400, 77, 200);
    m.resize(0x420, 0);
    return m;
}
} // namespace

TEST(exe, parses_a_plain_mz) {
    const bytes module = sample_module();
    auto img =
        formats::parse_exe(make_mz(module, {{0x10, 0x2}, {0x30, 0x4}}, 0x5, 0x6, 0x7, 0x100));
    ASSERT_TRUE(img) << img.error().message;
    EXPECT_EQ(img->module, module);
    EXPECT_EQ(img->cs, 5);
    EXPECT_EQ(img->ip, 6);
    EXPECT_EQ(img->ss, 7);
    EXPECT_EQ(img->sp, 0x100);
    EXPECT_EQ(img->min_alloc, 3);
    EXPECT_FALSE(img->lzexe);
    ASSERT_EQ(img->relocations.size(), 2u);
    EXPECT_EQ(img->relocations[0], (std::pair<std::uint16_t, std::uint16_t>{0x2, 0x10}));
}

TEST(exe, unpacks_lzexe_with_relocations) {
    const bytes module = sample_module();
    const std::vector<std::pair<std::uint16_t, std::uint16_t>> relocs = {
        {0x1, 0x4}, {0x1, 0x8}, {0x20, 0x2}, {0x200, 0xE}, {0x2000, 0}};
    auto img = formats::parse_exe(make_lzexe(module, relocs, 0x12, 0x34, 0x56, 0x200));
    ASSERT_TRUE(img) << img.error().message;
    EXPECT_TRUE(img->lzexe);
    EXPECT_EQ(img->module, module);
    EXPECT_EQ(img->cs, 0x12);
    EXPECT_EQ(img->ip, 0x34);
    EXPECT_EQ(img->ss, 0x56);
    EXPECT_EQ(img->sp, 0x200);
    EXPECT_EQ(img->relocations, relocs);
}

TEST(exe, rejects_non_programs) {
    EXPECT_EQ(formats::parse_exe({}).error().code, errc::bad_format);
    EXPECT_FALSE(formats::parse_exe(bytes(100, 'x')));
    bytes mz = make_mz(sample_module(), {}, 0, 0, 0, 0);
    mz.resize(mz.size() / 2);
    EXPECT_FALSE(formats::parse_exe(mz));
}

namespace {
/// A module whose entry segment (cs = 1) holds an overlay table with two records.
bytes module_with_overlay_table(std::uint16_t second_flags, std::uint16_t second_seg,
                                std::uint16_t second_file_para, bool banner_in_module) {
    bytes m(0x1000, 0);
    const std::size_t table = 16 + 0xC24;
    m[table] = 2;
    auto record = [&](int i, std::uint16_t seg, std::uint16_t file_para, std::uint16_t flags,
                      std::uint16_t paras, std::uint16_t relocs) {
        const std::size_t e = 16 + 0xC2C + 16 * i;
        const std::uint16_t v[] = {seg, 0, file_para, flags, paras, relocs};
        for (int k = 0; k < 6; ++k) {
            m[e + 2 * k] = static_cast<std::uint8_t>(v[k]);
            m[e + 2 * k + 1] = static_cast<std::uint8_t>(v[k] >> 8);
        }
    };
    // (the table reads seg@0, file_para@4, flags@6, paras@8, relocs@10)
    record(0, 0x300, 0x10, formats::overlay_in_ovl_file, 5, 2);
    record(1, second_seg, second_file_para, second_flags, 1, 0);
    if (banner_in_module)
        std::memcpy(&m[0x208], "MS Run-Time Library", 19);
    return m;
}
} // namespace

TEST(exe, reads_the_overlay_table) {
    auto img =
        formats::parse_exe(make_mz(module_with_overlay_table(0, 0, 0, true), {}, 1, 0, 0, 0));
    ASSERT_TRUE(img);
    auto table = formats::read_overlay_table(*img);
    ASSERT_TRUE(table) << table.error().message;
    ASSERT_EQ(table->size(), 2u);
    EXPECT_EQ((*table)[0].segment, 0x300);
    EXPECT_EQ((*table)[0].file_para, 0x10);
    EXPECT_EQ((*table)[0].flags, formats::overlay_in_ovl_file);
    EXPECT_EQ((*table)[0].paragraphs, 5);
    EXPECT_EQ((*table)[0].relocation_count, 2);
    // 2 relocation records (8 bytes) are padded to a paragraph before the code.
    EXPECT_EQ((*table)[0].code_offset(), 0x10u * 16 + 16);

    auto none = formats::parse_exe(make_mz(bytes(64, 0), {}, 0, 0, 0, 0));
    ASSERT_TRUE(none);
    EXPECT_EQ(formats::read_overlay_table(*none).error().code, errc::not_found);
}

TEST(exe, slices_overlay_code_out_of_an_ovl_file) {
    formats::overlay_record r;
    r.file_para = 1;
    r.relocation_count = 2;
    r.paragraphs = 2;
    bytes ovl(16 + 16 + 32, 0);
    ovl[32] = 0xAB;
    auto code = formats::overlay_code(ovl, r);
    ASSERT_TRUE(code);
    EXPECT_EQ(code->size(), 32u);
    EXPECT_EQ((*code)[0], 0xAB);
    ovl.resize(40);
    EXPECT_EQ(formats::overlay_code(ovl, r)->size(), 8u); // padding past the end is dropped
    ovl.resize(20);
    EXPECT_FALSE(formats::overlay_code(ovl, r));
}

TEST(program_image, finds_dgroup_and_reads_data_in_the_module) {
    auto prog = formats::build_program_image(
        make_mz(module_with_overlay_table(0, 0, 0, true), {}, 1, 0, 0, 0));
    ASSERT_TRUE(prog) << prog.error().message;
    EXPECT_EQ(prog->dgroup, 0x20); // banner at 0x208, 8 bytes into the segment
    EXPECT_EQ(prog->overlays.size(), 2u);
    EXPECT_EQ(prog->cstring(8), "MS Run-Time Library");
    EXPECT_EQ(prog->data(8, 2).size(), 2u);
    EXPECT_TRUE(prog->data(0xFFF0, 100).empty());
}

TEST(program_image, places_a_block_appended_to_the_exe) {
    // The second record is a block appended after the module: it runs at segment 0x120
    // (image offset 0x1200) and its code is at the file paragraph where the tail starts.
    const bytes module_only = module_with_overlay_table(0, 0, 0, false);
    const std::size_t header = (0x1C + 15) / 16 * 16;
    const std::uint16_t tail_para = static_cast<std::uint16_t>((header + module_only.size()) / 16);
    const bytes module = module_with_overlay_table(
        formats::overlay_in_ovl_file | formats::overlay_in_exe_tail, 0x120, tail_para, false);

    bytes tail(0x40, 0);
    std::memcpy(&tail[0x18], "MS Run-Time Library", 19);
    auto prog = formats::build_program_image(make_mz(module, {}, 1, 0, 0, 0, tail));
    ASSERT_TRUE(prog) << prog.error().message;
    // The tail's byte 0x18 lands at image offset 0x1200 + 0x18, so DGROUP starts 8 bytes earlier.
    EXPECT_EQ(prog->dgroup, (0x1200 + 0x18 - 8) / 16);
    EXPECT_EQ(prog->cstring(8), "MS Run-Time Library");
}

TEST(program_image, reports_a_missing_runtime) {
    auto prog = formats::build_program_image(
        make_mz(module_with_overlay_table(0, 0, 0, false), {}, 1, 0, 0, 0));
    ASSERT_FALSE(prog);
    EXPECT_EQ(prog.error().code, errc::not_found);
}

// ---------------------------------------------------------------------- bin

TEST(bin, finds_text_runs) {
    bytes f = {0x1b, 0x00, 0xff, 0xff};
    const std::string a = "Hello there", b = "xy", c = "Second\nline";
    f.insert(f.end(), a.begin(), a.end());
    f.push_back(0);
    f.insert(f.end(), b.begin(), b.end());
    f.push_back(0x01);
    f.insert(f.end(), c.begin(), c.end());
    auto runs = formats::find_text_runs(f);
    ASSERT_EQ(runs.size(), 2u);
    EXPECT_EQ(runs[0].text, a);
    EXPECT_EQ(runs[0].offset, 4u);
    EXPECT_EQ(runs[1].text, c);
    EXPECT_EQ(formats::find_text_runs(f, 2).size(), 3u);
    EXPECT_TRUE(formats::find_text_runs({}).empty());
}

// ------------------------------------------------------------------ cluster

#include "formats/original/cluster.h"
#include "formats/original/text_list.h"

namespace {
content::cluster sample_cluster() {
    content::cluster c;
    for (int i = 0; i < 3; ++i) {
        content::star_system s;
        s.name = i == 0 ? "HOME BASE" : "SYSTEM " + std::to_string(i);
        s.x = static_cast<std::int16_t>(-20 * i), s.y = static_cast<std::int16_t>(15 * i),
        s.z = static_cast<std::int16_t>(100 + i);
        s.race = static_cast<std::uint8_t>(i + 1);
        s.header_fields = {static_cast<std::uint8_t>(i), 0x0F, 7};
        s.trailer = {3, 0, 0, 0, 0, static_cast<std::uint8_t>(i == 2 ? 0xFF : 2)};
        for (std::size_t k = 0; k < s.state.size(); ++k)
            s.state[k] = static_cast<std::uint8_t>(k + i);
        for (std::size_t k = 0; k < s.deposits.size(); ++k)
            s.deposits[k] = k % 3 == 0 ? 0xFF : static_cast<std::uint8_t>(k);
        c.systems.push_back(s);
    }
    return c;
}
} // namespace

TEST(cluster, round_trips) {
    const auto original = sample_cluster();
    const auto file = formats::write_cluster(original);
    EXPECT_EQ(file.size(), 2u + 3 * 97);
    auto parsed = formats::parse_cluster(file);
    ASSERT_TRUE(parsed) << parsed.error().message;
    ASSERT_EQ(parsed->systems.size(), 3u);
    EXPECT_EQ(parsed->systems[0].name, "HOME BASE");
    EXPECT_EQ(parsed->systems[1].x, -20);
    EXPECT_EQ(parsed->systems[1].y, 15);
    EXPECT_EQ(parsed->systems[2].z, 102);
    EXPECT_EQ(parsed->systems[1].race, 2);
    EXPECT_EQ(parsed->systems[0].kind(), 2);
    EXPECT_EQ(parsed->systems[2].kind(), 0xFF);
    EXPECT_EQ(parsed->systems[1].deposits[0], 0xFF);
    EXPECT_EQ(parsed->systems[1].deposits[4], 4);
    EXPECT_EQ(parsed->systems[2].state[5], 7);
    EXPECT_EQ(formats::write_cluster(*parsed), file); // byte-identical
}

TEST(cluster, rejects_wrong_sizes) {
    auto file = formats::write_cluster(sample_cluster());
    file.pop_back();
    EXPECT_EQ(formats::parse_cluster(file).error().code, errc::bad_format);
    file.push_back(0);
    file.push_back(0);
    EXPECT_FALSE(formats::parse_cluster(file));
    EXPECT_FALSE(formats::parse_cluster({}));
    EXPECT_FALSE(formats::parse_cluster(bytes{5}));
}

TEST(cluster, an_empty_cluster_is_valid) {
    auto parsed = formats::parse_cluster(bytes{0, 0});
    ASSERT_TRUE(parsed);
    EXPECT_TRUE(parsed->systems.empty());
}

TEST(cluster, long_names_are_cut_to_fit_the_field) {
    content::cluster c;
    content::star_system s;
    s.name = std::string(60, 'X');
    c.systems.push_back(s);
    auto parsed = formats::parse_cluster(formats::write_cluster(c));
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->systems[0].name.size(), 29u);
}

TEST(bin, unwrap_text_joins_the_originals_hard_line_breaks) {
    EXPECT_EQ(formats::unwrap_text("have come\rin peace"), "have come in peace");
    EXPECT_EQ(formats::unwrap_text("have come\r\nin peace"), "have come in peace");
    EXPECT_EQ(formats::unwrap_text("treaty guaran-\rtees peace"), "treaty guarantees peace");
    EXPECT_EQ(formats::unwrap_text("ends with a break\r"), "ends with a break");
    EXPECT_EQ(formats::unwrap_text("  spaces   collapse  "), "spaces collapse");
    EXPECT_EQ(formats::unwrap_text("line \r break"), "line break");
    EXPECT_EQ(formats::unwrap_text(""), "");
    EXPECT_EQ(formats::unwrap_text("\r\r"), "");
}

// ---------------------------------------------------------------- dialogue

#include "formats/original/dialog_bin.h"

namespace {
/// A dialogue file with two nodes: node 0 has two left options and two buttons, node 1 only a
/// button.
bytes make_dialog_bin() {
    const std::string pool = std::string("ASK\0", 4) + std::string("TRADE\0", 6) +
                             std::string("LEAVE\0", 6) + std::string("Hello,\rtraveller.\0", 18) +
                             std::string("Bye\0", 4);
    // offsets: ASK 0, TRADE 4, LEAVE 10, prose 16, Bye 34
    bytes f;
    put16(f, 2);
    auto node = [&](std::initializer_list<int> left, std::initializer_list<int> right, int prose) {
        std::vector<int> l(left), r(right);
        l.resize(6, 0xFFFF);
        r.resize(2, 0xFFFF);
        for (int w : l)
            put16(f, static_cast<std::uint32_t>(w));
        for (int w : r)
            put16(f, static_cast<std::uint32_t>(w));
        put16(f, static_cast<std::uint32_t>(prose));
        put16(f, static_cast<std::uint32_t>(left.size()));
        put16(f, static_cast<std::uint32_t>(right.size()));
    };
    node({0, 4}, {10, 34}, 16);
    node({}, {10}, 16);
    put16(f, static_cast<std::uint32_t>(pool.size() - 1));
    f.insert(f.end(), pool.begin(), pool.end());
    return f;
}
} // namespace

TEST(dialog_bin, reads_nodes_options_and_texts) {
    auto bin = formats::parse_dialog_bin(make_dialog_bin());
    ASSERT_TRUE(bin) << bin.error().message;
    ASSERT_EQ(bin->nodes.size(), 2u);
    EXPECT_EQ(bin->prose(0), "Hello,\rtraveller.");
    EXPECT_EQ(bin->options(0), (std::vector<std::string>{"ASK", "TRADE", "LEAVE",
                                                         "Bye"})); // left list, then buttons
    EXPECT_EQ(bin->option_count(0), 4u);
    EXPECT_EQ(bin->options(1), (std::vector<std::string>{"LEAVE"}));
    EXPECT_EQ(bin->text_at(formats::no_text), "");
    EXPECT_EQ(bin->text_at(9999), "");
    EXPECT_THROW(bin->prose(5), std::out_of_range);
}

TEST(dialog_bin, rejects_inconsistent_files) {
    EXPECT_FALSE(formats::parse_dialog_bin({}));
    auto f = make_dialog_bin();
    f.push_back(7);
    f.push_back(0);
    EXPECT_FALSE(formats::parse_dialog_bin(f)); // extra data after the pool
    f = make_dialog_bin();
    f.resize(f.size() - 10);
    EXPECT_FALSE(formats::parse_dialog_bin(f)); // truncated
    f = make_dialog_bin();
    f[2 + 2 * 9] = 9; // node 0 claims nine left options
    EXPECT_FALSE(formats::parse_dialog_bin(f));
    f = make_dialog_bin();
    f[2] = 0xFF, f[3] = 0x7F; // an option offset far outside the pool
    EXPECT_FALSE(formats::parse_dialog_bin(f));
    f = make_dialog_bin();
    f[2] = 0xFF, f[3] = 0xFF; // a counted option with no text
    EXPECT_FALSE(formats::parse_dialog_bin(f));
}

TEST(dialog_bin, a_third_button_reads_the_prose_word) {
    auto f = make_dialog_bin();
    // Node 1: three buttons; the third is whatever the prose word (offset 16) points at.
    f[2 + 22 + 2 * 7] = 4, f[2 + 22 + 2 * 7 + 1] = 0; // the second button's text
    f[2 + 22 + 2 * 10] = 3;
    auto bin = formats::parse_dialog_bin(f);
    ASSERT_TRUE(bin) << bin.error().message;
    EXPECT_EQ(bin->nodes[1].right[2], bin->nodes[1].prose);
}

// ------------------------------------------------------------------------------ 3D models

#include "formats/original/model.h"

namespace {

// A catalog with one object of two details: a triangle with one face (so its drawing list is found
// through the face table), three edges and a polygon command.
std::vector<std::uint8_t> make_model_catalog() {
    std::vector<std::uint8_t> d;
    auto w16 = [&](int v) {
        d.push_back(static_cast<std::uint8_t>(v)), d.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    auto w32 = [&](std::int32_t v) { w16(v & 0xFFFF), w16((v >> 16) & 0xFFFF); };
    w16(1);               // one object
    w16(4);               // its detail table is at 4
    w16(100), w16(12);    // near detail, model at 12
    w16(0x8001), w16(12); // far detail uses the same model
    // model at 12
    w16(50);                              // radius
    w16(1);                               // one part
    w16(3);                               // three vertices
    w16(1);                               // one face
    w16(0), w16(0), w16(-32), w32(-1000); // normal and plane constant
    d.push_back(3), d.push_back(0), d.push_back(1),
        d.push_back(2); // the face needs vertices 0, 1, 2
    w16(10), w16(0), w16(0);
    w16(0), w16(10), w16(0);
    w16(-10), w16(-10), w16(0);
    w16(3); // three edges
    w16(0 | 1 << 8), w16(1 | 2 << 8), w16(2 | 0 << 8);
    const int table = static_cast<int>(d.size());
    w16(table + 2); // the face's list is right after the table
    d.push_back(3), d.push_back(0), d.push_back(1), d.push_back(2),
        d.push_back(7); // polygon of three edges, colour 7
    d.push_back(0xFF);
    return d;
}

} // namespace

TEST(model_catalog, decodes_a_small_model) {
    const auto bytes = make_model_catalog();
    auto catalog = formats::parse_model_catalog(bytes);
    ASSERT_TRUE(catalog) << catalog.error().message;
    ASSERT_EQ(catalog->objects.size(), 1u);
    ASSERT_EQ(catalog->objects[0].detail.size(), 2u);
    const auto& m = catalog->objects[0].detail[0].body;
    EXPECT_EQ(m.radius, 50);
    EXPECT_EQ(m.part_count, 1);
    ASSERT_EQ(m.faces.size(), 1u);
    EXPECT_EQ(m.faces[0].nz, -32);
    EXPECT_EQ(m.faces[0].distance, -1000);
    EXPECT_EQ(m.faces[0].vertices, (std::vector<std::uint8_t>{0, 1, 2}));
    ASSERT_EQ(m.vertices.size(), 3u);
    EXPECT_EQ(m.vertices[2].x, -10);
    ASSERT_EQ(m.edges.size(), 3u);
    EXPECT_EQ(m.edges[1].a, 1);
    EXPECT_EQ(m.edges[1].b, 2);
    ASSERT_EQ(m.lists.size(), 1u);
    ASSERT_EQ(m.lists[0].size(), 2u);
    EXPECT_EQ(m.lists[0][0].what, formats::model_command::kind::polygon);
    EXPECT_EQ(m.lists[0][0].color, 7);
    EXPECT_EQ(m.lists[0][0].items, (std::vector<std::uint8_t>{0, 1, 2}));
    EXPECT_EQ(m.lists[0][1].what, formats::model_command::kind::end);
}

TEST(model_catalog, picks_the_detail_by_distance_and_rejects_truncated_files) {
    const auto bytes = make_model_catalog();
    auto catalog = formats::parse_model_catalog(bytes);
    ASSERT_TRUE(catalog);
    const auto& object = catalog->objects[0];
    EXPECT_EQ(formats::model_lod_for(object, 50).limit, 100);
    EXPECT_EQ(formats::model_lod_for(object, 100).limit, 100); // up to and including the limit
    EXPECT_EQ(formats::model_lod_for(object, 101).limit, 0x8001);
    for (std::size_t cut : {std::size_t{0}, std::size_t{3}, std::size_t{20}, bytes.size() - 3})
        EXPECT_FALSE(formats::parse_model_catalog(core::byte_view(bytes.data(), cut))) << cut;
}

// ------------------------------------------------------------------ saved games of the original

#include "formats/original/sav.h"

namespace {
bytes sample_sav() {
    bytes file{1, 0}; // the version
    const auto cluster = formats::write_cluster(sample_cluster());
    file.insert(file.end(), cluster.begin(), cluster.end());
    using F = formats::original_save;
    for (std::size_t f = 0; f < F::field_count; ++f) {
        const auto [size, count] = formats::sav_field_shape(static_cast<F::field>(f));
        for (std::size_t i = 0; i < std::size_t{size} * count; ++i)
            file.push_back(static_cast<std::uint8_t>(f == F::fuel ? (i == 0 ? 0xF4 : 1) : f + i));
    }
    return file;
}
} // namespace

TEST(sav, a_hyperspeed_save_has_29_races_and_ten_blocks_more) {
    bytes file{3, 0};
    const auto cluster = formats::write_cluster(sample_cluster());
    file.insert(file.end(), cluster.begin(), cluster.end());
    using F = formats::original_save;
    for (std::size_t f = 0; f < F::field_count + F::extra_blocks; ++f) {
        const auto [size, count] = formats::sav_field_shape(static_cast<F::field>(f), 3);
        for (std::size_t i = 0; i < std::size_t{size} * count; ++i)
            file.push_back(static_cast<std::uint8_t>(f == F::fuel ? (i == 0 ? 0xF4 : 1) : f + i));
    }
    auto save = formats::parse_sav(file);
    ASSERT_TRUE(save) << save.error().message;
    EXPECT_EQ(save->version, 3);
    EXPECT_EQ(save->word(F::fuel), 500);
    EXPECT_EQ(save->blocks[F::prices].bytes.size(), 46u * 29);
    EXPECT_EQ(save->blocks[F::race_records].bytes.size(), 29u * 29);
    EXPECT_EQ(save->blocks[F::race_records_b].bytes.size(), 23u * 29);
    EXPECT_EQ(save->blocks.size(), std::size_t{F::field_count + F::extra_blocks});
    file.push_back(0);
    EXPECT_FALSE(formats::parse_sav(file));
}

TEST(sav, reads_the_cluster_and_the_blocks_after_it) {
    const auto file = sample_sav();
    auto save = formats::parse_sav(file);
    ASSERT_TRUE(save) << save.error().message;
    using F = formats::original_save;
    EXPECT_EQ(save->cluster.systems.size(), 3u);
    EXPECT_EQ(save->cluster.systems[0].name, "HOME BASE");
    EXPECT_EQ(save->word(F::fuel), 500); // 0x01F4
    EXPECT_EQ(save->blocks[F::prices].bytes.size(), 46u * 17);
    EXPECT_EQ(save->ship_bytes().size(), 167u);
    EXPECT_EQ(save->dword(F::score), 0x0A090807u); // the bytes 7, 8, 9, 10 the sample puts there
}

TEST(sav, writes_back_what_it_reads) {
    const auto file = sample_sav();
    auto save = formats::parse_sav(file);
    ASSERT_TRUE(save) << save.error().message;
    auto again = formats::write_sav(*save);
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(*again, file);
    // ... and Hyperspeed's version too.
    bytes hs{3, 0};
    const auto cluster = formats::write_cluster(sample_cluster());
    hs.insert(hs.end(), cluster.begin(), cluster.end());
    using F = formats::original_save;
    for (std::size_t f = 0; f < F::field_count + F::extra_blocks; ++f) {
        const auto [size, count] = formats::sav_field_shape(static_cast<F::field>(f), 3);
        for (std::size_t i = 0; i < std::size_t{size} * count; ++i) hs.push_back(static_cast<std::uint8_t>(f * 7 + i));
    }
    auto hs_save = formats::parse_sav(hs);
    ASSERT_TRUE(hs_save) << hs_save.error().message;
    EXPECT_EQ(*formats::write_sav(*hs_save), hs);
    // A block of the wrong size is refused.
    save->blocks[F::fuel].bytes.pop_back();
    EXPECT_EQ(formats::write_sav(*save).error().code, errc::invalid);
}

TEST(sav, rejects_what_is_not_a_saved_game) {
    auto file = sample_sav();
    EXPECT_FALSE(formats::parse_sav({}));
    EXPECT_FALSE(formats::parse_sav(bytes{2, 0, 0, 0}));       // another version
    file.push_back(0);
    EXPECT_EQ(formats::parse_sav(file).error().code, errc::bad_format); // bytes left over
    file.pop_back();
    file.pop_back();
    EXPECT_EQ(formats::parse_sav(file).error().code, errc::bad_format); // cut short
}

TEST(text_list, reads_the_texts_in_order) {
    const bytes file{2, 0, 3, 0, 0, 0, 6, 0, 'a', 'b', 0, 'c', 'd', 0};
    auto texts = formats::parse_text_list(file);
    ASSERT_TRUE(texts) << texts.error().message;
    EXPECT_EQ(*texts, (std::vector<std::string>{"cd", "ab"}));
}

TEST(text_list, refuses_a_file_of_another_shape) {
    EXPECT_FALSE(formats::parse_text_list({}));
    EXPECT_FALSE(formats::parse_text_list(bytes{0, 0, 0, 0}));
    EXPECT_FALSE(formats::parse_text_list(bytes{1, 0, 9, 0, 2, 0, 'a', 0}));    // offset outside
    EXPECT_FALSE(formats::parse_text_list(bytes{1, 0, 0, 0, 9, 0, 'a', 0}));    // truncated
    EXPECT_FALSE(formats::parse_text_list(bytes{1, 0, 0, 0, 2, 0, 'a', 0, 'b', 'c'})); // too long
}
