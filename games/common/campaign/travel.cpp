#include "games/common/campaign/travel.h"

#include "games/common/flight/flight_math.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace starspeed::games::common {

namespace {
constexpr int nobody = -1; // (no one is met)
} // namespace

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

std::vector<int> even_journey_legs(int distance, int leg_length) {
    const int count = std::max(1, (distance + leg_length - 1) / leg_length);
    std::vector<int> legs;
    int left = distance;
    for (int i = 0; i < count; ++i) {
        const int length = left / (count - i);
        legs.push_back(length);
        left -= length;
    }
    return legs;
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
int near_species(const encounter_world& w, int radius, int looked_at) {
    int best = 0x7fff, found = 0;
    // (Only the first systems of the file are looked at: nineteen, as the original does, unless the
    // game's table says another number.)
    int looked = 0;
    for (const auto& s : w.systems) {
        if (looked++ >= looked_at)
            break;
        using fm = flight::flight_math;
        const std::int16_t dy = static_cast<std::int16_t>(s.y - w.position[1]);
        const std::int16_t dz = static_cast<std::int16_t>(s.z - w.position[2]);
        const std::uint16_t yz = fm::distance(dy, dz);
        const auto d = static_cast<std::int16_t>(
            fm::distance(static_cast<std::int16_t>(s.x - w.position[0]), static_cast<std::int16_t>(yz)));
        if (d <= best && is_alien(s.species)) {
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
    if (w.met ? !*w.met
              : (table.meet_percent > 0 ? w.random() % 100 >= table.meet_percent : w.random() % table.meet_one_in != 0))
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
    const attack_rule* when = nullptr;
    if (table.default_species && pick >= table.default_species->from)
        species = table.default_species->species;
    for (const auto& r : table.ranges)
        if (pick >= r.low && pick < r.high) {
            species = r.species;
            when = r.when ? &*r.when : nullptr;
        }
    // (A range's own rule: a standing that is too low, or a chance that fails, meets no one.)
    if (when && w.standing && !species_attacks(*when, species, w.standing, w.random))
        species = -1;
    if (pick >= table.near_from) {
        species = near_species(w, table.near_radius, table.systems_looked_at);
        if (species != nobody)
            out.level = 2;
    }
    if (species != nobody && (!w.lives(species) || w.signed_treaty(species)))
        species = -1;
    if (species != nobody && w.never_met && w.never_met(species))
        species = -1;
    out.species = species;
    return out;
}

bool species_attacks(const attack_rule& rule, int species, const std::function<int(int, unsigned)>& standing,
                     const std::function<int()>& random) {
    switch (rule.what) {
    case attack_rule::kind::always:
        return true;
    case attack_rule::kind::never:
        return false;
    case attack_rule::kind::standing: {
        const int raw = standing(species, rule.offset);
        const int byte = rule.whole_values ? raw : static_cast<std::int8_t>(raw);
        bool passes = false;
        switch (rule.test) {
        case attack_rule::compare::at_least: passes = byte >= rule.value; break;
        case attack_rule::compare::above: passes = byte > rule.value; break;
        case attack_rule::compare::equals: passes = byte == rule.value; break;
        case attack_rule::compare::not_equals: passes = byte != rule.value; break;
        }
        if (!passes)
            return false;
        break;
    }
    case attack_rule::kind::chance:
        break;
    }
    if (rule.chance.percent > 0)
        return random() % 100 < rule.chance.percent;
    if (rule.chance.mask == 0)
        return true;
    const int left = random() & rule.chance.mask;
    return std::find(rule.chance.accept.begin(), rule.chance.accept.end(), left) != rule.chance.accept.end();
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
