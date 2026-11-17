#include "games/lightspeed/travel.h"

#include <cmath>
#include <cstdint>
#include "games/common/flight/flight_math.h"

namespace starspeed::games::lightspeed {

int system_distance(int dx, int dy, int dz) {
    const std::uint32_t sum = static_cast<std::uint32_t>(dx * dx) + static_cast<std::uint32_t>(dy * dy) +
                              static_cast<std::uint32_t>(dz * dz);
    std::uint32_t root = static_cast<std::uint32_t>(std::sqrt(static_cast<double>(sum)));
    while (root * root > sum)
        --root;
    while ((root + 1) * (root + 1) <= sum)
        ++root;
    return static_cast<int>(root);
}

int spindrive_fuel(int length, int working) {
    if (working > 3)
        return static_cast<std::int16_t>(length * (0xb - working)) >> 3;
    return length;
}

std::vector<int> journey_legs(int distance) {
    const int legs = distance / 50;
    int rest = distance % 50, leg = 0;
    if (legs != 0) {
        leg = (rest / legs) >> 1;
        rest -= legs * leg;
    }
    leg += 50;
    std::vector<int> out;
    for (int k = 0; k < legs; ++k) {
        if (legs == 1) {
            leg >>= 1;
            rest += leg;
        }
        out.push_back(leg);
    }
    out.push_back(rest);
    return out;
}

namespace {
int near_race(const encounter_world& w, int radius) {
    int best = 0x7fff, found = 0;
    for (const auto& s : w.systems) {
        using fm = flight::flight_math;
        const std::int16_t dy = static_cast<std::int16_t>(s.y - w.position[1]);
        const std::int16_t dz = static_cast<std::int16_t>(s.z - w.position[2]);
        const std::uint16_t yz = fm::distance(dy, dz);
        const auto d = static_cast<std::int16_t>(
            fm::distance(static_cast<std::int16_t>(s.x - w.position[0]), static_cast<std::int16_t>(yz)));
        if (d <= best && s.race > 1) {
            best = d;
            found = s.race;
        }
    }
    return found != 0 && best <= radius ? found : -1;
}
} // namespace

encounter roll_encounter(const encounter_world& w) {
    encounter out;
    if (w.random() % 4 != 0)
        return out;
    if (w.forced && *w.forced != 0) {
        out.race = *w.forced;
        *w.forced = 0;
        return out;
    }
    const int pick = w.random() % 0x3f;
    int race = -1;
    bool near = false;
    if (w.cluster == 1) {
        if (pick < 5) race = 2;
        else if (pick < 10) race = 3;
        if (pick >= 10 && pick < 16) race = 4;
        if (pick >= 16 && pick < 21) race = 5;
        if (pick >= 21 && pick < 26) race = 6;
        if (pick >= 26 && pick < 32) race = 7;
        near = pick >= 32;
    } else if (w.cluster == 2) {
        if (pick < 3) race = 8;
        if (pick >= 3 && pick < 7) race = 9;
        if (pick >= 7 && pick < 10) race = 10;
        if (pick >= 10 && pick < 13) race = 2;
        if (pick >= 13 && pick < 16) race = 3;
        if (pick >= 16 && pick < 19) race = 12;
        if (pick >= 22 && pick < 25) race = 15;
        if (pick >= 25 && pick < 28) race = 17;
        if (pick >= 28 && pick < 32) race = 18;
        near = pick >= 32;
    } else {
        return out;
    }
    if (near) {
        race = near_race(w, w.cluster == 1 ? 0x3c : 0x96);
        if (race != -1)
            out.level = 2;
    }
    if (race != -1 && (!w.lives(race) || w.signed_treaty(race)))
        race = -1;
    if (race == 13)
        race = -1;
    out.race = race;
    return out;
}

bool race_attacks(int cluster, int race, const std::function<int(unsigned)>& standing,
                  const std::function<int()>& random) {
    const int p = race - 2;
    const auto signed8 = [&](unsigned address) { return static_cast<std::int8_t>(standing(address)); };
    if (cluster == 1) {
        switch (p) {
        case 0:
            return signed8(0x1) > 12 && (random() & 1) != 0;
        case 1:
            return signed8(0x1E) >= 19;
        case 3:
            return false;
        case 4:
            return (random() & 3) == 0;
        default:
            return true;
        }
    }
    if (p > 0x10 || p < 0)
        return (random() & 3) == 0;
    const unsigned at = 0x1 + 29u * static_cast<unsigned>(p);
    switch (p) {
    case 0: case 6: case 10: case 12:
        return signed8(at) >= 13 && (random() & 1) != 0;
    case 1: case 11:
        return signed8(at) >= 19;
    case 13:
        return signed8(0x17A) >= 4 && (random() & 1) != 0;
    case 15:
        return signed8(0x1B4) >= 2;
    case 2: case 3: case 4: case 5: case 7: case 8: case 14:
        return (random() & 3) == 0;
    default:
        return true;
    }
}

journey_position journey_step(journey_position now, const std::array<std::int16_t, 3>& destination,
                              int legs, int leg) {
    for (std::size_t i = 0; i < 3; ++i) {
        auto delta = static_cast<std::int16_t>(destination[i] * 16 - now.sixteenths[i]);
        if (legs == 1)
            delta = static_cast<std::int16_t>(delta >> 1);
        now.sixteenths[i] = static_cast<std::int16_t>(now.sixteenths[i] + delta / (legs - leg));
        const auto sign = static_cast<std::uint16_t>(now.sixteenths[i] >> 15);
        const auto magnitude = static_cast<std::uint16_t>((static_cast<std::uint16_t>(now.sixteenths[i]) ^ sign) - sign);
        now.whole[i] = static_cast<std::int16_t>(
            (static_cast<std::uint16_t>(static_cast<std::int16_t>(magnitude) >> 4) ^ sign) - sign);
    }
    return now;
}

} // namespace starspeed::games::lightspeed
