#include "wide/formats/model_motion.h"

#include "core/words.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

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

/// Where a channel is at `seconds`: between the times `before` and, where it is not that one's
/// alone (`k` 0), the next, `k` of the way, `span` seconds apart.
struct channel_moment {
    std::size_t before = 0;
    double k = 0, span = 0;
};

channel_moment moment_of(const motion_channel& channel, double seconds) {
    const auto next = std::ranges::upper_bound(channel.times, seconds, {},
                                               [](float t) { return static_cast<double>(t); });
    if (next == channel.times.begin())
        return {};
    channel_moment out;
    out.before = static_cast<std::size_t>(next - channel.times.begin()) - 1;
    if (next == channel.times.end() || channel.between == motion_channel::way::step)
        return out;
    const double from = static_cast<double>(channel.times[out.before]);
    out.span = static_cast<double>(channel.times[out.before + 1]) - from;
    out.k = out.span > 0 ? (seconds - from) / out.span : 1;
    return out;
}

/// The number `n` of the `width` a channel has at each time, at the moment `at`, on a line or a
/// curve.
double number_at(const motion_channel& channel, const channel_moment& at, std::size_t width,
                 std::size_t n) {
    const bool curve = channel.between == motion_channel::way::curve;
    const auto value = [&](std::size_t time, std::size_t part) {
        return static_cast<double>(channel.values[(curve ? time * 3 + part : time) * width + n]);
    };
    const double a = value(at.before, 1);
    if (!(at.k > 0))
        return a;
    const double b = value(at.before + 1, 1), k = at.k;
    if (!curve)
        return a + (b - a) * k;
    const double k2 = k * k, k3 = k2 * k;
    return (2 * k3 - 3 * k2 + 1) * a + (k3 - 2 * k2 + k) * at.span * value(at.before, 2) +
           (3 * k2 - 2 * k3) * b + (k3 - k2) * at.span * value(at.before + 1, 0);
}

/// The values of a channel at `seconds`: three numbers, or four of a turn.
quaternion value_at(const motion_channel& channel, double seconds) {
    const std::size_t width = channel.what == motion_channel::of::turn ? 4 : 3;
    auto at = moment_of(channel, seconds);
    quaternion out{};
    if (width == 4 && channel.between == motion_channel::way::line && at.k > 0) {
        const double k = std::exchange(at.k, 0);
        quaternion to{};
        for (std::size_t n = 0; n < width; ++n)
            out[n] = number_at(channel, at, width, n);
        ++at.before;
        for (std::size_t n = 0; n < width; ++n)
            to[n] = number_at(channel, at, width, n);
        return turned(unit(out), unit(to), k);
    }
    for (std::size_t n = 0; n < width; ++n)
        out[n] = number_at(channel, at, width, n);
    return width == 4 ? unit(out) : out;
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

namespace {

/// The part of `model` each part of `names` is, by its name (-1: none).
std::vector<int> parts_by_name(const model_motion& model, const model_motion& names) {
    std::unordered_map<std::string_view, int> by_name;
    for (std::size_t n = 0; n < model.nodes.size(); ++n)
        if (!model.nodes[n].name.empty())
            by_name.try_emplace(model.nodes[n].name, static_cast<int>(n));
    std::vector<int> out;
    out.reserve(names.nodes.size());
    for (const auto& node : names.nodes) {
        const auto found = by_name.find(node.name);
        out.push_back(found == by_name.end() ? -1 : found->second);
    }
    return out;
}

/// Lays what `clip` gives at `seconds` over `to` (`parts`: the part each of its own is; empty: its
/// own).
void lay_clip(const model_motion& model, const motion_clip& clip, double seconds,
              const std::vector<int>& parts, std::vector<given_place>& to) {
    for (const auto& channel : clip.channels) {
        const int node =
            parts.empty() ? channel.node : parts[static_cast<std::size_t>(channel.node)];
        if (node < 0 || channel.what == motion_channel::of::shapes ||
            model.nodes[static_cast<std::size_t>(node)].whole)
            continue;
        auto& part = to[static_cast<std::size_t>(node)];
        const auto v = value_at(channel, seconds);
        switch (channel.what) {
        case motion_channel::of::place:
            part.place = {v[0], v[1], v[2]};
            break;
        case motion_channel::of::turn:
            part.turn = v;
            break;
        case motion_channel::of::size:
            part.size = {v[0], v[1], v[2]};
            break;
        case motion_channel::of::shapes:
            break;
        }
        part.touched = true;
    }
}

} // namespace

std::vector<affine> places_at(const model_motion& model, const motion_clip* clip, double seconds,
                              std::span<const part_change> changes, const model_motion* names) {
    const clip_moment one{clip, seconds, 1};
    return places_at(model, {&one, 1}, changes, names);
}

std::vector<affine> places_at(const model_motion& model, std::span<const clip_moment> moments,
                              std::span<const part_change> changes, const model_motion* names) {
    // What the clips give of each part, over what the file says.
    std::vector<given_place> moved;
    if (std::ranges::any_of(moments, [](const clip_moment& m) { return m.clip != nullptr; })) {
        std::vector<given_place> still;
        still.reserve(model.nodes.size());
        for (const auto& node : model.nodes)
            still.push_back({node.place, node.turn, node.size});
        const auto parts =
            names && names != &model ? parts_by_name(model, *names) : std::vector<int>{};
        for (std::size_t m = 0; m < moments.size(); ++m) {
            const auto& moment = moments[m];
            const double share = std::clamp(moment.share, 0.0, 1.0);
            if ((m > 0 || moment.over) && share <= 0)
                continue;
            if (moment.over && moved.empty())
                moved = still;
            auto now = still;
            if (moment.clip)
                lay_clip(model, *moment.clip, moment.seconds, parts, now);
            if (!moment.over && (m == 0 || share >= 1)) {
                moved = std::move(now);
                continue;
            }
            for (std::size_t n = 0; n < moved.size(); ++n) {
                auto& was = moved[n];
                const auto& next = now[n];
                if (!next.touched && (moment.over || !was.touched))
                    continue;
                if (share >= 1) {
                    was = next;
                    continue;
                }
                for (std::size_t k = 0; k < 3; ++k) {
                    was.place[k] += (next.place[k] - was.place[k]) * share;
                    was.size[k] += (next.size[k] - was.size[k]) * share;
                }
                was.turn = turned(unit(was.turn), unit(next.turn), share);
                was.touched = true;
            }
        }
    }
    if (moved.size() != model.nodes.size())
        moved.clear();
    const auto rest = changes.empty() ? std::vector<affine>{} : rest_places(model);
    std::vector<affine> out(model.nodes.size());
    for (const int n : model.order) {
        const auto at = static_cast<std::size_t>(n);
        const auto& node = model.nodes[at];
        const auto own = !moved.empty() && moved[at].touched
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

namespace {

/// Which of the shapes of `to` each of the shapes of `from` is, by its name (-1: none).
std::vector<int> shapes_by_name(const motion_node& to, const motion_node& from) {
    std::vector<int> out;
    out.reserve(from.shapes.size());
    for (const auto& shape : from.shapes) {
        const auto found = std::ranges::find(to.shapes, shape);
        out.push_back(found == to.shapes.end() ? -1 : static_cast<int>(found - to.shapes.begin()));
    }
    return out;
}

/// Lays what `channel` gives at `seconds` over `to`. Of a clip of another model (`names`; `parts`:
/// the part of `model` each of its own is) the shapes go by their names.
void lay_shapes(const model_motion& model, const motion_channel& channel, double seconds,
                const std::vector<int>& parts, const model_motion* names,
                std::vector<std::vector<double>>& to) {
    const auto from = static_cast<std::size_t>(channel.node);
    const int node = names ? parts[from] : channel.node;
    if (node < 0)
        return;
    const auto own = static_cast<std::size_t>(node);
    const auto which =
        names ? shapes_by_name(model.nodes[own], names->nodes[from]) : std::vector<int>{};
    const auto at = moment_of(channel, seconds);
    for (std::size_t n = 0; n < channel.shapes.size(); ++n) {
        const int shape =
            names ? which[static_cast<std::size_t>(channel.shapes[n])] : channel.shapes[n];
        if (shape >= 0)
            to[own][static_cast<std::size_t>(shape)] =
                number_at(channel, at, channel.shapes.size(), n);
    }
}

} // namespace

std::vector<std::vector<double>> shapes_at(const model_motion& model,
                                           std::span<const clip_moment> moments,
                                           const model_motion* names) {
    std::vector<std::vector<double>> still;
    still.reserve(model.nodes.size());
    for (const auto& node : model.nodes)
        still.push_back(node.levels);
    const auto moves = [](const motion_channel& c) { return c.what == motion_channel::of::shapes; };
    if (std::ranges::none_of(moments, [&](const clip_moment& m) {
            return m.clip && std::ranges::any_of(m.clip->channels, moves);
        }))
        return still;
    const bool other = names && names != &model;
    const auto parts = other ? parts_by_name(model, *names) : std::vector<int>{};
    auto out = still;
    for (std::size_t m = 0; m < moments.size(); ++m) {
        const auto& moment = moments[m];
        const double share = m == 0 && !moment.over ? 1 : std::clamp(moment.share, 0.0, 1.0);
        if (share <= 0)
            continue;
        // (Laid over the others, it leaves the shapes it does not move as they have them.)
        auto now = moment.over ? out : still;
        if (moment.clip)
            for (const auto& channel : moment.clip->channels)
                if (channel.what == motion_channel::of::shapes)
                    lay_shapes(model, channel, moment.seconds, parts, other ? names : nullptr, now);
        for (std::size_t n = 0; n < out.size(); ++n)
            for (std::size_t k = 0; k < out[n].size(); ++k)
                out[n][k] = share >= 1 ? now[n][k] : out[n][k] + (now[n][k] - out[n][k]) * share;
    }
    return out;
}

namespace {

std::string called(const model_motion& model, int node) {
    if (node < 0)
        return core::tr("model_motion.nothing");
    const auto& name = model.nodes[static_cast<std::size_t>(node)].name;
    return "'" +
           (name.empty() ? core::tr("model_motion.part_number", {std::to_string(node + 1)})
                         : name) +
           "'";
}

double length_of(const std::array<double, 3>& v) {
    return std::hypot(v[0], v[1], v[2]);
}

/// A clip's place channel, for a part that rests at `to` in place of `from`.
void measure_anew(motion_channel& channel, const std::array<double, 3>& to,
                  const std::array<double, 3>& from) {
    const double was = length_of(from), is = length_of(to);
    // (A part that rests all but on the one it hangs on tells no measure.)
    const double by = is > 0 && was > is * 1e-3 ? is / was : 1;
    constexpr double most = 1e12; // (past any model's points: what is worked out stays a number)
    const bool curve = channel.between == motion_channel::way::curve;
    for (std::size_t n = 0; n < channel.values.size(); ++n) {
        const std::size_t axis = n % 3;
        // (Of a curve, the first and the last of each three are slopes.)
        const bool slope = curve && n / 3 % 3 != 1;
        const double v = static_cast<double>(channel.values[n]);
        channel.values[n] = static_cast<float>(
            std::clamp(slope ? v * by : to[axis] + (v - from[axis]) * by, -most, most));
    }
}

} // namespace

namespace {

/// Gives `made`, a clip of a model whose part `own` is the part `face` of another, what `channel`
/// does to the shapes of `face`: `which` has the model's own (-1: none, which `lacking` is told of,
/// once).
void take_shapes(const motion_channel& channel, const motion_node& face, int own,
                 const std::vector<int>& which, motion_clip& made,
                 std::vector<std::string>& lacking) {
    std::vector<std::size_t> kept;
    motion_channel out;
    for (std::size_t n = 0; n < channel.shapes.size(); ++n) {
        const auto shape = static_cast<std::size_t>(channel.shapes[n]);
        if (which[shape] >= 0) {
            kept.push_back(n);
            out.shapes.push_back(which[shape]);
        } else if (std::ranges::find(lacking, face.shapes[shape]) == lacking.end()) {
            lacking.push_back(face.shapes[shape]);
        }
    }
    if (kept.empty())
        return;
    out.node = own, out.what = channel.what, out.between = channel.between,
    out.times = channel.times;
    for (std::size_t row = 0; row < channel.values.size(); row += channel.shapes.size())
        for (const auto n : kept)
            out.values.push_back(channel.values[row + n]);
    made.channels.push_back(std::move(out));
}

} // namespace

core::result<shared_clips> clips_for(const model_motion& to, const model_motion& from) {
    const auto wrong = [](const std::string& why) {
        return std::unexpected(core::error{core::errc::bad_format, why});
    };
    const auto at = [](int n) { return static_cast<std::size_t>(n); };
    const auto parts = parts_by_name(to, from);
    std::vector<bool> moved(from.nodes.size(), false);
    for (const auto& clip : from.clips)
        for (const auto& channel : clip.channels)
            if (channel.what != motion_channel::of::shapes)
                moved[at(channel.node)] = true;
    shared_clips out;
    // The nearest part a part hangs on that the clips move (-1: none).
    const auto hangs_on = [&](int n) {
        do
            n = from.nodes[at(n)].parent;
        while (n >= 0 && !moved[at(n)]);
        return n;
    };
    std::vector<bool> holds(from.nodes.size(), false); // (another moved part hangs on it)
    for (const int n : from.order)
        if (moved[at(n)])
            if (const int up = hangs_on(n); up >= 0)
                holds[at(up)] = true;
    std::vector<bool> taken(to.nodes.size(), false); // (the parts of `to` the clips move)
    double longest = 0;
    bool any = false;
    for (const int n : from.order) {
        if (!moved[at(n)])
            continue;
        if (parts[at(n)] >= 0)
            any = taken[at(parts[at(n)])] = true;
        if (hangs_on(n) >= 0)
            longest = std::max(longest, length_of(from.nodes[at(n)].place));
    }
    for (const int n : from.order) {
        if (!moved[at(n)])
            continue;
        const int own = parts[at(n)];
        if (own < 0) {
            if (holds[at(n)] || !any)
                return wrong(core::tr("model_motion.no_such_part", {called(from, n)}));
            out.lacking.push_back(from.nodes[at(n)].name);
            continue;
        }
        const int up = hangs_on(n);
        int own_up = own;
        do
            own_up = to.nodes[at(own_up)].parent;
        while (own_up >= 0 && !taken[at(own_up)]);
        if (own_up != (up < 0 ? -1 : parts[at(up)]))
            return wrong(core::tr("model_motion.part_hangs_elsewhere",
                                  {called(from, n), called(from, up), called(to, own_up)}));
        // (Where the part stands from the one it hangs on, in that one's own axes: the same
        // however the two models are posed in their files, and not where the axes differ. A part
        // that stands close to the other one tells nothing.)
        if (up < 0 || from.nodes[at(n)].parent != up || to.nodes[at(own)].parent != own_up ||
            to.nodes[at(own)].whole || from.nodes[at(n)].whole)
            continue;
        const auto &a = from.nodes[at(n)].place, &b = to.nodes[at(own)].place;
        const double la = length_of(a), lb = length_of(b);
        if (la < longest / 20 || !(lb > 0))
            continue;
        if (a[0] * b[0] + a[1] * b[1] + a[2] * b[2] < la * lb / 2)
            return wrong(core::tr("model_motion.part_stands_another_way",
                                  {called(from, n), called(from, up)}));
    }
    for (const auto& clip : from.clips) {
        motion_clip made{clip.name, clip.seconds, {}};
        for (const auto& channel : clip.channels) {
            const int own = parts[at(channel.node)];
            if (channel.what == motion_channel::of::shapes) {
                const auto& face = from.nodes[at(channel.node)];
                const auto which = own < 0 ? std::vector<int>(face.shapes.size(), -1)
                                           : shapes_by_name(to.nodes[at(own)], face);
                take_shapes(channel, face, own, which, made, out.lacking);
                continue;
            }
            if (own < 0)
                continue;
            auto& taken_over = made.channels.emplace_back(channel);
            taken_over.node = own;
            const auto &rest = to.nodes[at(own)].place, &was = from.nodes[at(channel.node)].place;
            if (channel.what == motion_channel::of::place && rest != was)
                measure_anew(taken_over, rest, was);
        }
        out.clips.push_back(std::move(made));
    }
    return out;
}

} // namespace starspeed::formats
