#include <algorithm>
#include "games/common/campaign/travel.h"

#include <cmath>
#include <cstdint>
#include "games/common/flight/flight_math.h"

namespace starspeed::games::common {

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
int near_species(const encounter_world& w, int radius) {
    int best = 0x7fff, found = 0;
    // (Only the first nineteen systems of the file are looked at, as the original does.)
    int looked = 0;
    for (const auto& s : w.systems) {
        if (looked++ >= 19)
            break;
        using fm = flight::flight_math;
        const std::int16_t dy = static_cast<std::int16_t>(s.y - w.position[1]);
        const std::int16_t dz = static_cast<std::int16_t>(s.z - w.position[2]);
        const std::uint16_t yz = fm::distance(dy, dz);
        const auto d = static_cast<std::int16_t>(
            fm::distance(static_cast<std::int16_t>(s.x - w.position[0]), static_cast<std::int16_t>(yz)));
        if (d <= best && s.species > 1) {
            best = d;
            found = s.species;
        }
    }
    return found != 0 && best <= radius ? found : -1;
}
} // namespace

encounter roll_encounter(const encounter_world& w) {
    encounter out;
    static const encounter_table none;
    const auto& table = w.table ? *w.table : none; // (the two numbers are drawn whether or not there is a table)
    if (w.random() % table.meet_one_in != 0)
        return out;
    if (w.forced && *w.forced != 0) {
        out.species = *w.forced;
        *w.forced = 0;
        return out;
    }
    const int pick = w.random() % table.pick_modulus;
    if (!w.table)
        return out;
    int species = -1;
    if (table.default_species && pick >= table.default_species->from)
        species = table.default_species->species;
    for (const auto& r : table.ranges)
        if (pick >= r.low && pick < r.high)
            species = r.species;
    if (pick >= table.near_from) {
        species = near_species(w, table.near_radius);
        if (species != -1)
            out.level = 2;
    }
    if (species != -1 && (!w.lives(species) || w.signed_treaty(species)))
        species = -1;
    if (species != -1 && w.never_met && w.never_met(species))
        species = -1;
    out.species = species;
    return out;
}

encounter roll_encounter_by_number(const encounter_world& w) {
    encounter out;
    const bool hyperspeed = w.hyperspeed;
    if (w.random() % 4 != 0)
        return out;
    if (w.forced && *w.forced != 0) {
        out.species = *w.forced;
        *w.forced = 0;
        return out;
    }
    const int pick = w.random() % 0x3f;
    int species = -1;
    bool near = false;
    if (w.cluster == 1) {
        if (pick < 5) species = 2;
        else if (pick < 10) species = 3;
        if (pick >= 10 && pick < 16) species = 4;
        if (pick >= 16 && pick < 21) species = 5;
        if (pick >= 21 && pick < 26) species = 6;
        if (pick >= 26 && pick < 32) species = 7;
        near = pick >= 32;
    } else if (w.cluster == 2) {
        if (pick < 3) species = 8;
        if (pick >= 3 && pick < 7) species = 9;
        if (pick >= 7 && pick < 10) species = 10;
        if (pick >= 10 && pick < 13) species = 2;
        if (pick >= 13 && pick < 16) species = 3;
        if (pick >= 16 && pick < 19) species = 12;
        if (pick >= 22 && pick < 25) species = 15;
        if (pick >= 25 && pick < 28) species = 17;
        if (pick >= 28 && pick < 32) species = 18;
        if (hyperspeed && pick >= 32 && pick < 34) species = 14;
        near = pick >= (hyperspeed ? 34 : 32);
    } else if (w.cluster == 3 && hyperspeed) {
        // (Hyperspeed's third cluster: ranges of the pick, later ranges over earlier ones.)
        struct range { int low, high, species; };
        for (const range& r : {range{0, 2, 9}, {2, 6, 10}, {6, 11, 0x13}, {11, 14, 0xc}, {14, 17, 4},
                               {17, 19, 0xf}, {19, 22, 7}, {22, 24, 0x16}, {24, 25, 0x15}, {25, 26, 0x18},
                               {26, 30, 0x12}, {30, 32, 0x19}, {32, 34, 0xe}})
            if (pick >= r.low && pick < r.high)
                species = r.species;
        near = pick >= 34;
    } else if (w.cluster == 4 && hyperspeed) {
        struct range { int low, high, species; };
        if (pick >= 12)
            species = 0x1b;
        for (const range& r : {range{0, 2, 8}, {2, 4, 10}, {4, 8, 2}, {8, 9, 5}, {9, 12, 6}, {13, 19, 0x1c},
                               {19, 21, 0x16}, {21, 22, 0x11}, {22, 24, 0x18}, {24, 27, 0x19}, {27, 32, 0x1d}})
            if (pick >= r.low && pick < r.high)
                species = r.species;
        near = pick >= 32;
    } else {
        return out;
    }
    if (near) {
        species = near_species(w, w.cluster == 1 ? 0x3c : 0x96);
        if (species != -1)
            out.level = 2;
    }
    if (species != -1 && (!w.lives(species) || w.signed_treaty(species)))
        species = -1;
    if (species == 13)
        species = -1;
    if (hyperspeed && species == 0x1e)
        species = -1;
    out.species = species;
    return out;
}

bool species_attacks(int cluster, int species, const std::function<int(int, unsigned)>& standing,
                  const std::function<int()>& random) {
    const int p = species - 2;
    const auto signed8 = [&](int of, unsigned offset) { return static_cast<std::int8_t>(standing(of, offset)); };
    if (cluster == 1) {
        switch (p) {
        case 0:
            return signed8(2, 1) > 12 && (random() & 1) != 0;
        case 1:
            return signed8(3, 1) >= 19;
        case 3:
            return false;
        case 4:
            return (random() & 3) == 0;
        default:
            return true;
        }
    }
    if (cluster == 3 || cluster == 4) {
        const int of = 2 + std::max(p, 0); // (whose standing is asked)
        if (cluster == 3) {
            if (p < 2 || p > 23)
                return true;
            switch (p) {
            case 17: return signed8(of, 1) == 2;
            case 21: return false;
            case 10: case 13: case 20: return signed8(of, 1) >= (p == 10 ? 13 : p == 13 ? 4 : 7) && (random() & 1) != 0;
            case 19: case 23: return (random() & 1) != 0;
            case 22: return signed8(24, 13) != 0 && (random() & 1) != 0;
            case 7: case 8: return (random() & 3) == 0;
            default: return true;
            }
        }
        switch (p) {
        case 0: case 6: case 12: return signed8(of, 1) >= 13 && (random() & 1) != 0;
        case 4: case 8: return (random() & 3) != 0;
        case 20: return signed8(of, 1) >= 7 && (random() & 1) != 0;
        case 15: return signed8(of, 1) > 1;
        case 22: case 23: case 26: return (random() & 1) != 0;
        case 27: return signed8(of, 1) > 0x12;
        case 9: case 24: return true;
        case 3: case 21: case 25: return false;
        default: return true;
        }
    }
    if (p > 0x10 || p < 0)
        return (random() & 3) == 0;
    const int of = 2 + p;
    switch (p) {
    case 0: case 6: case 10: case 12:
        return signed8(of, 1) >= 13 && (random() & 1) != 0;
    case 1: case 11:
        return signed8(of, 1) >= 19;
    case 13:
        return signed8(15, 1) >= 4 && (random() & 1) != 0;
    case 15:
        return signed8(17, 1) >= 2;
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

} // namespace starspeed::games::common
