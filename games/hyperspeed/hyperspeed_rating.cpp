#include "games/hyperspeed/hyperspeed_rating.h"

namespace starspeed::games::hyperspeed {


namespace {
// A resource's worth: each unit gives `first` points, and the next one a point less, down to one.
int resource_points(int units, int first) {
    int total = 0, each = first;
    for (; units > 0; --units) {
        total += each;
        if (each > 1)
            --each;
    }
    return total;
}
} // namespace

int hyperspeed_rating(const hyperspeed_expedition& e) {
    int rating = 0;
    int divisor = 250;
    auto resources = [&](int first) {
        for (const auto r : e.resources)
            rating += resource_points(r, first);
    };
    switch (e.cluster) {
    case 1:
        resources(5);
        break;
    case 2: {
        int left = e.colony;
        if (left != 0) {
            --left;
            rating = 0x32;
        }
        if (left != 0) {
            rating += 0x14;
            --left;
        }
        rating += 10 * left;
        resources(10);
        break;
    }
    case 3:
        divisor = 1000;
        if (e.colony != 0)
            rating = 0x32;
        for (const bool prize : e.prizes)
            rating += prize ? 0x32 : 0;
        resources(5);
        break;
    case 4:
        divisor = 1000;
        rating += 0x1E * e.colony;
        resources(10);
        break;
    default:
        return 0;
    }
    for (std::size_t i = 0; i < e.weights.size(); ++i)
        rating +=
            (e.destroyed[i] ? e.weights[i].destroyed : 0) + (e.treaty[i] ? e.weights[i].treaty : 0);
    return static_cast<std::int16_t>(rating - e.score / divisor);
}

} // namespace starspeed::games::hyperspeed
