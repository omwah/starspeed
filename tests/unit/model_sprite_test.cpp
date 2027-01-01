// Sprites drawn from a 3D model's clips: how the clips become frames and tags, which way a figure
// faces, the moments that become events, and what an order is refused for.
#include "games/wide/present/model_sprite.h"
#include "moving_models.h"

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <numeric>

namespace {

namespace present = starspeed::games::present;
namespace animation = starspeed::games::animation;
namespace formats = starspeed::formats;

formats::gltf_model read(const starspeed::test::glb_maker& made) {
    auto model = formats::decode_gltf(made.file());
    EXPECT_TRUE(model) << model.error().message;
    return std::move(*model);
}

present::model_sprite_order order_of(std::vector<present::sprite_clip> clips) {
    present::model_sprite_order order;
    order.clips = std::move(clips);
    order.height = 48;
    order.frames_a_second = 10;
    return order;
}

const animation::sprite_tag& tag_of(const animation::sprite_sheet& sheet, const char* name) {
    const int at = sheet.tag_index(name);
    EXPECT_GE(at, 0) << name;
    return sheet.tags[static_cast<std::size_t>(std::max(at, 0))];
}

int ticks_of(const animation::sprite_sheet& sheet, const animation::sprite_tag& tag) {
    int out = 0;
    for (int i = tag.from; i <= tag.to; ++i)
        out += sheet.frames[static_cast<std::size_t>(i)].ticks;
    return out;
}

/// The middle, from the origin, of the pixels of a frame that are mostly of channel `channel`.
double middle_of(const animation::sprite_frame& frame, std::size_t channel) {
    double sum = 0, count = 0;
    const auto& p = frame.picture;
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < p.width; ++x) {
            const auto* const at = &p.pixels[static_cast<std::size_t>(y * p.width + x) * 4];
            if (at[3] > 200 && at[channel] > 2 * at[(channel + 1) % 3] &&
                at[channel] > 2 * at[(channel + 2) % 3])
                sum += frame.part_x + x - frame.origin_x, count += 1;
        }
    EXPECT_GT(count, 0);
    return sum / std::max(count, 1.0);
}

TEST(ModelSprite, AClipGoesRoundInItsOwnTimeAndOnePlayedOnceEndsAtItsEnd) {
    const auto model = read(starspeed::test::gate_maker());
    const auto made = present::sprite_of_model(
        model,
        order_of({{"open", "", false, {}}, {"swing", "shut", true, {}}, {"", "still", false, {}}}));
    ASSERT_TRUE(made) << made.error().message;
    const auto& sheet = made->sheet;
    const auto& open = tag_of(sheet, "open");
    EXPECT_EQ(open.to - open.from + 1, 20);
    EXPECT_EQ(ticks_of(sheet, open), 140); // (two seconds)
    EXPECT_EQ(open.repeat, 0);
    const auto& shut = tag_of(sheet, "shut");
    EXPECT_EQ(shut.to - shut.from + 1, 11); // (the clip's last moment has a frame)
    EXPECT_EQ(shut.repeat, 1);
    const auto& still = tag_of(sheet, "still");
    EXPECT_EQ(still.from, still.to);
    for (const auto& frame : sheet.frames)
        EXPECT_TRUE(frame.w == sheet.frames.front().w && frame.h == sheet.frames.front().h);
}

TEST(ModelSprite, AWayTurnsTheModelTheWayARoomMeansIt) {
    // (The gate's green door hangs to its own left: x goes there, as the front is +z.)
    const auto model = read(starspeed::test::gate_maker());
    auto order = order_of({{"", "gate", false, {}}});
    order.ways.clear();
    for (const char* way : {"s", "e", "n", "w"})
        order.ways.push_back({way, *present::turn_of_way(way)});
    const auto made = present::sprite_of_model(model, order);
    ASSERT_TRUE(made) << made.error().message;
    const auto door = [&](const char* tag) {
        return middle_of(
            made->sheet.frames[static_cast<std::size_t>(tag_of(made->sheet, tag).from)], 1);
    };
    // Facing the viewer, its left is the picture's right; from behind, the other way round.
    EXPECT_GT(door("gate_s"), 10);
    EXPECT_LT(door("gate_n"), -10);
    EXPECT_LT(std::abs(door("gate_w")), 8);
    EXPECT_FALSE(present::turn_of_way("up"));
}

TEST(ModelSprite, NothingIsBehindTheModelAndTheSameOrderGivesTheSamePixels) {
    const auto model = read(starspeed::test::arm_maker());
    const auto order = order_of({{"bend", "", false, {}}});
    const auto one = present::sprite_of_model(model, order),
               two = present::sprite_of_model(model, order);
    ASSERT_TRUE(one && two);
    ASSERT_EQ(one->sheet.frames.size(), two->sheet.frames.size());
    for (std::size_t i = 0; i < one->sheet.frames.size(); ++i)
        EXPECT_EQ(one->sheet.frames[i].picture.pixels, two->sheet.frames[i].picture.pixels);
    EXPECT_NE(one->sheet.frames.front().picture.pixels, one->sheet.frames.back().picture.pixels);
    // (The bent arm leaves a corner of the frame free.)
    const auto& last = one->sheet.frames.back();
    bool clear = last.picture.width < last.w || last.picture.height < last.h;
    for (std::size_t i = 3; i < last.picture.pixels.size(); i += 4)
        clear = clear || last.picture.pixels[i] == 0;
    EXPECT_TRUE(clear);
}

TEST(ModelSprite, AMomentOfAClipIsAnEventOfEachWaysFrame) {
    const auto model = read(starspeed::test::gate_maker());
    auto order = order_of({{"open", "", false, {{1.0, "creak"}}}});
    order.ways = {{"s", 0}, {"n", 180}};
    const auto made = present::sprite_of_model(model, order);
    ASSERT_TRUE(made) << made.error().message;
    for (const char* name : {"open_s", "open_n"}) {
        const auto& tag = tag_of(made->sheet, name);
        ASSERT_EQ(tag.events.size(), 1u) << name;
        EXPECT_EQ(tag.events.front().name, "creak");
    }
    order.clips.front().moments = {{3.0, "late"}};
    EXPECT_FALSE(present::sprite_of_model(model, order));
}

TEST(ModelSprite, WhatCannotBeDrawnIsToldInWords) {
    const auto model = read(starspeed::test::gate_maker());
    const auto told = [&](const present::model_sprite_order& order, const char* words) {
        const auto made = present::sprite_of_model(model, order);
        ASSERT_FALSE(made) << words;
        EXPECT_NE(made.error().message.find(words), std::string::npos) << made.error().message;
    };
    told(order_of({}), "open, swing");
    told(order_of({{"close", "", false, {}}}), "'close'");
    told(order_of({{"open", "a/b", false, {}}}), "'a/b'");
    told(order_of({{"open", "x", false, {}}, {"swing", "x", false, {}}}), "'x'");
    auto order = order_of({{"open", "", false, {}}});
    for (const double rate : {0.0, -1.0, 1e300, std::numeric_limits<double>::quiet_NaN()}) {
        order.frames_a_second = rate;
        told(order, "frames a second");
    }
    order = order_of({{"open", "", false, {}}});
    order.height = 4096;
    told(order, "at most 4096 each way");
    order.height = 1500;
    order.frames_a_second = 30;
    told(order, "one sheet");
    order.height = std::numeric_limits<double>::infinity();
    told(order, "height");
    order = order_of({{"open", "", false, {}}});
    order.scale = 1e9;
    told(order, "pixels to a unit");
    order.scale = 1e-3; // (so small that hardly a pixel is left)
    EXPECT_TRUE(present::sprite_of_model(model, order));
}

} // namespace
