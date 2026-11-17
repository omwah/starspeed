#include "games/lightspeed/travel.h"

#include <cmath>
#include <cstdint>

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

} // namespace starspeed::games::lightspeed
