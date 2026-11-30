#include "games/common/campaign/ending_text.h"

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
} // namespace

std::vector<std::string> parse_ending_strings(const std::vector<std::uint8_t>& file) {
    auto word = [&](std::size_t at) { return static_cast<std::size_t>(file[at] | file[at + 1] << 8); };
    std::vector<std::string> out;
    if (file.size() < 4)
        return out;
    const std::size_t n = word(0), text = 2 + 2 * n + 2;
    if (text > file.size())
        return out;
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t at = text + word(2 + 2 * i);
        std::string s;
        while (at < file.size() && file[at] != 0)
            s.push_back(static_cast<char>(file[at++]));
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<std::string> split_strings(const std::vector<std::uint8_t>& bytes) {
    std::vector<std::string> out;
    std::string s;
    for (const auto b : bytes) {
        if (b == 0) {
            out.push_back(std::move(s));
            s.clear();
        } else {
            s.push_back(static_cast<char>(b));
        }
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

} // namespace starspeed::games::common
