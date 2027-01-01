// A room's 3D models (see the header).
#include "games/wide/room/room_figure.h"

#include "core/words.h"
#include "games/common/sequence/front_json.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/present/mouth_pose.h"
#include "games/wide/scene3d/scene3d_poses.h"
#include "games/wide/supply/mesh_content.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>
#include <numbers>

namespace starspeed::games::room {

namespace {

constexpr int ticks_per_second = 70;
/// The ticks it takes to come to an action from the one before, where nothing says.
constexpr int usual_blend = 12;
/// The ticks a whole turn takes.
constexpr std::int64_t whole_turn = 47;

std::string lower(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return out;
}

/// What a model plays where its list names no action for a name a room needs: the first clip that
/// is called one of these, whatever its case.
struct usual {
    std::string_view name;
    std::vector<std::string_view> clips;
};
const std::vector<usual>& usuals() {
    static const std::vector<usual> all{{"idle", {"idle", "stand", "standing"}},
                                        {"stand", {"stand", "idle", "standing"}},
                                        {"walk", {"walk", "walking"}},
                                        {"talk", {"talk", "talking"}}};
    return all;
}

/// The actions of a model and the names they have.
class actions_of {
public:
    explicit actions_of(const supply::model_moves& moves) : moves_(moves) {
        for (const auto& one : moves.actions)
            named_.try_emplace(one.name, add(one));
        for (const auto& clip : moves.clips)
            if (!named_.contains(clip.name))
                named_.emplace(clip.name, add({clip.name, clip.name}));
        for (const auto& one : usuals())
            for (const auto want : one.clips) {
                const auto at = std::ranges::find_if(
                    moves.clips, [&](const auto& clip) { return lower(clip.name) == want; });
                if (at != moves.clips.end() && !named_.contains(one.name))
                    named_.emplace(one.name, add({std::string(one.name), at->name}));
            }
        // (Every model stands and goes, if only as its file leaves it.)
        if (!named_.contains("idle"))
            named_.emplace("idle",
                           named_.contains("stand") ? named_.find("stand")->second : add({}));
        if (!named_.contains("stand"))
            named_.emplace("stand", named_.find("idle")->second);
        if (!named_.contains("walk"))
            named_.emplace("walk", named_.find("stand")->second);
        for (const auto& clip : moves.clips)
            if (const auto name = lower(clip.name); !named_.contains(name))
                named_.emplace(name, named_.find(clip.name)->second);
    }

    /// The sheet, each of its frames `box` with its points.
    std::shared_ptr<const animation::sprite_sheet>
    sheet(const animation::sprite_frame& box, int head_x, int head_y, model_figure& out) {
        auto made = std::make_shared<animation::sprite_sheet>();
        std::vector<animation::sprite_tag> bare;
        for (std::size_t n = 0; n < out_.size(); ++n)
            bare.push_back(frames_of(out_[n], clips_[n], loops_[n], box, *made));
        std::map<std::string, model_figure::tagged, std::less<>> all;
        for (const auto& [name, action] : named_)
            all.emplace(name, model_figure::tagged{action, std::nullopt});
        for (const auto& [name, action] : named_)
            for (int way = 0; way < 8; ++way) {
                const auto f = static_cast<facing>(way);
                all.emplace(name + "_" + std::string(facing_name(f)),
                            model_figure::tagged{action, f});
            }
        for (const auto& [name, tag] : all) {
            auto& one = made->tags.emplace_back(bare[static_cast<std::size_t>(tag.action)]);
            one.name = name;
            out.tags.push_back(tag);
        }
        made->points.push_back(
            {"head", {{0, static_cast<int>(made->frames.size()) - 1, head_x, head_y}}});
        out.actions = std::move(out_);
        return made;
    }

    /// The clip it stands in (empty: none).
    const std::string& stands_in() const {
        return out_[static_cast<std::size_t>(named_.find("stand")->second)].clip;
    }

private:
    int add(const supply::model_action& order) {
        model_figure::action made;
        const auto* const clip = order.clip.empty() ? nullptr : moves_.clip_of(order.clip);
        if (clip) {
            made.clip = clip->name;
            made.length = std::max<std::int64_t>(clip->microseconds, 0);
            made.backwards = order.speed < 0;
            // (As many whole ticks as come nearest to it: the clip goes that little faster or
            // slower, so that its picture and its marks keep together however long it goes round.)
            const double ticks = static_cast<double>(made.length) * ticks_per_second / 1e4 /
                                 std::abs(static_cast<double>(order.speed));
            made.ticks = static_cast<int>(std::clamp(std::floor(ticks + 0.5), 1.0, 1e9));
        }
        made.blend = order.blend.value_or(usual_blend);
        out_.push_back(std::move(made));
        clips_.push_back(clip);
        // (What goes on for as long as it is asked for goes round; anything else is done once.)
        loops_.push_back(order.loop.value_or(
            order.clip.empty() || std::ranges::any_of(usuals(), [&](const usual& u) {
                return u.name == order.name || std::ranges::contains(u.clips, lower(order.clip));
            })));
        return static_cast<int>(out_.size()) - 1;
    }

    /// Puts an action's frames on `sheet`: one from its start, and one from each of its marks on.
    static animation::sprite_tag frames_of(model_figure::action& action,
                                           const supply::model_moves::clip* clip, bool loops,
                                           const animation::sprite_frame& box,
                                           animation::sprite_sheet& sheet) {
        std::map<int, std::vector<const supply::clip_mark*>> marks;
        if (clip && action.length > 0)
            for (const auto& mark : clip->marks) {
                const double share =
                    static_cast<double>(mark.at) / static_cast<double>(action.length);
                const double at = (action.backwards ? 1 - share : share) * action.ticks;
                int tick = static_cast<int>(
                    std::clamp(std::floor(at + 0.5), 0.0, static_cast<double>(action.ticks)));
                // (The end of what goes round is its start; what is done once ends a tick later.)
                if (tick == action.ticks)
                    tick = loops ? 0 : action.ticks - 1;
                marks[tick].push_back(&mark);
            }
        animation::sprite_tag tag;
        tag.repeat = loops ? 0 : 1;
        action.first = tag.from = static_cast<int>(sheet.frames.size());
        marks.try_emplace(0);
        for (auto at = marks.begin(); at != marks.end(); ++at) {
            const int frame = static_cast<int>(sheet.frames.size());
            const auto next = std::next(at);
            sheet.frames.push_back(box);
            sheet.frames.back().ticks =
                (next == marks.end() ? action.ticks : next->first) - at->first;
            for (const auto* const mark : at->second) {
                tag.events.push_back({frame, mark->name});
                if (!mark->sound.empty())
                    action.sounds.emplace_back(frame, mark->sound);
            }
        }
        tag.to = static_cast<int>(sheet.frames.size()) - 1;
        return tag;
    }

    const supply::model_moves& moves_;
    std::vector<model_figure::action> out_;
    std::vector<const supply::model_moves::clip*> clips_;
    std::vector<bool> loops_;
    std::map<std::string, int, std::less<>> named_;
};

/// How far a clip has been come to `gone` ticks after it began.
double come_to(std::int64_t gone, int blend) {
    if (blend <= 0 || gone >= blend)
        return 1;
    const double s = std::max(0.0, static_cast<double>(gone) / blend);
    return s * s * (3 - 2 * s);
}

} // namespace

bool names_model(std::string_view sprite) {
    const auto colon = sprite.find(':');
    return colon != std::string_view::npos && colon > 0 && colon + 1 < sprite.size();
}

figure_ask asked_by(const camera_record& camera, const object_record& object) {
    figure_ask out{camera, object.model};
    out.as.held.reset();
    // (A thing is as wide as it is seen from the side it is turned; a person turns.)
    out.as.turn = object.actor ? std::nullopt : std::optional(object.model.turn.value_or(0));
    return out;
}

figure_store::figure_store(const supply::content_source& content)
    : read_([&content](const std::string& set, const std::string& mesh) -> core::result<source> {
          auto alone = content.mesh_of(set, mesh);
          if (!alone)
              return std::unexpected(alone.error());
          auto moves = content.moves_of_model(set, mesh);
          if (!moves)
              return std::unexpected(moves.error());
          return source{std::move(*alone), std::move(*moves)};
      }) {}

figure_store::figure_store(
    std::function<core::result<core::byte_vector>(const std::string& file)> files)
    : read_([files = std::move(files)](const std::string& set,
                                       const std::string& mesh) -> core::result<source> {
          const std::string file = set + ".json";
          const auto text = files(file);
          if (!text)
              return std::unexpected(text.error());
          const auto list = supply::read_mesh_list_json(std::string(text->begin(), text->end()),
                                                        "models/" + file);
          if (!list)
              return std::unexpected(list.error());
          const auto* const entry = supply::mesh_called(*list, mesh);
          if (!entry)
              return source{};
          auto alone = supply::read_mesh_alone(*entry, files);
          if (!alone)
              return std::unexpected(alone.error());
          auto moves = supply::moves_of_mesh(*list, *entry, files);
          if (!moves)
              return std::unexpected(moves.error());
          return source{std::move(*alone),
                        std::make_shared<const supply::model_moves>(std::move(*moves))};
      }) {}

core::result<figure_store::read_model> figure_store::read(const std::string& name) const {
    const auto colon = name.find(':');
    const std::string set = name.substr(0, colon), mesh = name.substr(colon + 1);
    auto held = read_(set, mesh);
    if (!held)
        return std::unexpected(held.error());
    if (!held->mesh)
        return core::fail(core::errc::not_found,
                          core::tr("room_figure.no_such_model", {set, mesh}));
    const auto& entry = held->mesh->entry;
    auto made = std::make_shared<present::mesh_model>(
        present::make_mesh_model(held->mesh->model, entry.scale));
    if (entry.smooth)
        present::light_evenly(*made);
    return read_model{std::move(made), std::move(held->moves)};
}

core::result<std::shared_ptr<const model_figure>> figure_store::find(const std::string& name,
                                                                     const figure_ask& ask) {
    for (const auto& one : made_)
        if (one.name == name && one.ask.camera == ask.camera && one.ask.as == ask.as)
            return one.figure;
    auto at = models_.find(name);
    if (at == models_.end())
        at = models_.emplace(name, read(name)).first;
    if (!at->second)
        return std::unexpected(at->second.error());
    auto figure = figure_of_model(at->second->mesh, at->second->moves, ask);
    if (figure)
        made_.push_back({name, ask, *figure});
    return figure;
}

scene3d::angle turn_of(facing way) {
    // (The ways go round from the front by the left; a turn goes by the right.)
    const auto n = static_cast<std::uint32_t>(way);
    return static_cast<scene3d::angle>(((8u - n) & 7u) << 29);
}

facing way_of(scene3d::angle turn) {
    const auto eighths = (static_cast<std::uint32_t>(turn) + (1u << 28)) >> 29;
    return static_cast<facing>((8u - eighths) & 7u);
}

double model_figure::seconds(int a, int gone) const {
    const auto& one = actions[static_cast<std::size_t>(a)];
    const double share = std::clamp(static_cast<double>(gone) / one.ticks, 0.0, 1.0);
    return static_cast<double>(one.length) / 1e6 * (one.backwards ? 1 - share : share);
}

core::result<std::shared_ptr<const model_figure>>
figure_of_model(std::shared_ptr<const present::mesh_model> mesh,
                std::shared_ptr<const supply::model_moves> moves, const figure_ask& ask) {
    if (!mesh->box)
        return core::fail(core::errc::invalid, core::tr("room_figure.nothing_to_draw"));
    auto out = std::make_shared<model_figure>();
    out->mesh = mesh, out->moves = moves;
    const auto &lo = mesh->box->lo, &hi = mesh->box->hi;
    const double tall = static_cast<double>(hi[1]) - static_cast<double>(lo[1]);
    if (ask.as.height && !(tall > 0))
        return core::fail(core::errc::invalid, core::tr("room_figure.model_is_flat"));
    out->per_unit = ask.as.height ? *ask.as.height / tall : ask.camera.scale / 100.0;
    if (!ask.as.own_origin)
        out->origin = {(static_cast<double>(lo[0]) + static_cast<double>(hi[0])) / 2,
                       static_cast<double>(lo[1]),
                       (static_cast<double>(lo[2]) + static_cast<double>(hi[2])) / 2};

    // The box it stands in, for the pointer, as large whichever way a person faces; a thing's, as
    // it is turned.
    actions_of actions(*moves);
    present::posed_mesh posed;
    present::model_pose stands;
    stands.clip = actions.stands_in();
    const auto& standing =
        !stands.clip.empty() && present::pose_mesh(*mesh, moves->motion.get(), stands, posed)
            ? posed.model
            : *mesh;
    const double down = ask.camera.down * std::numbers::pi / 180, sine = std::sin(down),
                 cosine = std::cos(down);
    const double turn = ask.as.turn.value_or(0) * std::numbers::pi / 180;
    double left = 0, right = 0, top = 0, foot = 0, high = 0, low = 1e30, feet = 0;
    const auto each_point = [&](const auto& tell) {
        for (const auto& part : standing.parts)
            for (const auto index : part.indices)
                if (index < part.points.size()) {
                    const auto& p = part.points[index];
                    tell((static_cast<double>(p.x) - out->origin[0]) * out->per_unit,
                         (static_cast<double>(p.y) - out->origin[1]) * out->per_unit,
                         (static_cast<double>(p.z) - out->origin[2]) * out->per_unit);
                }
    };
    each_point([&](double x, double y, double z) {
        const double reach = std::hypot(x, z);
        // (Right of the picture, and toward the viewer, as `figure_painter` has them.)
        const double across = -x * std::cos(turn) - z * std::sin(turn);
        const double toward = -z * std::cos(turn) + x * std::sin(turn);
        const double side = ask.as.turn ? across : reach;
        left = std::min(left, ask.as.turn ? side : -side), right = std::max(right, side);
        top = std::min(top, -y * cosine + (ask.as.turn ? toward : -reach) * sine);
        foot = std::max(foot, -y * cosine + (ask.as.turn ? toward : reach) * sine);
        high = std::max(high, y), low = std::min(low, y);
    });
    each_point([&](double x, double y, double z) {
        if (y <= low + (high - low) / 8)
            feet = std::max(feet, std::hypot(x, z));
    });
    constexpr double most = ceilings::place;
    if (!(right - left <= most && foot - top <= most))
        return core::fail(core::errc::invalid,
                          core::tr("room_figure.too_large", {std::to_string(ceilings::place)}));
    animation::sprite_frame box;
    box.origin_x = static_cast<int>(-std::floor(left));
    box.origin_y = static_cast<int>(-std::floor(top));
    box.w = std::max(1, box.origin_x + static_cast<int>(std::ceil(right)));
    box.h = std::max(1, box.origin_y + static_cast<int>(std::ceil(foot)));
    // (Seen from above, or from its side, it may be far taller or deeper than it is seen to be.)
    const auto units = [&](double v) { return static_cast<int>(std::clamp(v, -most, most)); };
    const int tall_seen = units(std::ceil(high * cosine));
    out->shape.half = std::max(1, units(std::ceil(feet * 0.8)));
    out->shape.tall = tall_seen;
    out->shape.hangs = low > (high - low) / 8 + 1;
    out->sheet = actions.sheet(box, box.origin_x, box.origin_y - tall_seen, *out);
    return out;
}

scene3d::angle live_state::turn_at(std::int64_t now) const {
    if (turn_ticks <= 0 || now >= turn_begun + turn_ticks)
        return turn_to;
    return scene3d::angle_between(
        turn_from, turn_to,
        scene3d::eased(scene3d::ease::in_out, scene3d::share_of_time(turn_begun, turn_ticks, now)));
}

void live_state::turn_toward(scene3d::angle to, std::int64_t now, bool at_once) {
    if (at_once) {
        turn_from = turn_to = to;
        turn_ticks = 0;
        return;
    }
    if (to == turn_to)
        return;
    turn_from = turn_at(now);
    turn_to = to;
    turn_begun = now;
    const auto off = static_cast<std::uint32_t>(to) - static_cast<std::uint32_t>(turn_from);
    const std::int64_t way = std::min<std::uint32_t>(off, 0u - off);
    turn_ticks = std::max<std::int64_t>(1, (way * whole_turn) >> 32);
}

void live_state::play(int next, int gone, std::int64_t now) {
    settle(now);
    if (action >= 0)
        from.push_back({action, gone, now, begun, blend});
    action = next;
    begun = now;
    blend = from.empty() ? 0 : of->actions[static_cast<std::size_t>(next)].blend;
    settle(now);
}

void live_state::settle(std::int64_t now) {
    if (now >= begun + blend) {
        from.clear();
        return;
    }
    // (One that had been come to wholly hides those before it.)
    while (from.size() > 1 && from[1].at >= from[1].begun + from[1].blend)
        from.erase(from.begin());
}

present::model_pose pose_of(const live_state& state, int gone, std::int64_t now) {
    present::model_pose out;
    if (state.action >= 0) {
        const auto& actions = state.of->actions;
        out.clip = actions[static_cast<std::size_t>(state.action)].clip;
        if (!out.clip.empty())
            out.seconds = state.of->seconds(state.action, gone);
        if (!state.from.empty() && now < state.begun + state.blend) {
            for (const auto& one : state.from) {
                const auto& was = actions[static_cast<std::size_t>(one.action)];
                // (It stays as it was left.)
                out.from.push_back({was.clip,
                                    was.clip.empty() ? 0 : state.of->seconds(one.action, one.gone),
                                    come_to(one.at - one.begun, one.blend)});
            }
            out.share = come_to(now - state.begun, state.blend);
        }
    }
    scene3d::lay_shapes(out, state.shapes, static_cast<double>(now));
    if (state.says)
        present::lay_mouth(out, state.of->moves->mouth,
                           animation::mouth_at(state.says->line, static_cast<double>(now)));
    return out;
}

} // namespace starspeed::games::room
