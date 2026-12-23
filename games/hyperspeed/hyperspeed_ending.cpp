#include "games/hyperspeed/hyperspeed_ending.h"

#include "games/dos16/campaign/original_ending.h"

namespace starspeed::games::hyperspeed {

using namespace common;

namespace {
int sum_of(const hyperspeed_ending_state& s) {
    int sum = 0;
    for (const auto r : s.expedition.resources)
        sum = static_cast<std::int16_t>(sum + r);
    return sum;
}
bool gone(const hyperspeed_ending_state& s, int species) {
    return s.expedition.destroyed[static_cast<std::size_t>(species - 2)];
}
int n(bool b) { return b ? 1 : 0; }

// The program's pieces by their place in its run of strings.
enum : std::size_t {
    p_closing_title = 12, p_closing_continue = 14, p_closing_end = 15, p_closing_scene = 27,
    p_prompt = 14, p_none_destroyed = 16, p_destroyed_comma, p_destroyed_and, p_destroyed_end,
    p_plural_y, p_plural_ies, p_none_signed, p_signed_comma, p_signed_and, p_signed_end
};
// ... and the file's strings by number.
enum : std::size_t {
    f_accumulated = 28, f_quantities, f_radioactives, f_organics, f_water, f_metal, f_thus,
    f_destroyed, f_species, f_comprising, f_signed, f_treat, f_friendly, f_to_wit, f_in_the_end,
    f_cluster, f_for_colony, f_took, f_complete, f_during, f_percent, f_outcome = 49,
    f_cluster_names = 54, f_resource_verdicts = 59, f_danger_verdicts = 62, f_narration = 66
};
} // namespace

int hyperspeed_ending_variant(const hyperspeed_ending_state& s) {
    const int rating = static_cast<std::int16_t>(hyperspeed_rating(s.expedition));
    switch (s.expedition.cluster) {
    case 1: return rating < 0x60 ? 0 : 1;
    case 2: return rating < 0x15F ? 0 : rating >= 0x191 ? 2 : 1;
    case 3: return rating < 0xFB ? 0 : rating > 400 ? 2 : 1;
    case 4: return rating < 0x12D ? 0 : rating >= 0x227 ? 2 : 1;
    default: return 0;
    }
}

int hyperspeed_resource_verdict(const hyperspeed_ending_state& s) {
    const int sum = sum_of(s);
    switch (s.expedition.cluster) {
    case 1: return sum > 0x19 ? 2 : sum > 0x15 ? 1 : 0;
    case 2: return sum > 0x32 ? 2 : sum > 0x2D ? 1 : 0;
    case 3: return sum > 5 ? 2 : sum > 0 ? 1 : 0;
    case 4: return sum > 0x14 ? 2 : sum > 0x10 ? 1 : 0;
    default: return 0;
    }
}

int hyperspeed_danger_verdict(const hyperspeed_ending_state& s) {
    int score = 0;
    for (std::size_t i = 0; i < 29; ++i)
        if (s.expedition.treaty[i] && s.in_cluster[i])
            --score;
    switch (s.expedition.cluster) {
    case 1:
        score += 3 - n(gone(s, 7)) - n(gone(s, 4)) - n(gone(s, 2));
        return score < -1 ? 2 : score < 1 ? 1 : 0;
    case 2:
        score += 5 - n(gone(s, 2)) - n(gone(s, 9)) - n(gone(s, 11)) - n(gone(s, 12)) - n(gone(s, 18));
        return score < -2 ? 2 : score < 2 ? 1 : 0;
    case 3:
        score += 8 - n(gone(s, 4)) - n(gone(s, 7)) - n(gone(s, 9)) - n(gone(s, 10)) - n(gone(s, 11)) -
                 n(gone(s, 12)) - n(gone(s, 18)) - n(gone(s, 25));
        return score < 3 ? 2 : score < 6 ? 1 : 0;
    case 4:
        score += 6 - n(gone(s, 10)) - n(gone(s, 2)) - n(gone(s, 24)) - n(gone(s, 25)) - n(gone(s, 26)) -
                 n(gone(s, 28)) + n(!gone(s, 29) && !gone(s, 30));
        return score < 0 ? 2 : score < 4 ? 1 : 0;
    default: return 0;
    }
}

int hyperspeed_colonists_lost(const hyperspeed_ending_state& s, int random) {
    std::int32_t remaining = s.expedition.score / 4, allowance, step;
    switch (s.expedition.cluster) {
    case 1: allowance = 1900, step = 100; break;
    case 2: allowance = 4000, step = 200; break;
    default: allowance = 10000, step = 200; break;
    }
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
    if (total != 0)
        lost = total + static_cast<std::int16_t>(random) % 10;
    lost /= 1000;
    return lost > 0x60 ? 0x60 : static_cast<std::uint16_t>(lost);
}

ending_outcome hyperspeed_outcome(const hyperspeed_ending_state& s, int random) {
    return {hyperspeed_rating(s.expedition), hyperspeed_ending_variant(s),
            hyperspeed_resource_verdict(s), hyperspeed_danger_verdict(s),
            hyperspeed_colonists_lost(s, random)};
}

ending_page make_hyperspeed_ending_page(const hyperspeed_ending_state& st,
                                        const hyperspeed_ending_words& w,
                                        const ending_outcome& outcome) {
    const auto& f = w.file;
    const auto& p = w.program;
    const auto& e = st.expedition;
    auto list = [&](const std::vector<std::size_t>& which, const std::string& comma,
                    const std::string& and_, const std::string& end) {
        std::string out;
        const int count = static_cast<int>(which.size());
        for (int k = 0; k < count; ++k) {
            out += f[which[static_cast<std::size_t>(k)]];
            if (k < count - 2)
                out += comma;
            if (k == count - 2)
                out += and_;
            if (k == count - 1)
                out += end;
        }
        return out;
    };
    auto here = [&](std::size_t i) { return st.in_cluster[i]; };
    ending_page page;
    page.prompt = p[p_prompt];
    page.narration = f[f_narration];
    const auto& r = e.resources;
    page.paragraphs.push_back(f[f_accumulated] + std::to_string(sum_of(st)) + f[f_quantities] +
                              std::to_string(r[0]) + f[f_radioactives] + std::to_string(r[2]) +
                              f[f_organics] + std::to_string(r[1]) + f[f_water] +
                              std::to_string(r[3]) + f[f_metal] + f[f_thus] +
                              f[f_resource_verdicts + static_cast<std::size_t>(outcome.resources)]);

    // The species lost: the program counts the last two of the list's species together (the twenty-ninth
    // and thirtieth), and names the twenty-ninth alone.
    std::vector<std::size_t> lost_species, named_lost;
    for (std::size_t i = 0; i < 28; ++i) {
        const bool down = i == 27 ? e.destroyed[27] && e.destroyed[28] : e.destroyed[i];
        if (down && here(i))
            lost_species.push_back(i);
        if (e.destroyed[i] && here(i))
            named_lost.push_back(i);
    }
    std::vector<std::size_t> friends;
    for (std::size_t i = 0; i < 29; ++i)
        if (e.treaty[i] && here(i))
            friends.push_back(i);
    std::string second = f[f_destroyed] + std::to_string(lost_species.size()) + f[f_species];
    if (lost_species.empty())
        second += p[p_none_destroyed];
    else
        second += f[f_comprising] + list(named_lost, p[p_destroyed_comma], p[p_destroyed_and], p[p_destroyed_end]);
    second += f[f_signed] + std::to_string(friends.size()) + f[f_treat] +
              (friends.size() == 1 ? p[p_plural_y] : p[p_plural_ies]) + f[f_friendly];
    if (friends.empty())
        second += p[p_none_signed];
    else
        second += f[f_to_wit] + list(friends, p[p_signed_comma], p[p_signed_and], p[p_signed_end]);
    const auto cluster = static_cast<std::size_t>(e.cluster);
    second += f[f_in_the_end] + f[f_cluster_names + cluster] + f[f_cluster] +
              f[f_danger_verdicts + static_cast<std::size_t>(outcome.danger)] + f[f_for_colony];
    page.paragraphs.push_back(second);

    const std::array<std::string, 11> time_words{p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10]};
    ending_state plain;
    plain.cluster = e.cluster;
    plain.score = e.score;
    std::string third = f[f_took] + expedition_time(plain, time_words) + f[f_complete];
    if (const int lost = outcome.colonists_lost; lost != 0)
        third += f[f_during] + std::to_string(lost) + f[f_percent];
    page.paragraphs.push_back(third);

    const auto v = static_cast<std::size_t>(outcome.variant);
    page.paragraphs.push_back(f[f_outcome + v * 2] + f[f_cluster_names + cluster] + f[f_outcome + 1 + v * 2]);
    page.closing_title = p[p_closing_title];
    // (The highest outcome has more to show, and its line says so.)
    page.closing_line = p[v == 2 ? p_closing_continue : p_closing_end];
    if (v == 2)
        page.closing_scene = p[p_closing_scene];
    return page;
}

} // namespace starspeed::games::hyperspeed
