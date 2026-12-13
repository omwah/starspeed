// The picture's way to the window without its copies: written into a texture's memory in place of
// an RGBA copy, and the GPU's mesh layer laid over the target from where it was read back. The
// bytes must be the same as by the copies.
#include "content/convert.h"
#include "render/gpu_surface.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <random>
#include <vector>

using namespace starspeed;

namespace {

content::palette random_palette(std::mt19937& rng) {
    content::palette pal;
    for (auto& c : pal.colors)
        c = {static_cast<std::uint8_t>(rng()), static_cast<std::uint8_t>(rng()),
             static_cast<std::uint8_t>(rng())};
    return pal;
}

content::image random_image(std::mt19937& rng, int w, int h, content::pixel_format format) {
    content::image im;
    im.width = w;
    im.height = h;
    im.format = format;
    im.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) *
                     (format == content::pixel_format::rgba8 ? 4 : 1));
    for (auto& b : im.pixels)
        b = static_cast<std::uint8_t>(rng());
    return im;
}

/// `write_rgba` into rows `pitch` bytes apart filled with `fill`, the rows then gathered.
struct written {
    std::vector<std::uint8_t> rows;   ///< the pixels of each row, gathered
    bool padding_kept = true;         ///< what lies past each row's pixels is still `fill`
};

written write_with_pitch(const content::image& im, std::size_t pitch,
                         const content::palette* fallback = nullptr) {
    constexpr std::uint8_t fill = 0xA5;
    const auto w = static_cast<std::size_t>(im.width), h = static_cast<std::size_t>(im.height);
    std::vector<std::uint8_t> memory(pitch * h + 16, fill);
    const auto done = content::write_rgba(im, memory.data(), pitch, fallback);
    EXPECT_TRUE(done) << (done ? "" : done.error().message);
    written out;
    for (std::size_t y = 0; y < h; ++y) {
        out.rows.insert(out.rows.end(), memory.begin() + static_cast<std::ptrdiff_t>(y * pitch),
                        memory.begin() + static_cast<std::ptrdiff_t>(y * pitch + w * 4));
        for (std::size_t x = w * 4; x < pitch; ++x)
            out.padding_kept = out.padding_kept && memory[y * pitch + x] == fill;
    }
    for (std::size_t i = pitch * h; i < memory.size(); ++i)
        out.padding_kept = out.padding_kept && memory[i] == fill;
    return out;
}

} // namespace

TEST(PresentCopies, WritingIntoTheTexturesMemoryGivesTheBytesOfTheRgbaCopy) {
    std::mt19937 rng(7);
    // (Odd sizes, a row or a column alone, the originals' and the packs' sizes.)
    const std::vector<std::pair<int, int>> sizes{{1, 1}, {3, 5}, {17, 1}, {1, 13}, {97, 61},
                                                 {320, 200}, {333, 251}, {1280, 720}};
    for (const auto& [w, h] : sizes) {
        for (const auto format : {content::pixel_format::rgba8, content::pixel_format::indexed8}) {
            auto im = random_image(rng, w, h, format);
            if (format == content::pixel_format::indexed8)
                im.pal = random_palette(rng);
            const auto copy = content::to_rgba(im);
            ASSERT_TRUE(copy);
            const auto row = static_cast<std::size_t>(w) * 4;
            for (const std::size_t pitch : {row, row + 4, row + 60}) {
                const auto out = write_with_pitch(im, pitch);
                EXPECT_EQ(out.rows, copy->pixels) << w << "x" << h << " pitch " << pitch;
                EXPECT_TRUE(out.padding_kept) << w << "x" << h << " pitch " << pitch;
            }
        }
    }
}

TEST(PresentCopies, AnIndexedPictureWithoutItsOwnPaletteTakesTheFallbackAsTheCopyDoes) {
    std::mt19937 rng(11);
    const auto im = random_image(rng, 31, 7, content::pixel_format::indexed8);
    const auto pal = random_palette(rng);
    const auto copy = content::to_rgba(im, &pal);
    ASSERT_TRUE(copy);
    EXPECT_EQ(write_with_pitch(im, 31 * 4, &pal).rows, copy->pixels);
    // (Every index, and index 0 opaque.)
    content::image all;
    all.width = 256, all.height = 1;
    for (int i = 0; i < 256; ++i)
        all.pixels.push_back(static_cast<std::uint8_t>(i));
    all.pal = pal;
    EXPECT_EQ(write_with_pitch(all, 256 * 4).rows, content::to_rgba(all)->pixels);
}

TEST(PresentCopies, WhatTheCopyRefusesIsRefusedBeforeAnythingIsWritten) {
    std::vector<std::uint8_t> memory(64, 0x11);
    content::image no_palette;
    no_palette.width = 2, no_palette.height = 2;
    no_palette.pixels.assign(4, 1);
    EXPECT_FALSE(content::to_rgba(no_palette));
    EXPECT_FALSE(content::write_rgba(no_palette, memory.data(), 8));
    content::image short_pixels;
    short_pixels.width = 4, short_pixels.height = 4;
    short_pixels.format = content::pixel_format::rgba8;
    short_pixels.pixels.assign(10, 1);
    EXPECT_FALSE(content::write_rgba(short_pixels, memory.data(), 16));
    content::image fine;
    fine.width = 4, fine.height = 1;
    fine.format = content::pixel_format::rgba8;
    fine.pixels.assign(16, 9);
    EXPECT_FALSE(content::write_rgba(fine, memory.data(), 15)) << "rows closer than a row";
    EXPECT_EQ(memory, std::vector<std::uint8_t>(64, 0x11));
}

namespace {

/// A device that "draws" a fixed layer, to try the layer laid over a target.
class fixed_layer final : public render::gpu_surface {
public:
    explicit fixed_layer(content::image layer) : layer_(std::move(layer)) {}
    std::string name() const override { return "fixed"; }
    bool lost() const override { return false; }
    core::result<int> upload_mesh(std::span<const render::gpu_vertex>,
                                  std::span<const std::uint32_t>) override {
        return 0;
    }
    core::result<int> upload_texture(const content::image&) override { return 0; }
    void release_mesh(int) override {}
    void release_texture(int) override {}
    core::result<content::image> draw_layer(int, int, const render::rect&,
                                            std::span<const render::gpu_draw>) override {
        return layer_;
    }

private:
    content::image layer_;
};

} // namespace

TEST(PresentCopies, TheLayerIsLaidOverAsThePixelByPixelCopyDidIt) {
    std::mt19937 rng(3);
    for (const auto& [w, h] : std::vector<std::pair<int, int>>{{1, 1}, {7, 3}, {97, 61}, {960, 540}}) {
        auto layer = random_image(rng, w, h, content::pixel_format::rgba8);
        // (Most of a mesh layer is not drawn: alpha 0.)
        for (std::size_t i = 3; i < layer.pixels.size(); i += 4)
            if (rng() % 3 != 0)
                layer.pixels[i] = 0;
        const auto start = random_image(rng, w, h, content::pixel_format::rgba8).pixels;
        // The copy as the painter made it before.
        auto expected = start;
        for (std::size_t i = 0; i < static_cast<std::size_t>(w) * static_cast<std::size_t>(h); ++i) {
            const auto* from = &layer.pixels[i * 4];
            if (from[3] == 0)
                continue;
            auto* to = expected.data() + i * 4;
            to[0] = from[0], to[1] = from[1], to[2] = from[2], to[3] = 255;
        }
        auto direct = start;
        render::lay_over(layer.pixels.data(), direct.data(),
                         static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
        EXPECT_EQ(direct, expected) << w << "x" << h;
        fixed_layer device(layer);
        auto through = start;
        EXPECT_TRUE(device.draw_layer_over(w, h, {0, 0, w, h}, {}, through.data()));
        EXPECT_EQ(through, expected) << w << "x" << h;
        // A layer of another size is refused, and nothing is written.
        auto untouched = start;
        EXPECT_FALSE(device.draw_layer_over(w + 1, h, {0, 0, w, h}, {}, untouched.data()));
        EXPECT_EQ(untouched, start);
    }
}
