#include "games/common/opening/space_scene.h"

#include "games/common/flight/motion.h"

namespace starspeed::games::opening {

namespace {
using i16 = std::int16_t;
using u16 = std::uint16_t;
i16 w(int v) {
    return static_cast<i16>(v);
}
// How far something moves in a frame of a script that is written for 3 frames a second per unit
// of the game's frame rate: `amount` over three seconds' worth of frames.
int per_frame(int amount, int rate) {
    return amount / w(rate * 3);
}
} // namespace

space_scene::space_scene(environment env)
    : objects({.math = env.math,
               .rng = env.rng,
               .species = 2,
               .frame_ticks = env.frame_rate,
               .move_ticks = env.frame_ticks,
               .options = {},
               .shape = {},
               .numbers = {}}),
      env_(env) {}

void space_scene::begin() {
    objects.count = 0;
    for (auto& o : objects.objects)
        o = {};
    // (Every object looks at nothing until the script says so.)
    for (auto& o : objects.objects)
        o.target = -1;
    // The marker: a point at (-100, 0, -50) for the others to look at.
    {
        const int i = objects.allocate();
        auto& o = objects.objects[static_cast<std::size_t>(i)];
        o.set_state(1);
        o.speed = 0;
        o.x = o.previous_x = -100;
        o.y = o.previous_y = 0;
        o.z = o.previous_z = -50;
    }
    // The first craft, in view and flying at the marker.
    {
        const int i = objects.allocate();
        auto& o = objects.objects[static_cast<std::size_t>(i)];
        o.set_state(1);
        o.damage_taken = 0;
        o.target = marker;
        o.model = 0;
        o.speed = 300, o.top_speed = 300;
        o.turn_rate = 0x7000;
        o.heading = 0x8000, o.pitch = 0xFF00, o.roll = 0;
        o.x = o.previous_x = 0;
        o.y = o.previous_y = 3000;
        o.z = o.previous_z = 0;
    }
    // The second craft: out of sight until it takes over.
    {
        const int i = objects.allocate();
        auto& o = objects.objects[static_cast<std::size_t>(i)];
        o.set_state(1);
        o.damage_taken = 1;
        o.target = marker;
        o.model = 0;
        o.speed = 0, o.top_speed = 0;
        o.turn_rate = 0x7000;
        o.heading = 0x8000, o.pitch = 0, o.roll = 0;
        o.x = o.previous_x = 0;
        o.y = o.previous_y = 3000;
        o.z = o.previous_z = 0;
    }
    // The third body: out of sight.
    {
        const int i = objects.allocate();
        auto& o = objects.objects[static_cast<std::size_t>(i)];
        o.model = 1;
        o.set_state(1);
        o.damage_taken = 1;
        o.speed = 0, o.top_speed = 0;
        o.turn_rate = 0x7000;
        o.heading = 0x4000, o.want_yaw = 0x4000, o.pitch = 0, o.roll = 0, o.want_pitch = 0;
        o.x = o.previous_x = 0;
        o.y = o.previous_y = 3000;
        o.z = o.previous_z = 0;
    }
    // The fourth: out of sight, looking at the marker.
    {
        const int i = objects.allocate();
        auto& o = objects.objects[static_cast<std::size_t>(i)];
        o.damage_taken = 1;
        o.target = marker;
        o.model = 2;
        o.set_state(1);
        o.speed = 0, o.top_speed = 0;
        o.turn_rate = 0x7000;
        o.heading = 0, o.pitch = 0x4000, o.roll = 0;
        o.x = o.previous_x = 0;
        o.y = o.previous_y = 0x5DC;
        o.z = o.previous_z = w(0xF060);
    }
    // The fifth.
    {
        const int i = objects.allocate();
        auto& o = objects.objects[static_cast<std::size_t>(i)];
        o.model = 3;
        o.set_state(1);
        o.damage_taken = 1;
        o.speed = 0, o.top_speed = 0;
        o.turn_rate = 0x7000;
        o.heading = 0x4000, o.want_yaw = 0x4000, o.pitch = 0, o.roll = 0, o.want_pitch = 0;
        o.x = o.previous_x = 0;
        o.y = o.previous_y = 0;
        o.z = o.previous_z = 0;
    }
    // The camera: a place in the table that is not an object (it is looked at only for its speed).
    {
        const int i = objects.allocate(); // (the slot stays free: nothing is put in it)
        objects.objects[static_cast<std::size_t>(i)].speed = 0x4B;
    }
    // (The movie lets the clock run sixteen frames before it starts counting, which leaves it part
    // of the way to the next quarter second: the first of them is long, as the game has just
    // started, the rest are the shortest a frame can be.)
    clock = 0;
    ticks_toward_quarter_ = 0;
    const int frame_ticks = env_.frame_ticks;
    for (int i = 0; i < 16; ++i) {
        env_.frame_ticks = i == 0 ? 20 : 4;
        run_clock();
    }
    env_.frame_ticks = frame_ticks;
    clock = 0;
    all_stars_move = true;
    stars.scatter(*env_.rng, *env_.star_tables, screen_width, screen_height);
}

void space_scene::run_clock() {
    // The clock counts quarter seconds: every 15 ticks of the game's clock, and a frame is
    // `frame_ticks` of them.
    ticks_toward_quarter_ += env_.frame_ticks;
    if (ticks_toward_quarter_ > 15) {
        ticks_toward_quarter_ -= 15;
        ++clock;
    }
}

void space_scene::move_stars() {
    flight::starfield::motion m;
    m.speed = objects.objects[eye].speed;
    m.frame_ticks = env_.frame_rate;
    m.field_width = screen_width - 1;
    m.field_height = screen_height - 1;
    m.odd_only = !all_stars_move;
    m.yaw = star_yaw;
    stars.step(*env_.math, *env_.rng, *env_.star_tables, m, screen_width - 1, screen_height - 1);
}

void space_scene::streak_stars() {
    // Each star goes on out from the middle by the same share as in an ordinary frame (with the
    // table the original keeps for this), and a line joins where it was to where it is.
    const auto moves = stars.run_out(*env_.rng, *env_.star_tables, objects.objects[eye].speed,
                                     env_.frame_rate, screen_width - 1, screen_height - 1,
                                     screen_width - 1, screen_height - 1);
    const auto pixels = [](i16 v) { return v < 0 ? -((-v) >> 6) : (v >> 6); };
    for (int i = 0; i < stars.size(); ++i) {
        const auto& m = moves[static_cast<std::size_t>(i)];
        streaks.push_back({pixels(m.from_x), pixels(m.from_y), pixels(m.to_x), pixels(m.to_y),
                           stars.colour[static_cast<std::size_t>(i)]});
    }
}

void space_scene::place_marker(i16 y, i16 z) {
    auto& o = objects.objects[marker];
    o = {};
    o.target = -1;
    o.set_state(1);
    o.speed = 0;
    o.x = o.previous_x = 0;
    o.y = o.previous_y = y;
    o.z = o.previous_z = z;
}

void space_scene::frame() {
    prepare();
    advance();
}

void space_scene::prepare() {
    auto& obj = objects.objects;
    // The stars, then what the bodies are asked to do: each in sight that looks at something
    // turns toward it. (This is the state the frame is drawn from.)
    move_stars();
    for (const int i : {5, 1, 2, 3, 4}) {
        auto& o = obj[static_cast<std::size_t>(i)];
        if (o.damage_taken == 0 && o.target >= 0) {
            const auto a = combat::aim_at(o, obj[static_cast<std::size_t>(o.target)]);
            o.want_yaw = a.yaw_error;
            o.want_pitch = a.pitch_error;
        }
    }
}

void space_scene::set_frame_timing(int rate, int ticks) {
    env_.frame_rate = rate, env_.frame_ticks = ticks;
    objects.env().frame_ticks = rate;
    objects.env().move_ticks = ticks;
}

std::array<std::int16_t, 32> space_scene::animation() const {
    std::array<std::int16_t, 32> a{};
    for (std::size_t i = 0; i < 3; ++i)
        a[1 + i] = lights[i] ? 1 : 0;
    // The spin: entry 15 is the slowest, 23 the fastest of the nine; 24 on are the negatives of
    // 23 downward.
    for (std::size_t i = 0; i < 9; ++i)
        a[15 + i] = static_cast<std::int16_t>(spin[i]);
    for (std::size_t i = 0; i < 8; ++i)
        a[24 + i] = static_cast<std::int16_t>(-a[23 - i]);
    return a;
}

void space_scene::advance(int measured_ticks) {
    auto& obj = objects.objects;
    streaks.clear();
    // (The frame's spin is stepped once it is drawn.)
    for (std::size_t i = 0; i < 9; ++i)
        spin[i] = static_cast<std::uint16_t>(spin[i] + env_.frame_ticks * 0x80 * (9 - static_cast<int>(i)));
    objects.move_all();
    // Each body turns toward what it was asked, and one with a lifetime counts it down.
    for (int i = 0; i < objects.count; ++i) {
        auto& o = obj[static_cast<std::size_t>(i)];
        if (o.state() == 0)
            continue;
        o.timer = w(o.timer - 1);
        if (o.timer == 0) {
            objects.remove(i);
            continue;
        }
        combat::steer(o, w(env_.frame_rate));
    }
    if (measured_ticks > 0) {
        // The frame's own length is known now: the clock counts it, and it is what the next
        // frame moves and turns by.
        const int saved = env_.frame_ticks;
        env_.frame_ticks = measured_ticks;
        run_clock();
        env_.frame_ticks = saved;
        set_frame_timing((measured_ticks / 2 + 60) / measured_ticks, measured_ticks);
    } else {
        run_clock();
    }
    script_ending();
    if (arrival_) {
        script_arrival();
        return;
    }
    script_first_crafts();
    script_third_body();
    script_fourth_body();
    script_last_body();
    if (part_ == part::logo_out)
        script_logo();
}

void space_scene::begin_arrival() {
    begin();
    arrival_ = true;
    part_ = part::logo_out;
    clock = 0x1E5;
    // The movie's earlier players are out of sight: only the bodies of this stretch are shown.
    for (const int i : {marker, first, second, fourth})
        objects.objects[static_cast<std::size_t>(i)].damage_taken = 1;
    objects.objects[eye].speed = 0x28;
    objects.objects[third].y = 20000;
}

// The last body's coming and its slowing, as the movie's last stretch has them (without the title).
void space_scene::script_arrival() {
    auto& t = objects.objects[third];
    const int d = w(env_.frame_rate * 3);
    if (clock > 0x1E9 && !logo_placed_) {
        place_marker(20000, -45);
        t.target = marker;
        t.speed = 2000;
        t.z = 300;
        t.y = 300;
        t.x = 0;
        t.pitch = w(0xF800);
        t.heading = 0;
        t.damage_taken = 0;
        logo_placed_ = true;
    }
    if (clock > 0x1F1 && clock < 0x212) {
        t.speed = 200;
        t.pitch = w(0xFF80);
        if (static_cast<i16>(t.roll) > -0x1000)
            t.roll = w(t.roll - 0x1000 / d);
    }
}

void space_scene::begin_logo() {
    part_ = part::logo_in;
    auto& obj = objects.objects;
    for (const int i : {first, second, third, fourth})
        obj[static_cast<std::size_t>(i)].damage_taken = 1;
    obj[eye].speed = 1;
    logo_frames = 0;
}

void space_scene::advance_second_call(int ticks) {
    const int saved = env_.frame_ticks;
    env_.frame_ticks = ticks;
    run_clock();
    env_.frame_ticks = saved;
    if (part_ == part::logo_in) {
        ++logo_frames;
        if (clock >= 0x1C2) {
            // The flight begins: the camera picks up speed and the third body is put far off.
            part_ = part::logo_out;
            objects.objects[eye].speed = 0x28;
            objects.objects[third].y = 20000;
        }
    }
}

void space_scene::script_logo() {
    auto& obj = objects.objects;
    auto& t = obj[third];
    const int d = w(env_.frame_rate * 3);
    if (t.y < 0x2A3) {
        t.target = -1;
        logo_y = w(logo_y - 600 / d);
    }
    if (clock > 0x1E9 && !logo_placed_) {
        place_marker(20000, -45);
        t.target = marker;
        t.speed = 2000;
        t.z = 300;
        t.y = 300;
        t.x = 0;
        t.pitch = w(0xF800);
        t.heading = 0;
        t.damage_taken = 0;
        logo_placed_ = true;
    }
    if (clock > 0x1F1 && clock < 0x212) {
        t.speed = 200;
        t.pitch = w(0xFF80);
        if (static_cast<i16>(t.roll) > -0x1000)
            t.roll = w(t.roll - 0x1000 / d);
    }
}

// ---------------------------------------------------------------- the script

void space_scene::script_first_crafts() {
    auto& obj = objects.objects;
    auto& a = obj[first];
    auto& b = obj[second];
    if (clock > 0x13 && a.damage_taken == 0) {
        const int step = per_frame(0x1000, env_.frame_rate);
        a.roll = w(a.roll - step);
        a.pitch = w(a.pitch - step);
        a.heading = w(a.heading + step);
    }
    if (clock > 0x19 && a.damage_taken == 0) {
        // The second craft takes over from the first.
        a.damage_taken = 1;
        a.speed = 0;
        b.damage_taken = 0;
        b.speed = 300, b.top_speed = 300;
    }
    if (clock > 0x25 && b.damage_taken == 0) {
        const int d = w(env_.frame_rate * 3);
        b.roll = w(b.roll + 0x2000 / d);
        b.pitch = w(b.pitch - 0x800 / d);
        b.heading = w(b.heading - 0x4000 / d);
    }
}

void space_scene::script_last_body() {
    auto& obj = objects.objects;
    if (clock > 0x1C2 && !last_placed_) {
        place_marker(w(0xF830), -50);
        auto& t = obj[third];
        t.x = 0;
        t.y = 20000;
        t.z = w(0xF830);
        t.speed = 0;
        t.damage_taken = 1;
        t.target = marker;
        t.heading = w(0x8000), t.roll = 0, t.pitch = 0;
        last_placed_ = true;
    }
    if (clock > 0x1C2 && !last_set_) {
        obj[eye].speed = 0x4B;
        obj[third].damage_taken = 0;
        obj[third].speed = 3000;
        last_set_ = true;
    }
}

void space_scene::script_fourth_body() {
    auto& obj = objects.objects;
    auto& b = obj[second];
    auto& f = obj[fourth];
    auto& camera = obj[eye];
    if (clock > 0x32 && !fourth_placed_ && !cut_short) {
        // The second craft goes; the fourth body comes in sight, and the marker moves up.
        b.damage_taken = 1;
        b.speed = 0;
        f.damage_taken = 0;
        f.speed = 0x50, f.top_speed = 0x50;
        place_marker(2000, 2000);
        fourth_placed_ = true;
    }
    if (clock > 0x32 && clock < 0x96) {
        // The camera slows, five a frame, to ten (and then half the stars stop).
        const auto speed = static_cast<u16>(camera.speed - 5);
        camera.speed = static_cast<i16>(speed);
        if (speed < 10) {
            camera.speed = 10;
            all_stars_move = false;
        }
    }
    if (clock > 0x96 && clock < 0xAB) {
        f.pitch = w(f.pitch - per_frame(0x2000, env_.frame_rate));
        f.target = -1;
    }
    if (clock > 0xAB && clock < 0xC3) {
        f.speed = 0x32;
        f.heading = w(f.heading - per_frame(0x1000, env_.frame_rate));
    }
    if (clock > 0xD2 && clock < 0xDA) {
        // The third body appears where the fourth is.
        auto& t = obj[third];
        t.damage_taken = 0;
        t.x = f.x;
        t.y = w(f.y << 2);
        t.z = w(f.z + 0x28);
        t.heading = f.heading, t.pitch = f.pitch, t.roll = f.roll;
    }
    if (clock > 0x10A && clock < 0x110) {
        f.speed = -20;
        f.heading = w(f.heading - 0x1000 / w(env_.frame_rate));
        f.roll = w(f.roll - 0x2000 / w(env_.frame_rate));
    }
    if (f.x < -29000) {
        f.damage_taken = 1;
        f.speed = 0;
    }
}

void space_scene::script_third_body() {
    auto& obj = objects.objects;
    auto& t = obj[third];
    auto& camera = obj[eye];
    const int rate = env_.frame_rate;
    if (clock > 0xD9 && clock < 0x10A)
        t.z = w(t.z - 1000 / w(rate * 3));
    if (clock > 0x115 && clock < 300) {
        const int d = w(rate * 3);
        const int turn = 0x800 / d;
        t.pitch = w(t.pitch + turn);
        t.roll = w(t.roll - turn);
        t.x = w(t.x + 1000 / d);
        t.z = w(t.z + 0x708 / d);
        t.y = w(t.y - 0x1194 / d);
        all_stars_move = true;
        camera.speed = 5;
    }
    if (clock > 300 && !camera_set_) {
        camera.speed = 0x1E;
        all_stars_move = false;
        camera_set_ = true;
    }
    if (clock > 299 && clock < 0x136 && static_cast<i16>(t.heading) < 0) {
        const int d = w(rate * 3);
        const int turn = static_cast<int>(0x8000u / static_cast<std::uint16_t>(d));
        t.heading = static_cast<u16>(t.heading - turn);
        t.speed = 400;
        if (static_cast<i16>(t.heading) < -0x3FFF) {
            t.roll = w(t.roll + 0x4000 / d);
            t.pitch = w(t.pitch + 0x1000 / d);
        } else {
            t.roll = w(t.roll - 0x4000 / d);
            t.pitch = w(t.pitch - turn);
        }
    }
    if (clock > 0x135 && static_cast<i16>(t.pitch) < 0x5000 && !marker_placed_) {
        place_marker(-20000, 20000);
        t.speed = 0x514;
        t.target = marker;
    }
    if (clock > 0x140 && !marker_placed_) {
        place_marker(30000, 0);
        t.target = marker;
        t.x = 0, t.y = -200, t.z = 400;
        t.speed = 0;
        t.roll = 0, t.heading = 0, t.pitch = static_cast<u16>(0xFF80);
        marker_placed_ = true;
    }
    if (clock > 0x147 && clock < 0x167)
        t.speed = 200;
    if (clock > 0x154 && clock < 0x163) {
        t.z = w(t.z - 400 / w(rate * 3));
        camera.speed = 10;
    }
    if (clock > 0x167 && clock < 0x177) {
        // Colour 13 goes grey and stops blinking.
        flashing = false;
        t.speed = w(t.speed - 0x3C / w(rate << 1));
        if (static_cast<u16>(t.speed) > 10000)
            t.speed = 0;
        lights_on = false;
    }
    if (clock > 0x177 && clock < 0x189) {
        lights_on = true;
        flashing = true;
        t.speed = 3000;
        camera.speed = 0x4B;
        streak_stars();
    }
    if (clock > 0x188 && clock < 0x18B) {
        camera.speed = 10;
        streak_stars();
        t.damage_taken = 1;
    }
}

void space_scene::script_ending() {
    auto& obj = objects.objects;
    auto& t = obj[third];
    auto& g = obj[fifth];
    auto& camera = obj[eye];
    const int rate = env_.frame_rate;
    if (clock > 0x1E6 && !ending_begun_) {
        g.x = w(0xD508), g.y = 7000, g.z = 0;
        g.damage_taken = 0;
        lights = {true, true, true};
        ending_begun_ = true;
    }
    if (rate < 5 && clock > 0x1E6)
        t.speed = 5000;
    if (g.x < 0 && clock > 0x1E6) {
        all_stars_move = true;
        star_yaw = -200;
        camera.speed = 0x1E;
        if (g.x < -0x313) {
            g.x = w(g.x + 7000 / w(rate * 3));
            g.y = w(g.y - 3000 / w(rate * 3));
        }
        if (-0x314 < g.x && g.x < -0x28) {
            g.x = w(g.x + 3000 / w(rate * 3));
            g.y = w(g.y - 1000 / w(rate * 3));
        }
    }
    if (g.x >= 0 && g.y > 2999 && clock > 0x1E6) {
        if (t.y > 0x4B0 && rate > 4)
            t.y = w(t.y - 5000 / w(rate * 3));
        g.y = w(g.y - 900 / w(rate * 3));
    }
    if (g.y < 3000 && clock > 0x1E6 && !drifting_) {
        star_yaw = 0;
        camera.speed = 0x32;
        const int d = w(rate * 3);
        g.y = w(g.y - 0x5DC / d);
        if (t.y > 0x4B0 && rate > 4)
            t.y = w(t.y - 5000 / d);
        if (static_cast<i16>(t.roll) < 0)
            t.roll = w(t.roll + 0x4000 / w(rate * 3));
        if (g.y < 0x6A4)
            lights[0] = false;
        if (g.y < 0x640)
            lights[1] = false;
        if (g.y < 0x5DC)
            lights[2] = false;
        if (g.y < 900) {
            if (rate < 5)
                ended = true;
            else
                drifting_ = true;
        }
    }
    if (drifting_ && t.y < 0x4B0) {
        t.speed = 0;
        t.target = -1;
        if (static_cast<i16>(t.heading) < -0x2FFF) {
            ended = true;
            return;
        }
        const int u = w(rate * 3);
        t.heading = static_cast<u16>(t.heading - static_cast<int>(0x8000u / static_cast<std::uint16_t>(u)));
        t.roll = w(t.roll + 0x1500 / u);
        t.pitch = w(t.pitch - 0x1000 / u);
        t.z = w(t.z - 0x400 / u);
        return;
    }
    if (drifting_ && t.y > 0x4AF)
        t.y = w(t.y - 5000 / w(rate * 3));
}

} // namespace starspeed::games::opening
