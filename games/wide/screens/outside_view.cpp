// A picture of what is outside a ship or a station (see the header).
#include "games/wide/screens/outside_view.h"

#include "games/common/flight/sky.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/screens/cinematic_camera.h"
#include "games/wide/screens/real_turns.h"
#include "render/frame.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

namespace starspeed::games::screens {

namespace {

namespace wide = combat::wide;

/// The samples a pixel the picture's meshes are drawn with: it is drawn once, so its edges are
/// smooth whatever the player has the flight drawn with.
constexpr int samples = 4;

/// Looks from an eye of its own while it lives, then as before.
class eye_for_now {
public:
    eye_for_now(combat::wide_fight& fight, const wide::free_eye& eye)
        : fight_(fight), before_(fight.free_eye()), flash_(fight.viewer_flash()),
          viewpoint_(std::exchange(fight.world_ref().viewpoint, 0)) {
        fight_.set_free_eye(eye);
        fight_.show_viewer_flash(0);
    }
    ~eye_for_now() {
        fight_.world_ref().viewpoint = viewpoint_;
        if (before_)
            fight_.set_free_eye(*before_);
        else
            fight_.clear_free_eye();
        fight_.show_viewer_flash(flash_);
    }
    eye_for_now(const eye_for_now&) = delete;
    eye_for_now& operator=(const eye_for_now&) = delete;

private:
    combat::wide_fight& fight_;
    std::optional<wide::free_eye> before_;
    std::int8_t flash_;
    decltype(wide::wide_world::viewpoint) viewpoint_;
};

/// A whole number of degrees as an angle.
wide::angle turned_by(int degrees) {
    return static_cast<wide::angle>(static_cast<std::uint32_t>(static_cast<std::int64_t>(degrees) *
                                                               (std::int64_t{1} << 32) / 360));
}

} // namespace

std::optional<content::image> outside_view(combat::wide_fight& fight, const outside_assets& assets,
                                           const outside_host& host, const outside_look& place) {
    auto& world = fight.world_ref();
    if (!assets.presentation || !assets.presentation->draws_meshes() || !assets.trig ||
        !assets.view.layout || place.width < 1 || place.height < 1 || host.body >= world.count ||
        (host.body > 0 && world.bodies[static_cast<std::size_t>(host.body)].state() == 0))
        return std::nullopt;

    wide::free_eye eye;
    wide::mat facing = host.facing;
    wide::vec64 at = host.at;
    if (host.body >= 0) {
        const auto& body = world.bodies[static_cast<std::size_t>(host.body)];
        facing = body.facing;
        at = {body.at.x, body.at.y, body.at.z};
    }
    const auto off =
        wide::rotate(facing, {std::int64_t{place.eye[0]} * 256, std::int64_t{place.eye[1]} * 256,
                              std::int64_t{place.eye[2]} * 256});
    eye.at = {static_cast<std::int32_t>(at.x + off.x), static_cast<std::int32_t>(at.y + off.y),
              static_cast<std::int32_t>(at.z + off.z)};
    eye.facing =
        wide::multiply(facing, wide::from_angles(turned_by(place.right), turned_by(place.up), 0));
    const eye_for_now looking(fight, eye);

    // (The layout with the picture's own size for its space, its pixels as wide as they are high.)
    cockpit_layout layout = *assets.view.layout;
    layout.space.width = place.width, layout.space.height = place.height;
    layout.square_models = true;
    auto view = assets.view;
    view.layout = &layout;
    view.presentation = assets.presentation;
    view.bursts = nullptr;
    flight_lights lights;
    lights.set_source(assets.lights);
    view.sunlit = [&lights, &fight](const seen_wide& item) { return lights.reaching(fight, item); };
    const placed_bodies placed{view.scenery_bodies, view.scenery_sky, view.scenery_index,
                               view.sky_index};
    cockpit_compositor under(layout, true);
    under.clear();
    const auto painter = present::make_painter(assets.presentation, *assets.trig);
    wide_view_painter drawn(*painter, under);
    drawn.set_assets(std::move(view));

    const int focal = cinematic_focal(place.wide, place.width);
    const space3d::view_window window{
        0, 0, place.width - 1, place.height - 1, place.width / 2, place.height / 2, focal};
    flight::sky stars;
    if (const auto& l = layout.sky; l.stars > 0 && l.colours.count > 0) {
        stars.scatter({l.stars, l.seed, l.bright, l.band, l.colours.count});
        wide_sky_layers layers;
        layers.sky = &stars;
        layers.sky_colours =
            std::span(l.colours.entries).first(static_cast<std::size_t>(l.colours.count));
        drawn.draw_sky(fight, 0, layers, 0, 0, place.width, place.height, focal);
    }
    auto seen = drawn.look(fight, 0, window, assets.tipped, false, true, nullptr);
    // (The one looked out of is not in its own view, nor is what is only for a moment: a blast, a
    // blow on a shield.)
    std::erase_if(seen.seen, [body = host.body](const seen_wide& item) {
        return (!item.sky && body >= 0 && (item.index == body || (body == 0 && item.index == 1))) ||
               item.how != seen_object::as::ship;
    });
    present::view3d view3d;
    view3d.colours = &present::own_colours;
    view3d.wide_pixels = true;
    view3d.window = window;
    view3d.camera = fight.view_camera(0);
    view3d.real_camera = real_view_camera(fight, 0);
    render::mesh_layer meshes;
    meshes.start(place.width, place.height, samples);
    present::paint_target target{under.picture().data(), under.width()};
    target.rgba = meshes.pixels();
    target.width = place.width, target.height = place.height;
    target.per_unit = 1;
    target.layer = &meshes;
    wide_view_painter::body_drawn beads;
    if (lights.light(view3d, fight, placed, seen.seen, {.blows = {}, .blasts = false}))
        beads = [&lights](const seen_wide& item, const present::draw_object& body,
                          present::model_painter& with) { lights.draw_beads(item, body, with); };
    drawn.draw_objects(fight, 0, view3d, target, {seen.seen, {}, nullptr, false}, window, 0, false,
                       beads ? &beads : nullptr);

    // The stars in the flight's colours on black, and the meshes over them.
    auto colours = assets.colours;
    const auto& own = layout.sky.colours;
    for (std::size_t i = 0; own.has_rgb && i < static_cast<std::size_t>(own.count); ++i)
        colours.colors[own.entries[i]] = {own.rgb[i][0], own.rgb[i][1], own.rgb[i][2]};
    colours.colors[0] = {0, 0, 0};
    const auto& over = meshes.picture();
    content::image out;
    out.width = place.width, out.height = place.height;
    out.format = content::pixel_format::rgba8;
    const auto count =
        static_cast<std::size_t>(place.width) * static_cast<std::size_t>(place.height);
    out.pixels.resize(count * 4);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& behind = colours.colors[under.picture()[i]];
        const std::array<int, 3> star{behind.r, behind.g, behind.b};
        const std::uint8_t* const mesh = over.pixels.data() + i * 4;
        for (std::size_t c = 0; c < 3; ++c)
            out.pixels[i * 4 + c] = static_cast<std::uint8_t>(
                (mesh[c] * mesh[3] + star[c] * (255 - mesh[3]) + 127) / 255);
        out.pixels[i * 4 + 3] = 255;
    }
    return out;
}

} // namespace starspeed::games::screens
