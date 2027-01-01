// What lights a view of the wide world (see the header).
#include "games/wide/screens/view_lights.h"

#include "games/wide/scene3d/track_poses.h"
#include "games/wide/screens/wide_view_painter.h"
#include "render/surface.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace starspeed::games::screens {

settings::lights_choice lights_level(bool asked, const settings::lights_choice* chosen,
                                     const present::presentation* drawing) {
    if (!asked)
        return settings::lights_choice::off;
    return settings::lights_drawn(chosen ? *chosen : settings::lights_choice::automatic,
                                  drawing && drawing->meshes_on_gpu());
}

double particle_density(const supply::pack_lighting& lighting, settings::lights_choice level) {
    return lighting.particles / 100.0 * (level == settings::lights_choice::high ? 2 : 1);
}

namespace {

/// The texels the edges of shadows are spread over: sharp at Medium, which reads a map four texels
/// a pixel; soft at High, nine times that.
float shadow_softness(const supply::pack_lighting& lighting, bool high) {
    return high ? static_cast<float>(lighting.shadow_edge) / 100.0f : 0.0f;
}

} // namespace

void light_view(present::view3d& view, const supply::pack_lighting& lighting,
                settings::lights_choice level, std::vector<render::lamp> lamps) {
    const bool high = level == settings::lights_choice::high;
    view.lamps = std::move(lamps);
    view.lamps_a_body = high ? 8 : 6;
    view.lamp_shadows = high ? render::lamp_maps : 0;
    view.lamp_soft = shadow_softness(lighting, high);
    view.shine = static_cast<float>(lighting.shine) / 100.0f;
}

std::array<std::int64_t, 3> point_of(const combat::wide::body& b, double x, double y, double z) {
    const auto turned = combat::wide::rotate(b.facing, {static_cast<std::int64_t>(x * 256),
                                                        static_cast<std::int64_t>(y * 256),
                                                        static_cast<std::int64_t>(z * 256)});
    return {b.at.x + turned.x, b.at.y + turned.y, b.at.z + turned.z};
}

render::lamp* lamp_gatherer::add(const std::array<std::int64_t, 3>& at,
                                 std::array<std::uint8_t, 3> colour, float reach, float strength) {
    if (!(strength * share_ > 0) || !(reach > 0))
        return nullptr;
    render::lamp lamp;
    lamp.at = {static_cast<double>(at[0] - eye_.x) / 256.0,
               static_cast<double>(at[2] - eye_.z) / 256.0,
               -static_cast<double>(at[1] - eye_.y) / 256.0};
    for (std::size_t k = 0; k < 3; ++k)
        lamp.colour[k] = colour[k] / 255.0f;
    lamp.reach = reach;
    lamp.strength = strength * share_;
    lamps_.push_back(lamp);
    return &lamps_.back();
}

void lamp_gatherer::add_model(const combat::wide::body& b,
                              const std::vector<supply::model_light>& lamps,
                              const std::function<int(const std::string& id)>& level_of) {
    const std::array<std::int64_t, 3> here{b.at.x, b.at.y, b.at.z};
    for (const auto& l : lamps) {
        const int level = level_of ? level_of(l.id) : 100;
        auto* const made = add(point_of(b, l.at[0], l.at[1], l.at[2]), l.colour, l.reach,
                               l.strength / 100.0f * level / 100.0f);
        if (!made || l.cone <= 0)
            continue;
        const auto way =
            point_of(b, l.facing[0] * 1000.0, l.facing[1] * 1000.0, l.facing[2] * 1000.0);
        const std::array<double, 3> turned{static_cast<double>(way[0] - here[0]),
                                           static_cast<double>(way[2] - here[2]),
                                           -static_cast<double>(way[1] - here[1])};
        const double length = std::hypot(turned[0], turned[1], turned[2]);
        for (std::size_t k = 0; length > 0 && k < 3; ++k)
            made->facing[k] = static_cast<float>(turned[k] / length);
        made->cone_cos = static_cast<float>(std::cos(l.cone * std::numbers::pi / 180.0));
        // (Its own bead, and what holds it, throw no shadow in its light.)
        made->clear = 1.5f * l.halo;
    }
}

void lamp_gatherer::add_blast(const combat::wide::body& b) {
    add({b.at.x, b.at.y, b.at.z}, {255, 170, 80}, std::max(600.0f, b.radius * 6.0f),
        1.5f * std::clamp(static_cast<float>(b.timer) / 8.0f, 0.0f, 1.0f));
}

void lamp_gatherer::add_shot(const combat::wide::body& b) {
    const bool ours = (b.state() >> 8) == 1;
    add({b.at.x, b.at.y, b.at.z},
        ours ? std::array<std::uint8_t, 3>{255, 220, 150}
             : std::array<std::uint8_t, 3>{255, 110, 80},
        500.0f, 1.0f);
}

void lamp_gatherer::add_blow(const std::array<std::int32_t, 3>& at, int age) {
    add({at[0], at[1], at[2]}, {255, 200, 120}, 500.0f,
        1.5f * std::clamp(1.0f - static_cast<float>(age) / 4.0f, 0.0f, 1.0f));
}

// ---- the sun -----------------------------------------------------------------------------------

bool view_sun::find(const placed_bodies& placed, const supply::pack_lighting& lighting,
                    std::span<const seen_wide> seen) {
    worlds_.clear();
    // The sun where the system's map has it, seen from the map's middle: one way for everything.
    std::optional<std::array<int, 3>> at;
    const auto look_for = [&at](const auto* set, const std::vector<int>* shown) {
        for (std::size_t k = 0; set && shown && k < set->items.size() && k < shown->size(); ++k)
            if (set->items[k].id == "sys.sun" && (*shown)[k] >= 0)
                at = set->items[k].map_at;
    };
    look_for(placed.bodies, placed.scenery_index);
    look_for(placed.sky, placed.sky_index);
    if (!at || *at == std::array<int, 3>{})
        at = lighting.sun_from;
    if (*at == std::array<int, 3>{})
        return false;
    const double length = std::hypot((*at)[0], (*at)[1], (*at)[2]);
    for (std::size_t k = 0; k < 3; ++k)
        way_[k] = (*at)[k] / length;
    // The worlds, as large as they are and where they are: a sky body is drawn nearer and as
    // much smaller.
    const auto is_world = [&placed](const seen_wide& item) {
        if (item.sky)
            return placed.sky && item.index >= 0 &&
                   static_cast<std::size_t>(item.index) < placed.sky->items.size() &&
                   placed.sky->items[static_cast<std::size_t>(item.index)].id == "sys.world";
        if (!item.scenery || !placed.bodies || !placed.scenery_index)
            return false;
        const auto& shown = *placed.scenery_index;
        for (std::size_t k = 0; k < shown.size() && k < placed.bodies->items.size(); ++k)
            if (shown[k] == item.index)
                return placed.bodies->items[k].id == "sys.world";
        return false;
    };
    for (const auto& item : seen) {
        if (!is_world(item))
            continue;
        const double grown =
            item.sky && item.drawn_away > 0
                ? static_cast<double>(item.away) / static_cast<double>(item.drawn_away)
                : 1.0;
        worlds_.push_back({item.x * grown, item.y * grown, item.z * grown, item.radius * grown});
    }
    return true;
}

render::sun_light view_sun::light(const supply::pack_lighting& lighting,
                                  settings::lights_choice level,
                                  const combat::wide::vec& eye) const {
    render::sun_light sun;
    // (The painter's axes: the world's z up is its y, and the world's y its -z.)
    sun.toward = {way_[0], way_[2], -way_[1]};
    sun.eye = {eye.x / 256.0, eye.z / 256.0, -eye.y / 256.0};
    // (At 100, shade: halfway between the 35% of the usual light and 12%, and a face of a colour
    // run one step or so off its darkest; at 200, 12% and the darkest. A face turned to the sun
    // is full.)
    sun.ambient = std::clamp(render::ambient_light - 0.115f * lighting.shade / 100.0f, 0.0f, 1.0f);
    sun.fill = std::clamp(0.2f * (2.0f - lighting.shade / 100.0f), 0.0f, 0.4f);
    sun.diffuse = 0.88f * lighting.sun / 100.0f;
    sun.turned = lighting.sun / 100.0f;
    const bool high = level == settings::lights_choice::high;
    sun.map_size = high ? 2048 : 1024;
    sun.soft = shadow_softness(lighting, high);
    return sun;
}

float view_sun::reaching(const seen_wide& item) const {
    float share = 1;
    for (const auto& world : worlds_) {
        const std::array<double, 3> to{world[0] - item.x, world[1] - item.y, world[2] - item.z};
        const double along = to[0] * way_[0] + to[1] * way_[1] + to[2] * way_[2];
        if (along <= 0 || world[3] <= 0)
            continue;
        const double past =
            std::hypot(to[0] - along * way_[0], to[1] - along * way_[1], to[2] - along * way_[2]);
        // (A soft edge of a hundredth of the radius each side.)
        share *= static_cast<float>(std::clamp((past / world[3] - 0.99) * 50, 0.0, 1.0));
    }
    return share;
}

// ---- the beads ---------------------------------------------------------------------------------

std::vector<const present::mesh_model*>
lamp_beads::of(const std::vector<supply::model_light>& lamps,
               const std::function<int(const std::string& id)>& level_of) {
    std::vector<const present::mesh_model*> out;
    for (const auto& l : lamps)
        if (const auto* const made = bead(l, level_of ? level_of(l.id) : 100))
            out.push_back(made);
    return out;
}

const present::mesh_model* lamp_beads::bead(const supply::model_light& l, int level) {
    if (level <= 0 || l.halo <= 0 || l.strength <= 0)
        return nullptr;
    const int step = (std::min(level, 100) * steps + 99) / 100;
    auto& made = made_[{&l, step}];
    if (!made) {
        // (Dimmer as the lamp is turned down.)
        const float share = 0.35f + 0.65f * static_cast<float>(step) / steps;
        // (In the model's space: x right, y up, z astern.)
        made = std::make_unique<present::mesh_model>(
            present::make_lamp_ball({l.at[0], l.at[2], -l.at[1]}, l.halo,
                                    {l.colour[0] / 255.0f * share, l.colour[1] / 255.0f * share,
                                     l.colour[2] / 255.0f * share}));
    }
    return made.get();
}

void draw_with(present::model_painter& painter, const present::draw_object& drawn,
               const present::mesh_model& mesh, const std::array<float, 3>& moved) {
    auto part = drawn;
    part.mesh = &mesh;
    part.original = nullptr;
    part.animation = {};
    part.pose = nullptr;
    part.lit = false;
    part.plain = false;
    part.light = space3d::vec3{0, 0, 0}; // (unlit)
    part.sunlit = false;
    if (moved != std::array<float, 3>{} && drawn.real_orientation) {
        const auto& o = *drawn.real_orientation;
        for (std::size_t c = 0; c < 3; ++c)
            part.part[c] += static_cast<float>(
                (moved[0] * o[0][c] + moved[2] * o[1][c] - moved[1] * o[2][c]) * drawn.size);
    }
    painter.draw(part);
}

// ---- the flight --------------------------------------------------------------------------------

bool is_bolt(const combat::wide::body& b) {
    return b.category == 1 && (b.owner & 0x80) == 0;
}

void shade_flight(render::sun_light& sun, int flight_shade) {
    const float dark = static_cast<float>(flight_shade) / 100.0f;
    sun.ambient = std::clamp(0.40f - 0.10f * dark, 0.0f, 1.0f);
    sun.from_eye = std::clamp(0.50f - 0.20f * dark, 0.0f, 1.0f);
    sun.fill = std::clamp(0.45f - 0.15f * dark, 0.0f, 1.0f);
}

void flight_lights::set_source(source from) {
    from_ = std::move(from);
    looks_.clear();
    names_.clear();
    if (!from_.lighting || !from_.names)
        return;
    for (const auto* set : from_.catalogs)
        if (set && !names_.contains(set->name))
            names_.emplace(set->name, from_.names(set->name));
}

settings::lights_choice flight_lights::level() const {
    return lights_level(from_.lighting != nullptr, from_.chosen.get(), from_.drawing);
}

const std::vector<supply::model_emitter>* flight_lights::emitters_of(std::uint16_t model) const {
    return from_.lighting ? look_of(model).emitters : nullptr;
}

const flight_lights::model_look& flight_lights::look_of(std::uint16_t model) const {
    const auto [at, added] = looks_.try_emplace(model);
    if (!added)
        return at->second;
    const std::size_t slot = model >> 8, object = model & 0x7F;
    // (A number past the table is drawn from the first catalogue: `wide_view_assets::catalog_of`.)
    const auto* const set = from_.catalogs.empty()         ? nullptr
                            : slot < from_.catalogs.size() ? from_.catalogs[slot]
                                                           : from_.catalogs[0];
    if (!set)
        return at->second;
    if (const auto names = names_.find(set->name);
        names != names_.end() && object < names->second.size()) {
        const auto called = set->name + ":" + names->second[object];
        at->second.lamps = supply::look_of(from_.lighting->looks, called);
        at->second.emitters = supply::look_of(from_.lighting->emitters, called);
        at->second.own_light = std::ranges::contains(from_.lighting->own_light, called);
    }
    return at->second;
}

bool flight_lights::light(present::view3d& view, const combat::wide_fight& fight,
                          const placed_bodies& placed, std::span<const seen_wide> seen,
                          const moment& now) {
    view.sun.reset();
    view.lamps.clear();
    const auto at = level();
    lit_ = at != settings::lights_choice::off;
    sun_shines_ = false;
    if (!lit_)
        return false;
    const auto& lighting = *from_.lighting;
    const auto& world = fight.world_ref();
    const auto eye = world.view_eye_at(now.eye);
    sun_shines_ = sun_.find(placed, lighting, seen);
    if (sun_shines_) {
        view.sun = sun_.light(lighting, at, eye);
        shade_flight(*view.sun, lighting.flight_shade);
    }
    // (The bodies are drawn `held_back` farther on, and so are their lamps: seen from as much
    // nearer.)
    auto from = eye;
    from.y = static_cast<std::int32_t>(from.y - now.held_back * 256);
    lamp_gatherer lamps(from, lighting.lamps);
    for (int i = 0; i < world.count; ++i) {
        const auto& b = world.bodies[static_cast<std::size_t>(i)];
        // (What no view draws gives no light: a model with bit 7 set, as the ship's turret has.)
        if (b.state() == 0 || b.category == 8 || (b.model & 0x80))
            continue;
        if (b.state() == 0x8000) {
            if (now.blasts)
                lamps.add_blast(b);
        } else if (is_bolt(b))
            lamps.add_shot(b);
        else if (const auto* const own = look_of(b.model).lamps; own && (b.owner & 0x80) == 0)
            lamps.add_model(b, placed_lamps(*own, i));
    }
    for (const auto& [where, age] : now.blows)
        lamps.add_blow(where, age);
    auto all = lamps.take();
    add_scenery(all, placed, world, eye);
    light_view(view, lighting, at, std::move(all));
    return true;
}

std::vector<render::lamp> lamps_of_scenery(const combat::wide::body& b,
                                           const std::vector<supply::model_light>& own,
                                           const combat::wide::vec& eye, int percent) {
    const auto nearer = scenery_nearer(std::hypot((b.at.x - double(eye.x)) / 256.0,
                                                  (b.at.y - double(eye.y)) / 256.0,
                                                  (b.at.z - double(eye.z)) / 256.0),
                                       b.radius);
    lamp_gatherer gathered(eye, percent);
    gathered.add_model(b, own);
    auto lamps = gathered.take();
    for (auto& l : lamps) {
        for (auto& part : l.at)
            part *= nearer;
        l.reach *= static_cast<float>(nearer);
        l.clear *= static_cast<float>(nearer);
    }
    return lamps;
}

std::vector<supply::model_light>
flight_lights::placed_lamps(const std::vector<supply::model_light>& own, int body) const {
    const bool fixed = from_.carried && std::ranges::any_of(own, [](const supply::model_light& l) {
                           return !l.node.empty();
                       });
    const auto parts = fixed ? from_.carried(body) : nullptr;
    return parts ? scene3d::carried_lamps(own, *parts) : own;
}

void flight_lights::add_scenery(std::vector<render::lamp>& lamps, const placed_bodies& placed,
                                const combat::wide::wide_world& world,
                                const combat::wide::vec& eye) const {
    for (std::size_t k = 0; placed.bodies && placed.scenery_index &&
                            k < placed.scenery_index->size() && k < placed.bodies->items.size();
         ++k) {
        const auto& item = placed.bodies->items[k];
        const int index = (*placed.scenery_index)[k];
        if (item.model.empty() || index < 0 || index >= world.count)
            continue;
        const auto* const own =
            supply::look_of(from_.lighting->looks, placed.bodies->set + ":" + item.model);
        const auto& b = world.bodies[static_cast<std::size_t>(index)];
        if (!own || b.state() == 0)
            continue;
        const auto its = lamps_of_scenery(b, placed_lamps(*own, index), eye, from_.lighting->lamps);
        lamps.insert(lamps.end(), its.begin(), its.end());
    }
}

std::optional<float> flight_lights::reaching(const combat::wide_fight& fight,
                                             const seen_wide& item) const {
    if (!lit_)
        return std::nullopt;
    if (!item.scenery) {
        // (A shot and a blast are light themselves: no shadow falls on them or from them.)
        if (item.how != seen_object::as::ship ||
            is_bolt(fight.world_ref().bodies[static_cast<std::size_t>(item.index)]) ||
            look_of(item.model).own_light)
            return std::nullopt;
    }
    return sun_shines_ ? sun_.reaching(item) : 1.0f;
}

void flight_lights::draw_beads(const seen_wide& item, const present::draw_object& drawn,
                               present::model_painter& painter) {
    if (item.scenery || item.how != seen_object::as::ship)
        return;
    const auto* const lamps = look_of(item.model).lamps;
    if (!lamps)
        return;
    std::unique_ptr<present::carried_parts> parts;
    bool looked = false;
    for (const auto& lamp : *lamps) {
        const auto* const bead = beads_.bead(lamp, 100);
        if (!bead)
            continue;
        std::array<float, 3> moved{};
        if (!lamp.node.empty() && from_.carried) {
            if (!std::exchange(looked, true))
                parts = from_.carried(item.index);
            if (const auto carry = parts ? parts->of(lamp.node) : std::nullopt) {
                const auto to = carry->place(lamp.at);
                for (std::size_t k = 0; k < 3; ++k)
                    moved[k] = to[k] - lamp.at[k];
            }
        }
        draw_with(painter, drawn, *bead, moved);
    }
}

} // namespace starspeed::games::screens
