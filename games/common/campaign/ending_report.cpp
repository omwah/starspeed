#include "games/common/campaign/ending_report.h"

namespace starspeed::games::lightspeed {

namespace {
bool destroyed(const ending_state& s, int race) { return s.destroyed[static_cast<std::size_t>(race - 2)]; }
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

int expedition_rating(const ending_state& s) {
    int rating = 0;
    const auto treaty = [&](int index) { return s.signed_treaty[static_cast<std::size_t>(index)]; };
    if (s.cluster == 1) {
        for (const auto r : s.resources)
            rating += resource_points(r, 5);
        rating += 0x14 * count(destroyed(s, 4)) + 0x14 * count(destroyed(s, 7)) +
                  5 * count(destroyed(s, 3)) + 10 * count(destroyed(s, 6)) +
                  10 * count(destroyed(s, 2)) + 5 * count(destroyed(s, 5));
        rating += 0x19 * (count(treaty(0)) + count(treaty(3)) + count(treaty(1)));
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
        rating += 0x14 * (count(destroyed(s, 9)) + count(destroyed(s, 0xB)) + count(destroyed(s, 0x12)));
        rating += 10 * (count(destroyed(s, 10)) + count(destroyed(s, 2)) + count(destroyed(s, 0xC)) +
                        count(destroyed(s, 0xD)) + count(destroyed(s, 0xF)) + count(destroyed(s, 0x11)));
        rating += 5 * (count(destroyed(s, 8)) + count(destroyed(s, 3)) + count(destroyed(s, 0xE)));
        rating += 0x14 * (count(treaty(6)) + count(treaty(1)) + count(treaty(12)) + count(treaty(13)));
        rating += 0x28 * (count(treaty(0)) + count(treaty(11)));
        rating += 0x3C * (count(treaty(10)) + count(treaty(15)));
    } else {
        return 0;
    }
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

} // namespace starspeed::games::lightspeed
