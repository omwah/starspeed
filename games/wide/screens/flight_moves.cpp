// How the models of a flight move (see the header).
#include "games/wide/screens/flight_moves.h"

#include "core/words.h"
#include "games/common/supply/model_moves.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/scene3d/track_poses.h"
#include "games/wide/screens/flight_particles.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace starspeed::games::screens {

namespace {

using supply::flight_cue;
using supply::flight_move;
using when = supply::flight_move::when;
using part_pose = present::model_pose::part_pose;

constexpr int rate = flight_moves::a_second;

/// Whether the movement is a clip that comes in over the others and goes again: one that loops, or
/// one that plays once as something happens. (Another stays at its end, and goes back.)
bool comes_and_goes(const flight_move& move) {
    return !move.clip.empty() && (move.loop || (move.how == when::on && !move.hold));
}

/// The clip of `own` a movement plays, as it begins at `now`.
scene3d::clip_track clip_of(const supply::model_moves& own, const std::string& name, int speed,
                            std::int64_t now) {
    scene3d::clip_track t;
    t.begun = now;
    const auto* const clip = own.clip_of(name);
    if (!clip)
        return t;
    t.clip = name;
    t.speed = speed;
    t.length = clip->microseconds;
    t.from = speed < 0 ? clip->microseconds : 0;
    // (The marks are the model's, which whoever plays the clip keeps.)
    if (!clip->marks.empty())
        t.marks = {std::shared_ptr<const void>(), &clip->marks};
    return t;
}

/// Where in the clip it is at `now`, in millionths of a second.
std::int64_t place_in(const scene3d::clip_track& t, std::int64_t now) {
    if (t.done(now, rate))
        return t.speed > 0 ? t.length : 0;
    const std::int64_t gone = std::max<std::int64_t>(0, now - t.begun);
    return std::clamp<std::int64_t>(t.from + gone * t.speed * 10000 / rate, 0, t.length);
}

/// How far along its way a part is at `now`, of `length` in all.
double along(std::int64_t from, int way, std::int64_t begun, std::int64_t length, double now) {
    const double gone = std::max(0.0, now - static_cast<double>(begun));
    return std::clamp(static_cast<double>(from) + way * gone, 0.0, static_cast<double>(length));
}

part_pose part_at(const flight_move& move, double share) {
    const auto whole = static_cast<double>(scene3d::whole_share);
    const double gone =
        static_cast<double>(scene3d::eased(move.ease, std::llround(share * whole))) / whole;
    std::array<scene3d::angle, 3> angles{};
    for (std::size_t k = 0; k < 3; ++k) {
        const double turns = static_cast<double>(move.turn[k]) * gone / 360;
        angles[k] =
            static_cast<scene3d::angle>(std::llround((turns - std::floor(turns)) * 4294967296.0));
    }
    part_pose out;
    out.part = move.part;
    out.turn = scene3d::turn_of(combat::wide::from_angles(angles[0], angles[1], angles[2]));
    for (std::size_t k = 0; k < 3; ++k)
        out.slide[k] = static_cast<double>(move.slide[k]) * gone / 256;
    return out;
}

/// Puts a turn and a move of a part over what others have made of it.
void add_part(std::vector<part_pose>& to, part_pose next) {
    const auto had = std::ranges::find(to, next.part, &part_pose::part);
    if (had == to.end()) {
        to.push_back(std::move(next));
        return;
    }
    auto turn = had->turn;
    for (std::size_t c = 0; c < 3; ++c) {
        for (std::size_t r = 0; r < 3; ++r)
            turn[c][r] = next.turn[c][0] * had->turn[0][r] + next.turn[c][1] * had->turn[1][r] +
                         next.turn[c][2] * had->turn[2][r];
        had->slide[c] += next.slide[c];
    }
    had->turn = turn;
}

} // namespace

// ---- the clips that come and go ----------------------------------------------------------------

double flight_moves::playing::share(double now) const {
    const double in = scene3d::share_of(clip, now);
    if (leaves < 0 || now < static_cast<double>(leaves))
        return in;
    if (leaving <= 0)
        return 0;
    const double s =
        std::min(1.0, (now - static_cast<double>(leaves)) / static_cast<double>(leaving));
    return in * (1 - s * s * (3 - 2 * s));
}

void flight_moves::clip_stack::begin(scene3d::clip_track clip) {
    // (There at once, it is all there is.)
    if (clip.blend <= 0)
        clips.clear();
    clips.push_back({std::move(clip), -1, 0});
}

void flight_moves::clip_stack::end(std::int64_t blend, std::int64_t now) {
    if (blend <= 0)
        clips.clear();
    for (auto& one : clips)
        if (one.leaves < 0)
            one.leaves = now, one.leaving = blend;
}

bool flight_moves::clip_stack::tidy(std::int64_t now) {
    const auto had = clips.size();
    std::erase_if(clips,
                  [now](const playing& p) { return p.leaves >= 0 && now >= p.leaves + p.leaving; });
    bool changed = clips.size() != had;
    // (What lies under a clip that is all there goes now: the parts that clip does not move come to
    // rest, and the others show nothing of it.)
    for (std::size_t n = clips.size(); n-- > 1;)
        if (clips[n].leaves < 0 && clips[n].clip.come(now)) {
            for (std::size_t under = 0; under < n; ++under)
                if (clips[under].leaves < 0) {
                    clips[under].leaves = now, clips[under].leaving = clips[n].clip.blend;
                    changed = true;
                }
            break;
        }
    return changed;
}

// ---- the movements of a set ---------------------------------------------------------------------

/// Whether what the movement waits for lasts, of what the fight itself shows.
bool flight_moves::lasting(const flight_move& move, const seen& at) {
    switch (move.cue) {
    case flight_cue::thrust:
        return at.thrust;
    case flight_cue::near_port:
        return at.near_port;
    case flight_cue::docked:
        return at.docked;
    case flight_cue::damaged:
        return at.damage > move.above;
    case flight_cue::recalling:
        return at.recalling;
    case flight_cue::fight:
        return at.fight;
    default:
        return false;
    }
}

/// Has a movement that lasts go on, or go back.
void flight_moves::set_going(const flight_move& move, running& run, bool going, std::int64_t now,
                             const supply::model_moves& own) const {
    run.active = going;
    if (move.spins()) {
        run.spin.from = scene3d::turned_by(run.spin, now, rate);
        run.spin.what = going ? scene3d::turn_track::kind::spin : scene3d::turn_track::kind::none;
        run.spin.per_second = move.spin;
        run.spin.begun = now;
    } else if (!move.part.empty()) {
        run.from = std::llround(
            along(run.from, run.way, run.begun, move.ticks * a_tick, static_cast<double>(now)));
        run.begun = now;
        run.way = going ? 1 : -1;
    } else if (comes_and_goes(move)) {
        if (!going) {
            run.clips.end(move.blend * a_tick, now);
            return;
        }
        auto clip = clip_of(own, move.clip, move.speed, now);
        clip.loop = move.loop;
        clip.blend = move.blend * a_tick;
        run.clips.begin(std::move(clip));
    } else {
        const auto at = place_in(run.there_and_back, now);
        auto clip = clip_of(own, move.clip, going ? move.speed : -move.speed, now);
        // (A mark where it turns about was come to already, unless it sets out from its start.)
        if (!going || at != clip.from)
            clip.marked = now;
        clip.from = at;
        run.there_and_back = std::move(clip);
    }
}

/// Puts a movement where it is when it has lasted for long, or has long been over.
void flight_moves::settle(const flight_move& move, running& run, bool going, std::int64_t now,
                          const supply::model_moves& own) const {
    if (move.spins() || comes_and_goes(move)) {
        if (!going)
            return;
        set_going(move, run, true, now, own);
        if (!run.clips.clips.empty())
            run.clips.clips.back().clip.blend = 0;
        return;
    }
    run.active = going;
    run.begun = now;
    if (!move.part.empty()) {
        run.from = going ? move.ticks * a_tick : 0;
        run.way = going ? 1 : -1;
        return;
    }
    // (At the end of its way there, or of its way back: it has come to all its marks.)
    run.there_and_back = clip_of(own, move.clip, going ? move.speed : -move.speed, now);
    auto& clip = run.there_and_back;
    clip.from = clip.length - clip.from;
    clip.marked = now;
}

/// Begins a movement as something happens.
void flight_moves::trigger(const flight_move& move, running& run, std::int64_t now,
                           const supply::model_moves& own) const {
    if (comes_and_goes(move) && !move.hold) {
        set_going(move, run, true, now, own);
        return;
    }
    if (!run.active)
        set_going(move, run, true, now, own);
    if (move.hold)
        run.until = now + *move.hold * a_tick;
    else // (a part: back as soon as it is there)
        run.until = now + move.ticks * a_tick -
                    std::llround(along(run.from, 1, run.begun, move.ticks * a_tick,
                                       static_cast<double>(now)));
}

/// At the first frame of all, what lasts has lasted for long.
void flight_moves::settle_lasting(entry& e, const seen& at) const {
    e.last = at;
    for (std::size_t n = 0; n < e.own->flight.size(); ++n) {
        const auto& move = e.own->flight[n];
        if (move.how == when::during && lasting(move, at))
            settle(move, e.now.runs[n], true, frame_ * a_frame, *e.own);
    }
}

flight_moves::state& flight_moves::changing(entry& e) const {
    if (e.changed != frame_) {
        e.before = e.now;
        e.changed = frame_;
    }
    return e.now;
}

flight_moves::entry* flight_moves::entry_of(int body, const combat::wide::body& b, const moves& own,
                                            const seen& at, bool settled) {
    const auto found = bodies_.find(body);
    if (found != bodies_.end() && same(found->second, b))
        return &found->second;
    if (found != bodies_.end())
        bodies_.erase(found);
    if (!own)
        return nullptr;
    entry e;
    e.made = b.made, e.model = b.model;
    e.own = own;
    e.last = at;
    e.now.runs.resize(own->flight.size());
    e.ordered.resize(own->flight.size());
    const std::int64_t now = frame_ * a_frame;
    for (std::size_t n = 0; n < own->flight.size(); ++n) {
        const auto& move = own->flight[n];
        const bool going = move.how == when::always;
        settle(move, e.now.runs[n], going && settled, now, *own);
        if (going && !settled)
            set_going(move, e.now.runs[n], true, now, *own);
    }
    if (!settled)
        e.last = {.shots = at.shots, .launches = at.launches, .blows = at.blows};
    return &bodies_.emplace(body, std::move(e)).first->second;
}

/// Goes on with the movements of a body to the frame it is at.
void flight_moves::follow(entry& e, const seen& at, const std::vector<flight_cue>& told) {
    const std::int64_t now = frame_ * a_frame;
    const auto& own = *e.own;
    const auto was = e.last;
    e.last = at;
    for (std::size_t n = 0; n < own.flight.size(); ++n) {
        const auto& move = own.flight[n];
        if (move.how != when::always) {
            bool on = false, before = false, came = false;
            switch (move.cue) {
            case flight_cue::fire:
                came = at.shots != was.shots;
                break;
            case flight_cue::launch:
                came = at.launches != was.launches;
                break;
            case flight_cue::hit:
                came = at.blows != was.blows;
                break;
            case flight_cue::undocked:
                came = was.docked && !at.docked;
                break;
            case flight_cue::recalled:
            case flight_cue::arrive:
                came = std::ranges::find(told, move.cue) != told.end();
                break;
            case flight_cue::script: // (begun as it is asked for: `take`)
                on = before = e.ordered[n];
                break;
            default:
                on = lasting(move, at), before = lasting(move, was);
                break;
            }
            if (move.how == when::during) {
                if (on != e.now.runs[n].active)
                    set_going(move, changing(e).runs[n], on, now, own);
            } else {
                if (came || (on && !before))
                    trigger(move, changing(e).runs[n], now, own);
                else if (e.now.runs[n].active && (move.hold || !comes_and_goes(move)) &&
                         now >= e.now.runs[n].until)
                    set_going(move, changing(e).runs[n], false, now, own);
            }
        }
        // (One that plays once goes as it comes to its end.)
        const auto& clips = e.now.runs[n].clips.clips;
        if (!move.loop && !clips.empty() && clips.back().leaves < 0 &&
            clips.back().clip.done(now, rate))
            set_going(move, changing(e).runs[n], false, now, own);
    }
    const auto tidy = [&](auto&& stack_of) {
        auto tidied = stack_of(e.now);
        if (!tidied.clips.empty() && tidied.tidy(now))
            stack_of(changing(e)) = std::move(tidied);
    };
    for (std::size_t n = 0; n < own.flight.size(); ++n)
        if (!e.now.runs[n].clips.clips.empty())
            tidy([n](state& s) -> clip_stack& { return s.runs[n].clips; });
    tidy([](state& s) -> clip_stack& { return s.script; });
}

void flight_moves::marks(int body, entry& e, std::vector<reached>& out) {
    const std::int64_t now = frame_ * a_frame;
    const auto look = [&](scene3d::clip_track& clip, const std::string& id) {
        if (!clip.marks || now <= clip.marked || now < clip.begun)
            return;
        const auto before = std::exchange(clip.marked, now);
        for (const auto* const mark : scene3d::marks_reached(clip, before, now, rate))
            out.push_back({body, clip.clip, id, *mark});
    };
    for (std::size_t n = 0; n < e.now.runs.size(); ++n) {
        auto& run = e.now.runs[n];
        look(run.there_and_back, e.own->flight[n].id);
        for (auto& one : run.clips.clips)
            if (one.leaves < 0)
                look(one.clip, e.own->flight[n].id);
    }
    for (auto& one : e.now.script.clips)
        if (one.leaves < 0)
            look(one.clip, {});
}

// ---- the whole of a flight ----------------------------------------------------------------------

void flight_moves::clear() {
    bodies_.clear();
    told_.clear();
    begun_ = false;
}

std::vector<flight_moves::reached> flight_moves::step(const moment& now, const moves_of& of) {
    std::vector<reached> out;
    frame_ = now.frame;
    const auto& world = now.world;
    // (What is known of a port and of a recall is asked for once, and only where a model moves.)
    std::optional<std::vector<int>> near, docked;
    bool recalling = false;
    const auto look = [&] {
        near.emplace(), docked.emplace();
        for (const auto& port : world.docking_ports()) {
            const auto range = world.port_range_of(port.body, port.port);
            if (range && range->distance <= range->guide)
                near->push_back(port.body);
            if (world.is_docked(port.body, port.port))
                docked->push_back(port.body);
        }
        if (const auto held = world.clamped_to())
            docked->push_back(held->body);
        for (int i = 2; i < world.count; ++i) {
            const auto& b = world.bodies[static_cast<std::size_t>(i)];
            recalling = recalling || (b.state() != 0 && b.owner == 1 && b.recall != 0);
        }
    };
    const auto has = [](const std::vector<int>& bodies, int body) {
        return body == 0 ? !bodies.empty() : std::ranges::find(bodies, body) != bodies.end();
    };
    std::erase_if(bodies_, [&world](const auto& one) {
        return one.first >= world.count ||
               world.bodies[static_cast<std::size_t>(one.first)].state() == 0;
    });
    for (int i = 0; i < world.count; ++i) {
        const auto& b = world.bodies[static_cast<std::size_t>(i)];
        // (What no view draws does nothing, nor what is being destroyed.)
        if (b.state() == 0 || (b.owner & 0x80) || (b.model & 0x80))
            continue;
        const auto known = bodies_.find(i);
        const bool here = known != bodies_.end() && same(known->second, b);
        const auto own = here ? known->second.own : of(i);
        if (!own && !here)
            continue;
        if (!near)
            look();
        seen at;
        at.thrust = b.category != 8 && drive_level(world, i) > 0;
        at.near_port = has(*near, i), at.docked = has(*docked, i);
        at.recalling = i == 0 && recalling;
        at.fight = now.fight;
        at.damage = i == 0 ? now.ship_damage : hull_damage(world, i);
        at.shots = b.shots, at.launches = b.launches, at.blows = b.blows;
        auto* const e = entry_of(i, b, own, at, !begun_);
        if (!e)
            continue;
        if (!begun_)
            settle_lasting(*e, at);
        std::vector<flight_cue> told;
        for (const auto& [body, cue] : told_)
            if (body == i)
                told.push_back(cue);
        follow(*e, at, told);
        marks(i, *e, out);
    }
    told_.clear();
    begun_ = true;
    return out;
}

model_answer flight_moves::take(const model_order& order, const combat::wide::wide_world& world,
                                int body, const moves& own, const std::string& model) {
    using what = model_order::what;
    using result = model_answer::result;
    const auto& b = world.bodies[static_cast<std::size_t>(body)];
    if (!own)
        return {result::wrong,
                core::tr("scene3d_director.model_has_no_parts", {model, order.part})};
    seen at;
    at.shots = b.shots, at.launches = b.launches, at.blows = b.blows;
    const auto known = [&]() -> entry& { return *entry_of(body, b, own, at, !begun_); };
    const std::int64_t now = frame_ * a_frame;
    if (order.does == what::move) {
        std::string can;
        for (std::size_t n = 0; n < own->flight.size(); ++n) {
            const auto& move = own->flight[n];
            if (move.how == when::always || move.cue != flight_cue::script)
                continue;
            if (move.id != order.id) {
                can += (can.empty() ? "'" : ", '") + move.id + "'";
                continue;
            }
            auto& e = known();
            if (move.how == when::on) {
                if (order.on)
                    trigger(move, changing(e).runs[n], now, *own);
                else if (e.now.runs[n].active)
                    set_going(move, changing(e).runs[n], false, now, *own);
                return {};
            }
            if (e.ordered[n] != order.on)
                set_going(move, changing(e).runs[n], order.on, now, *own);
            e.ordered[n] = order.on;
            return {};
        }
        return {result::wrong, can.empty()
                                   ? core::tr("flight_moves.no_move_for_scripts", {model, order.id})
                                   : core::tr("flight_moves.no_such_move", {model, order.id, can})};
    }
    if (order.does == what::animate) {
        if (order.clip.empty()) {
            auto& e = known();
            changing(e).script.end(order.blend * a_tick, now);
            return {};
        }
        const auto* const clip = own->clip_of(order.clip);
        if (!clip)
            return {result::wrong, supply::not_of_model(*own, model, order.clip, true)};
        auto track = clip_of(*own, order.clip, order.speed, now);
        track.loop = order.loop;
        track.blend = order.blend * a_tick;
        if (order.start)
            track.from = std::min(*order.start * 1000000 /
                                      static_cast<std::int64_t>(core::sim_clock::default_rate_hz),
                                  clip->microseconds);
        model_answer out;
        if (const auto lasts = track.ticks(rate))
            out.ticks = (*lasts + a_tick - 1) / a_tick;
        changing(known()).script.begin(std::move(track));
        return out;
    }
    if (!own->has_part(order.part))
        return {result::wrong, supply::not_of_model(*own, model, order.part, false)};
    auto& parts = changing(known()).parts;
    auto part = std::ranges::find(parts, order.part, &scene3d::part_track::part);
    if (part == parts.end()) {
        parts.emplace_back().part = order.part;
        part = parts.end() - 1;
    }
    if (order.does == what::slide) {
        part->from = scene3d::slid_by(*part, now);
        part->to = {order.to[0], order.to[1], order.to[2]};
        part->begun = now, part->ticks = order.ticks * a_tick, part->how = order.ease;
        return {};
    }
    auto& turn = part->turn;
    turn.from = scene3d::turned_by(turn, now, rate);
    turn.begun = now;
    if (order.does == what::spin) {
        turn.what = scene3d::turn_track::kind::spin;
        turn.per_second = order.to;
        return {};
    }
    turn.what = scene3d::turn_track::kind::turn;
    for (std::size_t k = 0; k < 3; ++k)
        turn.to[k] = scene3d::angle_of_degrees(order.to[k]);
    turn.ticks = order.ticks * a_tick, turn.how = order.ease;
    return {};
}

flight_moves::moves flight_moves::of_body(int body, const combat::wide::body& b) const {
    const auto found = bodies_.find(body);
    return found != bodies_.end() && same(found->second, b) ? found->second.own : nullptr;
}

std::optional<present::model_pose> flight_moves::pose(int body, const combat::wide::body& b,
                                                      double frames) const {
    const auto found = bodies_.find(body);
    if (found == bodies_.end() || !same(found->second, b))
        return std::nullopt;
    const auto& e = found->second;
    const double now = frames * a_frame;
    // (A picture is drawn a little after the time it shows: what has changed since is not in it.)
    const auto& s = frames < static_cast<double>(e.changed) ? e.before : e.now;
    present::model_pose out;
    // (Each clip moves its own parts alone, and the last lies over the rest: there is no one clip
    // that all of the model is at.)
    out.share = 0;
    const auto lay = [&](const scene3d::clip_track& clip, double share) {
        if (!clip.clip.empty() && share > 0)
            out.from.push_back({clip.clip, scene3d::seconds_into(clip, now, rate), share, true});
    };
    for (std::size_t n = 0; n < s.runs.size(); ++n) {
        const auto& move = e.own->flight[n];
        const auto& run = s.runs[n];
        if (move.spins()) {
            if (run.spin.what == scene3d::turn_track::kind::none &&
                run.spin.from == std::array<scene3d::angle, 3>{})
                continue; // (it never turned yet)
            scene3d::part_track turning;
            turning.part = move.part;
            turning.turn = run.spin;
            add_part(out.parts, scene3d::laid(turning, now, rate));
        } else if (!move.part.empty()) {
            const std::int64_t length = move.ticks * a_tick;
            const double share = length > 0    ? along(run.from, run.way, run.begun, length, now) /
                                                     static_cast<double>(length)
                                 : run.way > 0 ? 1.0
                                               : 0.0;
            if (share > 0)
                add_part(out.parts, part_at(move, share));
        } else if (comes_and_goes(move)) {
            for (const auto& one : run.clips.clips)
                lay(one.clip, one.share(now));
        } else {
            lay(run.there_and_back, 1);
        }
    }
    for (const auto& one : s.script.clips)
        lay(one.clip, one.share(now));
    for (const auto& part : s.parts)
        add_part(out.parts, scene3d::laid(part, now, rate));
    if (out.still())
        return std::nullopt;
    return out;
}

} // namespace starspeed::games::screens
