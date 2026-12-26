#include "games/dos16/screens/dos_combat_screen.h"

#include "games/common/flight/flight_math.h"
#include "games/common/flight/motion.h"
#include "games/common/flight/projection.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/dos16/combat/dos_fight.h"
#include "games/dos16/present/original_presentation.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <utility>

namespace starspeed::games::screens {

namespace {
constexpr int ticks_per_frame = combat_ticks_per_frame;
const flight::frame_timing timing = flight::measure_frame(ticks_per_frame);
std::int16_t w16(int v) {
    return static_cast<std::int16_t>(v);
}
} // namespace

std::unique_ptr<combat::fight_sim> dos_combat_screen::make_fight(const assets& a, core::rng* rng) {
    return std::make_unique<combat::dos_fight>(fight_environment(a, rng));
}

dos_combat_screen::dos_combat_screen(assets a, core::shared_rng chance)
    : combat_screen(std::move(a), std::move(chance), make_fight) {
    start();
}

const combat::world& dos_combat_screen::world() const {
    return sim_->dos()->world_ref();
}

combat::world& dos_combat_screen::dos_world() {
    return sim_->dos()->world_ref();
}

bool dos_combat_screen::cockpit_over_meshes() const {
    auto* const drawing = assets_.player.presentation;
    const auto* const original = drawing ? present::as_original(*drawing) : nullptr;
    return original && original->cockpit_over_meshes();
}

std::optional<std::uint64_t> dos_combat_screen::frames_made() const {
    return frames_made_;
}

controls::flight_situation dos_combat_screen::situation() const {
    return {world().viewpoint, assets_.airplane_control && *assets_.airplane_control,
            world().objects[static_cast<std::size_t>(world().viewpoint)].turn_rate, world().held,
            100, false,
            // (A pack with a hoist frees the pointer for it, and the mouse then steers nothing.)
            pointer_free()};
}

void dos_combat_screen::steer() {
    const auto now = situation();
    const auto asked = controls_->take_turn(now);
    if (dos_world().held)
        return; // (a beam holds what is flown as it is)
    auto& look = dos_world().viewpoint != 0 ? missile_attitude_ : attitude_;
    if (controls_->basis() == controls::turn_basis::whole_frame) {
        constexpr std::uint16_t most_a_frame = 0x2000; // (45 degrees)
        turn_flown(look, flight::frame_turn(asked, most_a_frame));
        return;
    }
    // (A turn is a signed 16-bit number: half a turn a second is as much as it can say.)
    const auto most = static_cast<std::uint16_t>(
        std::clamp(controls_->turn_limit(now.craft_turn, now), 0, 0x7FFF));
    turn_flown(
        look, flight::limit_turn(
                  asked, most, timing.rate)); // (the limit is by the second: a frame has its share)
}

// The movement of what is being flown, the ship or a missile: speed toward the throttle, heading
// from the turns. (The ship, when not flown, goes on at the speed it has.)
void dos_combat_screen::move_flown() {
    auto& flown = dos_world().objects[static_cast<std::size_t>(dos_world().viewpoint)];
    const auto& look = dos_world().viewpoint == 0 ? attitude_ : missile_attitude_;
    flight::space_object ship;
    ship.speed = flown.speed;
    ship.top_speed = flown.top_speed;
    // (The turret is part of the ship and goes at the ship's speed whatever the throttle says.)
    if (dos_world().viewpoint != 1)
        flight::accelerate(ship,
                           (dos_world().viewpoint == 0 ? throttle_ : missile_throttle_).target,
                           ticks_per_frame);
    engine_sound(flown.speed, ship.speed);
    flown.speed = ship.speed;
    flown.heading = look.heading, flown.pitch = look.pitch, flown.roll = look.roll;
}

// The dust goes by as the eye of the view moves: by how far its object has gone since the last
// frame (the spindrive moves it the faster, in step with the streaks). Where the ship goes by
// without its object moving (`glide`: the pass-by and the way in from the drive), the dust goes by
// the distance the speed would have taken it along the heading.
void dos_combat_screen::move_dust(bool glide) {
    const auto& l = assets_.layout;
    if (l.dust.count <= 0)
        return;
    const auto eye = dos_world().eye_of(dos_world().viewpoint);
    const std::array<int, 3> now{eye.x, eye.y, eye.z};
    if (dust_eye_ == dos_world().viewpoint) {
        int pace = 100;
        if (l.streak_light > l.streak_sublight && l.dust.drive_speed > 100) {
            const int ramp = std::clamp(streak_percent() - l.streak_sublight, 0,
                                        l.streak_light - l.streak_sublight);
            pace += (l.dust.drive_speed - 100) * ramp / (l.streak_light - l.streak_sublight);
        }
        // (The positions are 16 bits and come round: the difference is taken in 16 bits.)
        std::array<int, 3> glided{};
        if (glide && dos_world().viewpoint == 0) {
            using M = flight::flight_math;
            const auto& own = dos_world().objects[0];
            const auto step =
                static_cast<std::int16_t>(static_cast<std::uint16_t>(static_cast<std::int16_t>(
                                              own.speed * ticks_per_frame)) >>
                                          5);
            const auto level = M::mul(step, assets_.math->cos(own.pitch));
            glided = {M::mul(level, assets_.math->sin(own.heading)),
                      M::mul(level, assets_.math->cos(own.heading)),
                      M::mul(step, assets_.math->sin(own.pitch))};
        }
        const auto moved = [&](std::size_t k) {
            return (static_cast<std::int16_t>(now[k] - dust_at_[k]) + glided[k]) * pace / 100;
        };
        auto& dust = dos_world().viewpoint == 0 ? dust_ : missile_dust_;
        dust.advance(moved(0), moved(1), moved(2));
    }
    dust_eye_ = dos_world().viewpoint, dust_at_ = now;
}

void dos_combat_screen::draw_sky_of_world(const flight::attitude& look, flight::dust& dust,
                                          int left, int top, int w, int h, int focal) {
    const auto neg = [](std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); };
    const auto camera =
        flight::matrix_from_angles(*assets_.math, look.heading, neg(look.pitch), neg(look.roll));
    const auto& l = assets_.layout;
    if (sky_on()) {
        sky_marks_.clear();
        sky_.project(camera, focal, sky_marks_, nullptr, l.square_models);
        // (The share of the push that is drawn, of the stretch the layout gives a star.)
        compositor_.sky_stars(sky_marks_, std::span(sky_entries_).first(sky_entry_count_), left,
                              top, w, h, std::max(0, streak_percent()) * l.sky.stretch);
    }
    if (dust.size() > 0) {
        dust_specks_.clear();
        dust.project(camera, focal, dust_specks_, l.square_models);
        compositor_.dust_specks(dust_specks_, std::span(dust_entries_).first(dust_entry_count_),
                                left, top, w, h);
    }
}

void dos_combat_screen::draw_target_bracket(render::renderer& r, const render::view& window, int cx,
                                            int cy) {
    // A bracket on the chosen target, wherever the view puts it (clipped to the window).
    if (target_ < 0 || !assets_.bracket || !dos_world().env().math)
        return;
    const auto me = dos_world().eye_of(0);
    const auto& t = dos_world().objects[static_cast<std::size_t>(target_)];
    draw_bracket(r, window, *assets_.bracket, *dos_world().env().math, me.heading, me.pitch,
                 me.roll, w16(t.x - me.x), w16(t.y - me.y), w16(t.z - me.z), cx, cy, view_focal(),
                 assets_.layout.square_models);
}

dos_combat_screen::view_of_frame dos_combat_screen::look_out(combat::world& world,
                                                             const scene_eye& from, bool rays) {
    const auto neg = [](std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); };
    view_of_frame view;
    view.eye = from.eye;
    view.seen =
        look_from(world, from.eye, false,
                  {assets_.species ? assets_.species->number() : -1, assets_.traits.view_tipped});
    const auto camera = flight::matrix_from_angles(*assets_.math, from.look->heading,
                                                   neg(from.look->pitch), neg(from.look->roll));
    // (The last column and row of the view the shapes go over.)
    const int max_x = from.window.right - from.window.left,
              max_y = from.window.bottom - from.window.top;
    const bool square = assets_.layout.square_models;
    view.beams = beam_shapes(world, camera, from.eye, max_x, max_y, square);
    if (world.ray == combat::world::ray_struck)
        view.glare = true;
    else if (world.ray && rays)
        view.ray = ray_shape(
            world, camera, from.eye, *world.ray, max_x, max_y,
            [this](int n) { return int{rng_.below(static_cast<std::int16_t>(n))}; }, square);
    return view;
}

void dos_combat_screen::draw_objects_into(std::uint8_t* pixels, int stride, int eye,
                                          const flight::attitude& look,
                                          const space3d::view_window& window) {
    const auto& t = *assets_.player.trig;
    scene_view_.camera = view_of(t, look);
    const bool plain = detail() < 2;

    // (A screen drawn before its frame has been settled is shown from a copy of the world, without
    // a ray.)
    view_of_frame unsettled;
    const bool settled = !view_stale_ && view_.eye == eye;
    if (!settled) {
        combat::world copy = dos_world();
        unsettled = look_out(copy, {eye, &look, window}, false);
    }
    const view_of_frame& view = settled ? view_ : unsettled;
    // (Coming out of the drive, everything is still that much further along the way in.)
    const int back = held_back();
    present::paint_target target{pixels, stride};
    use_mesh_layer(target, true);
    painter_->begin(scene_view_, target);
    for (auto item : view.seen) {
        item.y = w16(item.y + back);
        const auto& o = dos_world().objects[static_cast<std::size_t>(item.index)];
        if (item.how == seen_object::as::explosion)
            shrink_explosion(item);
        const auto orientation =
            space3d::object_orientation(t, item.heading, item.pitch, item.roll);
        if (item.how == seen_object::as::shield) {
            if (!assets_.shield_box || !assets_.boxes)
                continue;
            for (const auto& box : assets_.boxes->boxes_for(
                     o.model, assets_.species ? assets_.species->number() : 0)) {
                const auto shape = box_shape(assets_.shield_box->objects[0], box);
                auto model = present::object_of(*assets_.shield_box, 0);
                model.original = &shape;
                model.x = item.x, model.y = item.z, model.z = w16(-item.y);
                model.orientation = orientation;
                model.lit = item.lit, model.plain = plain;
                painter_->draw(model);
            }
            continue;
        }
        const formats::model_catalog& catalog =
            (item.model >> 8) == 1 ? *assets_.enemy : *assets_.player.models;
        const std::size_t object = item.model & 0x7F;
        if (object >= catalog.objects.size() || catalog.objects[object].detail.empty())
            continue;
        std::array<std::int16_t, 32> animation{};
        if (item.parts_shown)
            for (int bit = 0; bit < 8; ++bit)
                animation[static_cast<std::size_t>(1 + bit)] = (item.light >> bit) & 1;
        auto model = present::object_of(catalog, object);
        model.x = item.x, model.y = item.z, model.z = w16(-item.y);
        model.orientation = orientation;
        model.animation = animation;
        model.lit = item.lit, model.plain = plain;
        painter_->draw(model);
    }
    painter_->end();
    keep_after_models(target);
    // The beams go over everything in view, and a ray on what is flown over them.
    const int max_x = window.right - window.left, max_y = window.bottom - window.top;
    const auto over = [&](std::uint8_t* on) {
        auto* corner = on + window.top * stride + window.left;
        for (const auto& beam : view.beams)
            fill_shape(corner, stride, max_x, max_y, beam);
        if (view.ray)
            fill_shape(corner, stride, max_x, max_y, *view.ray);
        if (view.glare)
            for (int y = 0; y <= max_y; ++y)
                std::fill_n(corner + y * stride, max_x + 1, assets_.layout.glare_colour);
    };
    over(pixels);
    if (after_models_kept_)
        over(after_models_turned_.data());
}

void dos_combat_screen::draw_radar_contacts(flight::radar_canvas& canvas, int eye) {
    const auto me = dos_world().eye_of(eye);
    const auto camera = flight::matrix_from_angles(*dos_world().env().math, me.heading,
                                                   static_cast<std::uint16_t>(0 - me.pitch),
                                                   static_cast<std::uint16_t>(0 - me.roll));
    // (From a missile the ship itself is one of the marks.)
    for (int i = eye == 0 ? 1 : 0; i < dos_world().count; ++i) {
        const auto& o = dos_world().objects[static_cast<std::size_t>(i)];
        if (i == eye || o.state() == 0 || o.category == 7 || o.category == 0x80)
            continue;
        flight::radar::contact c;
        c.dx = w16(o.x - me.x), c.dy = w16(o.y - me.y), c.dz = w16(o.z - me.z);
        c.category = o.category;
        c.chosen = i == target_;
        radar_.draw_contact(canvas, *dos_world().env().math, camera, c);
    }
}

void dos_combat_screen::take_frame_view(const scene_eye& from) {
    view_ = look_out(dos_world(), from, true);
}

shown_target dos_combat_screen::target_now(bool settled) {
    if (settled)
        return show_target(dos_world(), target_, target_spin_);
    combat::world copy = dos_world();
    return show_target(copy, target_, target_spin_);
}

namespace {
class dos_cockpits final : public cockpit_maker {
public:
    bool flies(combat::fight_world::kind world) const override {
        return world != combat::fight_world::kind::wide;
    }
    std::unique_ptr<combat_screen> make(combat_screen::assets a,
                                        core::shared_rng chance) const override {
        if (a.world_numbers.world == combat::fight_world::kind::wide)
            throw std::logic_error("the game flies no fight of the wide world");
        return std::make_unique<dos_combat_screen>(std::move(a), std::move(chance));
    }
};
} // namespace

std::unique_ptr<cockpit_maker> make_dos_cockpit_maker() {
    return std::make_unique<dos_cockpits>();
}

} // namespace starspeed::games::screens
