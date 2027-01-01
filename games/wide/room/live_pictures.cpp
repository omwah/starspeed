// The pictures of a room's 3D models (see the header).
#include "games/wide/room/live_pictures.h"

#include <algorithm>
#include <cmath>
#include <future>
#include <thread>

namespace starspeed::games::room {

namespace {

double degrees(scene3d::angle a) {
    return static_cast<double>(static_cast<std::uint32_t>(a)) * (360.0 / 0x1p32);
}

using matrix = std::array<std::array<double, 3>, 3>;

matrix times(const matrix& a, const matrix& b) {
    matrix out{};
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            for (std::size_t k = 0; k < 3; ++k)
                out[r][c] += a[r][k] * b[k][c];
    return out;
}

/// `carry`, right, ahead and up, in a mesh's axes: right, up, and ahead along -z.
present::part_carry in_mesh(const present::part_carry& carry) {
    constexpr matrix to{{{1, 0, 0}, {0, 0, 1}, {0, -1, 0}}},
        from{{{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}};
    present::part_carry out;
    out.turn = times(to, times(carry.turn, from));
    for (std::size_t r = 0; r < 3; ++r) {
        out.move[r] = 0;
        for (std::size_t k = 0; k < 3; ++k)
            out.move[r] += to[r][k] * carry.move[k];
    }
    return out;
}

/// The two carries one after the other, `first` and then `then`.
present::part_carry both(const present::part_carry& then, const present::part_carry& first) {
    present::part_carry out;
    out.turn = times(then.turn, first.turn);
    for (std::size_t r = 0; r < 3; ++r) {
        out.move[r] = then.move[r];
        for (std::size_t k = 0; k < 3; ++k)
            out.move[r] += then.turn[r][k] * first.move[k];
    }
    return out;
}

/// Where the hold `order` has a model in the space of the one that holds it, whose part carries
/// what hangs on it so.
present::part_carry held_at(const present::part_carry& hand, const scene3d::hold_order& order) {
    present::part_carry in_hand;
    const auto facing = combat::wide::from_angles(scene3d::angle_of_degrees(order.turn[0]),
                                                  scene3d::angle_of_degrees(order.turn[1]),
                                                  scene3d::angle_of_degrees(order.turn[2]));
    for (std::size_t r = 0; r < 3; ++r) {
        for (std::size_t c = 0; c < 3; ++c)
            in_hand.turn[r][c] = static_cast<double>(facing[3 * r + c]) / combat::wide::one;
        in_hand.move[r] = static_cast<double>(order.offset[r]) / 256;
    }
    return both(hand, in_hand);
}

} // namespace

live_pictures::key live_pictures::key_of(const director& d, int index, int per_unit) const {
    key out;
    const auto stands = [&](int i, int by) {
        const auto& o = d.at(i);
        out.pieces.push_back({o.live->of, pose_of(*o.live, d.gone_in(i), d.tick()),
                              by < 0 ? std::nullopt : o.live->held, by});
    };
    stands(index, -1);
    // (What it holds, and what that holds; `hold` lets no ring of them come to be.)
    std::vector<int> all{index};
    for (std::size_t n = 0; n < all.size(); ++n)
        for (int i = 0; i < d.count(); ++i)
            if (d.at(i).live && d.at(i).live->held && d.at(i).record.shown &&
                d.holder_of(i) == all[n] && !std::ranges::contains(all, i)) {
                all.push_back(i);
                stands(i, static_cast<int>(n));
            }
    const auto& o = d.at(index);
    const auto& setup = d.setup();
    auto& view = out.view;
    view.turn = degrees(o.live->turn_at(d.tick()));
    view.down = setup.camera.down;
    view.scale = o.live->of->per_unit * d.scale_of(index) / 100 * per_unit;
    view.origin = o.live->of->origin;
    if (d.focal() > 0) {
        view.focal = static_cast<double>(d.focal()) * per_unit;
        view.across = (o.record.x - setup.space.width / 2.0) * per_unit;
        view.below = (o.record.y - d.up_of(index) - setup.space.height / 2.0) * per_unit;
    }
    return out;
}

/// The room's sides from the figure's origin, in pixels. (Apart from the key: only a figure larger
/// than the room is painted again because it is somewhere else.)
std::array<int, 4> live_pictures::room_about(const director& d, int index, int per_unit) {
    const auto& o = d.at(index);
    const auto& space = d.setup().space;
    const std::int64_t x = o.record.x, y = std::int64_t{o.record.y} - d.up_of(index);
    const auto pixels = [&](std::int64_t units) {
        return static_cast<int>(std::clamp<std::int64_t>(units * per_unit, -(1 << 30), 1 << 30));
    };
    return {pixels(-x), pixels(-y), pixels(space.width - x), pixels(space.height - y)};
}

bool live_pictures::key::same_things(const key& other) const {
    return std::ranges::equal(pieces, other.pieces, [](const stood& a, const stood& b) {
        return a.of == b.of && a.held == b.held && a.by == b.by;
    });
}

void live_pictures::paint(kept& one, const figure_light& light, int per_unit) const {
    const auto& pieces = one.made_of.pieces;
    one.posed.resize(pieces.size());
    std::vector<present::figure_piece> painted;
    painted.reserve(pieces.size());
    for (std::size_t n = 0; n < pieces.size(); ++n) {
        const auto& piece = pieces[n];
        const auto& mesh = *piece.of->mesh;
        auto& made = painted.emplace_back();
        made.pictures = &surfaces_.at(&mesh).pictures;
        made.points = !piece.pose.still() && piece.of->moves->motion &&
                              present::pose_mesh(mesh, piece.of->moves->motion.get(), piece.pose,
                                                 one.posed[n])
                          ? &one.posed[n].model
                          : &mesh;
        if (piece.by < 0)
            continue;
        const auto& by = pieces[static_cast<std::size_t>(piece.by)];
        const auto& moves = *by.of->moves;
        const present::carried_parts parts(*moves.motion, static_cast<float>(moves.scale), by.pose);
        const auto hand = parts.hung_on(piece.held->part);
        made.carry = both(painted[static_cast<std::size_t>(piece.by)].carry,
                          in_mesh(held_at(hand.value_or(present::part_carry{}), *piece.held)));
    }
    auto view = one.made_of.view;
    view.within = one.room;
    one.painter.paint(painted, view,
                      {static_cast<double>(light.round), static_cast<double>(light.up),
                       light.strength / 100.0, light.everywhere / 100.0},
                      per_unit, one.picture);
    ++one.version;
}

void live_pictures::prepare(const director& d, const std::vector<int>& which,
                            const live_look& look) {
    struct wanted {
        int index = 0;
        kept* at = nullptr;
        key now;
        std::array<int, 4> room{};
    };
    std::vector<wanted> differ;
    for (const int index : which) {
        auto& at = kept_[index];
        if (!at)
            at = std::make_unique<kept>();
        auto now = key_of(d, index, look.per_unit);
        const auto room = room_about(d, index, look.per_unit);
        if (!at->made || at->made_of != now || (at->picture.cut && at->room != room))
            differ.push_back({index, at.get(), std::move(now), room});
    }
    const bool in_turns = differ.size() > static_cast<std::size_t>(at_ease);
    std::vector<kept*> changed;
    for (auto& [index, at, now, room] : differ) {
        const auto since = d.tick() - at->tick;
        if (in_turns && at->made && at->per_unit == look.per_unit && since >= 0 && since < 2 &&
            (d.tick() + index) % 2 != 0 && at->made_of.same_things(now) && !at->picture.cut)
            continue;
        at->made_of = std::move(now);
        at->room = room;
        at->made = true;
        at->per_unit = look.per_unit;
        at->tick = d.tick();
        changed.push_back(at);
        for (const auto& piece : at->made_of.pieces) {
            const auto [pictures, fresh] = surfaces_.try_emplace(piece.of->mesh.get());
            if (!fresh)
                continue;
            pictures->second.mesh = piece.of->mesh;
            for (const auto& picture : piece.of->mesh->textures)
                pictures->second.pictures.emplace_back(picture);
        }
    }
    painted_ = static_cast<int>(changed.size());
    const auto& light = d.setup().light;
    // (Each is painted by one thread with a painter of its own, so that it is the same picture
    // however many there are.)
    const std::size_t threads = std::min<std::size_t>(
        {changed.size(), std::max(1u, std::thread::hardware_concurrency()), 4});
    const auto some = [&](std::size_t first) {
        for (std::size_t n = first; n < changed.size(); n += threads)
            paint(*changed[n], light, look.per_unit);
    };
    std::vector<std::future<void>> beside;
    for (std::size_t t = 1; t < threads; ++t)
        beside.push_back(std::async(std::launch::async, some, t));
    if (threads > 0)
        some(0);
    for (auto& one : beside)
        one.get();
}

live_pictures::placed live_pictures::of(const director& d, int index,
                                        const screens::sprite_light& light, const live_look& look) {
    const auto at = kept_.find(index);
    if (at == kept_.end())
        return {};
    auto& one = *at->second;
    const auto* picture = &one.picture.picture;
    if (picture->width <= 0)
        return {};
    if (look.entries && (!entries_ || entries_->colours().colors != look.entries->colors)) {
        entries_.emplace(*look.entries);
        for (auto& [which, other] : kept_)
            other->lit_version = 0;
    }
    if (look.entries || !light.none()) {
        if (one.lit_version != one.version || one.light != light ||
            one.in_entries != (look.entries != nullptr)) {
            one.shown = light.none() ? *picture : screens::lit(*picture, light, {});
            if (look.entries)
                one.shown = in_entries(one.shown, *entries_);
            one.lit_version = one.version, one.light = light;
            one.in_entries = look.entries != nullptr;
        }
        picture = &one.shown;
    }
    const auto& o = d.at(index);
    const int k = look.per_unit;
    return {picture, o.record.x + one.picture.left / k,
            o.record.y - d.up_of(index) + one.picture.top / k, picture->width / k,
            picture->height / k};
}

} // namespace starspeed::games::room
