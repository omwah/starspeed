#include "dos16/import/manifest.h"

#include <cstring>
#include <gtest/gtest.h>

using namespace starspeed;
using core::errc;

namespace {

/// A tiny program image whose data segment is paragraph 1 (bytes 16..).
formats::program_image make_image() {
    formats::program_image img;
    img.dgroup = 1;
    img.bytes.assign(16 + 0x200, 0);
    auto put = [&](std::size_t off, std::initializer_list<int> v) {
        std::size_t i = 16 + off;
        for (int x : v)
            img.bytes[i++] = static_cast<std::uint8_t>(x);
    };
    auto put_str = [&](std::size_t off, const char* s) {
        std::memcpy(&img.bytes[16 + off], s, std::strlen(s) + 1);
    };
    put_str(0x100, "alpha");
    put_str(0x110, "beta");
    put_str(0x120, "gamma");
    // Pointer array at 0x10: three string pointers.
    put(0x10, {0x00, 0x01, 0x10, 0x01, 0x20, 0x01});
    // Record array at 0x40: 2 records of 8 bytes: u8, i8, u16, i16(-2), name ptr? (2 bytes) ->
    // 1+1+2+2 = 6, ptr at 6
    put(0x40, {7, 0xFE, 0x34, 0x12, 0xFE, 0xFF, 0x10, 0x01});
    put(0x48, {9, 0x05, 0x00, 0x80, 0x01, 0x00, 0x20, 0x01});
    return img;
}

const char* kManifest = R"(
build = "test-build"
[[string_array]]
id = "word"
offset = 0x10
count = 3
[[table]]
id = "thing"
offset = 0x40
count = 2
stride = 8
fields = [
  { name = "a", type = "u8", offset = 0 },
  { name = "b", type = "i8", offset = 1 },
  { name = "c", type = "u16", offset = 2 },
  { name = "d", type = "i16", offset = 4 },
  { name = "name", type = "cstring_ptr", offset = 6 },
]
)";

} // namespace

TEST(import_manifest, parses_arrays_and_tables) {
    auto m = import::parse_import_manifest(kManifest);
    ASSERT_TRUE(m) << m.error().message;
    EXPECT_EQ(m->build, "test-build");
    ASSERT_EQ(m->string_arrays.size(), 1u);
    EXPECT_EQ(m->string_arrays[0].offset, 0x10);
    EXPECT_EQ(m->string_arrays[0].count, 3u);
    ASSERT_EQ(m->tables.size(), 1u);
    EXPECT_EQ(m->tables[0].stride, 8u);
    ASSERT_EQ(m->tables[0].fields.size(), 5u);
    EXPECT_EQ(m->tables[0].fields[3].type, import::field_type::i16);
}

TEST(import_manifest, rejects_malformed_manifests) {
    EXPECT_FALSE(import::parse_import_manifest("build = "));
    EXPECT_FALSE(
        import::parse_import_manifest("[[string_array]]\nid='x'\noffset=0\ncount=1")); // no build
    EXPECT_FALSE(
        import::parse_import_manifest("build='b'\n[[string_array]]\noffset=0\ncount=1")); // no id
    EXPECT_FALSE(import::parse_import_manifest(
        "build='b'\n[[string_array]]\nid='x'\noffset=70000\ncount=1"));
    EXPECT_FALSE(
        import::parse_import_manifest("build='b'\n[[table]]\nid='t'\noffset=0\ncount=1\nstride="
                                      "2\nfields=[{name='a',type='u32',offset=0}]")); // too wide
    EXPECT_FALSE(
        import::parse_import_manifest("build='b'\n[[table]]\nid='t'\noffset=0\ncount=1\nstride="
                                      "4\nfields=[{name='a',type='float',offset=0}]"));
    EXPECT_FALSE(import::parse_import_manifest(
        "build='b'\n[[table]]\nid='t'\noffset=0\ncount=1\nstride=4\nfields=[]"));
}

TEST(extract_content, reads_strings_and_records) {
    auto m = import::parse_import_manifest(kManifest);
    ASSERT_TRUE(m);
    auto content = import::extract_content(make_image(), *m);
    ASSERT_TRUE(content) << content.error().message;
    EXPECT_EQ(content->strings.get("word.0"), "alpha");
    EXPECT_EQ(content->strings.get("word.1"), "beta");
    EXPECT_EQ(content->strings.get("word.2"), "gamma");
    const auto& t = content->tables.at("thing");
    ASSERT_EQ(t.rows.size(), 2u);
    EXPECT_EQ(t.integer(0, "a"), 7);
    EXPECT_EQ(t.integer(0, "b"), -2);
    EXPECT_EQ(t.integer(0, "c"), 0x1234);
    EXPECT_EQ(t.integer(0, "d"), -2);
    EXPECT_EQ(t.text(0, "name"), "beta");
    EXPECT_EQ(t.integer(1, "a"), 9);
    EXPECT_EQ(t.integer(1, "c"), 0x8000);
    EXPECT_EQ(t.text(1, "name"), "gamma");
    EXPECT_EQ(t.integer(0, "nope"), 0);
    EXPECT_EQ(t.integer(5, "a"), 0);
}

TEST(extract_content, reads_wide_integers) {
    auto img = make_image();
    img.bytes[16 + 0x60] = 0xFF, img.bytes[16 + 0x61] = 0xFF, img.bytes[16 + 0x62] = 0xFF,
                   img.bytes[16 + 0x63] = 0xFF;
    auto m = import::parse_import_manifest(
        "build='b'\n[[table]]\nid='w'\noffset=0x60\ncount=1\nstride=4\n"
        "fields=[{name='u',type='u32',offset=0},{name='i',type='i32',offset=0}]");
    ASSERT_TRUE(m);
    auto c = import::extract_content(img, *m);
    ASSERT_TRUE(c);
    EXPECT_EQ(c->tables.at("w").integer(0, "u"), 0xFFFFFFFFLL);
    EXPECT_EQ(c->tables.at("w").integer(0, "i"), -1);
}

TEST(extract_content, reports_entries_that_do_not_match_the_file) {
    auto img = make_image();
    // Outside the data segment.
    auto far = import::parse_import_manifest(
        "build='b'\n[[string_array]]\nid='x'\noffset=0x1F0\ncount=40");
    ASSERT_TRUE(far);
    auto r = import::extract_content(img, *far);
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("'x'"), std::string::npos);

    // A pointer that leads outside the image.
    img.bytes[16 + 0x10] = 0xFF, img.bytes[16 + 0x11] = 0xFF;
    auto m = import::parse_import_manifest(kManifest);
    auto bad = import::extract_content(img, *m);
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("entry 0"), std::string::npos);

    // An unterminated string running to the end of the image.
    auto img2 = make_image();
    std::fill(img2.bytes.begin() + 16 + 0x1F0, img2.bytes.end(), 'z');
    img2.bytes[16 + 0x10] = 0xF0, img2.bytes[16 + 0x11] = 0x01;
    auto unterminated = import::extract_content(img2, *m);
    ASSERT_FALSE(unterminated);
    EXPECT_NE(unterminated.error().message.find("not terminated"), std::string::npos);
}

TEST(shipped_manifest, exists_for_lightspeed_and_parses) {
    auto m = import::shipped_manifest("lightspeed-1990");
    ASSERT_TRUE(m) << m.error().message;
    EXPECT_EQ(m->build, "lightspeed-1990");
    EXPECT_FALSE(m->string_arrays.empty());
}

TEST(shipped_manifest, serves_both_hyperspeed_releases_from_one_file) {
    for (const char* id : {"hyperspeed-1991", "hyperspeed-gog"}) {
        auto m = import::shipped_manifest(id);
        ASSERT_TRUE(m) << m.error().message;
        EXPECT_EQ(m->build, "hyperspeed");
        EXPECT_FALSE(m->blob_tables.empty());
    }
}

TEST(shipped_manifest, is_reported_missing_for_builds_without_one) {
    auto m = import::shipped_manifest("no-such-build");
    ASSERT_FALSE(m);
    EXPECT_EQ(m.error().code, errc::not_found);
}

TEST(extract_content, reads_blob_tables_as_raw_rows) {
    auto img = make_image();
    for (int i = 0; i < 12; ++i)
        img.bytes[16 + 0x80 + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i + 1);
    auto m = import::parse_import_manifest(
        "build='b'\n[[blob_table]]\nid='rows'\noffset=0x80\ncount=3\nstride=4");
    ASSERT_TRUE(m) << m.error().message;
    auto c = import::extract_content(img, *m);
    ASSERT_TRUE(c) << c.error().message;
    const auto& rows = c->blobs.at("rows");
    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows[0], (std::vector<std::uint8_t>{1, 2, 3, 4}));
    EXPECT_EQ(rows[2], (std::vector<std::uint8_t>{9, 10, 11, 12}));
    auto far = import::parse_import_manifest(
        "build='b'\n[[blob_table]]\nid='x'\noffset=0x1F0\ncount=9\nstride=8");
    EXPECT_FALSE(import::extract_content(img, *far));
    EXPECT_FALSE(import::parse_import_manifest(
        "build='b'\n[[blob_table]]\nid='x'\noffset=0\ncount=1\nstride=0"));
    EXPECT_FALSE(
        import::parse_import_manifest("build='b'\n[[blob_table]]\noffset=0\ncount=1\nstride=4"));
}
