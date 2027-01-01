// The painter of the wide world's view (see the header): what the cockpit of a wide fight drew
// itself, taken out of it unchanged so that a world no fight runs is drawn by the same code.
#include "games/wide/screens/wide_view_painter.h"

#include "games/common/flight/projection.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/wide/screens/burst_effects.h"
#include "games/wide/screens/real_turns.h"
#include "games/wide/screens/scenery_models.h"
#include "render/renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace starspeed::games::screens {

namespace {

/// The parts of a unit past a seen body's whole units, in the painter's axes (across, ahead and
/// down: x, z and -y of the world's).
std::array<float, 3> parts_of(const seen_wide& item) {
    return {static_cast<float>(item.part[0]) / 256.0f, static_cast<float>(item.part[2]) / 256.0f,
            -static_cast<float>(item.part[1]) / 256.0f};
}

} // namespace

int wide_view_assets::box_species_of(std::uint16_t model) const {
    const auto file = static_cast<std::size_t>(model >> 8);
    return file >= 2 && file - 2 < box_allies.size() ? box_allies[file - 2] : box_species;
}

const formats::model_catalog* wide_view_assets::catalog_of(std::uint16_t model) const {
    const std::size_t slot = model >> 8;
    if (catalogs.empty())
        return nullptr;
    return slot < catalogs.size() ? catalogs[slot] : catalogs[0];
}

wide_look wide_view_painter::look(combat::wide_fight& fight, int eye,
                                  const space3d::view_window& window, tipped_ships tipped,
                                  bool advance, bool parts,
                                  const std::function<int(int)>* chance) const {
    wide_look view;
    view.seen = look_from_wide(fight, eye, false, tipped, advance, parts);
    const auto camera = fight.view_projection(eye);
    const int max_x = window.right - window.left, max_y = window.bottom - window.top;
    const bool square = assets_.layout->square_models;
    view.beams = beams_wide(fight, camera, eye, max_x, max_y, square);
    if (fight.ray_struck())
        // (The glare fills the view, as a ray on the glass: from outside the body struck there is
        // no glass, and the view shows what it shows of a blow.)
        view.glare = !fight.eye_is_free(eye);
    else if (const auto ray = fight.ray(); ray && chance)
        view.ray = ray_shape_wide(fight, camera, eye, *ray, max_x, max_y, *chance, square);
    return view;
}

/// The sky and the dust as seen through the camera of the view of `eye`.
void wide_view_painter::draw_sky(const combat::wide_fight& fight, int eye,
                                 const wide_sky_layers& layers, int left, int top, int w, int h,
                                 int focal) {
    const auto camera = fight.view_projection(eye);
    const auto& l = *assets_.layout;
    const int streak = std::max(0, layers.streak_percent);
    if (layers.sky && layers.sky->size() > 0) {
        sky_marks_.clear();
        // (Out of a window the lines are drawn from the way the ship goes as that window sees
        // it: a window that looks astern has the stars stream toward its middle. So does a free
        // eye, outside the body it is the view of. Without either the lines run from the point
        // below, as they always did.)
        std::optional<flight::sky::streak> going;
        if (layers.going) {
            const auto& way = *layers.going;
            if (fight.view_is_moved(eye))
                going = flight::sky::streak{way[0], way[1], way[2], streak * l.sky.stretch};
        } else if (fight.view_is_moved(eye)) {
            const auto& world = fight.world_ref();
            const auto& body = world.bodies[static_cast<std::size_t>(eye)];
            auto way = l.sky.streak_from_motion
                           ? world.velocity_of(body)
                           : combat::wide::vec{body.facing[1], body.facing[4], body.facing[7]};
            going = flight::sky::streak{way.x, way.y, way.z, streak * l.sky.stretch};
        }
        // (Placed to the nearest unit of their finer places, so that as the view turns they move a
        // unit at a time with the meshes, on every path: see `flight::sky::project`.)
        layers.sky->project(camera, focal, sky_marks_, going ? &*going : nullptr, l.square_models,
                            true);
        // (The streaks run away from the point the body really goes toward, whatever pushes it: its
        // nose, its drift, gravity and recoil. Still, or going backward, it is the middle.)
        // (A way the caller gives is taken in place of the body's: the lines run from its point,
        // whether it is a motion or a nose.)
        int from_x = 0, from_y = 0;
        if (layers.going || l.sky.streak_from_motion) {
            const auto& world = fight.world_ref();
            const auto v =
                layers.going
                    ? combat::wide::vec{(*layers.going)[0], (*layers.going)[1], (*layers.going)[2]}
                    : world.velocity_of(world.bodies[static_cast<std::size_t>(eye)]);
            const auto far = [](std::int32_t n) {
                return static_cast<std::int32_t>(
                    std::clamp<std::int64_t>(n * 256ll, -1 << 30, 1 << 30));
            };
            const auto heads = flight::project_point_wide(camera, far(v.x), far(v.y), far(v.z), 0,
                                                          0, focal, l.square_models);
            if (heads.in_front)
                from_x = std::clamp<int>(heads.x, -w, w), from_y = std::clamp<int>(heads.y, -h, h);
        }
        compositor_->sky_stars(sky_marks_, layers.sky_colours, left, top, w, h,
                               streak * l.sky.stretch, from_x, from_y);
    }
    if (layers.dust && layers.dust->size() > 0) {
        dust_specks_.clear();
        layers.dust->project(camera, focal, dust_specks_, l.square_models, layers.dust_beyond,
                             layers.dust_shift, true);
        compositor_->dust_specks(dust_specks_, layers.dust_colours, left, top, w, h);
    }
}

/// The things of a wide fight drawn from `eye`: the models in their places from the camera of the
/// body, the shields as their boxes, then the beams, the ray and the glare.
void wide_view_painter::draw_objects(const combat::wide_fight& fight, int eye,
                                     const present::view3d& view,
                                     const present::paint_target& target,
                                     const wide_look_drawn& seen,
                                     const space3d::view_window& window, int held_back, bool plain,
                                     const body_drawn* after) {
    drawn_things_.assign(seen.seen.begin(), seen.seen.end());
    painter_->begin(view, target);
    const auto camera = fight.view_projection(eye);
    for (auto item : seen.seen) {
        if (item.sky) {
            draw_sky_body(item, camera);
            continue;
        }
        if (item.scenery) {
            draw_scenery_body(item, camera);
            continue;
        }
        item.y += held_back;
        if (item.how == seen_object::as::explosion) {
            // (A body whose end the pack's effects show as a burst has no models of a blast.)
            if (assets_.bursts && assets_.bursts->covers(item.radius))
                continue;
            shrink_explosion_wide(item);
        }
        if (item.how == seen_object::as::shield) {
            if (!assets_.shield_box || (!assets_.boxes && !assets_.boxes_of))
                continue;
            const auto* own = assets_.boxes_of ? assets_.boxes_of(item.index) : nullptr;
            const auto boxes =
                own ? std::vector<combat::hit_box>{}
                : assets_.boxes
                    ? assets_.boxes->boxes_for(fight.at(item.index).model,
                                                 assets_.box_species_of(fight.at(item.index).model))
                    : std::vector<combat::hit_box>{};
            for (const auto& box : own ? *own : boxes) {
                const auto shape = box_shape(assets_.shield_box->objects[0], box);
                auto model = present::object_of(*assets_.shield_box, 0);
                model.original = &shape;
                model.x = item.x, model.y = item.z, model.z = -item.y;
                model.part = parts_of(item);
                model.orientation = item.orientation;
                model.real_orientation = real_orientation_of(item.facing);
                model.lit = item.lit, model.plain = plain;
                painter_->draw(model);
            }
            continue;
        }
        const auto* const catalog = assets_.catalog_of(item.model);
        const std::size_t object = item.model & 0x7F;
        if (!catalog || object >= catalog->objects.size() ||
            catalog->objects[object].detail.empty())
            continue;
        std::array<std::int16_t, 32> animation{};
        if (item.parts_shown)
            for (int bit = 0; bit < 8; ++bit)
                animation[static_cast<std::size_t>(1 + bit)] = (item.light >> bit) & 1;
        auto model = present::object_of(*catalog, object);
        model.x = item.x, model.y = item.z, model.z = -item.y;
        model.part = parts_of(item);
        model.orientation = item.orientation;
        model.real_orientation = real_orientation_of(item.facing);
        model.animation = animation;
        model.lit = item.lit, model.plain = plain;
        light_by_sun(item, model);
        if (assets_.lamps && item.how == seen_object::as::ship)
            model.lamps = assets_.lamps(item);
        const auto pose =
            assets_.pose && item.how == seen_object::as::ship ? assets_.pose(item) : std::nullopt;
        if (pose)
            model.pose = &*pose;
        painter_->draw(model);
        if (after && *after)
            (*after)(item, model, *painter_);
    }
    painter_->end();
    // The beams go over everything in view, and a ray on what is flown over them.
    auto* corner = target.pixels + window.top * target.pitch + window.left;
    const int max_x = window.right - window.left, max_y = window.bottom - window.top;
    for (const auto& beam : seen.beams)
        fill_shape(corner, target.pitch, max_x, max_y, beam);
    if (seen.ray)
        fill_shape(corner, target.pitch, max_x, max_y, *seen.ray);
    if (seen.glare)
        for (int y = 0; y <= max_y; ++y)
            std::fill_n(corner + y * target.pitch, max_x + 1, assets_.layout->glare_colour);
}

void wide_view_painter::light_by_sun(const seen_wide& item, present::draw_object& drawn) const {
    if (!assets_.sunlit)
        return;
    if (const auto share = assets_.sunlit(item)) {
        drawn.sunlit = true;
        drawn.sun_share = *share;
    }
}

/// A body of scenery as a mesh in the ships' own pass, so that a ship in front of it is in front
/// and a ship behind it is hidden. Its mesh has a radius of `list_radius` units and is drawn as
/// large as the body's radius; a body farther than 60,000 units is drawn as the same picture
/// nearer and smaller (its place and size both scaled by what brings it within 60,000), which no
/// ship can tell from where it is (its depth is tested as at its true distance, so that a ship
/// nearer than it is in front of it though drawn farther off: `draw_object::nearer`), and which
/// keeps the raise of its raised faces (`raised_depth`, which grows as the square of the distance)
/// to what it is at 60,000. It is lit from the way its pack gives (fixed in the world, so that it
/// keeps its day side as the ship flies round it), or from the ship.
void wide_view_painter::draw_scenery_body(const seen_wide& item, const flight::matrix& camera) {
    if (!assets_.scenery_bodies || !assets_.scenery_index)
        return;
    const auto& set = *assets_.scenery_bodies;
    const auto& index = *assets_.scenery_index;
    // (A presentation that draws no meshes does not show the bodies.)
    if (const auto* const drawing = assets_.presentation; !drawing || !drawing->draws_meshes())
        return;
    std::size_t at = 0;
    while (at < index.size() && index[at] != item.index)
        ++at;
    if (at >= set.items.size() || at >= index.size())
        return;
    const auto& body = set.items[at];
    const present::model_ref mesh{set.set, body.mesh};
    if (!painter_->has_model(mesh))
        return;
    const double k = scenery_nearer(
        std::sqrt(double(item.x) * item.x + double(item.y) * item.y + double(item.z) * item.z),
        item.radius);
    present::draw_object o;
    o.model = mesh;
    if (item.part[0] != 0 || item.part[1] != 0 || item.part[2] != 0) {
        // (Drawn between the ticks: the place with its parts of a unit, scaled as a whole.)
        const std::array<double, 3> place{(item.x + item.part[0] / 256.0) * k,
                                          (item.z + item.part[2] / 256.0) * k,
                                          -(item.y + item.part[1] / 256.0) * k};
        std::array<std::int32_t, 3> whole{};
        for (std::size_t c = 0; c < 3; ++c) {
            whole[c] = static_cast<std::int32_t>(std::floor(place[c]));
            o.part[c] = static_cast<float>(place[c] - whole[c]);
        }
        o.x = whole[0], o.y = whole[1], o.z = whole[2];
    } else {
        o.x = static_cast<std::int32_t>(std::lround(item.x * k));
        o.y = static_cast<std::int32_t>(std::lround(item.z * k));
        o.z = -static_cast<std::int32_t>(std::lround(item.y * k));
    }
    o.orientation = item.orientation;
    o.real_orientation = real_orientation_of(item.facing);
    o.size = static_cast<float>(item.radius * k / std::max(1, body.list_radius));
    o.nearer = k;
    o.light = light_of_body(body.eye_lit ? std::nullopt : std::optional(body.light), camera);
    if (body.id == "sys.second")
        light_by_sun(item, o);
    const auto pose = assets_.scenery_pose ? assets_.scenery_pose(item) : std::nullopt;
    if (pose)
        o.pose = &*pose;
    painter_->draw(o);
}

/// A body of the sky as a mesh behind everything: where and as large as the view gives it (the
/// same angle as the true body has from the eye, nearer and smaller), lit as the scenery's are.
void wide_view_painter::draw_sky_body(const seen_wide& item, const flight::matrix& camera) {
    if (!assets_.scenery_bodies || !assets_.scenery_sky)
        return;
    const auto& set = *assets_.scenery_bodies;
    const auto& sky = *assets_.scenery_sky;
    if (const auto* const drawing = assets_.presentation; !drawing || !drawing->draws_meshes())
        return;
    if (item.index < 0 || static_cast<std::size_t>(item.index) >= sky.items.size())
        return;
    const auto& body = sky.items[static_cast<std::size_t>(item.index)];
    const present::model_ref mesh{set.set, body.mesh};
    if (!painter_->has_model(mesh))
        return;
    present::draw_object o;
    o.model = mesh;
    o.x = item.x;
    o.y = item.z;
    o.z = -item.y;
    o.orientation = item.orientation;
    o.real_orientation = real_orientation_of(item.facing);
    o.size = static_cast<float>(item.radius) / static_cast<float>(std::max(1, body.list_radius));
    if (item.away > item.drawn_away)
        o.nearer = static_cast<double>(item.drawn_away) / static_cast<double>(item.away);
    o.light = light_of_body(body.eye_lit ? std::nullopt : std::optional(body.light), camera);
    painter_->draw(o);
}

/// The marks of the radar for a wide fight: every body but the viewer's own, the ship among them
/// from a craft, at its exact offset from the eye (one beyond the radar's range is not drawn).
/// Where the radar marks bodies, the system's own are marked too: a body of the scenery (a second
/// body like a ship's blip, a world or a sun as a dot) and each of the sky, a dot at the rim of the
/// field in its direction when it is beyond the range, in its own colour.
std::vector<flight::radar::contact_wide>
wide_view_painter::radar_marks(const combat::wide_fight& fight, int eye, int target,
                               const flight::radar& radar,
                               const cockpit_layout* mark_layout) const {
    std::vector<flight::radar::contact_wide> marks;
    const auto& mark = (mark_layout ? mark_layout : assets_.layout)->target_mark;
    for (int i = eye == 0 ? 1 : 0; i < fight.count(); ++i) {
        const auto o = fight.at(i);
        if (i == eye || o.state() == 0 || o.category == 7 || o.category == 8 || o.category == 0x80)
            continue;
        const auto d = fight.from_eye(eye, i);
        flight::radar::contact_wide c;
        c.dx = d[0], c.dy = d[1], c.dz = d[2];
        c.category = o.category;
        c.chosen = i == target;
        // (With the target mark the target's box is in its colour, and a target past the radar's
        // range is kept at the rim.)
        if (c.chosen && mark.shown) {
            c.box_colour = mark.colour;
            c.clamp = true;
        }
        marks.push_back(c);
    }
    if (!radar.marks_bodies())
        return marks;
    if (assets_.scenery_bodies && assets_.scenery_index) {
        const auto& set = *assets_.scenery_bodies;
        const auto& index = *assets_.scenery_index;
        for (std::size_t k = 0; k < index.size() && k < set.items.size(); ++k) {
            const auto& item = set.items[k];
            if (item.radar == 0 || index[k] < 0)
                continue;
            const auto d = fight.from_eye(eye, index[k]);
            flight::radar::contact_wide c;
            c.dx = d[0], c.dy = d[1], c.dz = d[2];
            c.colour = item.radar_colour;
            // (A second body, in range, is the blip of a ship; out of it, a dot at the rim as the
            // others.)
            if (item.radar == 2 && radar.sees(c))
                c.category = 5;
            else
                c.dot = true, c.clamp = true;
            marks.push_back(c);
        }
    }
    if (assets_.scenery_sky && assets_.sky_index) {
        const auto& sky = *assets_.scenery_sky;
        const auto& index = *assets_.sky_index;
        for (std::size_t k = 0; k < index.size() && k < sky.items.size(); ++k) {
            if (index[k] < 0 || !sky.items[k].radar)
                continue;
            const auto sight = fight.world_ref().sky_from_eye(eye, index[k]);
            flight::radar::contact_wide c;
            c.dx = sight.offset.x >> 8, c.dy = sight.offset.y >> 8, c.dz = sight.offset.z >> 8;
            c.colour = sky.items[k].radar_colour;
            c.dot = true, c.clamp = true;
            marks.push_back(c);
        }
    }
    return marks;
}

// Where the layout gives the sky's and the dust's colours as values, they are put in their entries.
void wide_view_painter::apply_sky_colours(render::renderer& r) const {
    const auto& l = *assets_.layout;
    for (const auto* layer : {&l.sky.colours, &l.dust.colours}) {
        if (!layer->has_rgb)
            continue;
        for (int i = 0; i < layer->count; ++i) {
            const auto k = static_cast<std::size_t>(i);
            const content::rgb colour{layer->rgb[k][0], layer->rgb[k][1], layer->rgb[k][2]};
            r.set_palette(layer->entries[k], std::span<const content::rgb>(&colour, 1));
        }
    }
}

} // namespace starspeed::games::screens
