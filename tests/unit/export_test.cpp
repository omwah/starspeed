#include "fixtures/builders.h"
#include "formats/modern/png.h"
#include "import/exporter.h"

#include <gtest/gtest.h>

using namespace starspeed;
using namespace starspeed::fixtures;

namespace {

std::uint32_t be32(const core::byte_vector& b, std::size_t at) {
    return static_cast<std::uint32_t>(b[at]) << 24 | b[at + 1] << 16 | b[at + 2] << 8 | b[at + 3];
}

std::uint32_t crc(const std::uint8_t* p, std::size_t n) {
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k)
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    }
    return ~c;
}

/// A minimal PNG reader for the files this engine writes: checks the chunk
/// CRCs, joins and inflates the stored blocks, and removes the (zero) filters.
struct decoded_png {
    std::uint32_t width = 0, height = 0;
    int color_type = -1;
    core::byte_vector palette;
    core::byte_vector pixels;
};

decoded_png read_png(const core::byte_vector& f) {
    decoded_png out;
    EXPECT_EQ(core::byte_vector(f.begin(), f.begin() + 8),
              (core::byte_vector{0x89, 'P', 'N', 'G', 13, 10, 26, 10}));
    core::byte_vector idat;
    for (std::size_t pos = 8; pos < f.size();) {
        const std::uint32_t len = be32(f, pos);
        const std::string type(f.begin() + static_cast<long>(pos) + 4,
                               f.begin() + static_cast<long>(pos) + 8);
        EXPECT_EQ(be32(f, pos + 8 + len), crc(&f[pos + 4], 4 + len)) << type;
        const auto* data = &f[pos + 8];
        if (type == "IHDR") {
            out.width = be32(f, pos + 8);
            out.height = be32(f, pos + 12);
            out.color_type = data[9];
            EXPECT_EQ(data[8], 8); // bit depth
        } else if (type == "PLTE") {
            out.palette.assign(data, data + len);
        } else if (type == "IDAT") {
            idat.insert(idat.end(), data, data + len);
        }
        pos += 12 + len;
    }
    // zlib header, stored blocks, adler32.
    EXPECT_EQ(idat[0], 0x78);
    core::byte_vector raw;
    std::size_t p = 2;
    for (bool last = false; !last;) {
        last = idat[p] & 1;
        EXPECT_EQ(idat[p] & 6, 0); // stored
        const std::size_t n = idat[p + 1] | idat[p + 2] << 8;
        EXPECT_EQ(static_cast<std::uint16_t>(idat[p + 3] | idat[p + 4] << 8),
                  static_cast<std::uint16_t>(~n));
        raw.insert(raw.end(), idat.begin() + static_cast<long>(p) + 5,
                   idat.begin() + static_cast<long>(p + 5 + n));
        p += 5 + n;
    }
    std::uint32_t a = 1, b = 0;
    for (auto v : raw)
        a = (a + v) % 65521, b = (b + a) % 65521;
    EXPECT_EQ(be32(idat, p), (b << 16 | a));
    const int channels = out.color_type == 6 ? 4 : 1;
    const std::size_t row = out.width * channels;
    EXPECT_EQ(raw.size(), (row + 1) * out.height);
    for (std::uint32_t y = 0; y < out.height; ++y) {
        EXPECT_EQ(raw[y * (row + 1)], 0);
        out.pixels.insert(out.pixels.end(), raw.begin() + static_cast<long>(y * (row + 1) + 1),
                          raw.begin() + static_cast<long>((y + 1) * (row + 1)));
    }
    return out;
}

content::image gradient(int w, int h, content::pixel_format fmt) {
    content::image i;
    i.width = w, i.height = h, i.format = fmt;
    i.pixels.resize(static_cast<std::size_t>(w) * h * i.bytes_per_pixel());
    for (std::size_t k = 0; k < i.pixels.size(); ++k)
        i.pixels[k] = static_cast<std::uint8_t>(k * 7);
    return i;
}

} // namespace

TEST(png, writes_rgba) {
    const auto img = gradient(5, 3, content::pixel_format::rgba8);
    auto png = formats::encode_png(img);
    ASSERT_TRUE(png);
    const auto d = read_png(*png);
    EXPECT_EQ(d.width, 5u);
    EXPECT_EQ(d.height, 3u);
    EXPECT_EQ(d.color_type, 6);
    EXPECT_EQ(d.pixels, img.pixels);
}

TEST(png, writes_palette_and_grayscale) {
    auto img = gradient(4, 4, content::pixel_format::indexed8);
    auto gray = formats::encode_png(img);
    ASSERT_TRUE(gray);
    EXPECT_EQ(read_png(*gray).color_type, 0);
    EXPECT_EQ(read_png(*gray).pixels, img.pixels);

    content::palette pal;
    pal.colors[3] = {10, 20, 30};
    img.pal = pal;
    auto indexed = formats::encode_png(img);
    ASSERT_TRUE(indexed);
    const auto d = read_png(*indexed);
    EXPECT_EQ(d.color_type, 3);
    ASSERT_EQ(d.palette.size(), 768u);
    EXPECT_EQ(d.palette[9], 10);
    EXPECT_EQ(d.palette[10], 20);
    EXPECT_EQ(d.pixels, img.pixels);
}

TEST(png, splits_large_images_into_several_stored_blocks) {
    const auto img = gradient(400, 300, content::pixel_format::rgba8); // 480 KB > 64 KB
    auto png = formats::encode_png(img);
    ASSERT_TRUE(png);
    EXPECT_EQ(read_png(*png).pixels, img.pixels);
}

TEST(png, rejects_bad_images) {
    EXPECT_FALSE(formats::encode_png({}));
    content::image bad;
    bad.width = 2, bad.height = 2;
    EXPECT_FALSE(formats::encode_png(bad)); // no pixels
}

namespace {
vfs::vfs make_game() {
    auto mem = std::make_unique<vfs::memory_source>();
    mem->add("BACK.PIC", make_pic(8, 4, bytes(32, 3)));
    pan_spec ps;
    ps.sprites = {bytes(16, 5), bytes(16, 6)};
    ps.four_bit = {false, true};
    ps.control_paragraphs = bytes(16, 9);
    mem->add("TALK.PAN", make_pan(ps));
    ps.bg_type = 1;
    ps.bg_pixels = bytes(64, 2);
    mem->add("BIG.PAN", make_pan(ps));
    mem->add("TEXT.FNT", make_fnt());
    mem->add("PAL.CAT", make_cat());
    mem->add("SHIP.ZDT", make_packed_file(bytes(300, 4)));
    mem->add("SPEECH.BIN", "Hello there, traveller");
    mem->add("SOUND.LT", "x");
    mem->add("EMPTY.PIC", bytes{});
    mem->add("BROKEN.PIC", bytes{'M', '0', 2, 0, 5, 1});
    mem->add("README.TXT", "ignored");
    vfs::vfs v;
    v.mount("game", std::move(mem));
    return v;
}
} // namespace

TEST(export_pack, converts_each_kind_of_file) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    auto report = import::export_pack(game, det, out);
    ASSERT_TRUE(report) << report.error().message;

    auto has = [&](const char* path) { return out.files.contains(path); };
    EXPECT_TRUE(has("images/back.png"));
    EXPECT_TRUE(has("animations/talk/pan.toml"));
    EXPECT_TRUE(has("animations/talk/control.bin"));
    EXPECT_TRUE(has("animations/talk/sprite_00.png"));
    EXPECT_TRUE(has("animations/talk/sprite_01.png"));
    EXPECT_FALSE(has("animations/talk/background.png"));
    EXPECT_TRUE(has("animations/big/background.png"));
    EXPECT_TRUE(has("fonts/text_1.png"));
    EXPECT_TRUE(has("fonts/text_1.toml"));
    EXPECT_FALSE(has("fonts/text_2.png")); // the empty slot
    EXPECT_TRUE(has("palettes/A.PAL.bin"));
    EXPECT_TRUE(has("palettes/B.PAL.bin"));
    EXPECT_EQ(out.files["models/ship.bin"], bytes(300, 4));
    EXPECT_TRUE(has("pack.toml"));

    // The converted picture is a valid PNG with the right pixels.
    const auto d = read_png(out.files["images/back.png"]);
    EXPECT_EQ(d.width, 8u);
    EXPECT_EQ(d.pixels, bytes(32, 3));
    EXPECT_EQ(d.color_type, 3);

    // Nothing was invented for unsupported or broken files; each is reported.
    auto skipped_with = [&](const std::string& what) {
        for (const auto& s : report->skipped) {
            if (s.find(what) != std::string::npos)
                return true;
        }
        return false;
    };
    EXPECT_TRUE(skipped_with("speech.bin: dialogue"));
    EXPECT_TRUE(skipped_with("sound.lt: sound"));
    EXPECT_TRUE(skipped_with("empty.pic: the file is empty"));
    EXPECT_TRUE(skipped_with("broken.pic"));
    EXPECT_FALSE(skipped_with("readme.txt"));
    EXPECT_FALSE(has("images/broken.png"));
}

TEST(export_pack, describes_animations_in_toml) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    ASSERT_TRUE(import::export_pack(game, det, out));
    const auto& t = out.files["animations/talk/pan.toml"];
    const std::string text(t.begin(), t.end());
    EXPECT_NE(text.find("width = 320"), std::string::npos);
    EXPECT_NE(text.find("sprite_bits = [ 8, 4 ]"), std::string::npos);
}

TEST(export_pack, writes_to_a_directory) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "starspeed_export_test";
    fs::remove_all(dir);
    const auto game = make_game();
    import::directory_writer out(dir);
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    ASSERT_TRUE(import::export_pack(game, det, out));
    EXPECT_TRUE(fs::exists(dir / "images" / "back.png"));
    EXPECT_TRUE(fs::exists(dir / "pack.toml"));
    fs::remove_all(dir);
}
