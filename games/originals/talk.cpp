#include "games/originals/talk.h"

#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/campaign/talk_events.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/screens/screens.h"
#include "games/common/world/components.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <string_view>

namespace starspeed::games::originals {

namespace {

using common::campaign_view_adapter;

/// The systems as a conversation sees them.
std::vector<dialog::seen_system> seen_by_talk(hooks::campaign_view& view) {
    std::vector<dialog::seen_system> seen;
    for (const auto e : view.systems()) {
        const auto& s = view.world().get<star_system_info>(e);
        seen.push_back({s.species, s.trailer[3] == 0, s.trailer[5]});
    }
    return seen;
}

/// How many worlds of the species have not been taken.
int live_in(entt::registry& world, int species) {
    int n = 0;
    for (const auto e : world.view<star_system_info>()) {
        const auto& s = world.get<star_system_info>(e);
        n += s.species == species && s.trailer[3] == 0;
    }
    return n;
}

std::string word(const std::vector<std::string>& words, std::size_t i) {
    return i < words.size() ? words[i] : std::string();
}

common::founded_system founded_from(const supply::system_naming& naming) {
    common::founded_system out;
    if (!naming.name.empty())
        out.name = naming.name;
    if (naming.mark)
        out.header_byte = *naming.mark;
    return out;
}

/// The Athdalde speak of a species: the species of a world not taken, chosen at random (never the
/// species numbered 0, 1, 3, 9, 11, 13, 16 and 18), kept as the species' number less two.
void pick_named_species(hooks::campaign_view& view, hooks::variable_map& vars) {
    const auto in_file_order = view.systems();
    if (in_file_order.empty())
        return;
    int named = -1;
    const auto of = common::species_vars_of(view);
    do {
        const auto& s = view.world().get<star_system_info>(
            in_file_order[static_cast<std::size_t>(view.random().next15()) % in_file_order.size()]);
        if (s.trailer[3] != 0)
            continue;
        const int species = s.species;
        named = species;
        if (species == of.number("athdal") || species == of.number("monad") ||
            species == of.number("dignee") || species == of.number("cicisbeo") ||
            species == of.number("vort") || species == of.number("balath") ||
            species == hooks::player_species || species == hooks::no_species)
            named = -1;
    } while (named == -1);
    common::species_bytes(vars).set(common::world_var::named_species, named - 2);
}

/// The first system that has been taken, if any, becomes a colony of the Didin under a new name.
void found_didin_colony(campaign_view_adapter& game) {
    constexpr int didin = 4;
    const auto& names = game.names();
    for (const auto e : game.systems()) {
        auto& info = game.world().get<star_system_info>(e);
        if (info.trailer[3] == 0)
            continue;
        const auto mark = static_cast<std::size_t>(didin) < names.symbols.size()
                              ? names.symbols[didin]
                              : info.header_fields[2];
        common::settle_colony(info, didin, {names.settled_colony, mark});
        return;
    }
}

hooks::talk_result handled() {
    return {true, {}, {}};
}

} // namespace

std::vector<dialog::colour_run> standing_colours(std::uint8_t standing) {
    switch ((static_cast<std::int8_t>(standing) - 1) / 6) {
    case 1:
        return {{0x21, 0x26, 4}, {0x30, 0x40, 16}};
    case 2:
        return {{0x21, 0x2B, 4}, {0x30, 0x50, 16}};
    case 3:
        return {{0x21, 0x71, 4}, {0x30, 0x60, 16}};
    default:
        return {};
    }
}

int draw_scout_target(const std::vector<dialog::seen_system>& systems,
                      const std::function<unsigned()>& next) {
    const auto fits = [](const dialog::seen_system& s) {
        for (const int species : {22, 11, 19, 16, 20, 1, 0})
            if (s.species == species)
                return false;
        return s.free && s.mark == 2;
    };
    bool any = false;
    for (const auto& s : systems)
        any = any || fits(s);
    while (any) {
        const auto& s = systems[next() % systems.size()];
        if (fits(s))
            return s.species;
    }
    return -1;
}

hooks::species_handlers::talk_extras talk_extras() {
    using call = hooks::talk_call;
    using view = hooks::campaign_view;
    hooks::species_handlers::talk_extras e;

    // --- actions ---
    // The Fel's treaty is looked at in the first cluster only.
    e.actions["update_treaty"] = [](view& v, const call& c) -> hooks::talk_result {
        if (c.arg != "fel")
            return {};
        if (v.cluster() == 1)
            if (auto* const game = dynamic_cast<campaign_view_adapter*>(&v))
                game->take_stock(*c.vars);
        return handled();
    };
    // The Stentors' new base: the first system of the cluster (the gift's other parts are the
    // common ones).
    e.actions["gift"] = [](view& v, const call& c) -> hooks::talk_result {
        if (std::atoi(c.arg.c_str()) != 3)
            return {};
        auto* const game = dynamic_cast<campaign_view_adapter*>(&v);
        if (!game)
            return {};
        for (const auto s : v.world().view<star_system_info>())
            if (v.world().get<star_system_info>(s).index == 0) {
                common::found_base(v.world().get<star_system_info>(s), v.species_of("stentor"),
                                   founded_from(game->names().gift_base));
                break;
            }
        return handled();
    };
    // Event 5: the first system becomes a colony of the Venge.
    e.actions["event"] = [](view& v, const call& c) -> hooks::talk_result {
        if (std::atoi(c.arg.c_str()) != 5)
            return {};
        auto* const game = dynamic_cast<campaign_view_adapter*>(&v);
        if (!game)
            return {};
        for (const auto s : v.world().view<star_system_info>())
            if (v.world().get<star_system_info>(s).index == 0) {
                common::found_system(v.world().get<star_system_info>(s), v.species_of("venge"),
                                     founded_from(game->names().founded));
                break;
            }
        return handled();
    };
    e.actions["pick_scout_target"] = [](view& v, const call& c) -> hooks::talk_result {
        const int found = draw_scout_target(
            seen_by_talk(v), [&v] { return static_cast<unsigned>(v.random().next15()); });
        if (found >= 0)
            (*c.vars)[common::species_vars_of(v)("thoth", "f0e")] = found;
        return handled();
    };
    e.actions["pick_next_system"] = [](view& v, const call& c) -> hooks::talk_result {
        if (c.arg.empty())
            return {};
        // (the species it may be of are joined by '+')
        std::vector<int> wanted;
        for (std::size_t at = 0; at < c.arg.size();
             at = std::min(c.arg.find('+', at), c.arg.size()) + 1)
            wanted.push_back(std::atoi(c.arg.c_str() + at));
        const auto of = common::species_vars_of(v);
        const int found = dialog::next_target_system(
            seen_by_talk(v), static_cast<int>((*c.vars)[of("thoth", "f11")]), wanted);
        if (found >= 0)
            (*c.vars)[of("thoth", "f11")] = (*c.vars)[of("thoth", "f0e")] = found;
        return handled();
    };
    e.actions["pick_other_species"] = [](view& v, const call& c) -> hooks::talk_result {
        if (c.arg.empty())
            return {};
        // (drawn once in a talk; the species' places are joined by '+')
        auto& vars = *c.vars;
        if (vars["zor_talk.found"] != 0)
            return handled();
        std::vector<int> unnamed;
        for (std::size_t at = 0; at < c.arg.size();
             at = std::min(c.arg.find('+', at), c.arg.size()) + 1)
            unnamed.push_back(std::atoi(c.arg.c_str() + at));
        const int found = dialog::draw_other_species(seen_by_talk(v), unnamed, 501, [&v] {
            return static_cast<unsigned>(v.random().next15());
        });
        vars["zor_talk.named_species"] =
            found < 0 ? -1 : found - 2; // (its place in the list of names)
        vars["zor_talk.found"] = found < 0 ? 0 : 1;
        return handled();
    };
    e.actions["pick_named_species"] = [](view& v, const call& c) -> hooks::talk_result {
        if (!c.arg.empty())
            return {};
        pick_named_species(v, *c.vars);
        return handled();
    };
    e.actions["mark_score"] = [](view&, const call& c) -> hooks::talk_result {
        if (!c.arg.empty() && c.arg != "jot")
            return {};
        (*c.vars)[c.arg.empty() ? "score.last" : "jot.last_contact"] = (*c.vars)["score.total"];
        return handled();
    };
    e.actions["found_didin_colony"] = [](view& v, const call& c) -> hooks::talk_result {
        if (!c.arg.empty())
            return {};
        if (auto* const game = dynamic_cast<campaign_view_adapter*>(&v))
            found_didin_colony(*game);
        return handled();
    };

    // --- the words set into a talk's text ---
    // (The nodes that speak of the species the Athdalde named.)
    e.inserts["named_species"] = [](view& v) -> std::function<std::string(int)> {
        if (v.cluster() != 2)
            return {};
        auto* const world = &v.world();
        auto* const strings = &v.strings();
        const auto player = ensure_player(*world);
        return [world, strings, player](int node) {
            if (node != 1 && node != 9)
                return std::string();
            const auto& vars = world->get<variables>(player).values;
            const auto at = vars.find(common::world_var::named_species);
            return screens::species_name(*strings,
                                         (at == vars.end() ? 0 : static_cast<int>(at->second)) + 2);
        };
    };
    // The Broodmasters' end of an alliance: the word set by their standing with the ship.
    e.inserts["alliance_end"] = [](view& v) -> std::function<std::string(int)> {
        auto* const game = dynamic_cast<campaign_view_adapter*>(&v);
        if (v.cluster() != 2 || !game)
            return {};
        auto* const world = &v.world();
        const auto player = ensure_player(*world);
        const auto brood = v.species_of("brood");
        const auto words = game->names().talk_words;
        return [world, player, brood, words](int node) {
            if (node != 9)
                return std::string();
            common::species_bytes bytes(world->get<variables>(player).values);
            const int kind = bytes.get(common::species_record(brood, 0));
            return kind == 1 ? word(words, 0) : kind == 2 ? word(words, 1) : std::string();
        };
    };
    // The Cicisbeo's word of the species the ship has been in touch with (the Halicot, else the
    // Monad).
    e.inserts["touched_species"] = [](view& v) -> std::function<std::string(int)> {
        auto* const game = dynamic_cast<campaign_view_adapter*>(&v);
        if (v.cluster() != 2 || !game)
            return {};
        auto* const world = &v.world();
        const auto player = ensure_player(*world);
        const auto cicisbeo = v.species_of("cicisbeo");
        const auto words = game->names().cicis_words;
        return [world, player, cicisbeo, words](int node) {
            if (node != 15)
                return std::string();
            common::species_bytes bytes(world->get<variables>(player).values);
            return bytes.get(common::species_record(cicisbeo, 13)) != 0   ? word(words, 1)
                   : bytes.get(common::species_record(cicisbeo, 16)) != 0 ? word(words, 0)
                                                                          : std::string();
        };
    };
    // The number of worlds the Broodmasters hold above the Dacians.
    e.inserts["worlds_ahead"] = [](view& v) -> std::function<std::string(int)> {
        if (v.cluster() != 2)
            return {};
        auto* const world = &v.world();
        const auto brood = v.species_of("brood");
        const auto dacian = v.species_of("dacian");
        return [world, brood, dacian](int node) {
            return node == 10 ? std::to_string(live_in(*world, brood) - live_in(*world, dacian))
                              : std::string();
        };
    };
    // The Dignee take a title as the talk begins (the homeworld's ruler is always the Potentate
    // Supreme), and name a world.
    e.inserts["title_and_world"] = [](view& v) -> std::function<std::string(int)> {
        auto* const game = dynamic_cast<campaign_view_adapter*>(&v);
        if (v.cluster() != 2 || !game)
            return {};
        int row = 0; // the header byte of the system the ship is at
        for (const auto p : v.world().view<player_tag, location>()) {
            const auto at = v.world().get<location>(p).system;
            if (at != entt::null && v.world().all_of<star_system_info>(at))
                row = v.world().get<star_system_info>(at).header_fields[1];
        }
        const auto& names = game->names();
        std::string title;
        if (row == 0x16)
            title = word(names.dignee_titles, 0);
        else
            title =
                word(names.dignee_titles, 1 + static_cast<std::size_t>(v.random().next15()) % 3);
        return [title, world = word(names.dignee_world, 0)](int node) {
            return node == 13 ? world : (node <= 7 || node == 10) ? title : std::string();
        };
    };
    // The Thoth name what they send the ship after: a species in the third cluster, a system in the
    // fourth.
    e.inserts["sought"] = [](view& v) -> std::function<std::string(int)> {
        auto* const world = &v.world();
        auto* const strings = &v.strings();
        const auto player = ensure_player(*world);
        const auto field = common::species_vars_of(v)("thoth", "f0e");
        if (v.cluster() == 3)
            return [world, strings, player, field](int node) {
                if (node != 13)
                    return std::string();
                const auto& vars = world->get<variables>(player).values;
                const auto at = vars.find(field);
                return at == vars.end()
                           ? std::string()
                           : screens::species_name(*strings, static_cast<int>(at->second));
            };
        if (v.cluster() == 4)
            return [world, player, field](int node) {
                if (node != 3 && node != 13 && node != 15)
                    return std::string();
                const auto& vars = world->get<variables>(player).values;
                const auto at = vars.find(field);
                const auto systems = systems_in_file_order(*world);
                if (at == vars.end() || at->second < 0 ||
                    static_cast<std::size_t>(at->second) >= systems.size())
                    return std::string();
                return world->get<star_system_info>(systems[static_cast<std::size_t>(at->second)])
                    .name;
            };
        return {};
    };

    // --- what a talk asks the world for ---
    // How far the Jot's score has moved on since they were last talked to.
    e.inputs["score.gain.jot"] = [](view& v) -> std::int64_t {
        return v.vars()["score.total"] - v.vars()["jot.last_contact"];
    };
    // Which of the Zeveult home worlds the ship is at (1 to 3), or none (0).
    e.inputs["system.home"] = [](view& v) -> std::int64_t {
        std::int64_t out = 0;
        for (const auto p : v.world().view<player_tag, location>()) {
            const auto at = v.world().get<location>(p).system;
            if (at == entt::null || !v.world().all_of<star_system_info>(at))
                continue;
            std::string text = v.world().get<star_system_info>(at).name;
            for (auto& ch : text)
                ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            for (int k = 1; k <= 3; ++k)
                if (text == "ZEVEULT HOME " + std::to_string(k))
                    out = k;
        }
        return out;
    };

    // --- the translator's picture ---
    // The Cicisbeo of the first two clusters show how they regard the ship.
    e.recolouring = [](view& v, hooks::species_number species) -> std::vector<dialog::colour_run> {
        if (v.cluster() != 1 && v.cluster() != 2)
            return {};
        return standing_colours(static_cast<std::uint8_t>(
            common::species_bytes(v.vars()).get(common::species_record(species, 1))));
    };
    return e;
}

} // namespace starspeed::games::originals
