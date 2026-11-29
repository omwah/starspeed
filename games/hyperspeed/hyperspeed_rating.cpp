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
    auto gone = [&](int species) { return e.destroyed[static_cast<std::size_t>(species - 2)] ? 1 : 0; };
    auto signed_ = [&](int index) { return e.treaty[static_cast<std::size_t>(index)] ? 1 : 0; };
    int rating = 0;
    int divisor = 250;
    auto resources = [&](int first) {
        for (const auto r : e.resources)
            rating += resource_points(r, first);
    };
    switch (e.cluster) {
    case 1:
        resources(5);
        rating += 0x14 * (gone(4) + gone(7)) + 5 * (gone(3) + gone(5)) + 10 * (gone(6) + gone(2));
        rating += 0x19 * (signed_(0) + signed_(3) + signed_(1));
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
        rating += 0x14 * (gone(9) + gone(0xB) + gone(0x12));
        rating += 10 * (gone(10) + gone(2) + gone(0xC) + gone(0xD) + gone(0xF) + gone(0x11));
        rating += 5 * (gone(8) + gone(3) + gone(0xE));
        rating += 0x14 * (signed_(6) + signed_(1) + signed_(12) + signed_(13));
        rating += 0x28 * (signed_(0) + signed_(11));
        rating += 0x3C * (signed_(10) + signed_(15));
        break;
    }
    case 3:
        divisor = 1000;
        if (e.colony != 0)
            rating = 0x32;
        for (const bool prize : e.prizes)
            rating += prize ? 0x32 : 0;
        resources(5);
        rating += 0x14 * (gone(9) + gone(0xB) + gone(0x13) + gone(4) + gone(7) + gone(0x12) + gone(0x19));
        rating += 10 * (gone(10) + gone(0xC) + gone(0xF) + gone(0x16) + gone(0x18));
        rating += 5 * (gone(0x17) + gone(0x15));
        rating += 0x14 * signed_(23) + 0x28 * (signed_(13) + signed_(20)) + 0x3C * signed_(10);
        break;
    case 4:
        divisor = 1000;
        rating += 0x1E * e.colony;
        resources(10);
        rating += 0x32 * (gone(0x1E) + gone(0x1D));
        rating += 0x1E * (gone(0x1A) + gone(0x1C));
        rating += 0x14 * (gone(0x18) + gone(0x19));
        rating += 10 * (gone(10) + gone(2) + gone(6) + gone(0x17) + gone(0x11));
        rating += 5 * (gone(8) + gone(5) + gone(0xE) + gone(0x1B) + gone(0x16));
        rating += 10 * (signed_(23) + signed_(6) + signed_(3) + signed_(12) + signed_(25) + signed_(20));
        rating += 0x14 * (signed_(0) + signed_(15));
        break;
    default:
        return 0;
    }
    return static_cast<std::int16_t>(rating - e.score / divisor);
}

} // namespace starspeed::games::hyperspeed
