#include "games/dos16/campaign/original_ending.h"

#include <cstddef>
#include <vector>

namespace starspeed::games::common {

namespace {
// The strings of the data file, by number.
enum : std::size_t {
    accumulated = 17, resources_in, radioactives, organics, water, metal, thus, expedition,
    hostile_species, comprising, signed_, treaties, to_wit, in_the_end, star_cluster, for_colony,
    took, to_complete, percent_died, outcome_first = 36, cluster_first = 42, verdicts_first = 44,
    danger_first = 47, friendly_aliens = 50, during_that_time = 51
};
// ... and the program's pieces.
enum : std::size_t {
    year, years_s, year_comma, year_space, month, months_s, month_comma, month_space, day, days_s,
    day_space, full_stop, comma, and_, list_end, plural_y, plural_ies, none_signed_end, signed_comma,
    signed_and, signed_end, prompt
};

bool destroyed(const ending_state& s, int species) { return s.destroyed[static_cast<std::size_t>(species - 2)]; }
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
} // namespace

ending_outcome outcome_of(const ending_state& s, int random) {
    return {expedition_rating(s), ending_variant(s), resource_verdict(s), danger_verdict(s),
            colonists_lost(s, random)};
}

int expedition_rating(const ending_state& s) {
    int rating = 0;
    if (s.cluster == 1) {
        for (const auto r : s.resources)
            rating += resource_points(r, 5);
    } else if (s.cluster == 2) {
        int left = s.colony;
        if (left != 0) {
            --left;
            rating = 0x32;
        }
        if (left != 0) {
            rating += 0x14;
            --left;
        }
        rating += 10 * left;
        for (const auto r : s.resources)
            rating += resource_points(r, 10);
    } else {
        return 0;
    }
    for (std::size_t i = 0; i < s.weights.size(); ++i)
        rating += s.weights[i].destroyed * count(s.destroyed[i]) +
                  s.weights[i].treaty * count(s.signed_treaty[i]);
    return static_cast<std::int16_t>(rating - static_cast<std::int16_t>(s.score / 250));
}

int ending_variant(const ending_state& s) {
    const int rating = static_cast<std::int16_t>(expedition_rating(s));
    if (s.cluster == 1)
        return rating > 0x5F ? 1 : 0;
    if (s.cluster == 2 && rating > 0x15E)
        return rating < 0x191 ? 1 : 2;
    return 0;
}

int resource_verdict(const ending_state& s) {
    int sum = 0;
    for (const auto r : s.resources)
        sum = static_cast<std::int16_t>(sum + r);
    if (s.cluster == 1)
        return sum > 0x19 ? 2 : sum > 0x15 ? 1 : 0;
    if (s.cluster == 2)
        return sum > 0x32 ? 2 : sum > 0x2D ? 1 : 0;
    return 0;
}

int danger_verdict(const ending_state& s) {
    int score = 0;
    for (std::size_t i = 0; i < 17; ++i)
        if (s.signed_treaty[i] && s.in_cluster[i])
            --score;
    if (s.cluster == 1) {
        score += 3 - count(destroyed(s, 7)) - count(destroyed(s, 4)) - count(destroyed(s, 2));
        return score < -1 ? 2 : score < 1 ? 1 : 0;
    }
    if (s.cluster == 2) {
        score += count(!destroyed(s, 0xB)) - count(destroyed(s, 9)) + count(!destroyed(s, 2)) -
                 count(destroyed(s, 0xC)) + 3 - count(destroyed(s, 0x12));
        return score < -2 ? 2 : score < 2 ? 1 : 0;
    }
    return 0;
}

int colonists_lost(const ending_state& s, int random) {
    std::int32_t remaining = s.score / 4, allowance, step;
    if (s.cluster == 1)
        allowance = 1900, step = 100;
    else if (s.cluster == 2)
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

std::string expedition_time(const ending_state& s, const std::array<std::string, 11>& words) {
    const std::int32_t days_all = s.score / 4;
    const std::int32_t months_all = days_all / 30;
    const std::int32_t years = months_all / 12;
    const std::int32_t months = months_all - 12 * years;
    const std::int32_t days = days_all - 30 * months_all;
    std::string out;
    if (years != 0) {
        out += std::to_string(years) + words[0];
        if (years > 1)
            out += words[1];
        out += (months == 0 && days == 0) ? words[3] : words[2];
    }
    if (months != 0) {
        out += std::to_string(months) + words[4];
        if (months > 1)
            out += words[5];
        out += days == 0 ? words[7] : words[6];
    }
    if (days != 0) {
        out += std::to_string(days) + words[8];
        if (days > 1)
            out += words[9];
        out += words[10];
    }
    return out;
}

ending_page make_ending_page(const ending_state& st, const ending_words& w,
                             const ending_outcome& outcome) {
    const auto& f = w.file;
    const auto& p = w.program;
    const std::array<std::string, 11> time_words{p[year], p[years_s], p[year_comma], p[year_space],
                                                 p[month], p[months_s], p[month_comma], p[month_space],
                                                 p[day], p[days_s], p[day_space]};
    auto here = [&](std::size_t i) { return st.in_cluster[i]; };
    // A list of species names: "A, B and C. ".
    auto names = [&](auto wanted) {
        std::vector<std::size_t> which;
        for (std::size_t i = 0; i < 17; ++i)
            if (wanted(i))
                which.push_back(i);
        return which;
    };
    auto list = [&](const std::vector<std::size_t>& which, const std::string& comma_s,
                    const std::string& and_s, const std::string& end_s) {
        std::string out;
        const int n = static_cast<int>(which.size());
        for (int k = 0; k < n; ++k) {
            out += f[which[static_cast<std::size_t>(k)]];
            if (k < n - 2)
                out += comma_s;
            if (k == n - 2)
                out += and_s;
            if (k == n - 1)
                out += end_s;
        }
        return out;
    };
    ending_page page;
    page.prompt = p[prompt];
    int resources = 0;
    for (const auto r : st.resources)
        resources = static_cast<std::int16_t>(resources + r);
    page.paragraphs.push_back(
        f[accumulated] + std::to_string(resources) + f[resources_in] +
        std::to_string(st.resources[0]) + f[radioactives] + std::to_string(st.resources[2]) +
        f[organics] + std::to_string(st.resources[1]) + f[water] + std::to_string(st.resources[3]) +
        f[metal] + f[thus] + f[verdicts_first + static_cast<std::size_t>(outcome.resources)]);

    const auto lost_species = names([&](std::size_t i) { return st.destroyed[i] && here(i); });
    const auto friends = names([&](std::size_t i) { return st.signed_treaty[i] && here(i); });
    std::string second = f[expedition] + std::to_string(lost_species.size()) + f[hostile_species];
    if (lost_species.empty())
        second += p[full_stop];
    else
        second += f[comprising] + list(lost_species, p[comma], p[and_], p[list_end]);
    second += f[signed_] + std::to_string(friends.size()) + f[treaties] +
              (friends.size() == 1 ? p[plural_y] : p[plural_ies]) + f[friendly_aliens];
    if (friends.empty())
        second += p[none_signed_end];
    else
        second += f[to_wit] + list(friends, p[signed_comma], p[signed_and], p[signed_end]);
    second += f[in_the_end] + f[cluster_first - 1 + static_cast<std::size_t>(st.cluster)] +
              f[star_cluster] + f[danger_first + static_cast<std::size_t>(outcome.danger)] +
              f[for_colony];
    page.paragraphs.push_back(second);

    std::string third = f[took] + expedition_time(st, time_words) + f[to_complete];
    if (const int lost = outcome.colonists_lost; lost != 0)
        third += f[during_that_time] + std::to_string(lost) + f[percent_died];
    page.paragraphs.push_back(third);

    const auto v = static_cast<std::size_t>(outcome.variant);
    page.paragraphs.push_back(f[outcome_first + v * 2] + f[cluster_first - 1 + static_cast<std::size_t>(st.cluster)] +
                              f[outcome_first + 1 + v * 2]);
    return page;
}

ending_state ending_state_of(const expedition_record& r) {
    ending_state state;
    state.cluster = r.cluster;
    state.resources = r.resources;
    state.colony = r.colony;
    state.score = r.score;
    for (std::size_t i = 0; i < first_game_aliens && i < r.species.size(); ++i) {
        state.destroyed[i] = r.species[i].destroyed;
        state.signed_treaty[i] = r.species[i].signed_treaty;
        state.in_cluster[i] = r.species[i].in_cluster;
        state.weights[i] = r.species[i].weights;
    }
    return state;
}

namespace {
/// The default ending rules' reckoning for an original game: the first game's record of its 17
/// aliens, whatever species the game's data has.
class original_ending_reckoner final : public ending_reckoner {
public:
    std::size_t species_count(int) const override { return first_game_aliens; }
    ending_outcome outcome(const expedition_record& r, int random) const override {
        return outcome_of(ending_state_of(r), random);
    }
    int rating(const expedition_record& r) const override {
        return expedition_rating(ending_state_of(r));
    }
    std::optional<ending_page> page(const expedition_record& r, const ending_words& words,
                                    const ending_outcome& outcome) const override {
        return make_ending_page(ending_state_of(r), words, outcome);
    }
};
} // namespace

std::unique_ptr<ending_reckoner> make_original_ending_reckoner() {
    return std::make_unique<original_ending_reckoner>();
}

} // namespace starspeed::games::common
