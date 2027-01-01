// A room as it is played (see the header).
#include "games/wide/room/room_director.h"

#include "core/words.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_hold.h"
#include "input/input.h"

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <nlohmann/json.hpp>
#include <tuple>

namespace starspeed::games::room {

namespace {

/// Whether a costume walks the four ways between the straight ones too.
bool walks_eight_ways(const animation::sprite_sheet& sheet) {
    return std::ranges::all_of(
        std::initializer_list<std::string_view>{"walk_se", "walk_sw", "walk_ne", "walk_nw"},
        [&](std::string_view tag) { return sheet.tag_index(tag) >= 0; });
}

/// The room's units its camera's eye is from the picture (0: it has no perspective): half the
/// room's width over the tangent of half the angle, in whole numbers.
int focal_of(const camera_record& camera, const core::layout_space& space) {
    if (camera.wide <= 0)
        return 0;
    namespace wide = combat::wide;
    const auto half = static_cast<wide::angle>(
        static_cast<std::uint32_t>((static_cast<std::uint64_t>(camera.wide) << 32) / 720));
    return static_cast<int>(
        std::max<std::int64_t>(1, static_cast<std::int64_t>(space.width) * wide::cos30(half) /
                                      (2 * static_cast<std::int64_t>(wide::sin30(half)))));
}

/// How steeply a camera that looks `down` degrees down, its eye `focal` units from the picture,
/// sees a level floor `below` 256ths of a unit under the picture's middle, in Q30: as long as a way
/// to the viewer looks there, of one as long to the right (0 or less: no floor is seen there).
std::int64_t slant_of(int down, int focal, std::int64_t below) {
    namespace wide = combat::wide;
    const auto angle = scene3d::angle_of_degrees(down);
    std::int64_t out = wide::sin30(angle);
    if (focal > 0)
        out += below * wide::cos30(angle) / focal / 256;
    return out;
}

/// The furthest a shape of a face is taken either way, in per cent (a guard for a saved game).
constexpr long long most_shape_level = 100000;

std::string in_quotes(std::string_view key) {
    return "'" + std::string(key) + "'";
}

/// Whether (`x`, `y`) is inside the polygon `points` (each moved by `dx`, `dy`), by the crossings
/// of a line from it to the right (even: outside), in whole numbers.
bool in_polygon(const std::vector<std::pair<int, int>>& points, int dx, int dy, int x, int y) {
    bool inside = false;
    const std::size_t n = points.size();
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const long long xi = points[i].first + dx, yi = points[i].second + dy;
        const long long xj = points[j].first + dx, yj = points[j].second + dy;
        if ((yi > y) == (yj > y))
            continue;
        // (x < xi + (xj - xi) * (y - yi) / (yj - yi), multiplied out by (yj - yi).)
        const long long left = (x - xi) * (yj - yi);
        const long long right = (xj - xi) * (y - yi);
        if (yj > yi ? left < right : left > right)
            inside = !inside;
    }
    return inside;
}

} // namespace

director::director(room_setup setup)
    : setup_(std::move(setup)), rng_(static_cast<std::uint32_t>(setup_.seed)) {}

core::result<void> director::take_set(const room_set& set) {
    walks_ = set.walks;
    walk_behinds_ = set.walk_behinds;
    scale_ = set.scale;
    setup_.camera = set.camera, setup_.light = set.light;
    focal_ = focal_of(set.camera, setup_.space);
    lamps_.clear();
    for (const auto& one : set.lamps)
        lamps_.push_back({one});
    for (const auto& list : {&set.objects, &set.actors})
        for (const auto& one : *list) {
            // (What holds a thing may be told of after it.)
            auto free = one;
            free.model.held.reset();
            if (auto made = add(free); !made)
                return std::unexpected(made.error());
        }
    for (const auto& list : {&set.objects, &set.actors})
        for (const auto& one : *list)
            if (one.model.held)
                if (auto done = hold(find(one.id), *one.model.held); !done)
                    return done;
    return {};
}

core::result<int> director::add(const object_record& record) {
    if (count() >= ceilings::objects)
        return core::fail(core::errc::invalid,
                          core::tr("room_director.room_has_objects_most_technical",
                                   {std::to_string(ceilings::objects)}));
    if (find(record.id) >= 0)
        return core::fail(core::errc::invalid, core::tr("room_director.there_object_id_already",
                                                        {in_quotes(record.id)}));
    object made;
    made.record = record;
    made.order = made_++;
    if (record.actor && record.actor->pilot && !setup_.pilot_costume.empty())
        made.record.sprite = setup_.pilot_costume;
    if (!made.record.sprite.empty()) {
        if (auto taken = take_looks(made, made.record.sprite); !taken)
            return core::fail(core::errc::not_found,
                              core::tr("room_director.object_sprite",
                                       {in_quotes(record.id), in_quotes(made.record.sprite),
                                        taken.error().message}));
        for (const auto& [name, state] : record.states)
            if (made.sheet->tag_index(state.tag) < 0)
                return core::fail(core::errc::invalid,
                                  core::tr("room_director.object_state_sprite_has_no",
                                           {in_quotes(record.id), in_quotes(name),
                                            in_quotes(made.record.sprite), in_quotes(state.tag)}));
    }
    if (record.actor) {
        if (!made.sheet)
            return core::fail(core::errc::invalid, core::tr("room_director.actor_needs_costume",
                                                            {in_quotes(record.id)}));
        if (const auto missing = costume_fault(*made.sheet); !missing.empty())
            return core::fail(
                core::errc::invalid,
                core::tr("room_director.actor_costume",
                         {in_quotes(record.id), in_quotes(made.record.sprite), missing}));
        if (player() >= 0 && record.actor->player)
            return core::fail(
                core::errc::invalid,
                core::tr("room_director.actor_players_room_has_players", {in_quotes(record.id)}));
        made.faces = made.seen = record.actor->faces;
        made.fx = static_cast<std::int64_t>(record.x) * 256;
        made.fy = static_cast<std::int64_t>(record.y) * 256;
    }
    made.state = record.state;
    if (made.live) {
        made.live->turn_toward(record.actor
                                   ? turn_of(made.faces)
                                   : scene3d::angle_of_degrees(record.model.turn.value_or(0)),
                               tick_, true);
    }
    objects_.push_back(std::move(made));
    const int index = count() - 1;
    if (record.model.held)
        if (auto done = hold(index, *record.model.held); !done) {
            objects_.pop_back();
            return std::unexpected(done.error());
        }
    if (!record.state.empty())
        static_cast<void>(set_state(index, record.state));
    if (record.actor && room_for_events())
        pose(index);
    // (What a saved game kept of it, where it is made again after a load.)
    if (const auto kept = restoring_.find(record.id); kept != restoring_.end()) {
        const auto saved = std::move(kept->second);
        restoring_.erase(kept);
        apply(index, saved);
    }
    return index;
}

core::result<void> director::take_looks(object& o, const std::string& name) {
    if (names_model(name)) {
        if (!setup_.model)
            return core::fail(core::errc::not_found, core::tr("room_director.game_has_no_models"));
        auto model = setup_.model(name, asked_by(setup_.camera, o.record));
        if (!model)
            return std::unexpected(model.error());
        live_state live;
        if (o.live) // (it is turned, and has its hands and its words, as it had)
            live = std::move(*o.live);
        live.of = *model;
        live.from.clear();
        live.action = -1, live.blend = 0;
        std::erase_if(live.shapes, [&](const scene3d::shape_track& t) {
            return !(*model)->moves->has_shape(t.shape);
        });
        o.live = std::move(live);
        o.sheet = (*model)->sheet;
    } else {
        if (!setup_.sprite)
            return core::fail(core::errc::not_found, core::tr("room_director.game_has_no_sprites"));
        auto sheet = setup_.sprite(name);
        if (!sheet)
            return std::unexpected(sheet.error());
        o.live.reset();
        o.sheet = *sheet;
    }
    o.figure.emplace(o.sheet);
    o.eight = walks_eight_ways(*o.sheet);
    return {};
}

std::uint64_t director::ask_looks() {
    looks_ = ++looks_asked_;
    return looks_asked_;
}

std::optional<std::uint64_t> director::take_looks() {
    return std::exchange(looks_, std::nullopt);
}

void director::looks_ended(std::uint64_t serial, bool changed) {
    looks_ended_ = std::max(looks_ended_, serial);
    if (serial == looks_ended_)
        looks_changed_ = changed;
}

core::result<void> director::wear(pilot_worn worn) {
    const std::string before = std::exchange(setup_.pilot_costume, worn.costume);
    setup_.dyes = std::move(worn.dyes);
    if (before == worn.costume)
        return {};
    for (int i = 0; i < count(); ++i)
        if (const auto& record = at(i).record;
            record.actor && record.actor->pilot && record.sprite == before)
            if (auto dressed = dress(i, worn.costume); !dressed)
                return dressed;
    return {};
}

std::uint64_t director::ask_trade(int species, int object) {
    trade_ = trade_asked{species, object, ++trades_asked_};
    return trades_asked_;
}

std::optional<trade_asked> director::take_trade() {
    return std::exchange(trade_, std::nullopt);
}

void director::trade_ended(std::uint64_t serial, int deals) {
    trades_ended_ = std::max(trades_ended_, serial);
    if (serial == trades_ended_)
        last_deals_ = deals;
}

std::uint64_t director::ask_visit(going_on to) {
    visit_ = visit_asked{std::move(to), ++visits_asked_};
    return visits_asked_;
}

core::result<void> director::enter_by(const room_set& set, std::string_view id) {
    const auto* const entry = set.entry(id);
    if (!entry)
        return core::fail(core::errc::not_found,
                          core::tr("room_director.room_has_no_entry_set", {in_quotes(id)}));
    entry_ = entry->id;
    if (const int p = player(); p >= 0) {
        place(p, entry->x, entry->y);
        if (entry->faces)
            face_at_once(p, *entry->faces);
    }
    return {};
}

kept_room director::kept() const {
    kept_room out;
    out.tick = tick_;
    out.random = rng_.state();
    out.entry = entry_;
    for (const auto& o : objects_) {
        kept_object k;
        if (!o.record.actor)
            k.state = o.state;
        k.shown = o.record.shown;
        k.x = o.record.x;
        k.y = o.record.y;
        k.name = o.record.name;
        if (o.record.actor)
            k.faces = o.faces;
        if (o.live) {
            const auto turn = static_cast<std::uint32_t>(o.live->turn_to);
            k.turned = static_cast<int>(((std::uint64_t{turn} * 360 + (1ull << 31)) >> 32) % 360);
            for (const auto& t : o.live->shapes)
                if (t.to != 0)
                    k.shapes.emplace_back(t.shape, static_cast<int>(t.to / 256));
            k.held = o.live->held;
        }
        out.objects.emplace(o.record.id, std::move(k));
    }
    return out;
}

void director::restore(kept_room saved) {
    restored_ = true;
    // (A save damaged into the end of all time leaves enough of it for what is reckoned from now.)
    tick_ = std::min(saved.tick, std::numeric_limits<std::int64_t>::max() / 2);
    rng_.seed(saved.random);
    entry_ = saved.entry;
    restoring_ = std::move(saved.objects);
    for (int i = 0; i < count(); ++i)
        if (const auto kept = restoring_.find(at(i).record.id); kept != restoring_.end()) {
            const auto one = std::move(kept->second);
            restoring_.erase(kept);
            apply(i, one);
        }
}

void director::apply(int index, const kept_object& saved) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    // (A state the object no longer has, where its set file has changed since, is left as it is.)
    if (!o.record.actor && !saved.state.empty() && saved.state != o.state &&
        o.record.states.contains(saved.state))
        static_cast<void>(set_state(index, saved.state));
    show(index, saved.shown);
    place(index, saved.x, saved.y);
    rename(index, saved.name);
    if (o.record.actor && saved.faces)
        face_at_once(index, *saved.faces);
    // (What only a model has: an object that is a sprite by now has no use for it.)
    if (!o.live)
        return;
    if (saved.turned)
        o.live->turn_toward(scene3d::angle_of_degrees(*saved.turned), tick_, true);
    o.live->shapes.clear();
    for (const auto& [shape, level] : saved.shapes)
        if (o.live->of->moves->has_shape(shape))
            scene3d::set_shape(o.live->shapes, shape, level, 0, scene3d::ease::linear, tick_);
    o.live->held = saved.held;
}

nlohmann::json kept_json(const kept_room& kept) {
    nlohmann::json out{{"tick", kept.tick}, {"random", kept.random}};
    if (!kept.entry.empty())
        out["entry"] = kept.entry;
    auto& objects = out["objects"] = nlohmann::json::object();
    for (const auto& [id, o] : kept.objects) {
        nlohmann::json one{{"shown", o.shown}, {"at", {o.x, o.y}}};
        if (!o.state.empty())
            one["state"] = o.state;
        // (A name that is not UTF-8, which no script can give, cannot be written as JSON: it is
        // written empty, which a load refuses, and so a save made with it is refused, judged as
        // a load judges it.)
        if (!o.name)
            one["name"] = nullptr;
        else
            one["name"] = utf8_text(*o.name) ? *o.name : std::string();
        if (o.faces)
            one["facing"] = facing_name(*o.faces);
        if (o.turned)
            one["turned"] = *o.turned;
        for (const auto& [shape, level] : o.shapes)
            if (utf8_text(shape))
                one["face"][shape] = level;
        if (o.held && utf8_text(o.held->part)) {
            const auto& h = *o.held;
            const auto units = [](std::int64_t fine) { return static_cast<double>(fine) / 256; };
            one["held"] = {{"by", h.by},
                           {"part", h.part},
                           {"offset", {units(h.offset[0]), units(h.offset[1]), units(h.offset[2])}},
                           {"turn", h.turn}};
        }
        objects[id] = std::move(one);
    }
    return out;
}

core::result<kept_room> kept_from_json(const nlohmann::json& in) {
    const auto bad = [](const std::string& why) -> core::result<kept_room> {
        return core::fail(core::errc::invalid, why);
    };
    const auto whole = [](const nlohmann::json& v, long long low, long long high) {
        return (v.is_number_integer() || v.is_number_unsigned()) &&
               (v.is_number_unsigned()
                    ? v.get<unsigned long long>() <= static_cast<unsigned long long>(high)
                    : v.get<long long>() >= low && v.get<long long>() <= high);
    };
    if (!in.is_object())
        return bad(core::tr("room_director.must_object"));
    for (const auto& [key, value] : in.items())
        if (key != "tick" && key != "random" && key != "entry" && key != "objects")
            return bad(core::tr("room_director.there_nothing_called", {key.substr(0, 32)}));
    kept_room out;
    constexpr long long most_tick = std::numeric_limits<std::int64_t>::max();
    if (!in.contains("tick") || !whole(in.at("tick"), 0, most_tick))
        return bad(
            core::tr("room_director.tick_must_whole_number_from", {std::to_string(most_tick)}));
    out.tick = in.at("tick").get<std::int64_t>();
    if (!in.contains("random") || !whole(in.at("random"), 0, 0xFFFFFFFFLL))
        return bad(core::tr("room_director.random_must_whole_number_from"));
    out.random = static_cast<std::uint32_t>(in.at("random").get<unsigned long long>());
    if (const auto e = in.find("entry"); e != in.end()) {
        if (!e->is_string() || !room_name(e->get<std::string>()))
            return bad(core::tr("room_director.entry_must_name_entry"));
        out.entry = e->get<std::string>();
    }
    const auto objects = in.find("objects");
    if (objects == in.end() || !objects->is_object() ||
        objects->size() > static_cast<std::size_t>(ceilings::objects))
        return bad(core::tr("room_director.objects_must_object_most_objects",
                            {std::to_string(ceilings::objects)}));
    for (const auto& [id, one] : objects->items()) {
        const std::string where = "'objects'." + (room_name(id) ? id : std::string("?"));
        if (!room_name(id))
            return bad(core::tr("room_director.objects_key_not_objects_id"));
        if (!one.is_object())
            return bad(core::tr("room_director.must_object_2", {where}));
        for (const auto& [key, value] : one.items())
            if (key != "state" && key != "shown" && key != "at" && key != "name" &&
                key != "facing" && key != "turned" && key != "face" && key != "held")
                return bad(
                    core::tr("room_director.there_nothing_called_2", {where, key.substr(0, 32)}));
        kept_object k;
        if (const auto st = one.find("state"); st != one.end()) {
            if (!st->is_string() || !room_name(st->get<std::string>()))
                return bad(core::tr("room_director.state_must_name_state", {where}));
            k.state = st->get<std::string>();
        }
        if (const auto sh = one.find("shown"); sh != one.end()) {
            if (!sh->is_boolean())
                return bad(core::tr("room_director.shown_must_true_false", {where}));
            k.shown = sh->get<bool>();
        }
        const auto at = one.find("at");
        if (at == one.end() || !at->is_array() || at->size() != 2 ||
            !whole((*at)[0], -ceilings::place, ceilings::place) ||
            !whole((*at)[1], -ceilings::place, ceilings::place))
            return bad(core::tr(
                "room_director.must_two_whole_numbers_from",
                {where, std::to_string(-ceilings::place), std::to_string(ceilings::place)}));
        k.x = (*at)[0].get<int>();
        k.y = (*at)[1].get<int>();
        if (const auto n = one.find("name"); n != one.end() && !n->is_null()) {
            if (!n->is_string() || n->get<std::string>().empty() ||
                !letters_within(n->get<std::string>(), ceilings::letters) ||
                !utf8_text(n->get<std::string>()))
                return bad(
                    core::tr("room_director.name_must_words_1_null", {where, text_ceiling()}));
            k.name = n->get<std::string>();
        }
        if (const auto f = one.find("facing"); f != one.end()) {
            const auto way = f->is_string() ? facing_of(f->get<std::string>()) : std::nullopt;
            if (!way)
                return bad(core::tr("room_director.facing_must_way_s_sw", {where}));
            k.faces = *way;
        }
        if (const auto t = one.find("turned"); t != one.end()) {
            if (!whole(*t, 0, 359))
                return bad(core::tr("room_director.turned_must_be", {where}));
            k.turned = t->get<int>();
        }
        if (const auto f = one.find("face"); f != one.end()) {
            if (!f->is_object())
                return bad(core::tr("room_director.face_must_be", {where}));
            for (const auto& [shape, level] : f->items()) {
                if (shape.empty() || !whole(level, -most_shape_level, most_shape_level))
                    return bad(core::tr("room_director.face_must_be", {where}));
                k.shapes.emplace_back(shape, level.get<int>());
            }
        }
        if (const auto h = one.find("held"); h != one.end()) {
            auto read = scene3d::read_hold(*h, where + ".held");
            if (!read)
                return bad(read.error().message);
            k.held = std::move(*read);
        }
        out.objects.emplace(id, std::move(k));
    }
    return out;
}

std::string costume_fault(const animation::sprite_sheet& sheet) {
    std::string missing;
    for (const auto tag : costume_needs)
        if (sheet.tag_index(tag) < 0)
            missing += (missing.empty() ? "" : ", ") + std::string(tag);
    return missing.empty() ? std::string()
                           : core::tr("room_director.has_not_tags_actor_stands", {missing});
}

int director::find(std::string_view id) const {
    for (int i = 0; i < count(); ++i)
        if (objects_[static_cast<std::size_t>(i)].record.id == id)
            return i;
    return -1;
}

core::result<void> director::set_state(int index, std::string_view state) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (o.record.actor)
        return core::fail(core::errc::invalid, core::tr("room_director.actor_has_no_states_stands",
                                                        {in_quotes(o.record.id)}));
    const auto found = o.record.states.find(state);
    if (found == o.record.states.end())
        return core::fail(core::errc::invalid,
                          core::tr("room_director.object_has_no_state",
                                   {in_quotes(o.record.id), in_quotes(state)}));
    if (o.figure)
        if (auto room = room_for_events(); !room)
            return room;
    o.state = found->first;
    o.talk_line = 0; // (the script takes the object over from its talking)
    if (o.figure)
        show(index, found->second.tag);
    return {};
}

core::result<void> director::play(int index, std::string_view tag) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.figure)
        return core::fail(core::errc::invalid, core::tr("room_director.object_has_no_sprite_play",
                                                        {in_quotes(o.record.id)}));
    if (auto room = room_for_events(); !room)
        return room;
    if (o.figure->sheet().tag_index(tag) < 0)
        return core::fail(core::errc::invalid,
                          core::tr("room_director.sprite_has_no_tag",
                                   {in_quotes(o.record.sprite), in_quotes(tag)}));
    o.talk_line = 0; // (the script takes the object over from its talking)
    o.turning.clear();
    o.seen = o.faces;
    // (A model shown a way a sprite has pictures for turns that way.)
    if (o.live)
        if (const auto way =
                o.live->of->tags[static_cast<std::size_t>(o.sheet->tag_index(tag))].way)
            o.live->turn_toward(turn_of(*way), tick_);
    show(index, tag);
    return {};
}

void director::show(int index, bool shown) {
    objects_[static_cast<std::size_t>(index)].record.shown = shown;
}

void director::place(int index, int x, int y) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (o.record.actor) {
        if (o.walk != 0)
            end_walk(index, walk_end::stopped);
        o.fx = static_cast<std::int64_t>(x) * 256;
        o.fy = static_cast<std::int64_t>(y) * 256;
    }
    o.record.x = x;
    o.record.y = y;
}

void director::rename(int index, std::optional<std::string> name) {
    objects_[static_cast<std::size_t>(index)].record.name = std::move(name);
}

std::vector<int> director::draw_order() const {
    std::vector<int> out(objects_.size());
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = static_cast<int>(i);
    std::ranges::stable_sort(out, [this](int a, int b) {
        const auto& oa = objects_[static_cast<std::size_t>(a)];
        const auto& ob = objects_[static_cast<std::size_t>(b)];
        if (oa.record.layer != ob.record.layer)
            return oa.record.layer < ob.record.layer;
        const int ya = oa.record.baseline.value_or(oa.record.y);
        const int yb = ob.record.baseline.value_or(ob.record.y);
        if (ya != yb)
            return ya < yb;
        return oa.order < ob.order;
    });
    return out;
}

std::vector<drawn> director::draw_list() const {
    const auto objects = draw_order();
    if (walk_behinds_.empty()) {
        std::vector<drawn> out;
        out.reserve(objects.size());
        for (const int i : objects)
            out.push_back({i, -1});
        return out;
    }
    struct keyed {
        int layer, y, kind, order;
        drawn what;
    };
    std::vector<keyed> all;
    for (const int i : objects) {
        const auto& r = objects_[static_cast<std::size_t>(i)].record;
        all.push_back({r.layer,
                       r.baseline.value_or(r.y),
                       0,
                       objects_[static_cast<std::size_t>(i)].order,
                       {i, -1}});
    }
    for (std::size_t k = 0; k < walk_behinds_.size(); ++k)
        all.push_back(
            {0, walk_behinds_[k].baseline, 1, static_cast<int>(k), {-1, static_cast<int>(k)}});
    std::ranges::stable_sort(all, [](const keyed& a, const keyed& b) {
        return std::tie(a.layer, a.y, a.kind, a.order) < std::tie(b.layer, b.y, b.kind, b.order);
    });
    std::vector<drawn> out;
    out.reserve(all.size());
    for (const auto& k : all)
        out.push_back(k.what);
    return out;
}

bool director::turn_lamp(std::string_view id, int level) {
    const auto at = std::ranges::find_if(lamps_, [&](const lamp& l) { return l.record.id == id; });
    if (at == lamps_.end())
        return false;
    at->level = level;
    return true;
}

int director::scale_of(int index) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    const bool scaled = o.record.actor ? o.record.actor->scaled : o.record.scaled;
    if (!scaled || !scale_)
        return 100;
    return scale_->at(o.record.y);
}

bool director::pointable(int index) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    return o.record.shown && o.record.name.has_value() && holder_of(index) < 0 &&
           (o.figure || o.record.area.what != area_record::kind::sprite);
}

bool director::hits(int index, int x, int y) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    const auto& a = o.record.area;
    switch (a.what) {
    case area_record::kind::sprite: {
        if (!o.figure)
            return false;
        const int percent = scale_of(index);
        if (percent == 100)
            return o.figure->hits(x - o.record.x, y - o.record.y);
        // (What is scaled: inside its frame as drawn, and on the pixel of its frame that place
        // comes from, rounded down.)
        const auto b = bounds(index);
        if (!b || x < b->x || y < b->y || x >= b->x + b->w || y >= b->y + b->h)
            return false;
        const auto unscale = [percent](long long v) {
            const long long n = v * 100;
            return static_cast<int>(n >= 0 ? n / percent : -((-n + percent - 1) / percent));
        };
        return o.figure->hits(unscale(static_cast<long long>(x) - o.record.x),
                              unscale(static_cast<long long>(y) - o.record.y));
    }
    case area_record::kind::box: {
        const long long left = static_cast<long long>(o.record.x) + a.x;
        const long long top = static_cast<long long>(o.record.y) + a.y;
        return x >= left && x < left + a.w && y >= top && y < top + a.h;
    }
    case area_record::kind::poly:
        return in_polygon(a.points, o.record.x, o.record.y, x, y);
    }
    return false;
}

int director::hit(int x, int y) const {
    const auto order = draw_order();
    for (auto at = order.rbegin(); at != order.rend(); ++at)
        if (pointable(*at) && hits(*at, x, y))
            return *at;
    return -1;
}

std::optional<render::rect> director::bounds(int index) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    const auto& a = o.record.area;
    switch (a.what) {
    case area_record::kind::sprite: {
        if (!o.figure)
            return std::nullopt;
        const int percent = scale_of(index);
        if (percent == 100)
            return o.figure->bounds(o.record.x, o.record.y);
        // (As it is drawn: from where its top left corner scales to where its bottom right does.)
        const auto b = o.figure->bounds(0, 0);
        if (!b)
            return std::nullopt;
        const screens::sprite_scale scale{percent, 100};
        const int left = scale.of(b->x), top = scale.of(b->y);
        return render::rect{o.record.x + left, o.record.y + top,
                            std::max(1, scale.of(b->x + b->w) - left),
                            std::max(1, scale.of(b->y + b->h) - top)};
    }
    case area_record::kind::box:
        return render::rect{o.record.x + a.x, o.record.y + a.y, a.w, a.h};
    case area_record::kind::poly: {
        int left = std::numeric_limits<int>::max(), top = left;
        int right = std::numeric_limits<int>::min(), bottom = right;
        for (const auto& [px, py] : a.points) {
            left = std::min(left, px);
            right = std::max(right, px);
            top = std::min(top, py);
            bottom = std::max(bottom, py);
        }
        return render::rect{o.record.x + left, o.record.y + top, right - left + 1,
                            bottom - top + 1};
    }
    }
    return std::nullopt;
}

std::vector<int> director::key_order() const {
    struct place {
        int index;
        long long x, y;
    };
    std::vector<place> found;
    for (int i = 0; i < count(); ++i) {
        if (!pointable(i))
            continue;
        const auto b = bounds(i);
        if (!b)
            continue;
        found.push_back(
            {i, static_cast<long long>(b->x) * 2 + b->w, static_cast<long long>(b->y) * 2 + b->h});
    }
    std::ranges::stable_sort(found, [this](const place& a, const place& b) {
        if (a.x != b.x)
            return a.x < b.x;
        if (a.y != b.y)
            return a.y < b.y;
        return objects_[static_cast<std::size_t>(a.index)].order <
               objects_[static_cast<std::size_t>(b.index)].order;
    });
    std::vector<int> out;
    out.reserve(found.size());
    for (const auto& p : found)
        out.push_back(p.index);
    return out;
}

void director::step() {
    walk_on();
    for (int i = 0; i < count(); ++i) {
        auto& o = objects_[static_cast<std::size_t>(i)];
        if (!o.figure)
            continue;
        o.figure->step();
        for (const auto& e : o.figure->body().events())
            fire(i, e);
        if (o.live) {
            if (!o.figure->body().events().empty())
                hear_marks(i);
            if (o.live->says && o.live->says->line.ended < 0 && o.live->says->until <= tick_ + 1)
                o.live->says->line.ended = tick_ + 1;
            if (const int by = holder_of(i); by >= 0)
                place(i, at(by).record.x, at(by).record.y);
        }
        if (!o.figure->ended())
            continue;
        ++o.ends;
        // (A state whose tag has ended goes on to its next.)
        const auto state = o.record.states.find(o.state);
        if (state != o.record.states.end() && !state->second.next.empty())
            static_cast<void>(set_state(i, state->second.next));
    }
    ++tick_;
    std::erase_if(captions_, [this](const caption& c) { return c.until >= 0 && c.until <= tick_; });
    for (std::size_t at = 0; at < lines_.size();) {
        if (lines_[at].until >= 0 && lines_[at].until <= tick_)
            end_line(at, false);
        else
            ++at;
    }
    for (int i = 0; i < count(); ++i)
        if (const auto& o = objects_[static_cast<std::size_t>(i)];
            !o.turning.empty() && o.turned_at <= tick_)
            end_turn(i);
    // (Who has come down stands or walks on, unless a script has had it play something since.)
    for (int i = 0; i < count(); ++i)
        if (auto& o = objects_[static_cast<std::size_t>(i)];
            o.jumped >= 0 && tick_ - o.jumped >= jump_ticks) {
            o.jumped = -1;
            if (o.figure && o.figure->tag() == o.jump_tag && room_for_events())
                pose(i);
        }
    // (An object whose words have gone stopped talking as they went.)
    for (int i = 0; i < count(); ++i)
        if (const auto& o = objects_[static_cast<std::size_t>(i)];
            o.talk_line != 0 && o.talk_until <= tick_)
            stop_talking(i);
    if (choice_ && choice_->until >= 0 && choice_->until <= tick_ && choice_->fallback >= 1)
        answer(choice_->fallback);
}

// ---- speech
// --------------------------------------------------------------------------------------

std::int64_t speaking_ticks(int letters) {
    return std::clamp<std::int64_t>(70 + 4 * static_cast<std::int64_t>(std::max(letters, 0)), 70,
                                    1400);
}

int choice_up::shown_as(int number) const {
    for (std::size_t i = 0; i < numbers.size(); ++i)
        if (numbers[i] == number)
            return static_cast<int>(i);
    return -1;
}

core::result<std::int64_t> director::say(line words) {
    // (Words in place of what their object says: those go first.)
    if (words.object >= 0) {
        for (std::size_t at = 0; at < lines_.size();) {
            if (lines_[at].object == words.object)
                end_line(at, false);
            else
                ++at;
        }
    }
    if (lines_.size() >= static_cast<std::size_t>(ceilings::lines))
        return core::fail(core::errc::invalid, core::tr("room_director.more_than_words_said_up",
                                                        {std::to_string(ceilings::lines)}));
    const std::size_t bytes = words.text.size() + words.speaker.size();
    if (bytes > ceilings::said_bytes - said_bytes_)
        return core::fail(core::errc::invalid, core::tr("room_director.words_said_up_once_would",
                                                        {std::to_string(ceilings::said_bytes)}));
    said_bytes_ += bytes;
    words.id = next_line_++;
    if (words.object >= 0 && words.object < count() && !words.tag.empty() &&
        words.talk_until > tick_) {
        auto& o = objects_[static_cast<std::size_t>(words.object)];
        if (o.figure && o.figure->sheet().tag_index(words.tag) >= 0) {
            if (auto room = room_for_events(); !room)
                return std::unexpected(room.error());
            // (One that turns talks as it has come round.)
            if (o.turning.empty())
                show(words.object, words.tag);
            o.talk_line = words.id;
            o.talk_tag = words.tag;
            o.talk_until = words.talk_until;
        }
    }
    if (words.object >= 0 && words.object < count() && words.talk_until > tick_)
        if (auto& live = objects_[static_cast<std::size_t>(words.object)].live;
            live && live->of->moves->mouth.any()) {
            auto& says = live->says.emplace();
            says.words = words.id, says.until = words.talk_until;
            says.line.sounds = std::make_shared<const std::vector<animation::mouth_sound>>(
                animation::sounds_of(words.text));
            says.line.begun = tick_;
        }
    lines_.push_back(std::move(words));
    return lines_.back().id;
}

void director::end_line(std::size_t at, bool skipped) {
    const line gone = std::move(lines_[at]);
    lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(at));
    said_bytes_ -= gone.text.size() + gone.speaker.size();
    if (gone.waited)
        line_ends_[gone.id] = skipped;
    if (gone.object >= 0 && gone.object < count())
        if (auto& live = objects_[static_cast<std::size_t>(gone.object)].live;
            live && live->says && live->says->words == gone.id && live->says->line.ended < 0)
            live->says->line.ended = tick_;
    if (gone.object >= 0 && gone.object < count() &&
        objects_[static_cast<std::size_t>(gone.object)].talk_line == gone.id)
        stop_talking(gone.object);
}

void director::stop_talking(int index) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    o.talk_line = 0;
    if (o.record.actor) {
        // (An actor stands or walks again the way it faces; where too many names have fired in
        // this tick already, it is left as it is.)
        if (o.figure && o.figure->tag() == o.talk_tag && room_for_events())
            pose(index);
        return;
    }
    if (!o.figure || o.figure->tag() != o.talk_tag)
        return;
    // (Back to its state's tag, from its start; where too many names have fired in this tick
    // already, it is left as it is.)
    const auto state = o.record.states.find(o.state);
    if (state != o.record.states.end() && room_for_events())
        show(index, state->second.tag);
}

void director::unsay(std::int64_t id) {
    for (std::size_t at = 0; at < lines_.size(); ++at)
        if (lines_[at].id == id) {
            end_line(at, false);
            return;
        }
}

void director::unsay_all() {
    while (!lines_.empty())
        end_line(lines_.size() - 1, false);
}

bool director::line_up(std::int64_t id) const {
    return std::ranges::any_of(lines_, [id](const line& l) { return l.id == id; });
}

std::optional<bool> director::take_line_end(std::int64_t id) {
    const auto at = line_ends_.find(id);
    if (at == line_ends_.end())
        return std::nullopt;
    const bool skipped = at->second;
    line_ends_.erase(at);
    return skipped;
}

bool director::skip_lines() {
    bool any = false;
    for (std::size_t at = 0; at < lines_.size();)
        if (lines_[at].skippable) {
            end_line(at, true);
            any = true;
        } else {
            ++at;
        }
    return any;
}

std::pair<int, int> director::speaker_place(int index) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    if (o.figure)
        if (const auto head = o.figure->point("head", 0, 0)) {
            const screens::sprite_scale scale{scale_of(index), 100};
            return {o.record.x + scale.of(head->first), o.record.y + scale.of(head->second)};
        }
    if (const auto b = bounds(index))
        return {b->x + b->w / 2, b->y};
    return {o.record.x, o.record.y};
}

// ---- choices
// -------------------------------------------------------------------------------------

core::result<int> director::put_choice(choice_up choice, std::optional<line> question) {
    std::size_t bytes = 0;
    for (const auto& answer : choice.answers)
        bytes += answer.size();
    if (choice.answers.size() > static_cast<std::size_t>(ceilings::answers) ||
        bytes > ceilings::answer_bytes)
        return core::fail(
            core::errc::invalid,
            core::tr("room_director.choice_has_answers_bytes_them",
                     {std::to_string(ceilings::answers), std::to_string(ceilings::answer_bytes)}));
    drop_choice();
    if (question) {
        auto said = say(std::move(*question));
        if (!said)
            return std::unexpected(said.error());
        choice.question = *said;
    }
    choice.serial = ++choices_made_;
    // (A script's choice is told by its number among the script's, a talk's offers not counted.)
    if (!choice.talk)
        choice.number = ++script_choices_;
    choice_ = std::move(choice);
    return choice_->serial;
}

void director::answer(int number) {
    if (!choice_)
        return;
    answered_ = std::pair{choice_->serial, number};
    if (!choice_->talk)
        answers_told_.emplace_back(
            choice_->name.empty() ? std::to_string(choice_->number) : choice_->name, number);
    drop_choice();
}

bool director::down(const std::string& action) const {
    if (!keys_ || choice_ || talking())
        return false;
    if (action.starts_with("mod.") &&
        (keys_->code_down("key:left_alt") || keys_->code_down("key:right_alt")))
        return false;
    // (Held, or pressed and let go within the tick.)
    return keys_->down(action) || keys_->pressed(action);
}

void director::drop_choice() {
    if (!choice_)
        return;
    const auto question = choice_->question;
    choice_.reset();
    if (question != 0)
        unsay(question);
}

std::optional<int> director::take_answer(int serial) {
    if (!answered_ || answered_->first != serial)
        return std::nullopt;
    const int number = answered_->second;
    answered_.reset();
    return number;
}

std::vector<std::pair<std::string, int>> director::take_answers_told() {
    return std::exchange(answers_told_, {});
}

// ---- talks
// ---------------------------------------------------------------------------------------

std::uint64_t director::ask_talk(std::string name, int species, std::string talk, int object,
                                 std::string called) {
    talk_ = talk_asked{std::move(name), species,           std::move(talk),
                       object,          std::move(called), ++talks_asked_};
    return talk_->serial;
}

std::optional<talk_asked> director::take_talk() {
    return std::exchange(talk_, std::nullopt);
}

void director::show(int index, std::string_view tag) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    // (The player keeps the names of the tick's frames until it steps: only those this tag's
    // first frame fires are new.)
    const std::size_t before = o.figure->body().events().size();
    const int gone = gone_in(index);
    o.figure->show(tag);
    ++o.ends;
    if (o.live)
        o.live->play(o.live->of->tags[static_cast<std::size_t>(o.figure->body().tag())].action,
                     gone, tick_);
    const auto& fired = o.figure->body().events();
    for (std::size_t i = before; i < fired.size(); ++i)
        fire(index, fired[i]);
    if (fired.size() > before)
        hear_marks(index);
}

void director::fire(int index, const std::string& name) {
    if (events_tick_ != tick_) {
        events_tick_ = tick_;
        events_counted_ = 0;
    }
    if (events_counted_ >= ceilings::events) {
        if (fault_.empty())
            fault_ = core::tr("room_director.objects_frames_fired_more_than",
                              {std::to_string(ceilings::events)});
        return;
    }
    ++events_counted_;
    events_.emplace_back(index, name);
}

core::result<void> director::room_for_events() const {
    if (events_tick_ == tick_ && events_counted_ >= ceilings::events)
        return core::fail(core::errc::invalid,
                          core::tr("room_director.rooms_objects_have_fired_names",
                                   {std::to_string(ceilings::events)}));
    return {};
}

core::result<void> director::room_for_order() const {
    if (sound_orders_.size() >= static_cast<std::size_t>(ceilings::sound_orders))
        return core::fail(core::errc::invalid,
                          core::tr("room_director.more_than_sounds_started_stopped",
                                   {std::to_string(ceilings::sound_orders)}));
    return {};
}

std::vector<std::pair<int, std::string>> director::take_events() {
    return std::exchange(events_, {});
}

int director::random(int below) {
    return rng_.below(static_cast<std::int16_t>(std::clamp(below, 1, 32767)));
}

core::result<std::int64_t> director::add_caption(caption words) {
    if (captions_.size() >= static_cast<std::size_t>(ceilings::captions))
        return core::fail(core::errc::invalid, core::tr("room_director.more_than_captions_up_once",
                                                        {std::to_string(ceilings::captions)}));
    words.id = next_caption_++;
    captions_.push_back(std::move(words));
    return captions_.back().id;
}

void director::clear_caption(std::int64_t id) {
    std::erase_if(captions_, [id](const caption& c) { return c.id == id; });
}

void director::clear_captions() {
    captions_.clear();
}

core::result<std::int64_t> director::sound(std::string cue) {
    if (auto room = room_for_order(); !room)
        return std::unexpected(room.error());
    const bool loops = setup_.cue_loops && setup_.cue_loops(cue);
    if (loops && playing_.size() >= static_cast<std::size_t>(ceilings::sounds))
        return core::fail(core::errc::invalid,
                          core::tr("room_director.more_than_sounds_loop_playing",
                                   {std::to_string(ceilings::sounds)}));
    const std::int64_t handle = next_sound_++;
    if (loops)
        playing_.push_back(handle);
    sound_orders_.push_back({sound_order::kind::start, handle, std::move(cue), 0});
    return handle;
}

core::result<void> director::stop_sound(std::int64_t handle, std::int64_t fade_ticks) {
    if (auto room = room_for_order(); !room)
        return room;
    std::erase(playing_, handle);
    sound_orders_.push_back({sound_order::kind::stop, handle, {}, fade_ticks});
    return {};
}

core::result<void> director::music(std::string cue) {
    if (auto room = room_for_order(); !room)
        return room;
    sound_orders_.push_back({sound_order::kind::music, 0, std::move(cue), 0});
    return {};
}

std::vector<sound_order> director::take_sounds() {
    return std::exchange(sound_orders_, {});
}

// ---- actors and walking
// ----------------------------------------------------------------------------

facing facing_toward(std::int64_t dx, std::int64_t dy, bool eight, facing now) {
    if (dx == 0 && dy == 0)
        return now;
    const std::int64_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    const facing across = dx > 0 ? facing::e : facing::w;
    const facing down = dy > 0 ? facing::s : facing::n;
    if (!eight)
        return ax >= ay ? across : down;
    // (Within 22.5 degrees of a straight way: tan 22.5 is 0.414..., taken as 414 / 1000.)
    if (ay * 1000 <= ax * 414)
        return across;
    if (ax * 1000 <= ay * 414)
        return down;
    if (dy > 0)
        return dx > 0 ? facing::se : facing::sw;
    return dx > 0 ? facing::ne : facing::nw;
}

int director::player() const {
    for (int i = 0; i < count(); ++i)
        if (const auto& a = objects_[static_cast<std::size_t>(i)].record.actor; a && a->player)
            return i;
    return -1;
}

std::string director::costume_tag(int index, std::string_view action) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.sheet)
        return {};
    const auto tag = [&](facing f) {
        return std::string(action) + "_" + std::string(facing_name(f));
    };
    const auto has = [&](const std::string& t) { return o.sheet->tag_index(t) >= 0; };
    if (const auto exact = tag(o.faces); has(exact))
        return exact;
    facing across = o.faces, down = o.faces;
    switch (o.faces) {
    case facing::se:
        across = facing::e, down = facing::s;
        break;
    case facing::sw:
        across = facing::w, down = facing::s;
        break;
    case facing::ne:
        across = facing::e, down = facing::n;
        break;
    case facing::nw:
        across = facing::w, down = facing::n;
        break;
    default:
        return {};
    }
    for (const auto f : {across, down})
        if (const auto t = tag(f); has(t))
            return t;
    return {};
}

std::vector<facing> director::turns_between(int index, facing from, facing to) const {
    const auto& o = objects_[static_cast<std::size_t>(index)];
    const auto has = [&o](facing a, facing b) {
        return o.sheet && o.sheet->tag_index("turn_" + std::string(facing_name(a)) + "_" +
                                             std::string(facing_name(b))) >= 0;
    };
    if (from == to)
        return {};
    if (has(from, to))
        return {to};
    // Half round: through the side it is to walk to (else by the right of the picture), or, from
    // one side to the other, by the front.
    const auto by = [&](facing way) {
        return has(from, way) && has(way, to) ? std::vector<facing>{way, to}
                                              : std::vector<facing>{};
    };
    if ((from == facing::s && to == facing::n) || (from == facing::n && to == facing::s)) {
        const bool left = o.walk != 0 && o.leg < o.path.size() &&
                          static_cast<std::int64_t>(o.path[o.leg].first) * 256 < o.fx;
        return by(left ? facing::w : facing::e);
    }
    if ((from == facing::e && to == facing::w) || (from == facing::w && to == facing::e))
        return by(facing::s);
    return {};
}

void director::begin_turn(int index) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    const std::string tag = "turn_" + std::string(facing_name(o.seen)) + "_" +
                            std::string(facing_name(o.turning.front()));
    const auto& run = o.sheet->tags[static_cast<std::size_t>(o.sheet->tag_index(tag))];
    // (Once through its frames, whatever the tag says of going round again.)
    o.turned_at = tick_;
    for (int k = run.from; k <= run.to; ++k)
        o.turned_at += o.sheet->frames[static_cast<std::size_t>(k)].ticks;
    show(index, tag);
}

void director::end_turn(int index) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    o.seen = o.turning.front();
    o.turning.erase(o.turning.begin());
    if (o.turning.empty())
        pose(index);
    else
        begin_turn(index);
}

void director::face_at_once(int index, facing way) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor)
        return;
    o.turning.clear();
    o.faces = o.seen = way;
    if (o.live)
        o.live->turn_toward(turn_of(way), tick_, true);
    if (room_for_events())
        pose(index);
}

void director::pose(int index) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor || !o.figure)
        return;
    // (The way it now faces is come round to first, where its costume has the frames of it; one
    // that turns already goes on from the turn it makes.)
    if (!o.turning.empty()) {
        if (o.turning.back() != o.faces) {
            const facing on = o.turning.front();
            auto more = turns_between(index, on, o.faces);
            o.turning.resize(1);
            o.turning.insert(o.turning.end(), more.begin(), more.end());
        }
        return;
    }
    if (o.seen != o.faces) {
        if (o.record.shown)
            o.turning = turns_between(index, o.seen, o.faces);
        if (!o.turning.empty()) {
            begin_turn(index);
            return;
        }
        o.seen = o.faces;
    }
    std::string want;
    if (o.talk_line != 0) {
        want = costume_tag(index, "talk");
        if (!want.empty())
            o.talk_tag = want;
    }
    if (want.empty() && o.jumped >= 0) {
        want = costume_tag(index, "jump");
        if (want.empty())
            want = costume_tag(index, "stand");
        o.jump_tag = want;
    }
    if (want.empty())
        want = costume_tag(index, o.walk != 0 ? "walk" : "stand");
    if (want.empty() || o.figure->tag() == want)
        return;
    // (A model that turns as it walks takes its next step, and not its first again.)
    if (o.live && o.figure->go_on_as(want))
        return;
    show(index, want);
}

core::result<void> director::dress(int index, std::string_view costume) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    const std::string who =
        core::tr("room_director.actor_costume_2", {in_quotes(o.record.id), in_quotes(costume)});
    if (!o.record.actor)
        return core::fail(core::errc::invalid, core::tr("room_director.object_no_actor_has_no",
                                                        {in_quotes(o.record.id)}));
    if (auto room = room_for_events(); !room)
        return room;
    // (Tried on first: where it cannot be worn, the actor stays as it is.)
    object worn;
    worn.record = o.record;
    worn.live = o.live;
    if (!names_model(costume) && !setup_.sprite)
        return core::fail(core::errc::not_found,
                          core::tr("room_director.game_has_no_sprites_there"));
    if (auto taken = take_looks(worn, std::string(costume)); !taken)
        return core::fail(
            core::errc::not_found,
            core::tr("room_director.cannot_used_give_name_sprite", {who, taken.error().message}));
    if (const auto missing = costume_fault(*worn.sheet); !missing.empty())
        return core::fail(core::errc::invalid,
                          core::tr("room_director.add_those_tags_sprite_name", {who, missing}));
    if (worn.live && !o.live)
        worn.live->turn_toward(turn_of(o.faces), tick_, true);
    o.record.sprite = costume;
    o.sheet = std::move(worn.sheet);
    o.eight = worn.eight;
    o.live = std::move(worn.live);
    o.figure.emplace(o.sheet);
    o.talk_tag.clear();
    o.turning.clear();
    o.seen = o.faces;
    pose(index);
    return {};
}

void director::face(int index, facing way) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor)
        return;
    if (o.live)
        o.live->turn_toward(turn_of(way), tick_);
    if (o.faces == way)
        return;
    o.faces = way;
    if (room_for_events())
        pose(index);
}

void director::face_toward(int index, int x, int y) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor)
        return;
    const std::int64_t dx = static_cast<std::int64_t>(x) * 256 - o.fx,
                       dy = static_cast<std::int64_t>(y) * 256 - o.fy;
    face(index, facing_toward(dx, dy, o.eight, o.faces));
    turn_along(o, dx, dy); // (a model, exactly)
}

void director::face_along(object& o, std::int64_t dx, std::int64_t dy) {
    o.faces = facing_toward(dx, dy, o.eight, o.faces);
    turn_along(o, dx, dy);
}

bool director::sees_floor(const camera_record& camera, const core::layout_space& space, int y) {
    return slant_of(camera.down, focal_of(camera, space),
                    (std::int64_t{2} * y - space.height) * 128) >= combat::wide::one / floor_most;
}

std::pair<std::int64_t, std::int64_t> director::on_floor(const object& o, std::int64_t dx,
                                                         std::int64_t dy) const {
    // (A level floor and an eye over it: a unit to the right is as long anywhere on a row, one
    // toward the viewer looks shorter by the slant, and the ways that go straight from the viewer
    // all lean to the one point of the horizon, so that one off the middle goes aside too where it
    // goes straight up the picture.)
    const std::int64_t slant = std::max<std::int64_t>(
        slant_of(setup_.camera.down, focal_, o.fy - std::int64_t{setup_.space.height} * 128),
        combat::wide::one / floor_most);
    const std::int64_t deep = (std::int64_t{1} << 46) / slant; // (in 65536ths)
    std::int64_t lean = 0;
    if (focal_ > 0) {
        constexpr std::int64_t most = std::int64_t{1} << 54;
        const std::int64_t aside =
            (o.fx - std::int64_t{setup_.space.width} * 128) *
            combat::wide::cos30(scene3d::angle_of_degrees(setup_.camera.down)) / focal_;
        lean = std::clamp<std::int64_t>(std::clamp(aside, -most, most) * 256 / slant,
                                        -floor_most * 65536, floor_most * 65536);
    }
    return {dx - dy * lean / 65536, dy * deep / 65536};
}

void director::turn_along(object& o, std::int64_t dx, std::int64_t dy, bool at_once) {
    if (!o.live || (dx == 0 && dy == 0))
        return;
    if (setup_.camera.floor_walks) {
        const auto [right, near] = on_floor(o, dx * 256, dy * 256);
        const auto to = combat::wide::atan2_turn(near, right);
        // (One whom the keys walk is turned anew at every tick, each time a hair's breadth
        // otherwise: a turn that goes on goes on, or it would begin again and again.)
        const auto off =
            static_cast<std::uint32_t>(to) - static_cast<std::uint32_t>(o.live->turn_to);
        constexpr std::uint32_t near_enough = 1u << 22; // (a third of a degree)
        if (!at_once && tick_ < o.live->turn_begun + o.live->turn_ticks &&
            std::min(off, 0u - off) < near_enough)
            return;
        o.live->turn_toward(to, tick_, at_once);
        return;
    }
    // (A floor looked down on at a slant has its far side drawn near its near one: who goes a
    // little up the picture goes far into the room. How much farther, by how far the eye looks down
    // on that place, and four times at the most.)
    namespace wide = combat::wide;
    auto down = static_cast<std::uint32_t>(scene3d::angle_of_degrees(setup_.camera.down));
    if (focal_ > 0)
        down += static_cast<std::uint32_t>(
            wide::atan2_turn(focal_, o.record.y - setup_.space.height / 2));
    const std::int64_t sine = std::abs(std::int64_t{wide::sin30(static_cast<wide::angle>(down))});
    const std::int64_t longer = std::clamp<std::int64_t>(
        (std::int64_t{256} << 30) / std::max<std::int64_t>(sine, 1), 256, 1024);
    o.live->turn_toward(wide::atan2_turn(dy * longer, dx * 256), tick_, at_once);
}

core::result<void> director::turn(int index, int degrees) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.live)
        return core::fail(core::errc::invalid,
                          core::tr("room_director.no_model_to_turn", {in_quotes(o.record.id)}));
    const auto to = scene3d::angle_of_degrees(degrees);
    if (o.record.actor)
        face(index, way_of(to));
    o.live->turn_toward(to, tick_);
    return {};
}

int director::gone_in(int index) const {
    const auto& o = at(index);
    return o.live && o.live->action >= 0 ? o.figure->body().ticks_in_tag() : 0;
}

void director::hear_marks(int index) {
    const auto& o = at(index);
    if (!o.live || o.live->action < 0 || !o.record.shown)
        return;
    const int frame = o.figure->body().frame();
    for (const auto& [at, cue] :
         o.live->of->actions[static_cast<std::size_t>(o.live->action)].sounds)
        if (at == frame)
            static_cast<void>(sound(cue)); // (past the ceiling of sounds in a tick it is not heard)
}

core::result<void> director::express(int index, const std::string& look, int level,
                                     std::int64_t ticks, scene3d::ease how) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.live)
        return core::fail(core::errc::invalid,
                          core::tr("room_director.no_model_with_face", {in_quotes(o.record.id)}));
    supply::face_expression shown;
    const auto& moves = *o.live->of->moves;
    if (!look.empty()) {
        auto found = moves.expression(look);
        if (!found)
            return core::fail(
                core::errc::not_found,
                supply::not_of_model(moves, o.record.sprite, look, supply::moved_kind::expression));
        shown = std::move(*found);
    }
    scene3d::express(o.live->shapes, shown, level, ticks, how, tick_);
    return {};
}

core::result<void> director::shape(int index, const std::string& shape, int level,
                                   std::int64_t ticks, scene3d::ease how) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.live)
        return core::fail(core::errc::invalid,
                          core::tr("room_director.no_model_with_face", {in_quotes(o.record.id)}));
    const auto& moves = *o.live->of->moves;
    if (!moves.has_shape(shape))
        return core::fail(core::errc::not_found, supply::not_of_model(moves, o.record.sprite, shape,
                                                                      supply::moved_kind::shape));
    scene3d::set_shape(o.live->shapes, shape, level, ticks, how, tick_);
    return {};
}

int director::holder_of(int index) const {
    const auto& o = at(index);
    if (!o.live || !o.live->held)
        return -1;
    const int by = find(o.live->held->by);
    return by >= 0 && by != index && at(by).live &&
                   at(by).live->of->moves->has_part(o.live->held->part)
               ? by
               : -1;
}

core::result<void> director::hold(int index, const scene3d::hold_order& order) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    const int by = find(order.by);
    if (!o.live || by < 0 || by == index || !at(by).live)
        return core::fail(core::errc::invalid, core::tr("room_director.held_needs_two_models",
                                                        {in_quotes(o.record.id), order.by}));
    const auto& moves = *at(by).live->of->moves;
    if (!moves.has_part(order.part))
        return core::fail(core::errc::not_found,
                          supply::not_of_model(moves, at(by).record.sprite, order.part,
                                               supply::moved_kind::part));
    int above = by;
    for (int k = 0; above >= 0 && k <= count(); ++k) {
        above = holder_of(above);
        if (above == index)
            return core::fail(core::errc::invalid, core::tr("room_director.held_by_what_it_holds",
                                                            {in_quotes(o.record.id), order.by}));
    }
    o.live->held = order;
    place(index, at(by).record.x, at(by).record.y);
    return {};
}

void director::let_go_of(int index) {
    if (auto& live = objects_[static_cast<std::size_t>(index)].live)
        live->held.reset();
}

void director::count_ways() {
    if (paths_tick_ == tick_)
        return;
    paths_tick_ = tick_;
    paths_found_ = 0;
    paths_work_ = 0;
}

void director::keep_ground(int index, int across, int down) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    o.ground_x = across;
    o.ground_y = down;
}

std::vector<std::vector<walk_point>> director::grounds_about(int index, bool standing) const {
    std::vector<std::vector<walk_point>> out;
    const auto& me = at(index).record;
    for (int i = 0; i < count(); ++i) {
        const auto& o = at(i);
        if (i == index || !o.record.actor || !o.record.shown || o.ground_x <= 0 ||
            o.ground_y <= 0 || (standing && o.walk != 0))
            continue;
        const int scale = scale_of(i);
        for (int part = 100; part > 0; part -= 5) {
            const int w =
                static_cast<int>(static_cast<std::int64_t>(o.ground_x) * scale * part / 10000);
            const int h =
                static_cast<int>(static_cast<std::int64_t>(o.ground_y) * scale * part / 10000);
            if (w < 3 || h < 3)
                break;
            // (Eight corners, about those of a ring: 5/12 is near enough the eighth's tangent.)
            const int u = w * 5 / 12, v = h * 5 / 12, x = o.record.x, y = o.record.y;
            std::vector<walk_point> ring{{x - u, y - h}, {x + u, y - h}, {x + w, y - v},
                                         {x + w, y + v}, {x + u, y + h}, {x - u, y + h},
                                         {x - w, y + v}, {x - w, y - v}};
            if (!clear_of({ring}, {me.x, me.y}, {me.x, me.y}))
                continue;
            out.push_back(std::move(ring));
            break;
        }
    }
    return out;
}

bool director::way_clear(int index) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    const auto blocked = [&o](const std::vector<std::vector<walk_point>>& grounds,
                              std::size_t legs) {
        walk_point from{o.record.x, o.record.y};
        for (std::size_t k = o.leg; k < o.path.size() && k < o.leg + legs; ++k) {
            if (!clear_of(grounds, from, o.path[k]))
                return true;
            from = o.path[k];
        }
        return false;
    };
    // (Those that stand, anywhere on the way; one that walks, where it is about to be met: it may
    // be gone from farther off by then.)
    auto grounds = grounds_about(index, true);
    const auto all = grounds_about(index, false);
    if (grounds.size() != all.size()) {
        const auto& next = o.path[o.leg];
        const std::int64_t dx = next.first - o.record.x, dy = next.second - o.record.y;
        const auto far =
            static_cast<std::int64_t>(whole_root(static_cast<std::uint64_t>(dx * dx + dy * dy)));
        const std::int64_t reach = std::max<std::int64_t>(o.record.actor->speed / 5, 4);
        const walk_point soon = far <= reach
                                    ? next
                                    : walk_point{static_cast<int>(o.record.x + dx * reach / far),
                                                 static_cast<int>(o.record.y + dy * reach / far)};
        if (!clear_of(all, {o.record.x, o.record.y}, soon))
            grounds = all;
    }
    if (grounds.empty() || !blocked(grounds, o.path.size()))
        return true;
    count_ways();
    walk_work work;
    work.spent = paths_work_;
    work.most = setup_.walk_work;
    auto way = walks_->find({o.record.x, o.record.y}, o.walk_goal, work, grounds);
    paths_work_ = work.spent;
    if (way.given_up)
        return false;
    o.path = std::move(way.points);
    o.leg = 0;
    o.walk_reaches = way.reaches;
    if (!o.path.empty())
        face_along(o, static_cast<std::int64_t>(o.path[0].first) * 256 - o.fx,
                   static_cast<std::int64_t>(o.path[0].second) * 256 - o.fy);
    return true;
}

core::result<std::int64_t> director::walk(int index, int x, int y, bool waited) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor)
        return core::fail(core::errc::invalid, core::tr("room_director.object_no_actor_does_not",
                                                        {in_quotes(o.record.id)}));
    if (!walks_ || walks_->empty())
        return core::fail(core::errc::invalid,
                          core::tr("room_director.room_has_no_walkable_areas"));
    count_ways();
    if (paths_found_ >= walk_ceilings::paths)
        return core::fail(core::errc::invalid, core::tr("room_director.more_than_walks_asked_one",
                                                        {std::to_string(walk_ceilings::paths)}));
    ++paths_found_;
    // (The work of all the ways found in a tick is counted together, and held to its ceiling.)
    walk_work work;
    work.spent = paths_work_;
    work.most = setup_.walk_work;
    auto way = walks_->find({o.record.x, o.record.y}, {x, y}, work, grounds_about(index, true));
    paths_work_ = work.spent;
    if (way.given_up)
        return core::fail(core::errc::invalid, core::tr("room_director.ways_asked_tick_would_take",
                                                        {std::to_string(setup_.walk_work)}));
    if (o.walk != 0)
        end_walk(index, walk_end::stopped, o.live.has_value());
    const std::int64_t id = next_walk_++;
    if (waited)
        waited_walks_.insert(id);
    o.walk = id;
    o.walk_reaches = way.reaches;
    o.walk_goal = {x, y};
    o.path = std::move(way.points);
    o.leg = 0;
    // (Where it stands already, it has arrived at once.)
    while (o.leg < o.path.size() && static_cast<std::int64_t>(o.path[o.leg].first) * 256 == o.fx &&
           static_cast<std::int64_t>(o.path[o.leg].second) * 256 == o.fy)
        ++o.leg;
    if (o.leg >= o.path.size()) {
        end_walk(index, o.walk_reaches ? walk_end::arrived : walk_end::short_of);
        return id;
    }
    const auto& next = o.path[o.leg];
    face_along(o, static_cast<std::int64_t>(next.first) * 256 - o.fx,
               static_cast<std::int64_t>(next.second) * 256 - o.fy);
    if (room_for_events())
        pose(index);
    return id;
}

void director::steer(int index, int across, int down) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor || !walks_ || walks_->empty())
        return;
    if (across == 0 && down == 0) {
        if (o.steered)
            stop(index);
        return;
    }
    count_ways();
    walk_work work;
    work.spent = paths_work_;
    work.most = setup_.walk_work;
    const auto grounds = grounds_about(index, true);
    const walk_point from{o.record.x, o.record.y};
    // (To a place a tenth of a second's walk ahead, found again at each tick: near enough that the
    // way there is the way asked for, and not one round to the far side of what stands before it.)
    const std::int64_t speed = static_cast<std::int64_t>(o.record.actor->speed) *
                               (o.record.actor->scale_speed ? scale_of(index) : 100) / 100;
    const int reach = static_cast<int>(std::max<std::int64_t>(speed / 10, 4));
    const int aslant = std::max(reach * 181 / 256, 3);
    // The way asked for, or, of one aslant, what of it is open.
    for (const auto& [dx, dy] :
         {std::pair{across, down}, std::pair{across, 0}, std::pair{0, down}}) {
        const bool both = across != 0 && down != 0;
        if ((dx == 0 && dy == 0) || (!both && (dx != across || dy != down)))
            continue;
        const int far = dx != 0 && dy != 0 ? aslant : reach;
        const walk_point goal{from.first + dx * far, from.second + dy * far};
        auto way = walks_->find(from, goal, work, grounds);
        paths_work_ = work.spent;
        if (way.given_up)
            return;
        std::int64_t length = 0;
        walk_point at = from;
        for (const auto& p : way.points) {
            length += sixteenths(at, p);
            at = p;
        }
        // (A way along a wall goes less far, never back. An actor outside every area, wherever it
        // stands, walks into the nearest first.)
        const std::int64_t gone_x = std::int64_t{at.first} - from.first;
        const std::int64_t gone_y = std::int64_t{at.second} - from.second;
        const bool moves = gone_x > 1 || gone_x < -1 || gone_y > 1 || gone_y < -1;
        if (!moves || (length > 32LL * reach && walks_->area_of(from) >= 0))
            continue;
        if (o.walk != 0 && !o.steered)
            end_walk(index, walk_end::stopped);
        if (o.walk == 0)
            o.walk = next_walk_++;
        o.steered = true;
        o.walk_reaches = true;
        o.walk_goal = at;
        o.path = std::move(way.points);
        o.leg = 0;
        // (It faces the way its keys ask, but for a part of it a wall takes.)
        const bool sideways = dx != 0 && (gone_x > 1 || gone_x < -1);
        const bool onward = dy != 0 && (gone_y > 1 || gone_y < -1);
        const facing way_faced =
            sideways || onward ? facing_toward(sideways ? dx : 0, onward ? dy : 0, o.eight, o.faces)
                               : facing_toward(dx, dy, o.eight, o.faces);
        o.faces = way_faced;
        turn_along(o, sideways || onward ? (sideways ? dx : 0) : dx,
                   sideways || onward ? (onward ? dy : 0) : dy);
        if (room_for_events())
            pose(index);
        return;
    }
    // (No way on: it stands, facing it.)
    stop(index);
    face(index, facing_toward(across, down, o.eight, o.faces));
}

void director::jump(int index) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    if (!o.record.actor || !o.record.shown || o.jumped >= 0)
        return;
    o.jumped = tick_;
    o.jump_tag.clear();
    if (room_for_events())
        pose(index);
}

int director::height_of(int index) const {
    const auto& o = at(index);
    int tall = 0;
    if (o.sheet)
        if (const int tag = o.sheet->tag_index("stand_s"); tag >= 0) {
            const auto& stands = o.sheet->tags[static_cast<std::size_t>(tag)];
            tall = o.sheet->frames[static_cast<std::size_t>(stands.from)].origin_y;
        }
    return static_cast<int>(
        std::max<std::int64_t>(static_cast<std::int64_t>(tall) * scale_of(index) / 100, 1));
}

int director::up_of(int index) const {
    const auto& o = at(index);
    if (o.jumped < 0)
        return o.raised;
    // (Thrown up, and fallen: four times the top, times the share gone, times the share left.)
    const std::int64_t gone = std::clamp<std::int64_t>(tick_ - o.jumped, 0, jump_ticks);
    return o.raised + static_cast<int>(std::int64_t{4} * height_of(index) * gone *
                                       (jump_ticks - gone) / (5 * jump_ticks * jump_ticks));
}

std::int64_t director::distance_to(int index, int x, int y) const {
    const auto& o = at(index);
    std::int64_t dx = (static_cast<std::int64_t>(x) - o.record.x) * 256;
    std::int64_t dy = (static_cast<std::int64_t>(y) - o.record.y) * 256;
    if (o.record.actor && o.live && setup_.camera.floor_walks)
        std::tie(dx, dy) = on_floor(o, dx, dy);
    return static_cast<std::int64_t>(whole_root(static_cast<std::uint64_t>(dx * dx + dy * dy)));
}

void director::stop(int index) {
    if (objects_[static_cast<std::size_t>(index)].walk != 0)
        end_walk(index, walk_end::stopped);
}

void director::end_walk(int index, walk_end how, bool goes_on) {
    auto& o = objects_[static_cast<std::size_t>(index)];
    const std::int64_t id = std::exchange(o.walk, 0);
    o.steered = false;
    o.path.clear();
    o.leg = 0;
    if (waited_walks_.erase(id) != 0)
        walk_ends_[id] = how;
    if (!goes_on && room_for_events())
        pose(index);
}

bool director::walk_up(std::int64_t id) const {
    return id != 0 && std::ranges::any_of(objects_, [id](const object& o) { return o.walk == id; });
}

std::optional<walk_end> director::take_walk_end(std::int64_t id) {
    const auto at = walk_ends_.find(id);
    if (at == walk_ends_.end())
        return std::nullopt;
    const auto how = at->second;
    walk_ends_.erase(at);
    return how;
}

void director::walk_on() {
    for (int i = 0; i < count(); ++i) {
        auto& o = objects_[static_cast<std::size_t>(i)];
        if (o.walk == 0)
            continue;
        // (Its step: its speed in 256ths of a unit a tick, rounded down, at its scale where it
        // walks slower or faster with it; one 256th at the least.)
        const auto& a = *o.record.actor;
        std::int64_t budget = static_cast<std::int64_t>(a.speed) * 256 / 70;
        if (a.scale_speed)
            budget = budget * scale_of(i) / 100;
        budget = std::max<std::int64_t>(budget, 1);
        const facing before = o.faces;
        // (It turns where it stands, then walks.)
        if (!o.turning.empty() || (!o.steered && !way_clear(i)))
            continue;
        while (budget > 0 && o.leg < o.path.size()) {
            const std::int64_t tx = static_cast<std::int64_t>(o.path[o.leg].first) * 256;
            const std::int64_t ty = static_cast<std::int64_t>(o.path[o.leg].second) * 256;
            const std::int64_t dx = tx - o.fx, dy = ty - o.fy;
            // (As long as it is on the picture, or for a model, where the room's camera says so, on
            // the floor.)
            const auto [lx, ly] =
                o.live && setup_.camera.floor_walks ? on_floor(o, dx, dy) : std::pair{dx, dy};
            const auto length = static_cast<std::int64_t>(
                whole_root(static_cast<std::uint64_t>(lx * lx + ly * ly)));
            if (length <= budget) {
                o.fx = tx, o.fy = ty;
                budget -= length;
                ++o.leg;
                if (o.leg < o.path.size() && !o.steered) {
                    const auto& next = o.path[o.leg];
                    face_along(o, static_cast<std::int64_t>(next.first) * 256 - o.fx,
                               static_cast<std::int64_t>(next.second) * 256 - o.fy);
                }
            } else {
                // (Along the line to the point, cut toward zero: the same on every machine. Where
                // both ways cut to nothing, a step of a 256th along the longer way, so that every
                // walk comes to its end.)
                std::int64_t sx = dx * budget / length, sy = dy * budget / length;
                if (sx == 0 && sy == 0) {
                    const bool across = (dx < 0 ? -dx : dx) >= (dy < 0 ? -dy : dy);
                    sx = across ? (dx > 0 ? 1 : -1) : 0;
                    sy = across ? 0 : (dy > 0 ? 1 : -1);
                }
                o.fx += sx;
                o.fy += sy;
                budget = 0;
            }
        }
        // (Its place in whole units: the nearest, a half rounded up.)
        o.record.x = static_cast<int>((o.fx + 128) >> 8);
        o.record.y = static_cast<int>((o.fy + 128) >> 8);
        if (o.leg >= o.path.size())
            end_walk(i, o.walk_reaches ? walk_end::arrived : walk_end::short_of);
        else if (o.faces != before && room_for_events())
            pose(i);
    }
}

} // namespace starspeed::games::room
