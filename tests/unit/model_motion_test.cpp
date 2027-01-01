// What moves in a model: its parts, skins and clips as they are read, damaged ones too; where a
// clip has each part at a moment; and the pictures of a model posed, which are those of the same
// model made so.
#include "games/wide/present/mesh_pose.h"
#include "unit/mesh_scenes.h"
#include "unit/moving_models.h"
#include "wide/formats/gltf_read.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <numbers>
#include <set>
#include <span>

using namespace starspeed;
using namespace starspeed::games;

namespace {

present::mesh_model made(const test::glb_maker& maker, float scale = 1) {
    const auto read = formats::decode_gltf(maker.file());
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return read ? present::make_mesh_model(*read, scale) : present::mesh_model{};
}

/// The turn about the up axis by `turns` of a whole one, as a pose has it (right, ahead, up).
std::array<std::array<double, 3>, 3> heading(double turns) {
    const double a = turns * 2 * std::numbers::pi, c = std::cos(a), s = std::sin(a);
    return {{{c, s, 0}, {-s, c, 0}, {0, 0, 1}}};
}

/// Draws `model` in `pose` ahead and a little below with `painter`, and returns the picture.
std::vector<std::uint8_t> drawn(const present::mesh_model& model, const present::model_pose* pose) {
    const auto painter =
        present::make_software_painter([&model](const present::model_ref&) { return &model; });
    test::rgba_canvas canvas(160, 100, 1);
    auto view = test::straight_view(160, 100);
    view.shaded = true;
    painter->begin(view, canvas.target());
    auto object = test::object_at(0, 30, -3, test::identity_q15());
    object.pose = pose;
    painter->draw(object);
    painter->end();
    return canvas.rgba;
}

std::size_t differing(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    std::size_t out = 0;
    for (std::size_t i = 0; i + 3 < a.size(); i += 4)
        out += !std::equal(a.begin() + static_cast<std::ptrdiff_t>(i),
                           a.begin() + static_cast<std::ptrdiff_t>(i + 4),
                           b.begin() + static_cast<std::ptrdiff_t>(i));
    return out;
}

} // namespace

TEST(model_motion, a_files_parts_and_clips_are_read_and_a_clip_moves_what_it_names) {
    const auto read = formats::decode_gltf(test::gate_maker().file());
    ASSERT_TRUE(read);
    ASSERT_TRUE(read->motion) << read->motion_fault;
    const auto& motion = *read->motion;
    ASSERT_TRUE(motion.clip("open"));
    EXPECT_FALSE(motion.clip("shut"));
    EXPECT_DOUBLE_EQ(motion.clip("open")->seconds, 2);
    const int door = motion.node("door");
    ASSERT_GE(door, 0);
    const auto at = [&](double seconds) {
        return formats::places_at(motion, motion.clip("open"),
                                  seconds)[static_cast<std::size_t>(door)]
            .origin();
    };
    EXPECT_NEAR(at(0)[1], 2, 1e-6);
    EXPECT_NEAR(at(1)[1], 4, 1e-6);
    EXPECT_NEAR(at(2)[1], 6, 1e-6);
    // (Before its first moment and past its last, it is as it is there.)
    EXPECT_NEAR(at(-5)[1], 2, 1e-6);
    EXPECT_NEAR(at(99)[1], 6, 1e-6);
}

TEST(model_motion, clips_that_step_and_that_curve_are_read_as_the_file_says) {
    auto maker = test::gate_maker();
    maker.json["animations"][0]["samplers"][0]["interpolation"] = "STEP";
    const auto steps = formats::decode_gltf(maker.file());
    ASSERT_TRUE(steps && steps->motion);
    const auto door = static_cast<std::size_t>(steps->motion->node("door"));
    EXPECT_NEAR(
        formats::places_at(*steps->motion, steps->motion->clip("open"), 1.9)[door].origin()[1], 2,
        1e-6);
    // (A curve that leaves and comes at rest: half way at half time, slower at its ends.)
    const int values = maker.floats({0, 0, 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 1, 6, 0, 0, 0, 0}, 3);
    maker.json["animations"][0]["samplers"][0]["interpolation"] = "CUBICSPLINE";
    maker.json["animations"][0]["samplers"][0]["output"] = values;
    const auto curves = formats::decode_gltf(maker.file());
    ASSERT_TRUE(curves && curves->motion) << curves->motion_fault;
    const auto height = [&](double s) {
        return formats::places_at(*curves->motion, curves->motion->clip("open"), s)[door]
            .origin()[1];
    };
    EXPECT_NEAR(height(1), 4, 1e-6);
    EXPECT_NEAR(height(0.2), 2 + 4 * (3 * 0.01 - 2 * 0.001), 1e-5);
}

TEST(model_motion, a_damaged_motion_is_told_of_and_the_model_stays_whole_and_still) {
    const auto fault = [](const test::glb_maker& maker, const char* says) {
        const auto read = formats::decode_gltf(maker.file());
        ASSERT_TRUE(read) << says << ": " << read.error().message;
        EXPECT_FALSE(read->motion) << says;
        EXPECT_NE(read->motion_fault.find(says), std::string::npos) << read->motion_fault;
        EXPECT_FALSE(read->meshes.empty());
        // (And it is drawn, as it was before it could move.)
        const auto model = present::make_mesh_model(*read, 1);
        present::model_pose pose;
        pose.clip = "open";
        EXPECT_EQ(drawn(model, &pose), drawn(model, nullptr));
    };
    {
        auto maker = test::arm_maker();
        maker.json["meshes"][0]["primitives"][0]["attributes"]["JOINTS_0"] =
            maker.words(std::vector<std::uint16_t>(48, 7), 4);
        fault(maker, "joint");
    }
    {
        auto maker = test::arm_maker();
        maker.json["meshes"][0]["primitives"][0]["attributes"].erase("WEIGHTS_0");
        fault(maker, "beam");
    }
    {
        auto maker = test::arm_maker();
        maker.json["meshes"][0]["primitives"][0]["attributes"]["WEIGHTS_0"] =
            maker.floats(std::vector<float>(48, std::numeric_limits<float>::quiet_NaN()), 4);
        fault(maker, "beam");
    }
    {
        auto maker = test::arm_maker();
        maker.json["skins"][0]["inverseBindMatrices"] =
            maker.floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, 16);
        fault(maker, "skin");
    }
    {
        auto maker = test::gate_maker();
        maker.json["animations"][0]["samplers"][0]["input"] = maker.floats({2, 0}, 1);
        fault(maker, "open");
    }
    {
        auto maker = test::gate_maker();
        maker.json["animations"][0]["samplers"][0]["output"] =
            maker.floats({1, 2, 0, std::numeric_limits<float>::infinity(), 6, 0}, 3);
        fault(maker, "open");
    }
}

TEST(model_motion, a_file_whose_numbers_add_up_past_the_largest_there_is_is_refused) {
    // (Sums of these come round to a few bytes: taken at their word they lie in the file.)
    constexpr std::int64_t huge = std::numeric_limits<std::int64_t>::max();
    {
        auto maker = test::gate_maker();
        const int at = maker.floats({0, 0, 0, 1, 0, 0, 0, 1, 0}, 3);
        maker.json["accessors"][static_cast<std::size_t>(at)]["byteOffset"] = huge;
        maker.json["bufferViews"][static_cast<std::size_t>(at)]["byteStride"] = std::int64_t{1}
                                                                                << 62;
        maker.json["meshes"][0]["primitives"][0] = {{"attributes", {{"POSITION", at}}}};
        EXPECT_FALSE(formats::decode_gltf(maker.file()));
        EXPECT_FALSE(formats::decode_gltf_motion(maker.file()));
    }
    {
        auto maker = test::gate_maker();
        const int at = maker.floats({0, 2}, 1);
        auto& times = maker.json["accessors"][static_cast<std::size_t>(at)];
        times["count"] = 3;
        times["byteOffset"] = huge;
        maker.json["bufferViews"][static_cast<std::size_t>(at)]["byteStride"] = std::int64_t{1}
                                                                                << 62;
        maker.json["animations"][0]["samplers"][0]["input"] = at;
        EXPECT_FALSE(formats::decode_gltf_motion(maker.file()));
    }
}

TEST(model_motion, a_small_file_that_asks_for_countless_joints_of_each_point_stays_still) {
    auto maker = test::arm_maker();
    auto& attributes = maker.json["meshes"][0]["primitives"][0]["attributes"];
    const int joints = attributes["JOINTS_0"], weights = attributes["WEIGHTS_0"];
    for (int n = 1; n < 2000; ++n) {
        attributes["JOINTS_" + std::to_string(n)] = joints;
        attributes["WEIGHTS_" + std::to_string(n)] = weights;
    }
    for (int n = 0; n < 1000; ++n)
        maker.json["nodes"].push_back({{"mesh", 0}, {"skin", 0}});
    const auto read = formats::decode_gltf(maker.file());
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_FALSE(read->motion);
    EXPECT_FALSE(read->motion_fault.empty());
}

TEST(model_motion, a_clip_that_sends_a_part_past_all_numbers_does_no_harm) {
    const float far = std::numeric_limits<float>::max();
    auto maker = test::gate_maker();
    maker.json["animations"][0]["samplers"][0]["output"] =
        maker.floats({far, -far, far, -far, far, -far}, 3);
    maker.json["animations"][1]["channels"][0]["target"]["path"] = "scale";
    maker.json["animations"][1]["samplers"][0]["output"] =
        maker.floats({far, far, far, -far, -far, -far}, 3);
    const auto model = made(maker, 1000);
    for (const char* const clip : {"open", "swing"})
        for (const double seconds : {0.0, 0.3, 1.0, 2.0}) {
            present::model_pose pose;
            pose.clip = clip, pose.seconds = seconds;
            present::posed_mesh posed;
            ASSERT_TRUE(present::pose_mesh(model, nullptr, pose, posed));
            for (const auto& part : posed.model.parts)
                for (const auto& p : part.points)
                    for (const float v : {p.x, p.y, p.z, p.nx, p.ny, p.nz})
                        ASSERT_TRUE(std::isfinite(v) && std::abs(v) <= 1e12f) << clip << v;
            (void)drawn(model, &pose);
            const present::carried_parts parts(*model.rig->motion, 1000, pose);
            if (const auto door = parts.of("door")) {
                for (const auto& at : {door->place({1, 2, 3}), door->way({0, 1, 0})})
                    for (const float v : at)
                        EXPECT_TRUE(std::isfinite(v));
            }
        }
}

TEST(model_motion, names_written_with_numbers_for_their_letters_are_read_as_meant) {
    auto maker = test::gate_maker();
    maker.json["animations"][0]["name"] = "ouvr\xC3\xA9 \"1\"";
    maker.json["nodes"][2]["name"] = "t\xC3\xBCr \xF0\x9F\x9A\xAA";
    // (As Blender writes them: every letter past ASCII as \\u and its number.)
    const auto read = formats::decode_gltf_motion(maker.file(true));
    ASSERT_TRUE(read && read->motion);
    EXPECT_TRUE(read->motion->clip("ouvr\xC3\xA9 \"1\""));
    EXPECT_GE(read->motion->node("t\xC3\xBCr \xF0\x9F\x9A\xAA"), 0);
}

TEST(model_motion, a_model_put_where_another_was_is_posed_from_its_own_points) {
    auto model = made(test::gate_maker());
    present::model_pose pose;
    pose.clip = "open", pose.seconds = 2;
    present::posed_meshes poses;
    poses.begin();
    ASSERT_TRUE(poses.take(model, nullptr, pose));
    model = made(test::gate_maker(), 2);
    const auto again = poses.take(model, nullptr, pose);
    ASSERT_TRUE(again && again->model.box);
    EXPECT_NEAR(again->model.box->hi[1], 20, 1e-4);
}

TEST(model_motion, a_model_in_a_pose_that_moves_nothing_is_drawn_as_without_one) {
    for (const auto& model : {made(test::gate_maker()), made(test::arm_maker())}) {
        ASSERT_TRUE(model.rig);
        const present::model_pose still;
        EXPECT_EQ(drawn(model, &still), drawn(model, nullptr));
    }
    // (Nor is a clip or a part the model has not anything to it.)
    const auto gate = made(test::gate_maker());
    present::model_pose other;
    other.clip = "no such clip";
    other.parts.push_back({"no such part", heading(0.2), {3, 3, 3}});
    EXPECT_EQ(drawn(gate, &other), drawn(gate, nullptr));
}

TEST(model_motion, a_posed_model_is_drawn_as_one_whose_file_has_its_parts_there) {
    const auto gate = made(test::gate_maker());
    // The clip "open" at its end: the door four higher.
    auto open = test::gate_maker();
    open.json["nodes"][2]["translation"] = {1, 6, 0};
    present::model_pose pose;
    pose.clip = "open";
    pose.seconds = 2;
    EXPECT_GT(differing(drawn(gate, &pose), drawn(gate, nullptr)), 100u);
    EXPECT_LE(differing(drawn(gate, &pose), drawn(made(open), nullptr)), 2u);
    // The door slid by a script: 2 to the right, 1 ahead, 3 up (the file's -x, +z and +y).
    auto slid = test::gate_maker();
    slid.json["nodes"][2]["translation"] = {-1, 5, 1};
    present::model_pose by_hand;
    by_hand.parts.push_back({"door", heading(0), {2, 1, 3}});
    EXPECT_LE(differing(drawn(gate, &by_hand), drawn(made(slid), nullptr)), 2u);
    // And both, one over the other.
    slid.json["nodes"][2]["translation"] = {-1, 9, 1};
    by_hand.clip = "open", by_hand.seconds = 2;
    EXPECT_LE(differing(drawn(gate, &by_hand), drawn(made(slid), nullptr)), 2u);
}

TEST(model_motion, a_turned_part_carries_what_hangs_on_it_about_its_own_origin) {
    // (The post's origin is the model's: turned, the whole gate turns as its body would.)
    const auto gate = made(test::gate_maker());
    present::model_pose pose;
    pose.parts.push_back({"post", heading(0.125), {0, 0, 0}});
    auto turned = test::gate_maker();
    // (A turn to the right, which is the file's -x, from ahead, its z.)
    const double half = -0.125 * std::numbers::pi;
    turned.json["nodes"][1]["rotation"] = {0, std::sin(half), 0, std::cos(half)};
    const auto one = drawn(gate, &pose);
    EXPECT_LE(differing(one, drawn(made(turned), nullptr)), 2u);
    EXPECT_GT(differing(one, drawn(gate, nullptr)), 100u);
}

TEST(model_motion, a_skinned_point_goes_where_its_joints_take_it) {
    const auto arm = made(test::arm_maker());
    present::model_pose pose;
    pose.clip = "bend";
    pose.seconds = 1;
    present::posed_mesh posed;
    ASSERT_TRUE(present::pose_mesh(arm, nullptr, pose, posed));
    const auto& points = posed.model.parts[0].points;
    ASSERT_EQ(points.size(), 12u);
    // (The model's x and z are the file's turned half about: x is the other way.)
    // The foot stays; the top, 4 above the elbow, lies 4 to the side of it.
    EXPECT_NEAR(points[0].x, 1, 1e-5);
    EXPECT_NEAR(points[0].y, 0, 1e-5);
    EXPECT_NEAR(points[8].x, 4, 1e-5);
    EXPECT_NEAR(points[8].y, 3, 1e-5);
    EXPECT_NEAR(points[9].x, 4, 1e-5);
    EXPECT_NEAR(points[9].y, 5, 1e-5);
    // The middle is half way between what the two joints would have of it.
    EXPECT_NEAR(points[4].x, 0.5, 1e-5);
    EXPECT_NEAR(points[4].y, 3.5, 1e-5);
    // Its box holds every point, and the one worked out without them holds that.
    const auto box = present::posed_box(arm, nullptr, pose);
    ASSERT_TRUE(box && posed.model.box);
    for (std::size_t k = 0; k < 3; ++k) {
        EXPECT_LE(box->lo[k], posed.model.box->lo[k] + 1e-4f);
        EXPECT_GE(box->hi[k], posed.model.box->hi[k] - 1e-4f);
    }
}

TEST(model_motion, a_skinned_mesh_that_nothing_moves_is_where_its_joints_have_it) {
    // The part the mesh is has a hundredth of its skin's size: the format says to heed the skin.
    auto maker = test::arm_maker();
    maker.json["nodes"][1]["scale"] = {0.01, 0.01, 0.01};
    const auto arm = made(maker), plain = made(test::arm_maker());
    const auto still = [](const present::mesh_model& model) { return model.parts[0].points; };
    present::model_pose pose;
    pose.clip = "bend";
    pose.seconds = 1;
    present::posed_mesh bent, as_plain;
    ASSERT_TRUE(present::pose_mesh(arm, nullptr, pose, bent));
    ASSERT_TRUE(present::pose_mesh(plain, nullptr, pose, as_plain));
    ASSERT_EQ(still(arm).size(), still(plain).size());
    for (std::size_t n = 0; n < still(arm).size(); ++n) {
        EXPECT_NEAR(still(arm)[n].x, still(plain)[n].x, 1e-5);
        EXPECT_NEAR(still(arm)[n].y, still(plain)[n].y, 1e-5);
        EXPECT_NEAR(bent.model.parts[0].points[n].x, as_plain.model.parts[0].points[n].x, 1e-5);
        EXPECT_NEAR(bent.model.parts[0].points[n].y, as_plain.model.parts[0].points[n].y, 1e-5);
    }
}

TEST(model_motion, what_is_fixed_to_a_part_is_carried_with_it) {
    const auto gate = made(test::gate_maker(), 10);
    present::model_pose pose;
    pose.clip = "open";
    pose.seconds = 1;
    const present::carried_parts parts(*gate.rig->motion, 10, pose);
    const auto door = parts.of("door");
    ASSERT_TRUE(door);
    EXPECT_FALSE(parts.of("window"));
    const auto at = door->place({5, 6, 7}), way = door->way({0, 1, 0});
    EXPECT_NEAR(at[0], 5, 1e-4);
    EXPECT_NEAR(at[1], 6, 1e-4);
    EXPECT_NEAR(at[2], 27, 1e-4);
    EXPECT_NEAR(way[1], 1, 1e-6);
}

namespace {

/// A GPU that notes the points of the meshes it holds, as they are when a layer is drawn.
class noting_gpu final : public render::gpu_surface {
public:
    explicit noting_gpu(bool updates) : updates_(updates) {}
    std::string name() const override { return "notes"; }
    bool lost() const override { return false; }
    core::result<int> upload_mesh(std::span<const render::gpu_vertex> points,
                                  std::span<const std::uint32_t>) override {
        ++uploads;
        meshes[next].assign(points.begin(), points.end());
        return next++;
    }
    core::result<void> update_meshes(std::span<const render::mesh_update> updates) override {
        if (!updates_)
            return gpu_surface::update_meshes(updates);
        ++sendings;
        for (const auto& u : updates) {
            EXPECT_EQ(meshes.at(u.mesh).size(), u.points.size());
            meshes[u.mesh].assign(u.points.begin(), u.points.end());
        }
        return {};
    }
    core::result<int> upload_texture(const content::image&) override { return next++; }
    void release_mesh(int mesh) override { meshes.erase(mesh); }
    void release_texture(int) override {}
    core::result<content::image> draw_layer(int width, int height, const render::rect&,
                                            std::span<const render::gpu_draw> draws) override {
        drawn.clear();
        for (const auto& d : draws)
            if (meshes.contains(d.mesh))
                drawn.push_back(meshes.at(d.mesh));
        content::image layer;
        layer.width = width, layer.height = height;
        layer.format = content::pixel_format::rgba8;
        layer.pixels.assign(static_cast<std::size_t>(width * height) * 4, 0);
        return layer;
    }
    std::map<int, std::vector<render::gpu_vertex>> meshes;
    std::vector<std::vector<render::gpu_vertex>> drawn;
    int next = 1, uploads = 0, sendings = 0;

private:
    bool updates_;
};

float highest(const std::vector<render::gpu_vertex>& points) {
    float out = -1e9f;
    for (const auto& p : points)
        out = std::max(out, p.y);
    return out;
}

} // namespace

TEST(model_motion, the_gpu_draws_each_body_in_its_own_pose_whether_or_not_it_can_change_meshes) {
    const auto gate = made(test::gate_maker());
    for (const bool updates : {true, false}) {
        auto device = std::make_shared<noting_gpu>(updates);
        const auto painter =
            present::make_gpu_painter([&gate](const present::model_ref&) { return &gate; }, device);
        present::model_pose open;
        open.clip = "open";
        for (int picture = 0; picture < 4; ++picture) {
            test::rgba_canvas canvas(160, 100, 1);
            painter->begin(test::straight_view(160, 100), canvas.target());
            // (Two gates: one as its file leaves it, one opening.)
            auto object = test::object_at(0, 40, -3, test::identity_q15());
            painter->draw(object);
            open.seconds = 0.5 * picture;
            object.pose = &open;
            painter->draw(object);
            painter->end();
            ASSERT_EQ(device->drawn.size(), 6u);
            EXPECT_NEAR(highest(device->drawn[1]), 6, 1e-4);
            EXPECT_NEAR(highest(device->drawn[4]), 6 + picture, 1e-4) << picture;
        }
        if (updates) {
            EXPECT_GT(device->sendings, 0);
            EXPECT_LE(device->uploads, 8); // (nothing is uploaded anew for a pose)
        }
    }
}

TEST(model_motion, a_stretched_parts_normals_stay_square_to_its_faces_and_one_long) {
    // (A slope whose normal is (1, 1, 0) over the root of two, twice as high and as large again.)
    test::glb_maker maker;
    const float half = std::sqrt(0.5f);
    const int points = maker.floats({1, 0, 0, 0, 1, 0, 0, 1, 1}, 3),
              normals = maker.floats({half, half, 0, half, half, 0, half, half, 0}, 3);
    maker.json["meshes"] = {
        {{"primitives", {{{"attributes", {{"POSITION", points}, {"NORMAL", normals}}}}}}}};
    const auto read_as = [&](const nlohmann::json& scale) {
        maker.json["nodes"] = {{{"mesh", 0}, {"scale", scale}}};
        const auto read = formats::decode_gltf(maker.file());
        EXPECT_TRUE(read);
        return read ? read->meshes.at(0).normals.at(0) : std::array<float, 3>{};
    };
    for (const float size : {1.0f, 0.01f, 40.0f}) {
        const auto n = read_as({size, size, size});
        EXPECT_NEAR(n[0], half, 1e-5) << size;
        EXPECT_NEAR(n[1], half, 1e-5) << size;
    }
    // (The slope goes from (1, 0) to (0, 2) now, and its normal leans as (2, 1).)
    const auto n = read_as({1, 2, 1});
    EXPECT_NEAR(n[0], 2 / std::sqrt(5.0f), 1e-5);
    EXPECT_NEAR(n[1], 1 / std::sqrt(5.0f), 1e-5);
    // (Mirrored, it still leans the way the face does.)
    const auto m = read_as({-1, 1, 1});
    EXPECT_NEAR(m[0], -half, 1e-5);
    EXPECT_NEAR(m[1], half, 1e-5);
}

TEST(model_motion, a_clip_is_laid_over_the_ones_before_it_by_its_share) {
    const auto read = formats::decode_gltf(test::gate_maker().file());
    ASSERT_TRUE(read && read->motion);
    const auto& motion = *read->motion;
    const auto door = static_cast<std::size_t>(motion.node("door"));
    const auto* const open = motion.clip("open");
    const auto at = [&](std::vector<formats::clip_moment> moments) {
        return formats::places_at(motion, moments)[door];
    };
    EXPECT_NEAR(at({{open, 2, 1}, {open, 0, 0.25}}).origin()[1], 5, 1e-6);
    EXPECT_NEAR(at({{open, 2, 1}, {open, 0, 1}}).origin()[1], 2, 1e-6);
    // (Each over all before it, and the model as its file leaves it is one of them.)
    EXPECT_NEAR(at({{open, 2, 1}, {open, 0, 0.5}, {nullptr, 0, 0.5}}).origin()[1], 3, 1e-6);
    // Half way through two turns it is still a turn: nothing of the door shrinks.
    const auto half = at({{motion.clip("swing"), 0, 1}, {motion.clip("swing"), 1, 0.5}});
    EXPECT_NEAR(formats::determinant(half), 1, 1e-6);
}

namespace {

/// The gate with a clip "shake" that moves its post as well as the door that hangs on it.
test::glb_maker shaken_gate() {
    auto maker = test::gate_maker();
    const int times = maker.floats({0, 1}, 1), post = maker.floats({0, 0, 0, 3, 0, 0}, 3),
              door = maker.floats({1, 2, 0, 1, 3, 0}, 3);
    maker.json["animations"].push_back(
        {{"name", "shake"},
         {"samplers", {{{"input", times}, {"output", post}}, {{"input", times}, {"output", door}}}},
         {"channels",
          {{{"sampler", 0}, {"target", {{"node", 1}, {"path", "translation"}}}},
           {{"sampler", 1}, {"target", {{"node", 2}, {"path", "translation"}}}}}}});
    return maker;
}

formats::model_motion motion_of(const test::glb_maker& maker) {
    const auto read = formats::decode_gltf(maker.file());
    EXPECT_TRUE(read && read->motion);
    return read && read->motion ? *read->motion : formats::model_motion{};
}

} // namespace

TEST(model_motion, clips_made_for_the_same_skeleton_move_another_model_by_its_own_measure) {
    const auto from = motion_of(shaken_gate());
    auto taller = shaken_gate();
    taller.json.erase("animations");
    taller.json["nodes"][2]["translation"] = {2, 4, 0};
    // (Its parts in another order: they go by their names.)
    taller.json["nodes"].push_back({{"name", "flag"}});
    const auto to = motion_of(taller);
    const auto fitted = formats::clips_for(to, from);
    ASSERT_TRUE(fitted) << fitted.error().message;
    EXPECT_TRUE(fitted->lacking.empty());
    ASSERT_EQ(fitted->clips.size(), 3u);
    const auto door = static_cast<std::size_t>(to.node("door"));
    EXPECT_NEAR(formats::places_at(to, &fitted->clips[0], 0)[door].origin()[1], 4, 1e-5);
    EXPECT_NEAR(formats::places_at(to, &fitted->clips[0], 2)[door].origin()[1], 12, 1e-5)
        << "twice as far for a door that hangs twice as high";
}

TEST(model_motion, clips_made_for_another_skeleton_are_refused_with_what_does_not_fit) {
    const auto from = motion_of(shaken_gate());
    const auto refused = [&](const test::glb_maker& maker, const char* part) {
        const auto fitted = formats::clips_for(motion_of(maker), from);
        ASSERT_FALSE(fitted) << part;
        EXPECT_NE(fitted.error().message.find(part), std::string::npos) << fitted.error().message;
    };
    auto lacks = shaken_gate();
    lacks.json["nodes"][1]["name"] = "pillar";
    refused(lacks, "'post'");
    auto apart = shaken_gate();
    apart.json["nodes"][0]["children"] = {1, 2};
    apart.json["nodes"][1].erase("children");
    refused(apart, "'door'");
    auto other_way = shaken_gate();
    other_way.json["nodes"][2]["translation"] = {1, -2, 0};
    refused(other_way, "'door'");
    // A limb's end may be missing.
    auto no_door = shaken_gate();
    no_door.json["nodes"][2]["name"] = "hatch";
    const auto fitted = formats::clips_for(motion_of(no_door), from);
    ASSERT_TRUE(fitted) << fitted.error().message;
    EXPECT_EQ(fitted->lacking, std::vector<std::string>{"door"});
}

// ---- faces -------------------------------------------------------------------------------------

namespace {

present::model_pose shaped(const std::string& shape, double level) {
    present::model_pose pose;
    pose.shapes = {{shape, level}};
    return pose;
}

/// The points of `a` and of `b`, which are as many, are in the same places.
void same_places(const present::mesh_model& a, const present::mesh_model& b) {
    ASSERT_EQ(a.parts.size(), b.parts.size());
    for (std::size_t p = 0; p < a.parts.size(); ++p) {
        ASSERT_EQ(a.parts[p].points.size(), b.parts[p].points.size());
        for (std::size_t i = 0; i < a.parts[p].points.size(); ++i) {
            const auto &u = a.parts[p].points[i], &v = b.parts[p].points[i];
            EXPECT_NEAR(u.x, v.x, 1e-4);
            EXPECT_NEAR(u.y, v.y, 1e-4);
            EXPECT_NEAR(u.z, v.z, 1e-4);
        }
    }
}

} // namespace

TEST(model_motion, a_face_given_shapes_is_the_one_whose_file_has_it_so) {
    const auto plain = made(test::face_maker(), 2);
    ASSERT_TRUE(plain.rig);
    EXPECT_EQ(plain.rig->shapes.size(), 2u);
    auto pose = shaped("mouth_open", 1);
    pose.shapes.push_back({"smile", 0.5});
    present::posed_mesh posed;
    present::pose_mesh(plain, nullptr, pose, posed);
    same_places(posed.model, made(test::face_maker(1, 0.5f), 2));
    EXPECT_GT(differing(drawn(plain, nullptr), drawn(plain, &pose)), 50u) << "and is drawn so";
    // The box it is judged by takes in all of it.
    const auto box = present::posed_box(plain, nullptr, pose);
    ASSERT_TRUE(box && posed.model.box);
    for (std::size_t k = 0; k < 3; ++k) {
        EXPECT_LE(box->lo[k], posed.model.box->lo[k] + 1e-4f);
        EXPECT_GE(box->hi[k], posed.model.box->hi[k] - 1e-4f);
    }
    // And back: a face that had a shape at rest, with it taken away by a clip that gives none.
    pose = {};
    pose.clip = "grin";
    present::pose_mesh(made(test::face_maker(1, 0.5f), 2), nullptr, pose, posed);
    same_places(posed.model, plain);
}

TEST(model_motion, a_clip_moves_the_shapes_and_a_script_adds_to_it_up_to_the_whole) {
    const auto face = made(test::face_maker());
    auto pose = shaped("smile", 0.25);
    pose.clip = "grin";
    const auto moved = [&](double seconds) {
        pose.seconds = seconds;
        present::posed_mesh posed;
        present::pose_mesh(face, nullptr, pose, posed);
        // (The game has the model's right to the left of the file's.)
        return std::abs(static_cast<double>(posed.model.parts[0].points[0].x -
                                            face.parts[0].points[0].x)) /
               2;
    };
    EXPECT_NEAR(moved(0), 0.25, 1e-5);
    EXPECT_NEAR(moved(0.5), 0.75, 1e-5);
    EXPECT_NEAR(moved(1), 1, 1e-5) << "no farther than all of it";
    pose.shapes = {{"smile", 1.5}};
    EXPECT_NEAR(moved(0), 1.5, 1e-5) << "but as far as one of them goes alone";
    pose.shapes = {{"frown", 1}};
    EXPECT_NEAR(moved(0.5), 0.5, 1e-5) << "a shape it has not does nothing";
}

TEST(model_motion, a_clip_laid_over_others_moves_its_own_shapes_alone_and_by_its_share) {
    const auto read = formats::decode_gltf(test::face_maker(0.5f, 0).file());
    ASSERT_TRUE(read && read->motion);
    const auto& face = *read->motion;
    // (One clip moves the second shape, and the other the first.)
    const auto one_shape = [&](int shape) {
        auto clip = face.clips.at(0);
        clip.channels.at(0).shapes = {shape};
        clip.channels.at(0).values = {0, 1};
        return clip;
    };
    const auto smile = one_shape(1), open = one_shape(0);
    const auto levels = [&](std::vector<formats::clip_moment> moments) {
        return formats::shapes_at(face, moments)[0];
    };
    auto now = levels({{&smile, 1, 0.5, true}});
    EXPECT_NEAR(now[0], 0.5, 1e-6) << "what it does not move stays as the file leaves it";
    EXPECT_NEAR(now[1], 0.5, 1e-6) << "the first of them counts by its share too";
    now = levels({{&open, 1, 1, true}, {&smile, 1, 1, true}, {nullptr, 0, 0}});
    EXPECT_NEAR(now[0], 1, 1e-6) << "and as the ones before have it";
    EXPECT_NEAR(now[1], 1, 1e-6);
    now = levels({{&open, 1}, {&smile, 1, 1}});
    EXPECT_NEAR(now[0], 0.5, 1e-6) << "where one that takes the place of the others does not";
}

TEST(model_motion, damaged_shapes_are_left_out_or_refused_and_never_read_out_of_bounds) {
    const auto read = [](const test::glb_maker& maker) {
        auto out = formats::decode_gltf(maker.file());
        EXPECT_TRUE(out) << (out ? "" : out.error().message);
        EXPECT_TRUE(!out || !out->meshes.empty());
        return out ? std::move(*out) : formats::gltf_model{};
    };
    EXPECT_TRUE(read(test::face_maker()).ignored.empty());
    {
        auto maker = test::face_maker();
        maker.json["meshes"][0]["primitives"][0]["targets"][0]["POSITION"] =
            maker.floats({1, 2, 3}, 3);
        EXPECT_FALSE(formats::decode_gltf(maker.file())) << "a shape of too few points";
    }
    {
        auto maker = test::face_maker();
        std::vector<float> wrong(24, std::numeric_limits<float>::quiet_NaN());
        maker.json["meshes"][0]["primitives"][0]["targets"][1]["POSITION"] = maker.floats(wrong, 3);
        EXPECT_EQ(read(maker).ignored.size(), 1u) << "a shape of no numbers";
    }
    {
        auto maker = test::face_maker();
        maker.json["animations"][0]["samplers"][0]["output"] = maker.floats({0, 1, 0}, 1);
        EXPECT_FALSE(formats::decode_gltf(maker.file())) << "a clip of too few levels";
    }
    {
        auto maker = test::face_maker();
        maker.json["animations"][0]["samplers"][0]["output"] =
            maker.floats({0, std::numeric_limits<float>::infinity(), 0, 1}, 1);
        const auto model = read(maker);
        EXPECT_EQ(model.ignored.size(), 1u) << "a clip of no numbers";
        ASSERT_TRUE(model.motion);
        EXPECT_EQ(model.motion->nodes[0].shapes.size(), 2u);
    }
    {
        auto maker = test::face_maker();
        maker.json["meshes"][0].erase("extras");
        const auto model = read(maker);
        ASSERT_TRUE(model.motion);
        EXPECT_EQ(model.motion->nodes[0].shapes, (std::vector<std::string>{"1", "2"}))
            << "shapes with no names go by their numbers";
    }
}

TEST(model_motion, names_of_shapes_without_end_are_refused_and_not_kept) {
    // (A short file: one mesh of many empty shapes, and as many parts that all have the mesh.)
    test::glb_maker many;
    const auto box = many.box({0, 0, 0}, {1, 1, 1});
    auto& json = many.json;
    json["meshes"] = {
        {{"primitives", {{{"attributes", {{"POSITION", box.first}}}, {"indices", box.second}}}}}};
    json["meshes"][0]["primitives"][0]["targets"] =
        nlohmann::json(2000, nlohmann::json{{"POSITION", box.first}});
    json["nodes"] = nlohmann::json(600, nlohmann::json{{"mesh", 0}});
    std::vector<int> all;
    for (int n = 0; n < 600; ++n)
        all.push_back(n);
    json["scenes"] = {{{"nodes", all}}};
    json["scene"] = 0;
    json["animations"] = {
        {{"name", "turn"},
         {"samplers",
          {{{"input", many.floats({0, 1}, 1)}, {"output", many.floats({0, 0, 0, 1, 1, 1}, 3)}}}},
         {"channels", {{{"sampler", 0}, {"target", {{"node", 0}, {"path", "translation"}}}}}}}};
    const auto read = formats::decode_gltf(many.file());
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->motion, nullptr);
    EXPECT_NE(read->motion_fault.find("1048576 shapes"), std::string::npos) << read->motion_fault;
}
