#include "wide/formats/model_motion.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace starspeed::formats {

std::array<double, 3> affine::at(const std::array<double, 3>& p) const {
    return {m[0] * p[0] + m[3] * p[1] + m[6] * p[2] + m[9],
            m[1] * p[0] + m[4] * p[1] + m[7] * p[2] + m[10],
            m[2] * p[0] + m[5] * p[1] + m[8] * p[2] + m[11]};
}

affine operator*(const affine& a, const affine& b) {
    affine out;
    for (std::size_t column = 0; column < 4; ++column)
        for (std::size_t row = 0; row < 3; ++row) {
            double sum = column == 3 ? a.m[9 + row] : 0;
            for (std::size_t k = 0; k < 3; ++k)
                sum += a.m[3 * k + row] * b.m[3 * column + k];
            out.m[3 * column + row] = sum;
        }
    return out;
}

affine moved_by(const std::array<double, 3>& by) {
    affine out;
    out.m[9] = by[0], out.m[10] = by[1], out.m[11] = by[2];
    return out;
}

double determinant(const affine& a) {
    const auto& m = a.m;
    return m[0] * (m[4] * m[8] - m[5] * m[7]) - m[3] * (m[1] * m[8] - m[2] * m[7]) +
           m[6] * (m[1] * m[5] - m[2] * m[4]);
}

std::optional<affine> inverse(const affine& a) {
    const auto& m = a.m;
    const double whole = determinant(a);
    // (Against the lengths of its columns: a small model is not a flat one.)
    const double most =
        std::hypot(m[0], m[1], m[2]) * std::hypot(m[3], m[4], m[5]) * std::hypot(m[6], m[7], m[8]);
    if (!std::isfinite(whole) || !(std::abs(whole) > most * 1e-9))
        return std::nullopt;
    affine out;
    out.m = {(m[4] * m[8] - m[5] * m[7]) / whole,
             (m[2] * m[7] - m[1] * m[8]) / whole,
             (m[1] * m[5] - m[2] * m[4]) / whole,
             (m[5] * m[6] - m[3] * m[8]) / whole,
             (m[0] * m[8] - m[2] * m[6]) / whole,
             (m[2] * m[3] - m[0] * m[5]) / whole,
             (m[3] * m[7] - m[4] * m[6]) / whole,
             (m[1] * m[6] - m[0] * m[7]) / whole,
             (m[0] * m[4] - m[1] * m[3]) / whole,
             0,
             0,
             0};
    const auto back = out.at({m[9], m[10], m[11]});
    out.m[9] = -back[0], out.m[10] = -back[1], out.m[11] = -back[2];
    for (const double v : out.m)
        if (!std::isfinite(v))
            return std::nullopt;
    return out;
}

const motion_clip* model_motion::clip(std::string_view name) const {
    const auto found = std::ranges::find(clips, name, &motion_clip::name);
    return found == clips.end() ? nullptr : &*found;
}

int model_motion::node(std::string_view name) const {
    if (name.empty())
        return -1;
    const auto found = std::ranges::find(nodes, name, &motion_node::name);
    return found == nodes.end() ? -1 : static_cast<int>(found - nodes.begin());
}

namespace {

using quaternion = std::array<double, 4>;

quaternion unit(const quaternion& q) {
    const double length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(length > 0) || !std::isfinite(length))
        return {0, 0, 0, 1};
    return {q[0] / length, q[1] / length, q[2] / length, q[3] / length};
}

/// The turn `k` (0 to 1) of the way from `a` to `b`, the short way about.
quaternion turned(const quaternion& a, quaternion b, double k) {
    double dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (dot < 0) {
        dot = -dot;
        for (double& v : b)
            v = -v;
    }
    double from = 1 - k, to = k;
    if (dot < 0.9995) {
        const double angle = std::acos(std::min(dot, 1.0)), over = std::sin(angle);
        from = std::sin((1 - k) * angle) / over, to = std::sin(k * angle) / over;
    }
    quaternion out{};
    for (std::size_t n = 0; n < 4; ++n)
        out[n] = from * a[n] + to * b[n];
    return unit(out);
}

/// The values of a channel at `seconds`: three numbers, or four of a turn.
quaternion value_at(const motion_channel& channel, double seconds) {
    const std::size_t width = channel.what == motion_channel::of::turn ? 4 : 3;
    const bool curve = channel.between == motion_channel::way::curve;
    const auto value = [&](std::size_t time, std::size_t part) {
        quaternion out{};
        for (std::size_t n = 0; n < width; ++n)
            out[n] =
                static_cast<double>(channel.values[(curve ? time * 3 + part : time) * width + n]);
        return out;
    };
    const auto finished = [&](const quaternion& v) { return width == 4 ? unit(v) : v; };
    const auto next = std::ranges::upper_bound(channel.times, seconds, {},
                                               [](float t) { return static_cast<double>(t); });
    if (next == channel.times.begin())
        return finished(value(0, 1));
    const auto before = static_cast<std::size_t>(next - channel.times.begin()) - 1;
    if (next == channel.times.end() || channel.between == motion_channel::way::step)
        return finished(value(before, 1));
    const double from = static_cast<double>(channel.times[before]),
                 span = static_cast<double>(channel.times[before + 1]) - from;
    const double k = span > 0 ? (seconds - from) / span : 1;
    const auto a = value(before, 1), b = value(before + 1, 1);
    if (curve) {
        const auto out_of = value(before, 2), in_to = value(before + 1, 0);
        const double k2 = k * k, k3 = k2 * k;
        quaternion out{};
        for (std::size_t n = 0; n < width; ++n)
            out[n] = (2 * k3 - 3 * k2 + 1) * a[n] + (k3 - 2 * k2 + k) * span * out_of[n] +
                     (3 * k2 - 2 * k3) * b[n] + (k3 - k2) * span * in_to[n];
        return finished(out);
    }
    if (width == 4)
        return turned(unit(a), unit(b), k);
    quaternion out{};
    for (std::size_t n = 0; n < width; ++n)
        out[n] = a[n] + (b[n] - a[n]) * k;
    return out;
}

affine place_of(const std::array<double, 3>& place, const quaternion& q,
                const std::array<double, 3>& size) {
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    affine out;
    out.m = {(1 - 2 * (y * y + z * z)) * size[0],
             2 * (x * y + z * w) * size[0],
             2 * (x * z - y * w) * size[0],
             2 * (x * y - z * w) * size[1],
             (1 - 2 * (x * x + z * z)) * size[1],
             2 * (y * z + x * w) * size[1],
             2 * (x * z + y * w) * size[2],
             2 * (y * z - x * w) * size[2],
             (1 - 2 * (x * x + y * y)) * size[2],
             place[0],
             place[1],
             place[2]};
    return out;
}

affine place_of(const motion_node& node) {
    return node.whole ? *node.whole : place_of(node.place, node.turn, node.size);
}

/// What a clip gives of a part.
struct given_place {
    std::array<double, 3> place{};
    std::array<double, 4> turn{};
    std::array<double, 3> size{};
    bool touched = false;
};

} // namespace

std::vector<affine> rest_places(const model_motion& model) {
    std::vector<affine> out(model.nodes.size());
    for (const int n : model.order) {
        const auto at = static_cast<std::size_t>(n);
        const auto& node = model.nodes[at];
        out[at] = node.parent < 0 ? place_of(node)
                                  : out[static_cast<std::size_t>(node.parent)] * place_of(node);
    }
    return out;
}

std::vector<affine> places_at(const model_motion& model, const motion_clip* clip, double seconds,
                              std::span<const part_change> changes, const model_motion* names) {
    if (!names)
        names = &model;
    // What the clip gives of each part, over what the file says.
    std::vector<given_place> moved;
    if (clip) {
        moved.reserve(model.nodes.size());
        for (const auto& node : model.nodes)
            moved.push_back({node.place, node.turn, node.size});
        std::unordered_map<std::string_view, int> by_name;
        if (names != &model)
            for (std::size_t n = 0; n < model.nodes.size(); ++n)
                if (!model.nodes[n].name.empty())
                    by_name.try_emplace(model.nodes[n].name, static_cast<int>(n));
        for (const auto& channel : clip->channels) {
            int node = channel.node;
            if (names != &model) {
                const auto found = by_name.find(names->nodes[static_cast<std::size_t>(node)].name);
                node = found == by_name.end() ? -1 : found->second;
            }
            if (node < 0 || model.nodes[static_cast<std::size_t>(node)].whole)
                continue;
            auto& to = moved[static_cast<std::size_t>(node)];
            const auto v = value_at(channel, seconds);
            switch (channel.what) {
            case motion_channel::of::place:
                to.place = {v[0], v[1], v[2]};
                break;
            case motion_channel::of::turn:
                to.turn = v;
                break;
            case motion_channel::of::size:
                to.size = {v[0], v[1], v[2]};
                break;
            }
            to.touched = true;
        }
    }
    const auto rest = changes.empty() ? std::vector<affine>{} : rest_places(model);
    std::vector<affine> out(model.nodes.size());
    for (const int n : model.order) {
        const auto at = static_cast<std::size_t>(n);
        const auto& node = model.nodes[at];
        const auto own = clip && moved[at].touched
                             ? place_of(moved[at].place, moved[at].turn, moved[at].size)
                             : place_of(node);
        const auto parent = static_cast<std::size_t>(std::max(node.parent, 0));
        out[at] = node.parent < 0 ? own : out[parent] * own;
        for (const auto& change : changes) {
            if (change.node != n)
                continue;
            // (Turned where it would be if the parts it hangs on had not moved, then carried.)
            affine held = node.parent < 0 ? own : rest[parent] * own, carry;
            if (node.parent >= 0) {
                const auto back = inverse(rest[parent]);
                if (!back)
                    continue;
                carry = out[parent] * *back;
            }
            const auto about = held.origin();
            held = moved_by({about[0] + change.slide[0], about[1] + change.slide[1],
                             about[2] + change.slide[2]}) *
                   change.turn * moved_by({-about[0], -about[1], -about[2]}) * held;
            out[at] = carry * held;
        }
    }
    return out;
}

} // namespace starspeed::formats
