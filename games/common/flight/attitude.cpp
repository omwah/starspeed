#include <algorithm>
#include "games/common/flight/attitude.h"

#include <cstdlib>

namespace starspeed::games::flight {

namespace {
using mul = flight_math;

std::int16_t add(int a, int b) {
    return static_cast<std::int16_t>(a + b);
}
std::int16_t abs16(std::int16_t v) {
    return v < 0 ? static_cast<std::int16_t>(-v) : v;
}
std::uint16_t half_turn(std::uint16_t v) {
    return static_cast<std::uint16_t>(v - 0x8000);
}

/// One angle read back from the matrix. `along` and `across` are two matrix elements that are
/// proportional to the sine and cosine of the angle (scaled by the cosine of the pitch); the one
/// that is better conditioned decides how it is measured and the signs of both pick the quadrant.
std::uint16_t angle_from(const flight_math& math, std::int16_t along, std::int16_t across,
                         std::int16_t scale) {
    std::int16_t angle;
    if (abs16(along) < 0x5A81) {
        angle = math.arcsin(abs16(flight_math::signed_ratio(along, scale)));
    } else {
        angle = math.arccos(abs16(flight_math::signed_ratio(across, scale)));
    }
    auto result = static_cast<std::uint16_t>(angle);
    if (along < 1 && across < 0)
        result = half_turn(result);
    if (0 < along && across < 0)
        result = static_cast<std::uint16_t>(-0x8000 - static_cast<std::int16_t>(result));
    if (along < 0 && 0 < across)
        result = static_cast<std::uint16_t>(-static_cast<std::int16_t>(result));
    return result;
}

} // namespace

void read_angles(attitude& ship, const flight_math& math) {
    const auto& m = ship.orientation;
    ship.pitch = static_cast<std::uint16_t>(math.arcsin(static_cast<std::int16_t>(-m[5])));
    const std::int16_t cp = math.cos(ship.pitch);
    if (cp == 0) {
        // Looking straight up or down: roll is meaningless, heading comes from the first row.
        ship.roll = 0;
        ship.heading = static_cast<std::uint16_t>(math.arcsin(m[1]));
        if (m[3] < 1 && m[4] < 0)
            ship.heading = half_turn(ship.heading);
        if (0 < m[3] && m[4] < 0)
            ship.heading =
                static_cast<std::uint16_t>(-0x8000 - static_cast<std::int16_t>(ship.heading));
        if (m[3] < 0 && m[4] > 0)
            ship.heading = static_cast<std::uint16_t>(-static_cast<std::int16_t>(ship.heading));
        return;
    }
    ship.heading = angle_from(math, m[2], m[8], cp);
    ship.roll = angle_from(math, m[3], m[4], cp);
}

namespace {
matrix rotation(std::int16_t c, std::int16_t s, int axis) {
    constexpr std::int16_t one = 0x7FFF;
    matrix r{};
    switch (axis) {
    case 0: // about the vertical: heading-like
        r[0] = c, r[2] = s, r[4] = one, r[6] = static_cast<std::int16_t>(-s), r[8] = c;
        break;
    case 1: // about the side axis
        r[0] = one, r[4] = c, r[5] = static_cast<std::int16_t>(-s), r[7] = s, r[8] = c;
        break;
    default: // about the line of flight
        r[0] = c, r[1] = s, r[3] = static_cast<std::int16_t>(-s), r[4] = c, r[8] = one;
        break;
    }
    return r;
}
} // namespace

matrix identity() {
    return {0x7FFF, 0, 0, 0, 0x7FFF, 0, 0, 0, 0x7FFF};
}

matrix matrix_from_angles(const flight_math& math, std::uint16_t heading, std::uint16_t pitch,
                          std::uint16_t roll) {
    const auto s1 = math.sin(heading), c1 = math.cos(heading);
    const auto s2 = math.sin(pitch), c2 = math.cos(pitch);
    const auto s3 = math.sin(roll), c3 = math.cos(roll);
    matrix m{};
    m[0] = add(mul::mul(c1, c3), mul::mul(s1, mul::mul(s2, s3)));
    m[1] = add(mul::mul(s1, mul::mul(s2, c3)), -mul::mul(c1, s3));
    m[2] = mul::mul(s1, c2);
    m[3] = mul::mul(s3, c2);
    m[4] = mul::mul(c3, c2);
    m[5] = static_cast<std::int16_t>(-s2);
    m[6] = add(mul::mul(c1, mul::mul(s2, s3)), -mul::mul(s1, c3));
    m[7] = add(mul::mul(s3, s1), mul::mul(c1, mul::mul(s2, c3)));
    m[8] = mul::mul(c1, c2);
    return m;
}

matrix multiply(const matrix& a, const matrix& b) {
    matrix out{};
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            const auto t2 = mul::mul(a[r * 3 + 2], b[6 + c]);
            const auto t1 = mul::mul(a[r * 3 + 1], b[3 + c]);
            const auto t0 = mul::mul(a[r * 3], b[c]);
            out[r * 3 + c] = static_cast<std::int16_t>(t0 + t1 + t2);
        }
    }
    return out;
}

asked_turn key_asks(steering_key key, bool shift) {
    constexpr int asked = 0x2000;
    switch (key) {
    case steering_key::up: return {0, asked, 0};
    case steering_key::down: return {0, -asked, 0};
    case steering_key::left: return shift ? asked_turn{0, 0, asked} : asked_turn{-asked, 0, 0};
    case steering_key::right: return shift ? asked_turn{0, 0, -asked} : asked_turn{asked, 0, 0};
    }
    return {};
}

asked_turn stick_asks(int x, int y, bool roll) {
    const auto live = [](int v) { return v < 0 ? std::min(v + 16, 0) : std::max(v - 16, 0); };
    asked_turn asked;
    asked.pitch = live(y) * -0x80;
    if (roll)
        asked.roll = live(x) * -0x80;
    else
        asked.yaw = live(x) * 0x80;
    return asked;
}

asked_turn original_asks(int dx, int dy, bool roll, bool airplane, const asked_turn& keys, const asked_turn& stick) {
    const auto steps = [](int moved) { return std::clamp(moved, -127, 127) * 0x100; };
    const auto word = [](int sum) { return static_cast<std::int16_t>(sum); };
    // (The joystick speaks for a turn the mouse says nothing about; the keys add to either.)
    const auto either = [](int mouse, int joystick) { return mouse != 0 ? mouse : joystick; };
    asked_turn asked;
    asked.yaw = word(either(roll ? 0 : steps(dx), stick.yaw) + keys.yaw);
    asked.roll = word(either(roll ? steps(-dx) : 0, stick.roll) + keys.roll);
    asked.pitch = word(either(steps(-dy), stick.pitch) + keys.pitch);
    if (airplane)
        asked.pitch = word(-asked.pitch);
    return asked;
}

turn_rates limit_turn(const asked_turn& asked, std::uint16_t most, int per_second) {
    const auto share = [&](int wanted) {
        const int limit = static_cast<std::int16_t>(most);
        return static_cast<std::uint16_t>(std::clamp(wanted, -limit, limit) / per_second);
    };
    turn_rates rates;
    rates.yaw = share(asked.yaw);
    rates.roll = share(asked.roll);
    rates.pitch = share(asked.pitch);
    return rates;
}

turn_rates frame_turn(const asked_turn& asked, std::uint16_t most) {
    return limit_turn(asked, most, 1);
}

turn_rates mouse_turns(int dx, int dy, std::uint16_t most, int per_second, bool roll, bool airplane,
                       const asked_turn& keys, const asked_turn& stick) {
    return limit_turn(original_asks(dx, dy, roll, airplane, keys, stick), most, per_second);
}

void turn(attitude& ship, const flight_math& math, const turn_rates& rates) {
    // Each turn is applied to the matrix as a rotation: about the line of flight first, then the
    // side axis, then the vertical.
    if (rates.roll != 0)
        ship.orientation =
            multiply(ship.orientation, rotation(math.cos(rates.roll), math.sin(rates.roll), 2));
    if (rates.pitch != 0)
        ship.orientation =
            multiply(ship.orientation, rotation(math.cos(rates.pitch), math.sin(rates.pitch), 1));
    if (rates.yaw != 0)
        ship.orientation =
            multiply(ship.orientation, rotation(math.cos(rates.yaw), math.sin(rates.yaw), 0));

    const auto old_heading = static_cast<std::int16_t>(ship.heading);
    const auto old_roll = static_cast<std::int16_t>(ship.roll);
    read_angles(ship, math);
    // Away from straight up or down, an angle that jumped nearly half a turn went round the other
    // way: put it back on its old side.
    if (abs16(static_cast<std::int16_t>(ship.pitch)) <= 0x7FF) {
        const auto d_heading =
            static_cast<std::int16_t>(old_heading - static_cast<std::int16_t>(ship.heading));
        if (d_heading == -0x8000 || abs16(d_heading) > 0x7000)
            ship.heading = half_turn(ship.heading);
        const auto d_roll =
            static_cast<std::int16_t>(old_roll - static_cast<std::int16_t>(ship.roll));
        if (d_roll == -0x8000 || abs16(d_roll) > 0x7000)
            ship.roll = half_turn(ship.roll);
    }
    ship.orientation = matrix_from_angles(math, ship.heading, ship.pitch, ship.roll);
}

} // namespace starspeed::games::flight
