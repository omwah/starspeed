#pragma once
/// glTF files with parts, skins and clips for the tests of what moves in a model, made in memory.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::test {

/// A glTF file put together from numbers: each of `floats`, `words` and `bytes` adds an accessor
/// and returns its number, and `json` is the rest of the file, for the test to fill in.
struct glb_maker {
    nlohmann::json json = {{"asset", {{"version", "2.0"}}},
                           {"accessors", nlohmann::json::array()},
                           {"bufferViews", nlohmann::json::array()}};
    std::vector<std::uint8_t> bin;

    int add(const void* from, std::size_t size, int component, std::size_t count,
            const char* type) {
        while (bin.size() % 4)
            bin.push_back(0);
        const int view = bytes(from, size);
        json["accessors"].push_back(
            {{"bufferView", view}, {"componentType", component}, {"count", count}, {"type", type}});
        return static_cast<int>(json["accessors"].size()) - 1;
    }
    /// A stretch of the file's data: a view's number.
    int bytes(const void* from, std::size_t size) {
        const auto* p = static_cast<const std::uint8_t*>(from);
        json["bufferViews"].push_back(
            {{"buffer", 0}, {"byteOffset", bin.size()}, {"byteLength", size}});
        bin.insert(bin.end(), p, p + size);
        return static_cast<int>(json["bufferViews"].size()) - 1;
    }
    int floats(const std::vector<float>& v, std::size_t width) {
        const char* const type = width == 1   ? "SCALAR"
                                 : width == 2 ? "VEC2"
                                 : width == 3 ? "VEC3"
                                 : width == 4 ? "VEC4"
                                              : "MAT4";
        const int made = add(v.data(), v.size() * sizeof(float), 5126, v.size() / width, type);
        if (width == 3 || width == 1) { // (a reader may ask for these of points and of times)
            auto& a = json["accessors"].back();
            for (std::size_t k = 0; k < width; ++k) {
                float lo = v[k], hi = v[k];
                for (std::size_t i = k; i < v.size(); i += width)
                    lo = std::min(lo, v[i]), hi = std::max(hi, v[i]);
                a["min"].push_back(lo), a["max"].push_back(hi);
            }
        }
        return made;
    }
    int words(const std::vector<std::uint16_t>& v, std::size_t width = 1) {
        return add(v.data(), v.size() * 2, 5123, v.size() / width, width == 1 ? "SCALAR" : "VEC4");
    }
    /// The file's bytes; `ascii`: each letter past ASCII written as its number.
    std::vector<std::uint8_t> file(bool ascii = false) const {
        auto data = bin;
        while (data.size() % 4)
            data.push_back(0);
        auto head = json;
        head["buffers"] = {{{"byteLength", data.size()}}};
        std::string text = head.dump(-1, ' ', ascii);
        while (text.size() % 4)
            text += ' ';
        std::vector<std::uint8_t> out;
        const auto word = [&out](std::size_t v) {
            for (int i = 0; i < 4; ++i)
                out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        };
        word(0x46546C67), word(2), word(12 + 8 + text.size() + 8 + data.size());
        word(text.size()), word(0x4E4F534A);
        out.insert(out.end(), text.begin(), text.end());
        word(data.size()), word(0x004E4942);
        out.insert(out.end(), data.begin(), data.end());
        return out;
    }
    /// A box from `lo` to `hi`: its points' and its indices' accessors.
    std::pair<int, int> box(std::array<float, 3> lo, std::array<float, 3> hi) {
        std::vector<float> points;
        for (int i = 0; i < 8; ++i)
            for (std::size_t k = 0; k < 3; ++k)
                points.push_back((i >> k & 1) ? hi[k] : lo[k]);
        const int at = floats(points, 3);
        return {at, words({0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                           2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5})};
    }
};

/// A gate: a red post that stays, and a green door hung on it ("door", its hinge at x = 1, y = 2,
/// turned a little as it hangs) with a white lamp of its own, and the clips "open" (the door moved
/// 4 up over two seconds) and "swing" (a half turn about the up axis in one second).
inline glb_maker gate_maker() {
    glb_maker m;
    const auto post = m.box({-1, 0, -1}, {1, 6, 1});
    const auto door = m.box({0, 0, -0.25f}, {5, 4, 0.25f});
    const auto lamp = m.box({4, 1, 0.25f}, {4.5f, 1.5f, 0.5f});
    m.json["materials"] = nlohmann::json::parse(
        R"([{"name":"post","pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1]}},
            {"name":"door","pbrMetallicRoughness":{"baseColorFactor":[0,1,0,1]}},
            {"name":"lamp","pbrMetallicRoughness":{"baseColorFactor":[1,1,1,1]},"emissiveFactor":[1,1,1]}])");
    const auto prim = [](std::pair<int, int> of, int material) {
        return nlohmann::json{{"attributes", {{"POSITION", of.first}}},
                              {"indices", of.second},
                              {"material", material}};
    };
    m.json["meshes"] = {{{"name", "post"}, {"primitives", {prim(post, 0)}}},
                        {{"name", "door"}, {"primitives", {prim(door, 1), prim(lamp, 2)}}}};
    m.json["nodes"] = nlohmann::json::parse(
        R"([{"name":"gate","children":[1]},
            {"name":"post","mesh":0,"children":[2]},
            {"name":"door","mesh":1,"translation":[1,2,0],"rotation":[0,0.0998334,0,0.9950042]}])");
    m.json["scenes"] = {{{"nodes", {0}}}};
    m.json["scene"] = 0;
    const auto clip = [&](const char* name, const char* what, int times, int values) {
        return nlohmann::json{
            {"name", name},
            {"samplers", {{{"input", times}, {"output", values}}}},
            {"channels", {{{"sampler", 0}, {"target", {{"node", 2}, {"path", what}}}}}}};
    };
    const int two = m.floats({0, 2}, 1), one = m.floats({0, 1}, 1);
    m.json["animations"] = {
        clip("open", "translation", two, m.floats({1, 2, 0, 1, 6, 0}, 3)),
        clip("swing", "rotation", one,
             m.floats({0, 0.0998334f, 0, 0.9950042f, 0, 0.9950042f, 0, -0.0998334f}, 4))};
    return m;
}

/// A face: a box from -1 to 1 ("head", three up) with the shapes "mouth_open" (its four lowest
/// points a unit down) and "smile" (all of it two to the right), each so much of it at rest, a box
/// below it on the part "jaw", and the clip "grin" (none to the whole of "smile" in one second).
inline glb_maker face_maker(float open = 0, float smile = 0) {
    glb_maker m;
    const auto face = m.box({-1, -1, -1}, {1, 1, 1}), jaw = m.box({-1, -1, 0}, {1, 0, 2});
    std::vector<float> down, right;
    for (int i = 0; i < 8; ++i) {
        down.insert(down.end(), {0, i >> 1 & 1 ? 0.f : -1.f, 0});
        right.insert(right.end(), {2, 0, 0});
    }
    const int fallen = m.floats(down, 3), moved = m.floats(right, 3);
    m.json["meshes"] = {
        {{"name", "face"},
         {"weights", {open, smile}},
         {"extras", {{"targetNames", {"mouth_open", "smile"}}}},
         {"primitives",
          {{{"attributes", {{"POSITION", face.first}}},
            {"indices", face.second},
            {"targets", {{{"POSITION", fallen}}, {{"POSITION", moved}}}}}}}},
        {{"name", "jaw"},
         {"primitives", {{{"attributes", {{"POSITION", jaw.first}}}, {"indices", jaw.second}}}}}};
    m.json["nodes"] = nlohmann::json::parse(
        R"([{"name":"head","mesh":0,"children":[1],"translation":[0,3,0]},
            {"name":"jaw","mesh":1,"translation":[0,-1,0]}])");
    m.json["scenes"] = {{{"nodes", {0}}}};
    m.json["scene"] = 0;
    const int times = m.floats({0, 1}, 1), levels = m.floats({0, 0, 0, 1}, 1);
    m.json["animations"] = {
        {{"name", "grin"},
         {"samplers", {{{"input", times}, {"output", levels}}}},
         {"channels", {{{"sampler", 0}, {"target", {{"node", 0}, {"path", "weights"}}}}}}}};
    return m;
}

/// An arm: a beam from y = 0 to 8 bent by two joints, "shoulder" at its foot and "elbow" half way
/// up (the foot is the shoulder's, the top the elbow's, the middle half each), with the clip "bend"
/// (the elbow a quarter turn about z in one second).
inline glb_maker arm_maker() {
    glb_maker m;
    std::vector<float> points, weights;
    std::vector<std::uint16_t> joints, indices;
    for (const float y : {0.f, 4.f, 8.f})
        for (int c = 0; c < 4; ++c) {
            points.insert(points.end(), {c == 1 || c == 2 ? 1.f : -1.f, y, c >= 2 ? 1.f : -1.f});
            joints.insert(joints.end(), {0, 1, 0, 0});
            const float elbow = y / 8;
            weights.insert(weights.end(), {1 - elbow, elbow, 0, 0});
        }
    for (std::uint16_t ring = 0; ring < 2; ++ring)
        for (std::uint16_t c = 0; c < 4; ++c) {
            const auto a = static_cast<std::uint16_t>(ring * 4 + c),
                       b = static_cast<std::uint16_t>(ring * 4 + (c + 1) % 4);
            const auto up = [](std::uint16_t i) { return static_cast<std::uint16_t>(i + 4); };
            indices.insert(indices.end(), {a, up(b), b, a, up(a), up(b)});
        }
    const int p = m.floats(points, 3), w = m.floats(weights, 4), j = m.words(joints, 4),
              i = m.words(indices);
    // (Column after column: the elbow's is moved down by where it is.)
    const int binds = m.floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0,  0, 1, //
                                1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -4, 0, 1},
                               16);
    m.json["meshes"] = {{{"name", "beam"},
                         {"primitives",
                          {{{"attributes", {{"POSITION", p}, {"JOINTS_0", j}, {"WEIGHTS_0", w}}},
                            {"indices", i}}}}}};
    m.json["nodes"] = nlohmann::json::parse(
        R"([{"name":"arm","children":[1,2]},{"name":"beam","mesh":0,"skin":0},
            {"name":"shoulder","children":[3]},{"name":"elbow","translation":[0,4,0]}])");
    m.json["skins"] = {{{"joints", {2, 3}}, {"inverseBindMatrices", binds}}};
    m.json["scenes"] = {{{"nodes", {0}}}};
    m.json["scene"] = 0;
    const int times = m.floats({0, 1}, 1),
              turns = m.floats({0, 0, 0, 1, 0, 0, 0.70710678f, 0.70710678f}, 4);
    m.json["animations"] = {
        {{"name", "bend"},
         {"samplers", {{{"input", times}, {"output", turns}}}},
         {"channels", {{{"sampler", 0}, {"target", {{"node", 3}, {"path", "rotation"}}}}}}}};
    return m;
}

} // namespace starspeed::test
