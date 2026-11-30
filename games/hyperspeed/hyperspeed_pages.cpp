#include "games/hyperspeed/hyperspeed_pages.h"

#include "games/common/campaign/ending_report.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/species_ratings.h"
#include "games/common/world/species_ids.h"
#include "games/common/world/world_fields.h"
#include "games/hyperspeed/hyperspeed_rating.h"

namespace starspeed::games::hyperspeed {

using namespace common;

hyperspeed_ending_state ending_state_of_world(const campaign& g) {
    hyperspeed_ending_state out;
    auto& e = out.expedition;
    e.cluster = g.current_cluster();
    e.weights = rating_weights_of<second_game_aliens>(g.data().species_list, e.cluster);
    std::array<int, second_game_aliens> systems_left{};
    for (const auto s : g.world().view<star_system_info>()) {
        const auto& info = g.world().get<star_system_info>(s);
        if (g.data().traits(info.species) &&
            static_cast<std::size_t>(info.species - 2) < systems_left.size() &&
            info.trailer[3] == 0)
            ++systems_left[static_cast<std::size_t>(info.species - 2)];
    }
    const variables* vars = nullptr;
    for (const auto p : g.world().view<variables>())
        vars = &g.world().get<variables>(p);
    auto record_byte = [&](unsigned offset) { return vars && vars->get(state_field(offset)) != 0; };
    if (vars)
        e.score = static_cast<std::int32_t>(vars->get("score.total"));
    for (const auto p : g.world().view<trade::ship_cargo>())
        for (std::size_t r = 0; r < 4; ++r)
            e.resources[r] = g.world().get<trade::ship_cargo>(p).goods.resources[r];
    for (const auto s : g.world().view<system_deposits>())
        for (const auto slot : g.world().get<system_deposits>(s).slots)
            if (slot == 0x14)
                ++e.colony;
    for (std::size_t r = 0; r < 29; ++r) {
        e.destroyed[r] = systems_left[r] == 0;
        e.treaty[r] = record_byte(static_cast<unsigned>(r * 29 + 8));
        const std::size_t at = r * 5 + static_cast<std::size_t>(g.current_cluster());
        out.in_cluster[r] = g.ending_presence().size() <= at || g.ending_presence()[at] != 0;
    }
    for (std::size_t k = 0; k < 5; ++k)
        e.prizes[k] = record_byte(0x217 + static_cast<unsigned>(k));
    return out;
}

std::unique_ptr<ui::screen> ending_screen_for(campaign& g, const hyperspeed_ending_state& state,
                                              const ending_outcome& outcome) {
    auto strings_file = g.files().read("ending.bin");
    if (!strings_file)
        return nullptr;
    hyperspeed_ending_words words;
    words.file =
        parse_ending_strings(std::vector<std::uint8_t>(strings_file->begin(), strings_file->end()));
    words.program = g.ending_program_words();
    if (!words.complete())
        return nullptr;
    return g.make_ending_screen(make_hyperspeed_ending_page(state, words, outcome),
                                outcome.variant);
}

std::unique_ptr<ui::screen> status_page_for(campaign& g) {
    auto a = g.status_assets();
    if (!a)
        return nullptr;
    // Hyperspeed's page: 29 species (those that live in the cluster), the trade permit and the
    // trajans among what is carried, and the performance set against the cluster's own best.
    hyperspeed_expedition e;
    e.cluster = g.current_cluster();
    e.weights = rating_weights_of<second_game_aliens>(g.data().species_list, e.cluster);
    std::array<int, second_game_aliens> systems_left{};
    for (const auto s : g.world().view<star_system_info>()) {
        const auto& info = g.world().get<star_system_info>(s);
        if (g.data().traits(info.species) &&
            static_cast<std::size_t>(info.species - 2) < systems_left.size() &&
            info.trailer[3] == 0)
            ++systems_left[static_cast<std::size_t>(info.species - 2)];
    }
    screens::status_screen::data d;
    const variables* vars = nullptr;
    for (const auto p : g.world().view<variables>())
        vars = &g.world().get<variables>(p);
    auto record_byte = [&](unsigned offset) { return vars && vars->get(state_field(offset)) != 0; };
    if (vars)
        e.score = static_cast<std::int32_t>(vars->get("score.total"));
    for (const auto p : g.world().view<trade::ship_cargo>()) {
        for (std::size_t r = 0; r < 4; ++r)
            e.resources[r] = g.world().get<trade::ship_cargo>(p).goods.resources[r];
    }
    for (const auto s : g.world().view<system_deposits>())
        for (const auto slot : g.world().get<system_deposits>(s).slots)
            if (slot == 0x14)
                ++e.colony;
    for (std::size_t r = 0; r < 29; ++r) {
        e.destroyed[r] = systems_left[r] == 0;
        e.treaty[r] = record_byte(static_cast<unsigned>(r * 29 + 8));
        // (Which species live in the cluster is a table of the program: a byte for each of the
        // clusters.)
        const std::size_t at = r * 5 + static_cast<std::size_t>(g.current_cluster());
        if (g.ending_presence().size() > at && g.ending_presence()[at] == 0)
            continue;
        if (e.treaty[r])
            d.treaties.push_back(screens::species_name(g.strings(), static_cast<int>(r) + 2));
        if (e.destroyed[r])
            d.eliminated.push_back(screens::species_name(g.strings(), static_cast<int>(r) + 2));
    }
    for (std::size_t k = 0; k < 5; ++k)
        e.prizes[k] = record_byte(0x217 + static_cast<unsigned>(k));
    const auto cluster = static_cast<std::size_t>(g.current_cluster());
    d.goal = g.resource_goal();
    d.found = {e.resources[0], e.resources[1], e.resources[2], e.resources[3]};
    d.colonies = e.colony;
    d.two_columns = true;
    d.time = e.score;
    d.pods = survey::starting_pods;
    for (const auto p : g.world().view<survey::mining_hold>())
        d.pods = g.world().get<survey::mining_hold>(p).pods;
    if (record_byte(0xF6))
        d.carried.push_back(g.status_words()[16]);
    if (record_byte(0x2FF))
        d.carried.push_back(g.status_words()[20]);
    if (record_byte(0x26E))
        d.carried.push_back(g.status_words()[21]);
    const int divisor = cluster < g.status_divisors().size() ? g.status_divisors()[cluster] : 1;
    d.rating = std::max(0, hyperspeed_rating(e) * 100 / (divisor != 0 ? divisor : 1));
    g.congratulate_if_met(d);
    auto page =
        std::make_unique<screens::status_screen>(std::move(*a), std::move(d), g.instruments());
    page->draw_from(g.chance());
    return page;
}

} // namespace starspeed::games::hyperspeed
