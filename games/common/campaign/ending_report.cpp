#include "games/common/campaign/ending_report.h"

#include "games/common/campaign/ending_reckoner.h"

#include <algorithm>
#include <cstddef>
#include <memory>

namespace starspeed::games::common {

namespace {
/// Whether the species `species` is gone: one the record does not reach keeps no system.
bool destroyed(const expedition_record& r, int species) {
    const auto at = static_cast<std::size_t>(species - 2);
    return at >= r.species.size() || r.species[at].destroyed;
}
int count(bool b) { return b ? 1 : 0; }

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

/// The default ending rules' reckoning for a game of its own species: the record holds the
/// species numbered from 2 to the highest the game has.
class own_species_reckoner final : public ending_reckoner {
public:
    std::size_t species_count(int highest) const override {
        return static_cast<std::size_t>(std::max(highest, 1) - 1);
    }
    ending_outcome outcome(const expedition_record& r, int random) const override {
        return outcome_of(r, random);
    }
    int rating(const expedition_record& r) const override { return expedition_rating(r); }
    std::optional<ending_page> page(const expedition_record&, const ending_words&,
                                    const ending_outcome&) const override {
        return std::nullopt;
    }
};
} // namespace

ending_outcome outcome_of(const expedition_record& r, int random) {
    return {expedition_rating(r), ending_variant(r), resource_verdict(r), danger_verdict(r),
            colonists_lost(r, random)};
}

int expedition_rating(const expedition_record& r) {
    int rating = 0;
    if (r.cluster == 1) {
        for (const auto held : r.resources)
            rating += resource_points(held, 5);
    } else if (r.cluster == 2) {
        int left = r.colony;
        if (left != 0) {
            --left;
            rating = 0x32;
        }
        if (left != 0) {
            rating += 0x14;
            --left;
        }
        rating += 10 * left;
        for (const auto held : r.resources)
            rating += resource_points(held, 10);
    } else {
        return 0;
    }
    for (const auto& s : r.species)
        rating +=
            s.weights.destroyed * count(s.destroyed) + s.weights.treaty * count(s.signed_treaty);
    return static_cast<std::int16_t>(rating - static_cast<std::int16_t>(r.score / 250));
}

int ending_variant(const expedition_record& r) {
    const int rating = static_cast<std::int16_t>(expedition_rating(r));
    if (r.cluster == 1)
        return rating > 0x5F ? 1 : 0;
    if (r.cluster == 2 && rating > 0x15E)
        return rating < 0x191 ? 1 : 2;
    return 0;
}

int resource_verdict(const expedition_record& r) {
    int sum = 0;
    for (const auto held : r.resources)
        sum = static_cast<std::int16_t>(sum + held);
    if (r.cluster == 1)
        return sum > 0x19 ? 2 : sum > 0x15 ? 1 : 0;
    if (r.cluster == 2)
        return sum > 0x32 ? 2 : sum > 0x2D ? 1 : 0;
    return 0;
}

int danger_verdict(const expedition_record& r) {
    int score = 0;
    for (const auto& s : r.species)
        if (s.signed_treaty && s.in_cluster)
            --score;
    if (r.cluster == 1) {
        score += 3 - count(destroyed(r, 7)) - count(destroyed(r, 4)) - count(destroyed(r, 2));
        return score < -1 ? 2 : score < 1 ? 1 : 0;
    }
    if (r.cluster == 2) {
        score += count(!destroyed(r, 0xB)) - count(destroyed(r, 9)) + count(!destroyed(r, 2)) -
                 count(destroyed(r, 0xC)) + 3 - count(destroyed(r, 0x12));
        return score < -2 ? 2 : score < 2 ? 1 : 0;
    }
    return 0;
}

int colonists_lost(const expedition_record& r, int random) {
    std::int32_t remaining = r.score / 4, allowance, step;
    if (r.cluster == 1)
        allowance = 1900, step = 100;
    else if (r.cluster == 2)
        allowance = 4000, step = 200;
    else
        return 0;
    remaining -= allowance;
    std::int32_t total = 0;
    for (int k = 0; k < 3; ++k) {
        if (remaining > 0) {
            total += (step < remaining ? step : remaining) * (1 << k);
            remaining -= step;
        }
    }
    if (remaining > 0)
        total += remaining * 8;
    std::int32_t lost = 0;
    if (total != 0) {
        lost = total + static_cast<std::int16_t>(random) % 10;
    }
    lost /= 1000;
    return lost > 0x60 ? 0x60 : static_cast<std::uint16_t>(lost);
}

std::unique_ptr<ending_reckoner> make_own_species_reckoner() {
    return std::make_unique<own_species_reckoner>();
}

const ending_reckoner& own_species_reckoning() {
    static const own_species_reckoner reckoner;
    return reckoner;
}

} // namespace starspeed::games::common
