#include "games/common/screens/screens.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {
constexpr int view_w = 320, view_h = 150;
constexpr std::uint16_t key_turn =
    0x00C0; // turn per tick while a key is held: a stand-in for the original's mouse steering
constexpr int ticks_per_frame =
    4; // simulation ticks per game frame (the original's frame length is a stand-in)
constexpr int ticks_between_shots = 12; // the original's gun delay
constexpr int hits_the_ship_survives =
    10; // units of 0xC0 damage: a stand-in for the original's damage to ship systems
std::int16_t w16(int v) {
    return static_cast<std::int16_t>(v);
}
void draw_text(screen_context& ctx, int x, int y, std::string_view text,
               render::color_index color) {
    render::text_style st;
    st.fg = color;
    ctx.renderer.draw_text({}, ctx.font, st, x, y, text);
}
} // namespace

combat_screen::combat_screen(assets a, std::uint32_t seed)
    : assets_(std::move(a)), rng_(seed),
      world_({assets_.math.get(), assets_.player.trig.get(), assets_.boxes.get(), &rng_, 2,
              ticks_per_frame, ticks_per_frame}),
      renderer_(*assets_.player.trig), picture_(static_cast<std::size_t>(view_w) * view_h) {
    world_.damage_unit = 0xC0;
    palette_colours_ = assets_.player.palette;
    for (int i = 192; i < 256; ++i)
        palette_colours_.colors[static_cast<std::size_t>(i)] =
            assets_.enemy_palette.colors[static_cast<std::size_t>(i)];
    for (int i = 0; i < 256; ++i)
        assets_.player.colours[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    renderer_.set_colours(assets_.player.colours);
    renderer_.set_window({0, 0, view_w - 1, view_h - 1, view_w / 2, view_h / 2});
    attitude_.orientation = flight::identity();
    combat::spawn_player(world_);
    assets_.brood->spawn_encounter(world_, assets_.level);
    throttle_.target = 0;
}

void combat_screen::frame() {
    auto& player = world_.objects[0];
    // The player's own movement: speed toward the throttle, heading from the turns.
    flight::space_object ship;
    ship.speed = player.speed;
    ship.top_speed = player.top_speed;
    flight::accelerate(ship, throttle_.target, ticks_per_frame);
    player.speed = ship.speed;
    player.heading = attitude_.heading, player.pitch = attitude_.pitch,
    player.roll = attitude_.roll;

    world_.move_all();

    combat::brood::senses senses; // the dodging flags belong to the player's missiles, not done yet
    world_.enemy_ai = [this, senses](combat::world& w, int i) {
        assets_.brood->think(w, i, senses);
    };
    world_.think_all();

    for (const auto& e : world_.events) {
        switch (e.what) {
        case combat::event::kind::player_hit:
            hits_ += e.value;
            break;
        case combat::event::kind::cleared:
            won_ = true;
            break;
        default:
            break;
        }
    }
    world_.events.clear();
    if (hits_ >= hits_the_ship_survives)
        lost_ = true;
}

screen_action combat_screen::update(screen_context& ctx) {
    const auto& in = ctx.input;
    if (in.pressed("ui.back")) {
        palette_.restore(ctx.renderer);
        return screen_action::pop();
    }
    flight::turn_rates rates;
    const bool shift = in.down("flight.shift");
    auto add = [](std::uint16_t& rate, int by) { rate = static_cast<std::uint16_t>(rate + by); };
    if (!lost_) {
        if (in.down("flight.pitch_up"))
            add(rates.pitch, key_turn);
        if (in.down("flight.pitch_down"))
            add(rates.pitch, -key_turn);
        if (in.down("flight.left"))
            add(shift ? rates.roll : rates.yaw, shift ? key_turn : -key_turn);
        if (in.down("flight.right"))
            add(shift ? rates.roll : rates.yaw, shift ? -key_turn : key_turn);
        flight::space_object engines;
        engines.top_speed = world_.objects[0].top_speed;
        if (in.pressed("flight.throttle_full"))
            throttle_.full(engines);
        if (in.pressed("flight.throttle_up"))
            throttle_.faster(engines);
        if (in.pressed("flight.throttle_down"))
            throttle_.slower();
        if (rates.yaw || rates.pitch || rates.roll)
            flight::turn(attitude_, *assets_.math, rates);
    }
    // The cannon fires one gun after another while the key is held.
    if (fire_clock_ > 0)
        --fire_clock_;
    if (!lost_ && in.down("flight.fire") && fire_clock_ == 0) {
        world_.fire_cannon(0, gun_++ & 3, 800);
        fire_clock_ = ticks_between_shots;
    }
    if (++frame_clock_ >= ticks_per_frame) {
        frame_clock_ = 0;
        frame();
    }
    return screen_action::none();
}

void combat_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    palette_.apply(r, palette_colours_, ctx.colors);
    r.clear(0, 0);
    std::fill(picture_.begin(), picture_.end(), std::uint8_t{0});
    const auto& t = *assets_.player.trig;
    const auto& me = world_.objects[0];
    const auto neg = [](std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); };
    renderer_.set_view(
        space3d::rotation_zyx(t, attitude_.heading, neg(attitude_.pitch), attitude_.roll), 0x80,
        true);

    struct placed {
        int index;
        int distance;
    };
    std::vector<placed> order;
    for (int i = 2; i < world_.count; ++i) {
        const auto& o = world_.objects[static_cast<std::size_t>(i)];
        if (o.state() == 0)
            continue;
        order.push_back({i, std::abs(o.x - me.x) + std::abs(o.y - me.y) + std::abs(o.z - me.z)});
    }
    std::sort(order.begin(), order.end(),
              [](const placed& a, const placed& b) { return a.distance > b.distance; });
    for (const auto& p : order) {
        auto& o = world_.objects[static_cast<std::size_t>(p.index)];
        const bool exploding = o.state() == 0x8000;
        const std::uint16_t model = exploding ? world_.next_explosion_model(p.index) : o.model;
        const formats::model_catalog& catalog =
            (model >> 8) == 1 ? *assets_.enemy : *assets_.player.models;
        const std::size_t object = model & 0x7F;
        if (object >= catalog.objects.size() || catalog.objects[object].detail.empty())
            continue;
        int dx = w16(o.x - me.x), dy = w16(o.y - me.y), dz = w16(o.z - me.z);
        if (exploding &&
            o.radius > 0x40) { // an explosion is drawn as if the whole scene were smaller
            dx = dx * 0x40 / o.radius, dy = dy * 0x40 / o.radius, dz = dz * 0x40 / o.radius;
        }
        std::array<std::int16_t, 32> animation{};
        if (o.category > 2)
            for (int bit = 0; bit < 8; ++bit)
                animation[static_cast<std::size_t>(1 + bit)] = (o.light >> bit) & 1;
        const auto orientation = space3d::rotation_zyx(t, o.heading, neg(o.pitch), o.roll);
        renderer_.draw({picture_.data(), view_w}, catalog.objects[object], w16(dx), w16(dz),
                       w16(-dy), orientation, animation);
    }
    content::image shot;
    shot.width = view_w;
    shot.height = view_h;
    shot.pixels = picture_;
    r.draw_sprite({}, 0, 0, shot);
    // The sight.
    const int cx = view_w / 2, cy = view_h / 2;
    r.line({}, {palette_.highlight, render::color_op::replace}, cx - 10, cy, cx - 4, cy);
    r.line({}, {palette_.highlight, render::color_op::replace}, cx + 4, cy, cx + 10, cy);
    r.line({}, {palette_.highlight, render::color_op::replace}, cx, cy - 8, cx, cy - 3);
    r.line({}, {palette_.highlight, render::color_op::replace}, cx, cy + 3, cx, cy + 8);

    ui::draw_frame(r, {}, {0, view_h, 320, 50}, palette_.frame);
    int enemies = 0;
    for (int i = 2; i < world_.count; ++i) {
        const auto& o = world_.objects[static_cast<std::size_t>(i)];
        if (o.state() != 0 && o.category == 5 && o.owner == 2)
            ++enemies;
    }
    draw_text(ctx, 8, view_h + 6,
              "SPEED " + std::to_string(me.speed) + "  HITS " + std::to_string(hits_) + "/" +
                  std::to_string(hits_the_ship_survives) + "  " + assets_.enemy_name + " " +
                  std::to_string(enemies) + "  SCORE " + std::to_string(world_.score),
              palette_.highlight);
    if (won_)
        draw_text(ctx, 8, view_h + 18, "ALL ENEMY SHIPS DESTROYED", palette_.text);
    else if (lost_)
        draw_text(ctx, 8, view_h + 18, "YOUR SHIP IS DESTROYED", palette_.text);
    else
        draw_text(ctx, 8, view_h + 18, "ARROWS TURN  SPACE FIRE  F + = - THROTTLE", palette_.dim);
    draw_text(ctx, 8, view_h + 30, "ESC LEAVE", palette_.dim);
}

} // namespace starspeed::games::screens
