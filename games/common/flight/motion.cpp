#include "games/common/flight/motion.h"

namespace starspeed::games::flight {

frame_timing measure_frame(int elapsed) {
    if (elapsed < 1)
        elapsed = 1;
    frame_timing t;
    t.ticks = static_cast<std::int16_t>(elapsed < 4 ? 4 : elapsed > 20 ? 20 : elapsed);
    t.rate = static_cast<std::int16_t>(((t.ticks >> 1) + 60) / t.ticks);
    return t;
}

void advance(space_object& o, const flight_math& math, std::int16_t ticks) {
    const auto scaled = static_cast<std::int16_t>(o.speed * ticks);
    o.step = static_cast<std::uint16_t>(static_cast<std::uint16_t>(scaled) >> 5);
    const auto distance = static_cast<std::int16_t>(o.step);
    const auto level = flight_math::mul(distance, math.cos(o.pitch));
    o.previous_x = o.x;
    o.previous_y = o.y;
    o.previous_z = o.z;
    o.x = static_cast<std::int16_t>(o.x + flight_math::mul(level, math.sin(o.heading)));
    o.y = static_cast<std::int16_t>(o.y + flight_math::mul(level, math.cos(o.heading)));
    o.z = static_cast<std::int16_t>(
        o.z + flight_math::mul(static_cast<std::int16_t>(static_cast<std::uint16_t>(scaled) >> 5),
                               math.sin(o.pitch)));
}

void throttle::slower(int step) {
    target = static_cast<std::int16_t>(target - step);
    if (target < 0)
        target = 0;
}

void throttle::faster(const space_object& ship, int step) {
    target = static_cast<std::int16_t>(target + step);
    if (ship.top_speed < target)
        target = ship.top_speed;
}

engine_event accelerate(space_object& ship, std::int16_t target, std::int16_t ticks) {
    engine_event event = engine_event::none;
    if (ship.speed == target)
        return event;
    const auto limit = static_cast<std::int16_t>((ship.top_speed * ticks + 0x7F) >> 7);
    const auto gap = static_cast<std::int16_t>(target - ship.speed);
    if (gap > 0) {
        if (ship.speed == 0)
            event = engine_event::started;
        ship.speed = static_cast<std::int16_t>(ship.speed + (gap < limit ? gap : limit));
    }
    if (gap < 0) {
        std::int16_t step = static_cast<std::int16_t>(-gap);
        if (static_cast<std::int16_t>(-limit) != gap && limit <= step)
            step = limit;
        ship.speed = static_cast<std::int16_t>(ship.speed - step);
        if (ship.speed == 0)
            event = engine_event::stopped;
    }
    return event;
}

} // namespace starspeed::games::flight
