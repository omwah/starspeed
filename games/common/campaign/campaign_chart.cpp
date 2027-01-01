#include "core/words.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/screen_parts.h"
#include "games/common/campaign/species_ratings.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/preferences.h"
#include "games/common/screens/pilot_screen.h"
#include "games/common/screens/star_map_dots.h"
#include "games/common/ui/colour_places.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdio>
#include <string>

namespace starspeed::games::common {

namespace {

/// An outcome of a pack's ending record that has no words but gives its own picture (`scene` or
/// `cut`).
bool gives_picture_only(const ending_outcome_record& outcome) {
    return outcome.paragraphs.empty() && (!outcome.scene.empty() || outcome.cut);
}

} // namespace

namespace {
constexpr int trap_harm = 10;         // what a tampered drive does to the ship
constexpr std::size_t trap_words = 9; // and which of a journey's lines says so
constexpr std::size_t entering_words = 5, entering_unknown_words = 6;   // the lines of an arrival
constexpr std::size_t attacking_words = 3, unknown_attacking_words = 4; // and of an attack
} // namespace

expedition_record campaign::expedition_of_world() const {
    // How the expedition went, as far as the world knows, for as many species as the rules'
    // reckoning asks.
    int highest = 0;
    for (const auto& s : data().species_list)
        highest = std::max(highest, s.number);
    const std::size_t count = ending_reckoning().species_count(highest);
    expedition_record record;
    record.cluster = current_cluster_;
    record.species.resize(count);
    const auto weights = rating_weights_of(data().species_list, current_cluster_, count);
    // A species is gone when none of its systems is still standing (the original's flag for a
    // system taken is the trailer's fourth byte).
    std::vector<int> systems_left(count);
    for (const auto e : world_.view<star_system_info>()) {
        const auto& info = world_.get<star_system_info>(e);
        if (data().traits(info.species) &&
            static_cast<std::size_t>(info.species - 2) < systems_left.size() &&
            info.trailer[3] == 0)
            ++systems_left[static_cast<std::size_t>(info.species - 2)];
    }
    std::vector<bool> treaty(count);
    for (const auto e : world_.view<variables>()) {
        const auto& vars = world_.get<variables>(e);
        record.score = static_cast<std::int32_t>(vars.get("score.total"));
        for (std::size_t r = 0; r < count; ++r)
            treaty[r] =
                vars.get("treaty." + std::to_string(r + 2)) != 0 ||
                vars.get(hooks::species_layout::named(static_cast<int>(r) + 2, "treaty")) != 0;
    }
    for (const auto e : world_.view<trade::ship_cargo>()) {
        // (A game with fewer than the original's four resources has fewer to count.)
        const auto& held = world_.get<trade::ship_cargo>(e).goods.resources;
        for (std::size_t r = 0; r < 4 && r < held.size(); ++r)
            record.resources[r] = held[r];
    }
    for (std::size_t r = 0; r < count; ++r) {
        // (Which species live in the cluster is a table of the program: a byte for each cluster.)
        const std::size_t at = r * 3 + static_cast<std::size_t>(current_cluster_);
        auto& species = record.species[r];
        species.in_cluster =
            ending_part().ending_presence.size() <= at || ending_part().ending_presence[at] != 0;
        species.destroyed = systems_left[r] == 0;
        species.signed_treaty = treaty[r];
        species.weights = weights[r];
    }
    for (const auto e : world_.view<system_deposits>())
        for (const auto slot : world_.get<system_deposits>(e).slots)
            if (slot == 0x14)
                ++record.colony;

    return record;
}

std::unique_ptr<ui::screen> campaign::make_ending(const std::string& outcome_name, bool told) {
    auto seen = view();
    auto outcome = ending_service().outcome(seen);
    if (!outcome_name.empty())
        outcome.name = outcome_name; // (a talk that ends the game says how)
    if (told && !untold_ && events_ &&
        (events_->heard<hooks::before_ending>() || events_->heard<hooks::ending_reached>())) {
        // (The outcome by its name: the one asked for, the one the layout declares for its
        // number, or else the number.)
        std::string named = outcome.name;
        if (named.empty() && ending_part().layout)
            if (const auto at = ending_part().layout->outcome_index({}, outcome.variant); at >= 0)
                named = ending_part().layout->outcomes[static_cast<std::size_t>(at)].name;
        if (named.empty())
            named = std::to_string(outcome.variant);
        if (!publish(hooks::before_ending{named}))
            return nullptr; // (called off: the game goes on)
        publish(hooks::ending_reached{named});
    }
    // An outcome the layout declares by name is shown from its declaration; the game's pages are
    // asked for the others.
    if (!outcome.name.empty()) {
        if (!ending_part().layout ||
            ending_part().layout->outcome_index(outcome.name, outcome.variant) < 0) {
            if (refused_screens_.insert("ending:" + outcome.name).second)
                std::fputs(
                    core::tr("campaign_chart.ending_asked_outcome_layout_does", {outcome.name})
                        .c_str(),
                    stderr);
            return nullptr;
        }
        return ending_screen_of(expedition_of_world(), outcome);
    }
    return pages_service().ending(seen, outcome);
}

std::string campaign::ending_problem() {
    if (!has_subsystem("ending"))
        return core::tr("campaign_chart.game_leaves_out_ending_subsystems");
    if (!ending_part().layout)
        return core::tr("campaign_chart.there_no_layout_ending_layouts");
    if (ending_part().ending_picture_name.empty())
        return core::tr("campaign_chart.there_no_picture_ending_pictures");
    if (const auto parts = ending_parts_of(*content_); !parts)
        return parts.error().message;
    if (!fights_part().flight_math)
        return core::tr("campaign_chart.ending_drawn_flight_rules_fights");
    const auto& layout = *ending_part().layout;
    auto seen = view();
    const auto outcome = ending_service().outcome(seen);
    const auto at = layout.outcome_index(outcome.name, outcome.variant);
    // (The outcome as the layout calls it, else by its number.)
    const auto declared_name = at >= 0 ? layout.outcomes[static_cast<std::size_t>(at)].name : "";
    const auto shown = !outcome.name.empty()    ? "'" + outcome.name + "'"
                       : !declared_name.empty() ? "'" + declared_name + "'"
                                                : "number " + std::to_string(outcome.variant);
    if (!outcome.name.empty() && at < 0)
        return core::tr("campaign_chart.outcome_not_declared_layouts_ending", {shown});
    // (A page of the outcome's own words, from the rules or the layout, needs no others.)
    if (!outcome.paragraphs.empty() ||
        (at >= 0 && !layout.outcomes[static_cast<std::size_t>(at)].paragraphs.empty()))
        return {};
    // (Else the page is made from the original's sentence plan, and a pack has no words for it.)
    if (!ending_plan_complete()) {
        // (An outcome that gives its picture and no words is shown as its picture alone.)
        if (at >= 0 && gives_picture_only(layout.outcomes[static_cast<std::size_t>(at)]))
            return {};
        return core::tr("campaign_chart.outcome_layouts_ending_json_has", {shown});
    }
    return {};
}

bool campaign::ending_plan_complete() {
    ending_words plan;
    if (auto words = content_->ending_words())
        plan.file = std::move(*words);
    plan.program = ending_part().ending_program_words;
    return plan.complete();
}

bool campaign::has_conversation(int species) const {
    const int key = talks_subsystem::key_of(current_cluster_, species);
    return talks_part().conversations.contains(key) && talks_part().dialog_files.contains(key);
}

int campaign::named_talk(const std::string& name) const {
    if (!has_subsystem(subsystem_names::talks))
        return 0;
    const auto found = talks_part().named.find(name);
    return found == talks_part().named.end() ? 0 : found->second;
}

std::vector<std::string> campaign::named_talks() const {
    std::vector<std::string> out;
    if (has_subsystem(subsystem_names::talks))
        for (const auto& [name, number] : talks_part().named)
            out.push_back(name);
    return out;
}

std::unique_ptr<ui::screen> campaign::make_ending(const expedition_record& record) {
    return ending_screen_of(record, ending_reckoning().outcome(record, static_cast<int>(ticks_)));
}

std::unique_ptr<ui::screen> campaign::ending_screen_of(const expedition_record& record,
                                                       const ending_outcome& outcome) {
    // The outcome the layout declares, if it gives its own page and scene, is shown from that.
    if (ending_part().layout) {
        const auto at = ending_part().layout->outcome_index(outcome.name, outcome.variant);
        if (at < 0)
            return nullptr;
        const auto& declared = ending_part().layout->outcomes[static_cast<std::size_t>(at)];
        if (!outcome.paragraphs.empty()) {
            // (The game's rules wrote the page; the layout's outcome gives its fades and scene.)
            ending_page page;
            page.paragraphs = outcome.paragraphs;
            page.prompt = outcome.prompt;
            page.narration = outcome.narration;
            page.closing_title = outcome.closing_title;
            page.closing_line = outcome.closing_line;
            return make_ending_screen(std::move(page), at, declared.scene);
        }
        if (!declared.paragraphs.empty()) {
            ending_page page;
            page.paragraphs = declared.paragraphs;
            page.prompt = declared.prompt;
            return make_ending_screen(std::move(page), at, declared.scene);
        }
        if (gives_picture_only(declared) && !ending_plan_complete()) {
            // (No words anywhere, but the picture is given: it is shown alone, with no page.)
            ending_page page;
            page.picture_only = true;
            return make_ending_screen(std::move(page), at, declared.scene);
        }
        if (!outcome.name.empty()) {
            // (A named outcome with no words of its own has the original's page for its place.)
            auto named = outcome;
            named.variant = at;
            return ending_screen_of_words(record, named);
        }
    }
    return ending_screen_of_words(record, outcome);
}

std::unique_ptr<ui::screen> campaign::ending_screen_of_words(const expedition_record& record,
                                                             const ending_outcome& outcome) {
    auto file = content_->ending_words();
    if (!file)
        return nullptr;
    ending_words words;
    words.file = std::move(*file);
    words.program = ending_part().ending_program_words;
    if (!words.complete())
        return nullptr;
    auto page = ending_reckoning().page(record, words, outcome);
    if (!page)
        return nullptr;
    return make_ending_screen(std::move(*page), outcome.variant);
}

std::unique_ptr<ui::screen> campaign::make_ending_screen(ending_page page, int variant,
                                                         const std::string& scene) {
    if (!fights_part().flight_math || !ending_part().layout ||
        ending_part().ending_picture_name.empty())
        return nullptr;
    const auto& layout = *ending_part().layout;
    // (What the catalogue looks at before it offers the ending.)
    const auto parts = ending_parts_of(*content_);
    if (!parts) {
        // (The ending is left out of the game's screens with no word, so it is said here, once.)
        if (missing_pictures_.insert("ending:" + parts.error().message).second)
            std::fputs(
                core::tr("campaign_chart.ending_cannot_made", {parts.error().message}).c_str(),
                stderr);
        return nullptr;
    }
    auto pan = parts->scene;
    if (!scene.empty()) { // (the outcome's own animation)
        const auto own = content_->ending_scene(scene);
        if (!own) {
            const auto fault = content_->ending_scene_fault(scene);
            const auto why =
                fault.empty() ? core::tr("campaign_chart.ending_scene_not_there", {scene}) : fault;
            if (missing_pictures_.insert("ending:" + why).second)
                std::fputs(core::tr("campaign_chart.ending_cannot_made", {why}).c_str(), stderr);
            return nullptr;
        }
        pan = std::make_shared<formats::pan_file>(*own);
    }
    const auto& pic = parts->picture;
    const auto* const fonts = &parts->fonts;
    ending_screen::assets a;
    a.in_full_colour = draws_own_colours();
    a.scene = pan;
    // (The picture carries the upper colours; the scene's animation has the lower.)
    // (A picture in full colour has none: the numbers mean the game's own.)
    if (!parts->colours)
        a.palette_picture = *pic;
    a.palette_picture.pal = parts->colours.value_or(content::palette{});
    a.palette_picture.pal_first = content::image{}.pal_first;
    a.palette_picture.pal_last = content::image{}.pal_last;
    if (pic->pal)
        for (int i = pic->pal_first; i <= pic->pal_last && i < 256; ++i)
            a.palette_picture.pal->colors[static_cast<std::size_t>(i)] =
                pic->pal->colors[static_cast<std::size_t>(i)];
    a.planet = ending_planet_of(*pic, layout, variant);
    if (parts->glow)
        a.planet_glow = ending_planet_of(*parts->glow, layout, variant);
    a.font = (*fonts)[static_cast<std::size_t>(layout.text_font)];
    a.title_font = (*fonts)[static_cast<std::size_t>(layout.title_font)];
    if (!page.closing_scene.empty())
        a.closing_scene = content_->ending_scene(page.closing_scene);
    a.page = std::move(page);
    a.title = [this] { return title_page(); };
    a.variant = variant;
    a.signed_colour_steps = data().rules.signed_ending_colours;
    a.layout = layout;
    a.math = fights_part().flight_math;
    a.star_tables = fights_part().star_tables;
    return std::make_unique<ending_screen>(std::move(a), rng_);
}

std::map<std::string, std::int64_t>* campaign::mod_variables() {
    const auto players = world_.view<player_tag, variables>();
    return players.begin() == players.end() ? nullptr
                                            : &world_.get<variables>(*players.begin()).values;
}

std::string campaign::stood_in(const supply::stand_ins::by_name& lists,
                               const std::string& name) const {
    const auto players = world_.view<player_tag, variables>();
    return supply::stand_in_for(lists, name,
                                players.begin() == players.end()
                                    ? nullptr
                                    : &world_.get<variables>(*players.begin()).values);
}

std::shared_ptr<const content::image> campaign::system_picture(std::string_view folder,
                                                               std::string_view system,
                                                               std::string* name) const {
    std::string plain;
    auto found = screens::find_system_picture(*content_, folder, system, &plain);
    if (const auto shown = stood_in(content_->stood_in().pictures, plain); shown != plain) {
        found = content_->picture(shown);
        plain = shown;
    }
    if (name)
        *name = plain;
    return found;
}

int campaign::variable_read(std::string_view name) {
    const auto* const vars = mod_variables();
    if (!vars)
        return 0;
    const auto found = vars->find(std::string(name));
    return found == vars->end()
               ? 0
               : static_cast<int>(std::clamp<std::int64_t>(found->second, 0, 1'000'000));
}

bool campaign::mark_on_chart(std::string_view mod, int system,
                             const std::optional<screens::chart_mark>& mark) {
    auto* const texts = mod_texts();
    if (!texts || !std::ranges::any_of(world_.view<star_system_info>().each(), [&](const auto& s) {
            return std::get<1>(s).index == system;
        }))
        return false;
    const auto name =
        std::string(screens::script_mark_prefix) + std::string(mod) + "." + std::to_string(system);
    auto* const numbers = mod_variables();
    if (mark) // (kept under the ceilings of the game's texts, which a load holds a saved game to)
        return numbers && set_text(*numbers, *texts, name, screens::text_of_mark(*mark)).empty();
    texts->erase(name);
    return true;
}

void campaign::add_script_marks(screens::chart_overlay& overlay) {
    const auto* const texts = mod_texts();
    if (!texts)
        return;
    for (auto at = texts->lower_bound(std::string(screens::script_mark_prefix));
         at != texts->end() && at->first.starts_with(screens::script_mark_prefix); ++at) {
        int number = -1;
        const auto last = at->first.rfind('.') + 1;
        std::from_chars(at->first.data() + last, at->first.data() + at->first.size(), number);
        auto mark = screens::mark_of_text(at->second);
        for (const auto [entity, info] : world_.view<star_system_info>().each())
            if (info.index == number)
                mark.system = entity;
        if (mark.system != entt::null)
            overlay.marks.push_back(std::move(mark));
    }
}

text_map* campaign::mod_texts() {
    const auto players = world_.view<player_tag, variables>();
    if (players.begin() == players.end())
        return nullptr;
    auto& held = world_.get<variables>(*players.begin());
    settle_texts(held.values, held.texts);
    return &held.texts;
}

std::optional<campaign::socket_look> campaign::look_at_socket(std::string_view bay,
                                                              int index) const {
    if (!has_subsystem(subsystem_names::ship))
        return std::nullopt;
    const auto* const ship = ships().player_model()->declared();
    if (!ship || !ship->layout || index < 0)
        return std::nullopt;
    const auto& layout = *ship->layout;
    for (std::size_t b = 0; b < layout.bays.size(); ++b) {
        if (layout.bays[b].name != bay)
            continue;
        if (static_cast<std::size_t>(index) >= ship->bays[b].size())
            return std::nullopt;
        const auto& socket = ship->bays[b][static_cast<std::size_t>(index)];
        socket_look look;
        if (socket.part >= 0 && static_cast<std::size_t>(socket.part) < layout.item_ids.size())
            look.part = layout.item_ids[static_cast<std::size_t>(socket.part)];
        look.working = socket.working;
        look.hit = socket.hit;
        return look;
    }
    return std::nullopt;
}

std::optional<long long> campaign::ship_spares_of(int number) const {
    if (!has_subsystem(subsystem_names::ship) || !data().items)
        return std::nullopt;
    const auto& items = *data().items;
    const auto* const ship = ships().player_model()->declared();
    if (!ship || !items.valid(number) || items.at(number).kind != trade::item_kind::fitted ||
        number == items.currency_item() || static_cast<std::size_t>(number) >= ship->spares.size())
        return std::nullopt;
    return ship->spares[static_cast<std::size_t>(number)];
}

std::optional<long long> campaign::hold_count_of(std::string_view item, std::string* why) const {
    const auto not_counted = [why](const char* reason) {
        if (why)
            *why = core::tr(reason);
        return std::nullopt;
    };
    const auto games = world_.view<player_tag, variables>();
    if (games.begin() == games.end())
        return not_counted("hold_count.no_game");
    const auto number = data().items ? data().items->find(std::string(item)) : -1;
    if (number < 0)
        return not_counted("hold_count.no_item");
    if (!has_subsystem(subsystem_names::trade)) {
        const auto spares = ship_spares_of(number);
        return spares ? spares : not_counted("hold_count.no_hold");
    }
    const auto players = world_.view<player_tag, trade::ship_cargo>();
    if (players.begin() == players.end())
        return not_counted("hold_count.no_game");
    return world_.get<trade::ship_cargo>(*players.begin()).goods.count(number);
}

void campaign::forget_game() {
    if (!trade_part().first_prices)
        trade_part().first_prices = trading().prices();
    else
        trading().prices() = *trade_part().first_prices;
    trading().prices_reshuffled() = false;
    ships().player_model() = ships().escape_model();
    travel_part().forced_meeting = 0; // (a meeting waiting in the game before is not this one's)
    travelling().journey() = {};
    travel_part().journey_from = entt::null;
    fights_part().greeting.clear();
    encounter_.reset();
    encounter_ships_stay_.reset();
    throwaway_ = false;
    travelling().drive_frames() = 0;
    travelling().drive_next().reset();
    leaving_bay_ = false;
    held_at_.reset();
    berth_ahead_.reset();
    compared_ = {}; // (what the next game starts or is loaded with is taken, not told)
    beaten_untold_.reset();
    beaten_after_end_ = false;
    absent_mod_states_ = nlohmann::json::object();
    if (mod_states_)
        mod_states_->new_game();
    if (const auto* const sections = module_sections())
        for (const auto& section : sections->all())
            section.section->reset();
}

std::unique_ptr<ui::screen> campaign::start_new_game(int cluster_index) {
    const auto found = content_->cluster(cluster_index);
    if (!found || !*found)
        return nullptr;
    forget_game();
    world_.clear();
    const auto systems = spawn_cluster(world_, **found);
    const auto player = ensure_player(world_, systems.empty() ? entt::null : systems.front());
    world_.emplace_or_replace<trade::ship_cargo>(player, fresh_cargo());
    if (const auto page = content_->pilot(); page && new_pilot_) {
        auto& kept = world_.get<variables>(player);
        screens::keep_pilot(*page, *new_pilot_, kept.values, kept.texts);
    }
    new_pilot_.reset();
    // A ship of the game's own shape carries what its new ship carries as spares and what the
    // game's starting goods put in the hold, as one store of parts.
    if (auto* const ship = ships().player_model().declared()) {
        const auto& items = *data().items;
        auto& cargo = world_.get<trade::ship_cargo>(player);
        for (std::size_t slot = 0;
             slot < cargo.goods.components.size() && slot < items.fitted_count(); ++slot) {
            if (items.fitted_item(slot) == items.currency_item())
                continue; // (the money stays in the hold)
            const auto item = static_cast<std::size_t>(items.fitted_item(slot));
            const long long both = static_cast<long long>(ship->spares[item]) +
                                   std::max<long long>(cargo.goods.components[slot], 0);
            ship->spares[item] =
                static_cast<int>(std::min<long long>(both, combat::ship_shape::most_count));
        }
        spares_into_hold();
    }
    // The relations a new game starts with: the third species stand at 12 (their second band) with
    // no contacts.
    auto& vars = world_.get<variables>(player).values;
    {
        auto seen = view();
        species_service().start(seen, vars);
    }
    for (const auto& s : data().species_list) // (so the first talk counts as a contact)
        if (s.contact_count == "by_score")
            vars[s.name + ".last_contact"] = -100;
    current_cluster_ = cluster_index;
    ticks_ = 0;
    // A new game starts with the ship ten units off the home base's place on the chart.
    travelling().ship_adrift() = !systems.empty();
    if (travelling().ship_adrift()) {
        const auto& home = world_.get<star_system_info>(systems.front());
        travelling().space_position() = {static_cast<std::int16_t>(home.x + 10),
                                         static_cast<std::int16_t>(home.y + 10), home.z};
    }
    note_encounter_game();
    publish(hooks::game_started{cluster_index});
    // (A game without a chart moves the player by its flow: the game is begun, and no chart is
    // made.)
    return has_subsystem(subsystem_names::chart) ? chart_with_file_keys(make_chart()) : nullptr;
}

std::unique_ptr<ui::screen> campaign::chart_with_file_keys(std::unique_ptr<ui::screen> chart) {
    // (The save and load keys, as every other chart of a game that says where it may be saved has
    // them; a game that says nothing (the originals) gets none from page_file_keys.)
    if (auto* const map = dynamic_cast<screens::starmap_screen*>(chart.get()))
        map->set_file_dialog(page_file_keys(), page_refusal());
    return chart;
}

std::unique_ptr<ui::screen> campaign::begin_new_game(int cluster_index) {
    auto chart = start_new_game(cluster_index);
    const bool no_chart = !has_subsystem(subsystem_names::chart);
    if (!chart && !(no_chart && current_cluster_ == cluster_index && ticks_ == 0 &&
                    !world_.view<player_tag>().empty()))
        return nullptr;
    // The game's own file says where a new game starts (`rules/new_game.json`), else its flow; with
    // neither it is as the original begins it.
    if (auto first = start_of_new_game())
        return first;
    {
        hooks::flow_event event;
        event.what = hooks::flow_event::kind::game_started;
        event.cluster = cluster_index;
        if (auto first = follow_flow(event)) {
            // (A game that says where its new game starts has no opening fight to leave the ship
            // adrift off the home base: the ship is at the system it starts in, as that game's
            // first journey measures it.)
            travelling().ship_adrift() = false;
            return first;
        }
    }
    // A new game starts in the cockpit with the game's opening fight, already fighting. Won, the
    // ship flies on in that cockpit, adrift ten units from the home base, and the chart is one key
    // away.
    const auto& first = data().fights.opening;
    const int tester = data().species_of(first.species);
    if (tester == hooks::no_species || !has_subsystem(subsystem_names::fights))
        return chart;
    auto fight = make_combat(tester, first.level, false, entt::null, false, true);
    if (!fight)
        return chart;
    return stays_after_win(std::move(fight));
}

std::unique_ptr<ui::screen> campaign::new_game_from_menu(int cluster_index) {
    const auto page = content_->pilot();
    if (!page)
        return begin_new_game(cluster_index);
    return std::make_unique<screens::pilot_screen>(
        page, [this, cluster_index](const screens::pilot_choice& chosen) {
            new_pilot_ = chosen;
            return begin_new_game(cluster_index);
        });
}

std::unique_ptr<ui::screen> campaign::begin_new_game_from(const screens::cockpit_menu_screen& menu,
                                                          int cluster_index) {
    fights_part().carried_stars = menu.stars();
    auto game = begin_new_game(cluster_index);
    fights_part().carried_stars.reset();
    return game;
}

std::unique_ptr<ui::screen> campaign::make_loaded_cockpit() {
    entt::entity here = entt::null;
    if (!travelling().ship_adrift())
        for (const auto p : world_.view<player_tag, location>())
            here = world_.get<location>(p).system;
    if (here != entt::null && world_.valid(here)) {
        const int seen = species_in_sight(here);
        if (seen >= 2)
            if (auto near =
                    make_combat(seen, fleet_level(world_.get<star_system_info>(here)), true, here))
                return stays_after_win(std::move(near));
    }
    if (auto cockpit = make_cockpit(here))
        return cockpit;
    return chart_with_file_keys(make_chart()); // (a game without what the cockpit needs)
}

screens::instrument_readings campaign::instruments() {
    screens::instrument_readings now;
    now.ship = ships().player_model().systems();
    now.model = &*ships().player_model();
    for (const auto [e, cargo] : world_.view<const trade::ship_cargo>().each())
        now.fuel = gauge_fuel(cargo.fuel), now.missiles = cargo.missiles;
    // (A game that makes its craft items of the ship counts them, as the cockpit does: the items'
    // spares, and the store for any kind that is not an item.)
    if (const auto* const declared = ships().player_model().declared(); declared && data().items) {
        const auto& kinds = data().fight_shape.launch_types;
        std::array<int, combat::weapon_stats::types> linked{-1, -1, -1};
        for (std::size_t i = 0; i < kinds.size() && i < linked.size(); ++i)
            if (!kinds[i].item.empty())
                linked[i] = data().items->find(kinds[i].item);
        now.missiles = combat::craft_aboard(declared->spares, linked,
                                            kinds.empty() ? combat::weapon_stats::types
                                                          : static_cast<int>(kinds.size()),
                                            now.missiles);
    }
    // (These are drawn, and so not those of the cockpit the drive has led to in the original
    // games.)
    if (const auto shown = cockpits().cockpit_pages_show().lock()) {
        const int fuel = now.fuel;
        now = (*shown)->instruments();
        now.fuel = fuel;
    } else {
        // (With no cockpit alive the clock reads as the game says it does.)
        auto seen = view();
        now.clock = world_event_service().cockpit_clock(seen);
        now.variable = [this](std::string_view name) { return variable_read(name); };
    }
    return now;
}

std::optional<screens::default_metrics> campaign::default_page_metrics() const {
    if (!default_pages_)
        return std::nullopt;
    return screens::default_metrics_for(*default_pages_, font_);
}

ui::page_scheme campaign::menu_scheme() const {
    if (!content_)
        return {};
    const auto pages = content_->window_pages();
    const auto& asked = pages.menu_controls;
    ui::page_scheme out{asked.scheme, asked.colours, {}};
    if (asked.theme.empty())
        return out;
    // (The single colours are entries of those pages' palette: their backdrop's, and the toolkit's
    // from 240. Over a cockpit they are the cockpit's, and stay with it.)
    const auto backdrop = pages.over_cockpit() || pages.backdrop.empty()
                              ? nullptr
                              : laid_picture_of(pages.backdrop, pages.space).entries;
    const auto toolkit = ui::toolkit_colours();
    for (const auto& [name, entry] : asked.theme) {
        if (entry < 0) {
            out.own.emplace(name, std::nullopt);
        } else if (ui::is_own_colour(entry)) {
            out.own.emplace(name, ui::rgb_of_own(entry));
            out.asked.push_back(ui::rgb_of_own(entry));
        } else if (entry >= 240 && entry < 256)
            out.own.emplace(name, toolkit[static_cast<std::size_t>(entry - 240)]);
        else if (entry < 240 && backdrop && backdrop->pal)
            out.own.emplace(name, backdrop->pal->colors[static_cast<std::size_t>(entry)]);
    }
    return out;
}

// What stands before the numbers of a plain list's journey, and of the fuel a system page tells:
// the game's own words where it gives them.
screens::starmap_screen::journey_words campaign::chart_journey_words() const {
    screens::starmap_screen::journey_words words;
    const auto& given = chart_part().chart_text;
    for (const auto& [at, into] : {std::pair{std::size_t{0}, &words.fuel_required},
                                   std::pair{std::size_t{1}, &words.fuel_onboard},
                                   std::pair{std::size_t{4}, &words.distance}})
        if (at < given.size() && !given[at].empty())
            *into = given[at];
    return words;
}

std::unique_ptr<ui::screen> campaign::make_chart() {
    if (!has_subsystem(subsystem_names::chart))
        return nullptr; // (the game has no chart)
    auto systems = systems_in_file_order(world_);
    screens::environment env{world_, strings_};
    auto chart = std::make_unique<screens::starmap_screen>(
        env, std::move(systems),
        [this](entt::entity system) -> std::unique_ptr<ui::screen> {
            return make_system_screen(system);
        },
        default_pages_ && !content_->gives_chart_layout() && content_->cockpit().picture.empty()
            ? screens::default_chart_layout(*default_page_metrics())
            : content_->chart_layout());
    if (current_cluster_ == 3) // (the third cluster is seen from further along)
        chart->move_eye(400);
    {
        // The cursor stays where it was left.
        if (const auto kept = system_kept_chosen(); kept != entt::null)
            chart->select(kept);
        chart->set_remember([this](entt::entity system) {
            if (const int number = number_of_system(world_, system); number >= 0)
                world_.get<variables>(ensure_player(world_)).values[world_var::chart_selected] =
                    number + 1;
        });
    }
    // The chart is told opened as it comes on display, and closed as it goes or as a journey is
    // taken from it (it stays under the drive, as the original games have it), whichever is first;
    // where the ship is then. (A chart over a cockpit takes its journeys by the cockpit, and goes
    // before the cockpit sets out.)
    auto left = std::make_shared<bool>(false);
    const auto tell_closed = [this, left] {
        if (!std::exchange(*left, true))
            publish(hooks::chart_closed{here_number()});
    };
    // (A chart a load makes tells neither.)
    const bool tells_closed = events_ && !untold_ && events_->heard<hooks::chart_closed>();
    if (events_ && !untold_ && events_->heard<hooks::chart_opened>())
        chart->tell_when_shown(screen_told,
                               [this] { publish(hooks::chart_opened{here_number()}); });
    if (tells_closed)
        chart->tell_when_closed(tell_closed);
    chart->set_travel([this, tell_closed, tells_closed](entt::entity to, std::string& refusal) {
        // (Told as the ship sets out, before the journey's own events, where it sets out from.)
        if (tells_closed)
            chart_left_ = tell_closed;
        auto journey = travel_to(to, refusal);
        chart_left_ = nullptr;
        return journey;
    });
    chart->set_mine(
        [this](entt::entity system, int body) { return mine_from_chart(system, body); });
    chart->set_journey_note([this](entt::entity to) { return rules_journey_note(to); });
    chart->set_journey_words(chart_journey_words());
    chart->set_fuel_cost([this](entt::entity to) {
        const auto shown = instruments();
        return fuel_for_journey(shown.model ? *shown.model : *ships().player_model(), to);
    });
    chart->set_state([this] {
        screens::starmap_screen::state s;
        s.ship = ship_position();
        for (const auto p : world_.view<player_tag, location>()) {
            s.here = world_.get<location>(p).system;
            if (s.here == entt::null)
                s.here = travel_part().journey_from;
            const auto* vars = world_.try_get<variables>(p);
            if (vars)
                s.species_met = [vars](int species) {
                    return vars->get(species_field(species, 10)) != 0;
                };
        }
        s.instruments = instruments();
        // (The chart prints the fuel in the same units as the fuel a leg needs, not as the gauge's
        // scale.)
        for (const auto [e, cargo] : world_.view<const trade::ship_cargo>().each())
            s.instruments.fuel = cargo.fuel;
        return s;
    });
    chart->set_overlay([this] {
        auto seen = view();
        auto overlay = world_event_service().chart_marks(seen);
        add_script_marks(overlay);
        return overlay;
    });
    // Which chart draws is the layout's `mode`; with none, the first that the game's parts allow:
    // the map, the cockpit's chart, the list.
    using chart_mode = screens::chart_layout::mode_kind;
    const auto mode = content_->chart_layout().mode;
    // A chart whose layout has a map is shown on the map's picture, not in the cockpit.
    if (const auto& look = content_->chart_layout().map;
        look && (mode == chart_mode::space ||
                 (fights_part().flight_math && (!mode || *mode == chart_mode::map)))) {
        // (A map in full colour is as large as the rest of the page, right and down of its place.)
        const auto& page = content_->chart_layout().space;
        const core::layout_space room{page.width - look->at.x, page.height - look->at.y,
                                      page.shape};
        if (auto laid = laid_picture_of(look->picture, room, {}, look->full_colour); laid.entries) {
            screens::starmap_screen::map_assets map;
            map.picture = std::move(laid.entries), map.view = std::move(laid.full);
            map.math = fights_part().flight_math;
            // (What is laid over the map: on a display of 256 colours, in the map's nearest.)
            const auto over_map = [&](const std::string& name) {
                auto picture = content_->picture(name);
                if (picture && picture->format == content::pixel_format::rgba8 &&
                    !draws_full_colour() && map.picture->pal)
                    picture = std::make_shared<const content::image>(
                        screens::entries_nearest(*picture, *map.picture->pal, {}));
                return picture;
            };
            const auto& words = chart_part().chart_text;
            if (words.size() >= 2)
                map.fuel_required = words[0], map.fuel_onboard = words[1];
            if (words.size() >= 5 && !words[4].empty())
                map.distance = words[4];
            if (look->tide && !look->tide->picture.empty()) {
                map.tide_picture = over_map(look->tide->picture);
                if (!map.tide_picture && missing_pictures_.insert(look->tide->picture).second)
                    std::fputs(
                        core::tr("campaign_chart.chart_has_no_tide_picture", {look->tide->picture})
                            .c_str(),
                        stderr);
            }
            if (look->dim) {
                auto dimmed = laid_picture_of(look->dim->picture, room, {}, look->dim->full_colour);
                map.dim_picture = std::move(dimmed.entries), map.dim_view = std::move(dimmed.full);
                if (!map.dim_picture && missing_pictures_.insert(look->dim->picture).second)
                    std::fputs(
                        core::tr("campaign_chart.chart_has_no_dim_picture", {look->dim->picture})
                            .c_str(),
                        stderr);
            }
            if (look->dial) {
                map.dial_sheet = over_map(look->dial->sheet);
                if (!map.dial_sheet && missing_pictures_.insert(look->dial->sheet).second)
                    std::fputs(
                        core::tr("campaign_chart.chart_has_no_dial_picture", {look->dial->sheet})
                            .c_str(),
                        stderr);
            }
            if (auto file = content_->star_map(); file && mode == chart_mode::space) {
                map.space.look = std::move(file);
                map.space.sun_colours = screens::star_map::sun_colours_of(content_->cockpit());
                map.space.holder_colours = species_symbols_;
                if (!star_map_dots_)
                    star_map_dots_ = std::make_shared<screens::star_map::dot_store>();
                map.space.dots = star_map_dots_;
                map.space.picture_of = [this](const std::string& name) {
                    auto picture = content_->picture(name);
                    if (!picture && missing_pictures_.insert(name).second)
                        std::fputs(
                            core::tr("campaign_chart.star_map_has_no_picture", {name}).c_str(),
                            stderr);
                    return picture;
                };
                map.space.file_key = [this](int number) -> std::string {
                    const auto found = content_->cluster(current_cluster_);
                    if (number < 0 || !found || !*found ||
                        static_cast<std::size_t>(number) >= (**found).systems.size())
                        return {};
                    return trade::system_key(
                        (**found).systems[static_cast<std::size_t>(number)].key());
                };
                map.space.one_leg = [this](entt::entity a, entt::entity b) {
                    const auto& from = world_.get<star_system_info>(a);
                    const auto& to = world_.get<star_system_info>(b);
                    const int far = system_distance(to.x - from.x, to.y - from.y, to.z - from.z);
                    return legs_for(far).size() <= 1;
                };
            }
            chart->follow_turning(
                [this] { return !preferences_ || preferences_->values().video.star_map_turns; });
            chart->set_map(std::move(map));
            if (chart->is_map())
                return chart;
        } else if (missing_pictures_.insert(look->picture).second) {
            std::fputs(
                core::tr("campaign_chart.chart_has_no_picture_pictures", {look->picture}).c_str(),
                stderr);
        }
    }
    // (A mode that is not the cockpit's draws the list, whatever else the game has.)
    if (mode && *mode != chart_mode::cockpit)
        return chart;
    if (!fights_part().cockpit)
        fights_part().cockpit = load_cockpit();
    if (!chart_part().chart_palette)
        load_chart_palette();
    bool in_cockpit = false;
    if (chart_part().chart_palette && ship_part().ship_assets && fights_part().flight_math) {
        if (fights_part().cockpit && chart_part().chart_text.size() >= 4) {
            in_cockpit = true;
            screens::starmap_screen::assets a;
            a.cockpit.picture = fights_part().cockpit;
            a.cockpit.view = fights_part().cockpit_view;
            a.cockpit.layout = cockpit_layout_in_use();
            a.cockpit.dial_sheets = dial_sheets_in_use();
            a.cockpit.glow_pictures = glow_pictures_of(a.cockpit.layout);
            a.cockpit.lights = fights_part().lights;
            for (std::size_t i = 0; i < a.cockpit.glow_shades.size(); ++i)
                a.cockpit.glow_shades[i] = static_cast<std::uint16_t>(fights_part().glow_shades[i]);
            a.cockpit.blink_tables = fights_part().blink_tables;
            a.palette = *chart_part().chart_palette;
            a.math = fights_part().flight_math;
            a.font = message_font_;
            a.fuel_required = chart_part().chart_text[0];
            a.fuel_onboard = chart_part().chart_text[1];
            a.unknown_system = chart_part().chart_text[2];
            a.gathering = chart_part().chart_text[3];
            a.info = load_chart_information();
            chart->set_assets(std::move(a));
        }
    }
    if (mode && !in_cockpit && missing_pictures_.insert("chart.mode.cockpit").second)
        std::fputs(core::tr("campaign_chart.charts_layout_asks_mode_cockpit").c_str(), stderr);
    return chart;
}

screens::starmap_screen::assets::information campaign::load_chart_information() {
    screens::starmap_screen::assets::information info;
    const auto& from = content_->screens().chart.information;
    info.words = from.words;
    info.names = from.names;
    info.planet_picture.assign(from.planet_pictures.begin(), from.planet_pictures.end());
    if (from.picture.empty() || from.frames.empty())
        return info;
    const auto& name = from.picture;
    const auto picture = content_->picture(name);
    if (!picture)
        return info;
    // Each picture is what its frame holds.
    for (const auto& frame : from.frames) {
        const int left = frame[0] + 1, top = frame[1] + 1, width = frame[2] - frame[0] - 1,
                  height = frame[3] - frame[1] - 1;
        content::image piece;
        piece.width = width, piece.height = height;
        if (left + width > picture->width || top + height > picture->height || width <= 0 ||
            height <= 0) {
            info.pictures.push_back(std::move(piece));
            continue;
        }
        for (int y = 0; y < height; ++y) {
            const auto row = picture->pixels.begin() + (top + y) * picture->width + left;
            piece.pixels.insert(piece.pixels.end(), row, row + width);
        }
        info.pictures.push_back(std::move(piece));
    }
    return info;
}

void campaign::load_chart_palette() {
    chart_part().chart_palette = load_named_palette("chart");
}

std::optional<content::palette> campaign::load_named_palette(const std::string& wanted) {
    if (!ship_part().ship_assets || !fights_part().cockpit)
        return std::nullopt;
    const auto named = content_->colours(wanted);
    if (!named)
        return std::nullopt;
    content::palette colours = ship_part().ship_assets->palette;
    if (fights_part().cockpit->pal)
        for (std::size_t i = 0; i < 192; ++i)
            colours.colors[i] = fights_part().cockpit->pal->colors[i];
    for (int i = named->first; i <= named->last && i < 256; ++i)
        colours.colors[static_cast<std::size_t>(i)] =
            named->colors.colors[static_cast<std::size_t>(i)];
    return colours;
}

std::array<std::int16_t, 3> campaign::ship_position() const {
    if (travelling().ship_adrift())
        return travelling().space_position();
    for (const auto p : world_.view<player_tag, location>()) {
        const auto at = world_.get<location>(p).system;
        if (at != entt::null && world_.all_of<star_system_info>(at)) {
            const auto& s = world_.get<star_system_info>(at);
            return {s.x, s.y, s.z};
        }
    }
    return travelling().space_position();
}

// The journey to a system: how far it is and what the drive burns (the whole distance's cost is
// what the chart shows; the ship burns each leg's, which can differ by a rounding).
int campaign::journey_distance(entt::entity to) const {
    const auto& b = world_.get<star_system_info>(to);
    const auto from = ship_position();
    return system_distance(b.x - from[0], b.y - from[1], b.z - from[2]);
}

std::string campaign::journey_line(entt::entity to) const {
    int fuel = 0;
    for (const auto e : world_.view<trade::ship_cargo>())
        fuel = world_.get<trade::ship_cargo>(e).fuel;
    return core::tr("campaign_chart.fuel_cost",
                    {std::to_string(fuel),
                     std::to_string(fuel_for_leg(*ships().player_model(), journey_distance(to)))});
}

std::vector<std::string> campaign::status_words() const {
    auto words = ending_part().status_words;
    // (The two lines are put at the end, so that the rest keeps the first game's order.)
    if (words.size() >= 22 && data().rules.status_words_rotated)
        std::rotate(words.begin() + 17, words.begin() + 19, words.begin() + 22);
    return words;
}

std::unique_ptr<ui::screen> campaign::title_page() {
    auto seen = view();
    auto page = port_pages_service().title(seen);
    return page ? std::move(page) : original_title(); // (there must be somewhere to go back to)
}

std::unique_ptr<ui::screen> campaign::pause_page(hooks::port_pages::pause_answer answer,
                                                 bool practice, bool no_save) {
    auto seen = view();
    return port_pages_service().pause_menu(seen, std::move(answer), practice, no_save);
}

std::unique_ptr<ui::screen> campaign::settings_page() {
    auto seen = view();
    return port_pages_service().settings(seen);
}

std::unique_ptr<ui::screen> campaign::file_dialog_page(bool saving,
                                                       hooks::port_pages::screen_sink sink) {
    if (saving && autosaving_) { // (the screen was asked by a script's save: no dialog)
        make_autosave();
        return nullptr;
    }
    auto seen = view();
    return port_pages_service().file_dialog(seen, saving, std::move(sink));
}

std::unique_ptr<ui::screen> campaign::make_status_page() {
    auto seen = view();
    return pages_service().status_page(seen);
}

std::optional<screens::status_screen::assets> campaign::status_assets() {
    if (!fights_part().flight_math || !ship_part().ship_assets ||
        ending_part().status_words.size() < 20)
        return std::nullopt;
    if (!fights_part().cockpit)
        fights_part().cockpit = load_cockpit();
    if (!ending_part().status_palette)
        ending_part().status_palette = load_named_palette("ships");
    if (!fights_part().cockpit || !ending_part().status_palette)
        return std::nullopt;
    screens::status_screen::assets a;
    a.cockpit.picture = fights_part().cockpit;
    a.cockpit.view = fights_part().cockpit_view;
    a.cockpit.layout = cockpit_layout_in_use();
    a.cockpit.dial_sheets = dial_sheets_in_use();
    a.cockpit.glow_pictures = glow_pictures_of(a.cockpit.layout);
    a.cockpit.lights = fights_part().lights;
    for (std::size_t i = 0; i < a.cockpit.glow_shades.size(); ++i)
        a.cockpit.glow_shades[i] = static_cast<std::uint16_t>(fights_part().glow_shades[i]);
    a.cockpit.blink_tables = fights_part().blink_tables;
    a.palette = *ending_part().status_palette;
    a.math = fights_part().flight_math;
    a.font = message_font_;
    a.words = status_words();
    // (Drawn over the cockpit: a layout that is not keeps the original's places.)
    if (auto layout = content_->window_pages(); layout.over_cockpit())
        a.layout = std::move(layout);
    a.layout.in_full_colour = draws_own_colours();
    // The four resources' icons: pieces of a picture, 19 x 17, in the order of the page's counts.
    if (auto picture = content_->picture(ending_part().status_picture_name)) {
        // (The icons are cut from it byte by byte.)
        if (picture->format == content::pixel_format::rgba8)
            picture = std::make_shared<const content::image>(screens::entries_nearest(
                *picture, a.palette, screens::changing_entries(cockpit_layout_in_use())));
        constexpr std::array<std::array<int, 2>, 4> at{
            {{1, 1}, {1, 0x13}, {0x15, 1}, {0x15, 0x13}}};
        for (std::size_t i = 0; i < 4; ++i) {
            auto& icon = a.icons[i];
            icon.width = 0x13, icon.height = 0x11;
            if (at[i][0] + icon.width > picture->width || at[i][1] + icon.height > picture->height)
                continue;
            for (int y = 0; y < icon.height; ++y) {
                const auto row =
                    picture->pixels.begin() + (at[i][1] + y) * picture->width + at[i][0];
                icon.pixels.insert(icon.pixels.end(), row, row + icon.width);
            }
        }
    }
    return a;
}

std::unique_ptr<ui::screen> campaign::original_status_page() {
    auto a = status_assets();
    if (!a)
        return nullptr;
    const auto state = expedition_of_world();
    screens::status_screen::data d;
    for (std::size_t i = 0; i < 4; ++i)
        d.found[i] = state.resources[i];
    d.goal = resource_goal();
    d.colonies = state.colony;
    for (std::size_t r = 0; r < state.species.size(); ++r) {
        if (!state.species[r].in_cluster)
            continue;
        if (state.species[r].signed_treaty)
            d.treaties.push_back(screens::species_name(strings_, static_cast<int>(r) + 2));
        if (state.species[r].destroyed)
            d.eliminated.push_back(screens::species_name(strings_, static_cast<int>(r) + 2));
    }
    d.time = state.score;
    d.pods = data().numbers.starting_pods; // (until the ship's hold says otherwise)
    for (const auto e : world_.view<survey::mining_hold>())
        d.pods = world_.get<survey::mining_hold>(e).pods;
    for (const auto e : world_.view<variables>())
        if (world_.get<variables>(e).get(world_var::carries_item) != 0)
            d.carried.push_back(status_words()[16]);
    const int table = current_cluster_ == 2 ? 403 : 110;
    d.rating = std::max(0, ending_reckoning().rating(state) * 100 / table);
    congratulate_if_met(d);
    auto page =
        std::make_unique<screens::status_screen>(std::move(*a), std::move(d), instruments());
    page->draw_from(rng_);
    return page;
}

int campaign::resource_goal() {
    // (A game whose program has no such table keeps the first game's goals.)
    if (!data().rules.resource_goals_by_cluster || ending_part().status_goals.empty())
        return current_cluster_ == 2 ? 10 : 5;
    const auto cluster = static_cast<std::size_t>(current_cluster_);
    int goal =
        cluster < ending_part().status_goals.size() ? ending_part().status_goals[cluster] : 0;
    if (current_cluster_ == raised_cluster)
        for (const auto p : world_.view<variables>())
            goal += static_cast<int>(world_.get<variables>(p).get(world_var::goal_raise));
    return goal;
}

void campaign::congratulate_if_met(screens::status_screen::data& page) {
    if (page.colonies == 0 || page.goal <= 0 ||
        !std::all_of(page.found.begin(), page.found.end(), [&](int n) { return n >= page.goal; }))
        return;
    page.congratulation = ending_part().congratulation;
    page.congratulated = [this] {
        for (const auto p : world_.view<variables>())
            world_.get<variables>(p).values[world_var::congratulated] = 1;
    };
}

std::string campaign::mine_from_chart(entt::entity system, int body) {
    // The original's mine key on a planet's information page, refusals in its order.
    auto word = [this](std::size_t i) {
        return i < mining_part().mine_words.size() ? mining_part().mine_words[i] : std::string();
    };
    const auto player = ensure_player(world_);
    auto& info = world_.get<star_system_info>(system);
    auto* deposits = world_.try_get<system_deposits>(system);
    auto& hold = mining_hold_of(player);
    survey::mining_site site;
    site.is_current = world_.get<location>(player).system == system;
    site.minable = info.trailer[2] != 0;
    site.deposit =
        deposits
            ? static_cast<std::uint8_t>(screens::starmap_screen::deposit_of(deposits->slots, body))
            : survey::no_deposit;
    give_site_its_yield(site);
    auto* cargo = world_.try_get<trade::ship_cargo>(player);
    const auto result = mining_service().mine(hold, site, cargo ? &cargo->goods : nullptr);
    mining_changed_hold();
    tell_mining_failed(system, result);
    switch (result) {
    case survey::mine_result::mined:
        deposits->slots[static_cast<std::size_t>(body - 1)] =
            site.deposit; // (mined: so the body has a slot)
        tell_mined(system, survey::deposit_type(site.deposit));
        return {};
    case survey::mine_result::not_in_view:
        return word(0);
    case survey::mine_result::not_here:
        return word(1);
    case survey::mine_result::no_pods:
        return word(2);
    case survey::mine_result::not_minable:
        return word(3);
    case survey::mine_result::no_deposit:
        return word(4);
    case survey::mine_result::already_mined:
        return word(5);
    }
    return {};
}

void campaign::mining_changed_hold() {
    // (A ship of the game's own shape keeps its loose parts as the hold's counts, which a game's
    // mining rule may have spent: the ship's spares follow.)
    if (ships().player_model().declared())
        hold_into_spares();
}

void campaign::tell_mined(entt::entity system, int type) {
    publish(hooks::deposit_mined{{world_.get<star_system_info>(system).index}, type});
    tell_compared("mined");
}

std::unique_ptr<ui::screen> campaign::make_system_cockpit(entt::entity system) {
    if (system == entt::null || !world_.valid(system) || !world_.all_of<star_system_info>(system))
        return make_cockpit(entt::null);
    const auto& info = world_.get<star_system_info>(system);
    if (info.species != player_species)
        fights_part().greeting = arrival_words(system);
    if (is_alien(info.species) && info.trailer[3] == 0)
        if (auto near = make_combat(info.species, fleet_level(info), true, system))
            return stays_after_win(std::move(near));
    return make_cockpit(system);
}

bool campaign::flow_answers_probe(entt::entity system) {
    hooks::flow_event event;
    event.what = hooks::flow_event::kind::named;
    event.name = "probe";
    event.cluster = current_cluster_;
    event.system = system;
    auto seen = view();
    return flow_service().next(seen, event).has_value();
}

bool campaign::scan_refused_by(int species) {
    const auto& rule = data().attack_rule_of(current_cluster_, species);
    if (rule.what != attack_rule::kind::standing)
        return false;
    // (A standing that would make the species attack, whatever the draw says, is a feud.)
    auto certain = rule;
    certain.chance.mask = 0;
    certain.chance.percent = 0;
    const auto& vars = world_.get<variables>(ensure_player(world_)).values;
    return species_attacks(
        certain, species,
        [&](int of, unsigned offset) {
            const auto name = data().layout.variable(of, offset);
            return static_cast<int>(vars.count(name) ? vars.at(name) : 0);
        },
        [] { return 0; });
}

void campaign::scan_system(entt::entity system) {
    if (!content_ || !content_->system_view().hide_unscanned)
        return;
    auto& info = world_.get<star_system_info>(system);
    auto& fields = world_.get_or_emplace<system_fields>(system).values;
    if (fields["probed"] == 0) {
        fields["probed"] = 1; // (the first probe reads who is there and where)
        if (content_->system_view().scan_probes > 1)
            return; // (a game whose scan takes two probes reads no more)
    }
    if (info.trailer[2] != 0)
        return;
    const int species = info.trailer[3] != 0 ? no_species : info.species;
    // (A people in feud keep the scan of their home worlds from the ship; their colonies are open
    // to it.)
    if (is_alien(species) && info.trailer[5] == 2 && scan_refused_by(species))
        scan_refused_ = true;
    else
        info.trailer[2] = 1; // (scanned: the deposits are read)
}

std::unique_ptr<ui::screen> campaign::probe_page_of(entt::entity system) {
    if (!flow_answers_probe(system))
        return nullptr;
    scan_refused_ = false;
    scan_system(system);
    auto page = raise_flow_event("probe", system);
    scan_refused_ = false;
    return page;
}

bool campaign::system_page_offers_flying() const {
    if (default_pages_ && content_ &&
        (!has_subsystem(subsystem_names::fights) || !ship_part().ship_assets ||
         !fights_part().flight_math))
        return false;
    if (!content_ || !content_->gives_system_view())
        return true;
    const auto& left_out = content_->system_view().left_out;
    return std::ranges::find(left_out, 3) == left_out.end(); // (the menu's fourth line is Fly)
}

std::unique_ptr<ui::screen> campaign::make_flying_page(entt::entity system) {
    // (A pack's game is the common module with a content source of its own.)
    return default_pages_ && content_ ? make_system_cockpit(system) : make_flight();
}

std::unique_ptr<ui::screen> campaign::make_system_screen(entt::entity system) {
    // A pack's game (on the common module) offers only what it has, whatever layout its page has:
    // no flying without a cockpit and fights, no ship viewer without the ship's models. A pack that
    // gives no layout for the page gets the default one.
    const bool pack_game = default_pages_ && content_;
    const bool plain = pack_game && !content_->gives_system_view();
    const bool shows_ships = ship_part().ship_assets && fights_part().flight_math;
    const bool can_fly = !pack_game || (has_subsystem(subsystem_names::fights) && shows_ships);
    const bool can_view = !pack_game || (has_subsystem(subsystem_names::ship) && shows_ships &&
                                         !ship_part().viewer_species.empty());
    auto page = std::make_unique<screens::system_screen>(
        screens::environment{world_, strings_}, system,
        [this](int species) { return make_conversation(species); },
        [this](int species) { return make_trade(species); },
        can_view ? screens::system_screen::ship_factory([this] { return make_ship_view(); })
                 : nullptr,
        can_fly ? screens::system_screen::ship_factory(
                      [this, system] { return make_flying_page(system); })
                : nullptr,
        [this](int species, entt::entity at) {
            const auto& info = world_.get<star_system_info>(at);
            // A home world's base brings the fleet of the first kind of fight, a colony's the
            // second.
            return make_combat(species, fleet_level(info), false, at);
        });
    // (A game's flow may take flying from the page to a screen of its own, the `fly` event; the
    // original games' flow says nothing, and flying opens the flight view over the page.)
    if (can_fly)
        page->set_fly_leaves([this, system] { return raise_flow_event("fly", system); });
    page->set_file_dialog(page_file_keys(), page_refusal());
    page->set_starting_pods(data().numbers.starting_pods);
    page->set_scan_refused(scan_refused_);
    if (data().systems.declared)
        page->set_deposit_yields(deposit_yields());
    page->set_miner([this, system](survey::mining_hold& hold, survey::mining_site& site,
                                   trade::holdings* cargo) {
        const auto result = mining_service().mine(hold, site, cargo);
        mining_changed_hold();
        tell_mining_failed(system, result);
        return result;
    });
    page->set_mined([this, system](int type) { tell_mined(system, type); });
    // (A game that travels burns fuel, and its pages say how much is aboard, in the chart's words.)
    const bool offers_fuel = has_subsystem(subsystem_names::travel);
    if (content_) {
        if (plain) {
            // (The page has a picture area where the pack has this system's picture, as
            // pictures/systems/<name>.png, its key in lower case or its plain form.)
            const auto& named = world_.get<star_system_info>(system).key();
            std::shared_ptr<const content::image> found = system_picture("systems", named);
            page->set_default_page(*default_page_metrics());
            if (found)
                page->set_picture(std::move(found));
            page->set_menu_scheme(menu_scheme());
            page->set_mining_offered(has_subsystem(subsystem_names::mining));
        } else {
            auto given = content_->system_view();
            // (A pack's own layout has the lines its game cannot do closed up, as if it listed them
            // in `menu_without`, unless it keeps them with `show_closed_lines`.)
            if (pack_game && !given.show_closed_lines) {
                const std::array<bool, 5> offered{
                    has_subsystem(subsystem_names::talks), has_subsystem(subsystem_names::trade),
                    has_subsystem(subsystem_names::mining), can_fly, can_view};
                for (int what = 0; what < 5; ++what)
                    if (!offered[static_cast<std::size_t>(what)] &&
                        std::ranges::find(given.left_out, what) == given.left_out.end())
                        given.left_out.push_back(what);
            }
            page->set_layout(given);
        }
        page->set_words(content_->screens().system_page);
        if (offers_fuel) {
            // (Where the game gives no words for it, the default page has its own.)
            const auto& told = chart_part().chart_text;
            const bool given = told.size() > 1 && !told[1].empty();
            page->set_fuel_aboard(plain && !given ? core::tr("campaign_chart.fuel_aboard")
                                                  : chart_journey_words().fuel_onboard,
                                  [this] {
                                      int fuel = 0;
                                      for (const auto e : world_.view<trade::ship_cargo>())
                                          fuel = world_.get<trade::ship_cargo>(e).fuel;
                                      return fuel;
                                  });
        }
        const auto& info = world_.get<star_system_info>(system);
        const auto& descriptions = content_->screens().system_page.descriptions;
        if (static_cast<std::size_t>(info.index) < descriptions.size())
            page->set_description(descriptions[static_cast<std::size_t>(info.index)]);
        if (const auto& area = content_->system_view().picture) {
            // (The system's name in lower case where the pack has that picture, else its plain
            // file name; a missing picture is told by the last.)
            std::string name;
            auto picture = system_picture(area->folder, info.key(), &name);
            // (One in full colour brings no colours for the page's words: they are the game's.)
            if (picture && picture->format == content::pixel_format::rgba8)
                if (const auto colours = content_->game_colours(); colours && *colours)
                    page->set_colours(**colours);
            if (picture)
                page->set_picture(std::move(picture));
            else if (missing_pictures_.insert(name).second)
                std::fputs(core::tr("campaign_chart.system_page_has_no_picture", {name}).c_str(),
                           stderr);
        }
    }
    // (Lines of the game's own, such as going aboard a ship the tug lies by: only on the page of
    // the system the ship is at, and never while a journey, a meeting or a fight is on.)
    bool journeying = false;
    if (has_subsystem(subsystem_names::travel))
        journeying = travelling().journey().active;
    const auto* const cockpit = cockpit_in_hand();
    const bool fighting =
        cockpit && (cockpit->may_fight() || cockpit->driving() || cockpit->coming_in());
    if (system == ship_system() && !encounter_ && !journeying && !fighting) {
        auto seen = view();
        for (auto& line : menu_lines_service().below(seen, page->name()))
            page->add_line(std::move(line.item.label),
                           [choose = std::move(line.choose)]() -> std::unique_ptr<ui::screen> {
                               auto action = choose();
                               return std::move(action.next);
                           });
    }
    return page;
}

std::unique_ptr<ui::screen> campaign::make_page_here() {
    for (const auto e : world_.view<location>()) {
        const auto at = world_.get<location>(e).system;
        if (at != entt::null)
            return make_system_screen(at);
    }
    return nullptr;
}

bool campaign::treaty_with(int species) const {
    for (const auto e : world_.view<variables>()) {
        const auto& vars = world_.get<variables>(e);
        if (vars.get("treaty." + std::to_string(species)) != 0 ||
            vars.get(hooks::species_layout::named(species, "treaty")) != 0)
            return true;
    }
    return false;
}

std::unique_ptr<ui::screen> campaign::travel_to(entt::entity to, std::string& refusal) {
    const auto player = ensure_player(world_);
    if (auto sprung = spring_drive_trap(*ships().player_model()); !sprung.empty()) {
        spares_into_hold();
        refusal = std::move(sprung);
        return nullptr;
    }
    {
        // The chosen system is where the ship is: the original's drive key says there is nowhere
        // to go (the system has no page of its own).
        const auto& there = world_.get<star_system_info>(to);
        const auto here = ship_position();
        if (there.x == here[0] && there.y == here[1] && there.z == here[2]) {
            refusal = travel_words(12);
            return nullptr;
        }
    }
    if (auto why = rules_refuse_journey(to); !why.empty()) {
        refusal = std::move(why);
        return nullptr;
    }
    if (world_.get<trade::ship_cargo>(player).fuel <= 0 ||
        (data().rules.journeys_must_be_paid && world_.get<trade::ship_cargo>(player).fuel <
                                                   fuel_for_journey(*ships().player_model(), to))) {
        refusal = travel_words(13);
        return nullptr;
    }
    const auto note = rules_journey_note(to);
    const int from = here_number();
    begin_journey(to);
    tell_set_out(from, to);
    return with_drive_note(drive_on(), note);
}

int campaign::system_number(entt::entity system) const {
    if (system == entt::null || !world_.valid(system) || !world_.all_of<star_system_info>(system))
        return -1;
    return world_.get<star_system_info>(system).index;
}

int campaign::here_number() const {
    for (const auto p : world_.view<player_tag, location>())
        return system_number(world_.get<location>(p).system);
    return -1;
}

void campaign::tell_set_out(int from, entt::entity to) {
    if (const auto left = std::exchange(chart_left_, nullptr))
        left();
    if (!events_ || untold_)
        return;
    const int there = system_number(to);
    publish(
        hooks::journey_chosen{from, there, static_cast<int>(travelling().journey().legs.size())});
    publish(hooks::departed{from, there});
}

std::unique_ptr<ui::screen> campaign::out_of_the_drive(std::unique_ptr<ui::screen> next) {
    // (A rush the hail went on in, its fleet giving no talk, has not left the drive; a cockpit that
    // plays its coming out of it tells that itself.)
    const auto* const cockpit = dynamic_cast<const screens::combat_screen*>(next.get());
    if (next && !(cockpit && (cockpit->driving() || cockpit->coming_in())))
        tell_drive_exit(*next, entt::null);
    return next;
}

void campaign::tell_drive_exit(ui::screen& shown, entt::entity system) {
    if (!events_ || untold_ || !events_->heard<hooks::drive_exit>())
        return;
    // (A cockpit the ship comes out into shows it coming out: a 3D scene placed instead of that
    // has the ship stand in it at once. Not one where a fight may come: the scene would wait for
    // its end, and the drop-out would be lost.)
    shown.tell_when_shown(exit_told, [this, at = system_number(system), shown = &shown] {
        auto* const cockpit = dynamic_cast<screens::combat_screen*>(shown);
        hooks::drive_exit told{at, cockpit && cockpit->coming_in() && !cockpit->may_fight()};
        if (told.replaceable)
            told.placing.replace = [cockpit] { cockpit->come_out_at_once(); };
        publish(std::move(told));
    });
}

std::unique_ptr<ui::screen> campaign::with_drive_note(std::unique_ptr<ui::screen> rush,
                                                      const std::string& note) {
    if (!note.empty())
        if (auto* const cockpit = dynamic_cast<screens::combat_screen*>(rush.get()))
            cockpit->say(note);
    return rush;
}

void campaign::tell_at_system(bool departing) {
    for (const auto p : world_.view<player_tag, location>())
        if (const auto at = world_.get<location>(p).system;
            at != entt::null && world_.valid(at) && world_.all_of<star_system_info>(at)) {
            auto seen = view();
            world_event_service().at_system(seen, at, departing);
        }
}

std::function<bool()> campaign::probe_payment() {
    const int probe_item = data().items && !data().fight_shape.probe_item.empty()
                               ? data().items->find(data().fight_shape.probe_item)
                               : -1;
    if (probe_item < 0)
        return nullptr;
    return [this, probe_item] {
        auto& cargo = world_.get_or_emplace<trade::ship_cargo>(ensure_player(world_));
        if (cargo.goods.count(probe_item) <= 0)
            return false;
        cargo.goods.add(probe_item, -1);
        hold_into_spares(); // (the ship's own count of its loose things follows the hold)
        return true;
    };
}

void campaign::begin_journey(entt::entity to) {
    end_encounter("left");
    if (berth_ahead_ && berth_ahead_->system != to)
        berth_ahead_.reset();
    tell_at_system(true);
    travelling().journey() = {};
    for (const auto p : world_.view<player_tag, location>())
        if (world_.get<location>(p).system != entt::null)
            travel_part().journey_from = world_.get<location>(p).system;
    travelling().journey().to = to;
    travelling().journey().legs = legs_for(journey_distance(to));
    const auto from = ship_position();
    for (std::size_t i = 0; i < 3; ++i)
        travelling().journey().at.sixteenths[i] = static_cast<std::int16_t>(from[i] * 16);
    travelling().journey().at.whole = from;
    travelling().journey().start = from;
    travelling().journey().active = true;
    travelling().ship_adrift() = false; // (from here the ship is wherever the journey has it)
}

// Why the emergency spindrive will not do (in the order the original asks): no working navigator,
// nowhere chosen to go, or no fuel.
void campaign::aim_at_chosen_system() {
    if (const auto kept = system_kept_chosen(); kept != entt::null)
        travelling().journey().to = kept;
}

entt::entity campaign::system_kept_chosen() {
    const auto kept = world_.get<variables>(ensure_player(world_)).get(world_var::chart_selected);
    return kept > 0 ? system_numbered(world_, kept - 1) : entt::null;
}

std::string campaign::rules_refuse_journey(entt::entity to) {
    // (A game whose rules refuse no journey is not asked, and its travel rules are not asked for
    // the legs.)
    if (!world_event_service().refuses_journeys())
        return {};
    entt::entity from = entt::null;
    for (const auto p : world_.view<player_tag, location>())
        from = world_.get<location>(p).system;
    const int legs = static_cast<int>(legs_for(journey_distance(to)).size());
    auto seen = view();
    return world_event_service().refuse_journey(seen, from, to, legs);
}

std::string campaign::rules_journey_note(entt::entity to) {
    if (!world_event_service().notes_journeys() || to == entt::null || !world_.valid(to) ||
        !world_.all_of<star_system_info>(to))
        return {};
    entt::entity from = entt::null;
    for (const auto p : world_.view<player_tag, location>())
        from = world_.get<location>(p).system;
    if (from == to)
        return {}; // (nowhere to go)
    const int legs = static_cast<int>(legs_for(journey_distance(to)).size());
    auto seen = view();
    return world_event_service().journey_note(seen, from, to, legs);
}

std::string campaign::emergency_refusal(const combat::ship_model& ship) {
    // (The ship says whether its navigator works and, if not, whether it has a spare for it.)
    if (const auto navigator = ship.navigator(); navigator != combat::navigator_state::ready)
        return travel_words(navigator == combat::navigator_state::none_spare ? 11 : 10);
    const auto here = ship_position();
    if (travelling().journey().to == entt::null || !world_.valid(travelling().journey().to) ||
        !world_.all_of<star_system_info>(travelling().journey().to))
        return travel_words(12);
    const auto& there = world_.get<star_system_info>(travelling().journey().to);
    if (there.x == here[0] && there.y == here[1] && there.z == here[2])
        return travel_words(12);
    if (auto why = rules_refuse_journey(travelling().journey().to); !why.empty())
        return why;
    for (const auto e : world_.view<trade::ship_cargo>())
        if (world_.get<trade::ship_cargo>(e).fuel <= 0 ||
            (data().rules.journeys_must_be_paid &&
             world_.get<trade::ship_cargo>(e).fuel <
                 fuel_for_journey(ship, travelling().journey().to)))
            return travel_words(13);
    return {};
}

int campaign::species_in_sight(entt::entity system) const {
    const auto& info = world_.get<star_system_info>(system);
    const auto* state = world_.try_get<system_state>(system);
    if (info.trailer[3] != 0 || (state && state->bytes[34] != 0xFF))
        return 0;
    return info.species;
}

std::string campaign::arrival_words(entt::entity system) const {
    const auto& info = world_.get<star_system_info>(system);
    const int species = species_in_sight(system);
    bool known = species == player_species ||
                 (species == no_species && info.trailer[2] != 0); // (an empty system once surveyed)
    for (const auto p : world_.view<variables>())
        known = known ||
                (is_alien(species) &&
                 world_.get<variables>(p).get(hooks::species_layout::named(species, "met")) != 0);
    return known ? travel_words(entering_words) + info.name : travel_words(entering_unknown_words);
}

std::string campaign::attack_words(int species) const {
    for (const auto p : world_.view<variables>())
        if (world_.get<variables>(p).get(hooks::species_layout::named(species, "met")) != 0)
            return screens::species_name(strings_, species) + travel_words(attacking_words);
    return travel_words(unknown_attacking_words);
}

int campaign::fuel_for_leg(const combat::ship_model& ship, int length) const {
    if (const auto own = ship.fuel_for(length))
        return *own;
    return travel_service().fuel_for(length, ship.drive_working());
}

int campaign::fuel_for_journey(const combat::ship_model& ship, entt::entity to) const {
    const int distance = journey_distance(to);
    if (!data().rules.journeys_must_be_paid)
        return fuel_for_leg(ship, distance);
    int total = 0;
    for (const int leg : legs_for(distance))
        total += fuel_for_leg(ship, leg);
    return total;
}

std::string campaign::spring_drive_trap(combat::ship_model& ship) {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    if (vars[world_var::drive_trapped] == 0)
        return {};
    vars[world_var::drive_trapped] = 0;
    ship.hit(combat::hit_effect::breaks, trap_harm, rng_);
    return travel_words(trap_words);
}

// Out of the fight on the drive: on to the chosen system.
std::unique_ptr<ui::screen> campaign::plain_spindrive(const combat::ship_model& ship,
                                                      int missiles) {
    ships().player_model() = combat::ship_holder(ship.clone());
    spares_into_hold();
    for (const auto entity : world_.view<trade::ship_cargo>())
        world_.get<trade::ship_cargo>(entity).missiles = missiles;
    const auto note = rules_journey_note(travelling().journey().to);
    const int from = here_number();
    begin_journey(travelling().journey().to);
    tell_set_out(from, travelling().journey().to);
    return with_drive_note(drive_on(), note);
}

// On at a price: ten hits of one point each on the ship, then on to the chosen system.
std::unique_ptr<ui::screen> campaign::emergency_spindrive(bool in_battle, combat::ship_model& ship,
                                                          int missiles, core::rng& rng,
                                                          screens::combat_screen& cockpit) {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    if (in_battle) // (running from a fight is remembered)
        vars[world_var::escape_cost] += 6;
    // Ten hits, each with a line of the components lost so far.
    std::vector<screens::combat_screen::drive_hit> hits;
    int lost = 0;
    for (int i = 0; i < 10; ++i) {
        const bool broke = ship.hit(combat::hit_effect::breaks, 1, rng) == 0;
        lost += broke;
        hits.push_back(
            {std::to_string(lost) + travel_words(16), broke, combat::ship_holder(ship.clone())});
    }
    ships().player_model() = combat::ship_holder(ship.clone());
    spares_into_hold();
    for (const auto entity : world_.view<trade::ship_cargo>())
        world_.get<trade::ship_cargo>(entity).missiles = missiles;
    const auto to = travelling().journey().to;
    cockpit.show_drive_hits(std::move(hits), [this, to] {
        const auto note = rules_journey_note(to);
        const int from = here_number();
        begin_journey(to);
        tell_set_out(from, to);
        return with_drive_note(drive_on(), note);
    });
    return nullptr;
}

std::unique_ptr<ui::screen> campaign::drive_view(std::unique_ptr<ui::screen> next, int frames) {
    if (!next)
        return next;
    travelling().drive_frames() = frames;
    travelling().drive_next() = std::make_shared<std::unique_ptr<ui::screen>>(std::move(next));
    auto rush = make_cockpit(entt::null);
    travelling().drive_frames() = 0;
    if (!rush) {
        auto kept = std::move(*travelling().drive_next());
        travelling().drive_next().reset();
        return kept;
    }
    return rush;
}

// The legs are flown and then the rush is shown, which leads to what they came to. Where the
// game's arrivals wait for the drive, a journey that ends at its system leaves what the arrival
// leads to unmade until the rush is over.
std::unique_ptr<ui::screen> campaign::drive_on(bool in_the_drive) {
    std::function<std::unique_ptr<ui::screen>()> arrival;
    if (data().rules.arrivals_wait_for_the_drive)
        arrival_waits_ = &arrival;
    const auto from = travelling().journey().next;
    auto next = fly_on();
    arrival_waits_ = nullptr;
    const int frames = drive_frames_for(from, travelling().journey().next);
    std::unique_ptr<ui::screen> rush;
    if (!arrival) {
        rush = drive_view(std::move(next), frames);
    } else {
        drive_arrival_ = arrival;
        travelling().drive_frames() = frames;
        rush = make_cockpit(entt::null);
        travelling().drive_frames() = 0;
        drive_arrival_ = nullptr;
        if (!rush)
            return arrival();
    }
    if (in_the_drive)
        if (auto* const cockpit = dynamic_cast<screens::combat_screen*>(rush.get());
            cockpit && cockpit->driving())
            cockpit->continue_drive();
    return rush;
}

int campaign::drive_frames_for(std::size_t from, std::size_t to) const {
    const int legs = static_cast<int>(travelling().journey().legs.size());
    const int whole = 100 + 8 * std::max(0, legs - 2);
    if (!data().rules.journey_meetings || legs <= 0)
        return whole;
    // (The legs flown from `from` to `to` have their share: the shares of a journey's stretches
    // make its whole rush.)
    const int a = std::clamp(static_cast<int>(from), 0, legs),
              b = std::clamp(static_cast<int>(to), 0, legs);
    return std::max(1, whole * b / legs - whole * a / legs);
}

std::unique_ptr<ui::screen> campaign::go_on(bool in_the_drive) {
    return data().rules.journey_meetings ? drive_on(in_the_drive) : fly_on();
}

namespace {
/// A cockpit reached by the spindrive shows the ship coming out of it.
std::unique_ptr<ui::screen> out_of_drive(std::unique_ptr<ui::screen> next) {
    if (auto* cockpit = dynamic_cast<screens::combat_screen*>(next.get()))
        cockpit->come_out_of_drive();
    return next;
}
} // namespace

// A fleet met on a journey is hailed: its conversation opens with no system to be at, and its end
// decides. The talk's `hostile` variable is 2 when the fleet attacks (the fight is made by
// `fight`); otherwise the fleet lets the ship go and the journey goes on.
std::unique_ptr<ui::screen> campaign::hail_fleet(int species, int level,
                                                 std::function<std::unique_ptr<ui::screen>()> fight,
                                                 bool goes_on_without_talk) {
    (void)level;
    const auto player = ensure_player(world_);
    auto& vars = world_.get<variables>(player).values;
    vars["hostile"] = 0;
    vars[hooks::journey_meeting_variable] = 1;
    talks_part().teleported = false;
    auto contact = make_conversation(species, 1, false, true);
    if (!contact) {
        vars[hooks::journey_meeting_variable] = 0;
        // (In the flow a fleet that did not decide to attack does not turn into a fight for want of
        // a talk.)
        return goes_on_without_talk ? go_on(false) : fight();
    }
    return std::make_unique<then_screen>(
        std::move(contact),
        [this, species, fight = std::move(fight)]() -> std::unique_ptr<ui::screen> {
            const auto who = ensure_player(world_);
            auto& talked = world_.get<variables>(who).values;
            talked[hooks::journey_meeting_variable] = 0;
            const bool attacks = std::exchange(talked["hostile"], 0) == 2;
            hooks::flow_event event;
            event.what = hooks::flow_event::kind::talk_ended;
            event.cluster = current_cluster_;
            event.species = species;
            if (auto elsewhere = follow_flow(event)) {
                travelling().journey().active = false;
                return elsewhere;
            }
            return attacks ? fight() : go_on(false);
        });
}

bool campaign::can_fly_fights() const {
    return has_subsystem(subsystem_names::fights) && has_subsystem(subsystem_names::ship) &&
           fights_part().fight_ready && ship_part().ship_assets && fights_part().flight_math &&
           fights_part().hit_boxes && fights_part().weapon_stats;
}

bool campaign::leg_meets_a_fleet() {
    const auto* const table = data().encounters_of(current_cluster_);
    if (!table)
        return false;
    const int drawn = static_cast<int>(rng_.next15());
    return table->meet_percent > 0 ? drawn % 100 < table->meet_percent
                                   : drawn % table->meet_one_in == 0;
}

bool campaign::attack_rolled(int species) {
    const auto& now = world_.get<variables>(ensure_player(world_)).values;
    return travel_service().attacks(
        current_cluster_, species, data().attack_rule_of(current_cluster_, species),
        [&](int of, unsigned offset) {
            const auto name = data().layout.variable(of, offset);
            return static_cast<int>(now.count(name) ? now.at(name) : 0);
        },
        [this] { return static_cast<int>(rng_.next15()); });
}

std::unique_ptr<ui::screen> campaign::attack_screen(int species, int level, bool from_the_drive) {
    // The ship is pulled out of the drive, the journey ending where it is, and the cockpit says
    // who is attacking. (A ship that is out of it already, held by a meeting, falls no more.)
    const bool was_flying = travelling().journey().active;
    travelling().journey().active = false;
    auto fight = stays_after_win(make_combat(species, level, false));
    if (!fight) {
        // (No fight can be made: the journey is as it was, for the caller to go on with.)
        travelling().journey().active = was_flying;
        return nullptr;
    }
    if (from_the_drive) {
        fight = out_of_drive(std::move(fight));
        tell_drive_exit(*fight, entt::null);
    }
    if (auto* cockpit = dynamic_cast<screens::combat_screen*>(fight.get())) {
        if (from_the_drive &&
            (data().rules.meetings_show_the_fleet || data().rules.journey_meetings))
            cockpit->show_the_fleet();
        cockpit->say(attack_words(species));
    }
    return fight;
}

// The ship is held in its cockpit by a fleet that may be hailed and the pilot may fly: a key hails
// it (its conversation decides between a fight and flying on), the ship standing still has the
// attack rolled by the fleet's rule, and a rise in speed approaches it.
std::unique_ptr<ui::screen> campaign::flown_meeting(int species, int level, bool engaged,
                                                    bool from_the_drive) {
    const auto* const traits = data().traits(species);
    if (!traits)
        return nullptr;
    const auto words = content_->fight().hails.find(traits->name);
    const auto none = supply::hail_lines{};
    const auto& lines = words == content_->fight().hails.end() ? none : words->second;
    auto near = stays_after_win(make_combat(species, level, false));
    auto* const cockpit = dynamic_cast<screens::combat_screen*>(near.get());
    if (!cockpit)
        return nullptr;
    // (The ship was dropped out of the drive into this meeting: the fight that follows it has no
    // second fall.)
    const auto announce = [this, species, level]() -> std::unique_ptr<ui::screen> {
        return attack_screen(species, level, false);
    };
    screens::combat_screen::meeting_plan plan;
    plan.on_hail = [this, species, level, announce] {
        return hail_fleet(species, level, announce);
    };
    if (data().rules.probes_always_spend) {
        plan.spend_probe = probe_payment();
        plan.no_probe_line = probe_none_text_;
    }
    // The ship has stood still: the fleet's rule is rolled; a fleet that attacks opens its fight,
    // any other lets the ship go on. (A fleet that has engaged the ship already attacks: its rule
    // was rolled as it engaged.)
    plan.on_still = [this, species, announce, engaged]() -> std::unique_ptr<ui::screen> {
        return engaged || attack_rolled(species) ? announce() : fly_on();
    };
    plan.engaged = engaged;
    // The ship has approached: a fleet of warriors warns it off and fights; any other hails it and
    // asks what it is doing.
    plan.approach_line = lines.approach;
    plan.on_approach = traits->warrior
                           ? screens::combat_screen::next_fn(announce)
                           : screens::combat_screen::next_fn([this, species, level, announce] {
                                 return hail_fleet(species, level, announce);
                             });
    // The ship drops out of the drive once, into this meeting and with the fleet in the cockpit's
    // table (a meeting a saved game is held in has the ship out of it already).
    if (from_the_drive) {
        cockpit->come_out_of_drive();
        tell_drive_exit(*cockpit, entt::null);
    }
    if (data().rules.meetings_show_the_fleet)
        cockpit->show_the_fleet();
    cockpit->meet(lines.passing, std::move(plan));
    return near;
}

// The journey a saved game was made on (in a meeting or a warning): set out from where it set out,
// as far as the leg the fleet was met at.
bool campaign::resume_journey(const hooks::screen_args& args) {
    const int next = args.number("next", 0);
    const auto to = args.system;
    if (next < 1 || to == entt::null || !world_.valid(to) || !world_.all_of<star_system_info>(to))
        return false;
    const auto& target = world_.get<star_system_info>(to);
    auto& journey = travelling().journey();
    journey = {};
    journey.to = to;
    journey.start = {static_cast<std::int16_t>(args.number("start_x", 0)),
                     static_cast<std::int16_t>(args.number("start_y", 0)),
                     static_cast<std::int16_t>(args.number("start_z", 0))};
    journey.legs = legs_for(system_distance(
        target.x - journey.start[0], target.y - journey.start[1], target.z - journey.start[2]));
    if (static_cast<std::size_t>(next) > journey.legs.size())
        return false;
    const std::array<std::int16_t, 3> destination{target.x, target.y, target.z};
    const int stages = static_cast<int>(journey.legs.size()) - 1;
    for (std::size_t i = 0; i < 3; ++i)
        journey.at.sixteenths[i] = static_cast<std::int16_t>(journey.start[i] * 16);
    journey.at.whole = journey.start;
    for (int k = 0; k < next && k < stages; ++k)
        journey.at = journey_step(journey.at, destination, stages, k);
    journey.next = static_cast<std::size_t>(next);
    journey.active = true;
    travelling().ship_adrift() = false;
    travelling().space_position() = journey.at.whole;
    for (const auto p : world_.view<player_tag, location>())
        world_.get<location>(p).system = entt::null;
    end_the_visit();
    return true;
}

// A meeting a saved game was made in: the journey is the one the ship was on, and the cockpit holds
// the ship as it held it.
std::unique_ptr<ui::screen> campaign::resume_meeting(const hooks::screen_args& args) {
    const int species = args.number("species", no_meeting), level = args.number("level", 3);
    if (!is_alien(species) || !resume_journey(args))
        return nullptr;
    auto& journey = travelling().journey();
    // (A save from before a meeting could follow a warning has no `engaged`: the meeting rolls.)
    auto held = flown_meeting(species, level, args.number("engaged", 0) != 0, false);
    if (auto* const cockpit = dynamic_cast<screens::combat_screen*>(held.get())) {
        screens::combat_screen::meeting_state state;
        state.still = args.number("still", 0);
        state.approach_left = args.number("approach_left", -1);
        state.stood = args.number("stood", 0) != 0;
        state.speed = args.number("speed", 0);
        state.throttle = args.number("throttle", 0);
        state.least = args.number("least", 0);
        cockpit->restore_meeting(state);
    } else {
        journey.active = false;
    }
    return held;
}

// The ship stays in the drive with the fleet near: the cockpit of the rush, warned. A fleet that
// engages drops the ship out into the meeting with it (engaged: standing still is no escape), the
// probe drops it out into the hail, and a warning that runs out leaves the fleet behind (it is not
// beaten: a later leg may meet it again by the encounters' rule) and the journey goes on.
std::unique_ptr<ui::screen> campaign::warning_in_drive(int species, int level, int engage_at,
                                                       int run) {
    const auto* const traits = data().traits(species);
    if (!traits)
        return nullptr;
    const auto words = content_->fight().hails.find(traits->name);
    const auto none = supply::hail_lines{};
    const auto& lines = words == content_->fight().hails.end() ? none : words->second;
    travelling().drive_frames() = std::max(1, data().fight_numbers.meeting_warn_frames);
    travelling().drive_next() = std::make_shared<std::unique_ptr<ui::screen>>();
    auto warned = make_cockpit(entt::null);
    travelling().drive_frames() = 0;
    travelling().drive_next().reset();
    auto* const cockpit = dynamic_cast<screens::combat_screen*>(warned.get());
    if (!cockpit || !cockpit->driving())
        return nullptr;
    const auto announce = [this, species, level]() -> std::unique_ptr<ui::screen> {
        return attack_screen(species, level);
    };
    screens::combat_screen::warning_plan plan;
    plan.on_probe = [this, species, level, announce] {
        return out_of_the_drive(hail_fleet(species, level, announce));
    };
    // (A game whose rules ask a price for it: one of the probe's item, from the hold.)
    if (data().rules.warning_probe_spends || data().rules.probes_always_spend) {
        plan.spend_probe = probe_payment();
        plan.no_probe_line = probe_none_text_;
    }
    plan.on_engage = [this, species, level]() -> std::unique_ptr<ui::screen> {
        if (auto held = flown_meeting(species, level, true))
            return held;
        return attack_screen(species, level);
    };
    plan.on_passed = [this] { return fly_on(); };
    plan.engage_at = engage_at;
    plan.species = species;
    plan.level = level;
    cockpit->warn(lines.warning.empty() ? lines.passing : lines.warning, std::move(plan));
    if (run > 0)
        cockpit->restore_warning({run, engage_at, species, level});
    return warned;
}

// The ship is met by a fleet and stays its own: the cockpit is flown as any is while the fleet is
// near, and the fleet's time decides (see `combat_screen::meet_open`). The cockpit is at no system,
// where the journey is, and says no notice.
std::vector<int> campaign::legs_for(int distance) const {
    if (data().rules.journey_meetings)
        if (const auto* const table = data().encounters_of(current_cluster_))
            return even_journey_legs(distance, table->leg_length);
    return travel_service().legs(distance);
}

int campaign::meeting_frames(int species) const {
    const auto* const table = data().encounters_of(current_cluster_);
    const int seconds = travel_service().meeting_seconds(current_cluster_, species,
                                                         table ? table->meeting_seconds : 10);
    return std::max(1, seconds) * 15;
}

std::unique_ptr<ui::screen> campaign::open_meeting(int species, int level, int engage_at, int run,
                                                   int length, bool hailed) {
    const auto* const traits = data().traits(species);
    if (!traits)
        return nullptr;
    const bool by_the_flow = data().rules.journey_meetings;
    const bool attacks = engage_at >= 0;
    // (The meeting's time is asked of the rules once, and kept: a save keeps it, and a load does
    // not ask again.)
    const int frames = by_the_flow
                           ? (length > 0 ? length : meeting_frames(species))
                           : std::max({1, data().fight_numbers.meeting_warn_frames, engage_at + 1});
    if (by_the_flow && attacks)
        engage_at = frames; // (the ambush comes as the time ends)
    const auto words = content_->fight().hails.find(traits->name);
    const auto none = supply::hail_lines{};
    const auto& lines = words == content_->fight().hails.end() ? none : words->second;
    journey_cockpit_ = true;
    auto met = make_cockpit(entt::null);
    journey_cockpit_ = false;
    auto* const cockpit = dynamic_cast<screens::combat_screen*>(met.get());
    if (!cockpit)
        return nullptr;
    // (Whatever the fight with the fleet is made of, a fleet that cannot be fought lets the ship go
    // on.)
    const auto announce = [this, species, level, by_the_flow]() -> std::unique_ptr<ui::screen> {
        if (auto fight = attack_screen(species, level, false))
            return fight;
        return by_the_flow ? go_on(false) : nullptr;
    };
    screens::combat_screen::warning_plan plan;
    // (In the flow a species that is not hailable takes no hail: the key does nothing but say so.)
    if (!by_the_flow || traits->hailable)
        plan.on_probe = [this, species, level, announce, by_the_flow, attacks] {
            return hail_fleet(species, level, announce, by_the_flow && !attacks);
        };
    if (by_the_flow) {
        // (A fleet with no talk to open gets no answer either: the meeting goes on.) In the flow
        // the hail is by radio, with a key of its own, and costs nothing: the buoys are the
        // probe's.
        plan.hail_ignored = [this, species, attacks] {
            return !has_talk_with(species) ||
                   !travel_service().answers_hail(current_cluster_, species, attacks);
        };
        plan.ignored_line = hail_no_reply_text_;
        plan.hail_key = true;
    } else if (data().rules.warning_probe_spends || data().rules.probes_always_spend) {
        // (The other games ask a price for it by their rules.)
        plan.spend_probe = probe_payment();
        plan.no_probe_line = probe_none_text_;
    }
    plan.on_engage = announce;
    plan.on_passed = [this, by_the_flow] { return by_the_flow ? go_on(false) : fly_on(); };
    plan.engage_at = engage_at;
    plan.species = species;
    plan.level = level;
    cockpit->meet_open(lines.passing.empty() ? lines.warning : lines.passing, std::move(plan),
                       frames);
    if (run > 0 || hailed)
        cockpit->restore_warning({run, engage_at, species, level, frames, hailed});
    tell_drive_exit(*cockpit, entt::null); // (the ship is out of the drive in it)
    return met;
}

std::unique_ptr<ui::screen> campaign::warp_meeting(int species, int level, bool attacks, int run,
                                                   int length, bool hailed) {
    const auto* const traits = data().traits(species);
    if (!traits)
        return nullptr;
    const int frames = length > 0 ? length : meeting_frames(species);
    const auto words = content_->fight().hails.find(traits->name);
    const auto none = supply::hail_lines{};
    const auto& lines = words == content_->fight().hails.end() ? none : words->second;
    // The cockpit has the fleet in its table (the target's display shows one of its ships); where
    // no fight can be made the cockpit is the empty one of the rush, and shows none.
    const auto in_the_drive = [this, frames, species, level](bool with_fleet) {
        travelling().drive_frames() = frames;
        travelling().drive_next() = std::make_shared<std::unique_ptr<ui::screen>>();
        journey_cockpit_ = true;
        // (As a fleet that has not turned on the ship: nothing hostile is begun, and nothing is
        // told of a fight.)
        auto held = with_fleet ? make_combat(species, level, true) : make_cockpit(entt::null);
        journey_cockpit_ = false;
        travelling().drive_frames() = 0;
        travelling().drive_next().reset();
        return held;
    };
    auto held = in_the_drive(true);
    const auto* const first = dynamic_cast<screens::combat_screen*>(held.get());
    if (!first || !first->driving())
        held = in_the_drive(false);
    auto* const cockpit = dynamic_cast<screens::combat_screen*>(held.get());
    if (!cockpit || !cockpit->driving())
        return nullptr;
    // What follows a talk that ends in a fight: the ship is out of the drive by then, and falls no
    // more. A fleet that cannot be fought lets the ship go on.
    const auto after_talk = [this, species, level]() -> std::unique_ptr<ui::screen> {
        if (auto fight = attack_screen(species, level, false))
            return fight;
        return go_on(false);
    };
    screens::combat_screen::warning_plan plan;
    // (A species that is not hailable takes no hail: the key does nothing but say so.)
    if (traits->hailable)
        plan.on_probe = [this, species, level, after_talk, attacks] {
            return out_of_the_drive(hail_fleet(species, level, after_talk, !attacks));
        };
    // The hail is by radio: it costs nothing. A fleet with no talk to open, one the rules say does
    // not answer (a fleet that decided to attack, unless the game says otherwise), or one that
    // cannot be hailed gives no answer: the console says so and the ship stays in the drive, the
    // meeting going on to its end.
    plan.hail_ignored = [this, species, attacks] {
        return !has_talk_with(species) ||
               !travel_service().answers_hail(current_cluster_, species, attacks);
    };
    plan.ignored_line = hail_no_reply_text_;
    plan.hail_key = true;
    plan.on_engage = [this, species, level]() -> std::unique_ptr<ui::screen> {
        if (auto fight = attack_screen(species, level, true))
            return fight;
        return go_on(true);
    };
    plan.on_passed = [this] { return go_on(true); };
    plan.engage_at = attacks ? frames : -1;
    plan.species = species;
    plan.level = level;
    const int engage_at = plan.engage_at;
    cockpit->meet_in_warp(lines.passing.empty() ? lines.warning : lines.passing, std::move(plan));
    if (data().rules.meeting_scanner_off)
        cockpit->leave_target_empty();
    if (run > 0 || hailed)
        cockpit->restore_warning({run, engage_at, species, level, frames, hailed, true});
    return held;
}

// A warning a saved game was made in: the journey is the one the ship was on, and the ship is in
// the drive with the fleet near, the warning as far run as it was.
std::unique_ptr<ui::screen> campaign::resume_warning(const hooks::screen_args& args) {
    const int species = args.number("species", no_meeting), level = args.number("level", 3);
    if (!is_alien(species) || !resume_journey(args))
        return nullptr;
    // (A meeting held in the drive is resumed in it; a save of an open one, or one made before the
    // flow held the ship in the drive, in the open cockpit.)
    if (args.numbers.contains("warp") && data().rules.journey_meetings) {
        const int attacking = args.number("engage_at", -1);
        auto held = warp_meeting(species, level, attacking >= 0, args.number("run", 0),
                                 args.number("length", 0), args.number("hailed", 0) != 0);
        if (!held)
            travelling().journey().active = false;
        return held;
    }
    auto warned =
        data().rules.meetings_never_block || data().rules.journey_meetings
            ? open_meeting(species, level, args.number("engage_at", -1), args.number("run", 0),
                           args.number("length", 0), args.number("hailed", 0) != 0)
            : warning_in_drive(species, level, args.number("engage_at", -1), args.number("run", 0));
    if (!warned)
        travelling().journey().active = false;
    return warned;
}

// What an arrival at `to` leads to, once the world has the ship there. As it comes on display the
// ship is told out of the drive there, and arrived.
std::unique_ptr<ui::screen> campaign::arrival_screen(entt::entity to) {
    bool movie = false;
    auto shown = arrival_screen_of(to, movie);
    if (shown && !untold_)
        call_arrived();
    if (shown && events_ && !untold_) {
        tell_drive_exit(*shown, to);
        // (A berth asked for before the journey is taken as one asked for at `arrived` is, and just
        // before that is told. Where a fight waits instead, there is none.)
        const auto berth = std::exchange(berth_ahead_, std::nullopt);
        if (berth && berth->system == to)
            shown->tell_when_shown(arrival_told, [this, port = berth->port_name] {
                std::string why;
                dock_ship(port, why);
            });
        const auto& target = world_.get<star_system_info>(to);
        // (Where the arrival is a movie, a 3D scene placed instead of it has what follows the
        // movie come after the scene.)
        auto* const arrival = movie ? dynamic_cast<then_screen*>(shown.get()) : nullptr;
        if (events_->heard<hooks::arrived>())
            shown->tell_when_shown(arrival_told, [this, at = system_number(to), arrival,
                                                  species = static_cast<int>(target.species)] {
                hooks::arrived told{at, species, species == player_species, arrival != nullptr};
                if (arrival)
                    told.placing.replace = [arrival] { arrival->skip_first(); };
                publish(std::move(told));
            });
    }
    return shown;
}

std::unique_ptr<ui::screen> campaign::arrival_screen_of(entt::entity to, bool& movie) {
    const auto& target = world_.get<star_system_info>(to);
    // (An encounter of the place is chosen first: a flow that names a cockpit for every arrival
    // would otherwise leave none to be met.)
    if (auto met = begin_encounter(to)) {
        fights_part().greeting.clear();
        return out_of_drive(stays_after_win(std::move(met)));
    }
    {
        // The game's flow may name where the arrival leads; with no answer it is as below.
        hooks::flow_event event;
        event.what = hooks::flow_event::kind::arrived;
        event.cluster = current_cluster_;
        event.system = to;
        // (A cockpit it names shows the ship coming out of the drive, as the arrival below does.)
        if (auto elsewhere = follow_flow(event))
            return out_of_drive(std::move(elsewhere));
    }
    // Near the system, in the cockpit: the probe reads it. At the home base the ship first docks
    // (the original's arrival movie), and leaves the bay into the cockpit. Without the movie's
    // files the page of the home comes (a game's own people are met on their page); a game without
    // fights has no movie, and its arrival at home is as one elsewhere.
    const bool home = target.species == player_species && has_subsystem(subsystem_names::fights);
    if (home)
        if (auto arrival = make_arrival(to)) {
            movie = true;
            return arrival;
        }
    // A system with a species in sight shows its base and ships (the approach: the enemy warns the
    // ship off unless there is a treaty; the original shows them on arrival).
    const int seen = species_in_sight(to);
    if (seen != 1)
        fights_part().greeting = arrival_words(to);
    if (seen >= 2)
        if (auto near = make_combat(seen, fleet_level(target), true, to))
            return out_of_drive(stays_after_win(std::move(near)));
    if (!home)
        if (auto cockpit = make_cockpit(to))
            return out_of_drive(std::move(cockpit));
    fights_part().greeting.clear();
    return make_system_screen(to);
}

// The ship comes to `to`, by the last stretch of a journey or put there (`put_ship_at`): the world
// is told, and what the arrival leads to is returned.
std::unique_ptr<ui::screen> campaign::reach_system(entt::entity to) {
    const auto player = ensure_player(world_);
    const auto& target = world_.get<star_system_info>(to);
    travelling().space_position() = {target.x, target.y, target.z};
    world_.get<location>(player).system = to;
    end_the_visit(); // (a new arrival meets its fleet afresh)
    {
        auto seen = view();
        world_event_service().arrived(seen, to);
    }
    // The world is marked as its species' again (Hyperspeed leaves a taken one its new
    // mark).
    if (auto& there = world_.get<star_system_info>(to);
        remarked_on_arrival(there.trailer[3] != 0, data().rules.taken_worlds_keep_their_mark) &&
        there.species < species_symbols_.size())
        there.header_fields[2] = species_symbols_[there.species];
    publish(hooks::system_reached{{target.index}});
    if (target.species == player_species)
        visit_home();
    if (colony_ship_waits(to))
        if (auto last = make_ending())
            return last;
    if (target.species != player_species)
        world_.get<star_system_info>(to).trailer[1] = 1; // (visited)
    if (arrival_waits_) {
        *std::exchange(arrival_waits_, nullptr) = [this, to] { return arrival_screen(to); };
        return nullptr;
    }
    return arrival_screen(to);
}

std::unique_ptr<ui::screen> campaign::put_ship_at(entt::entity to) {
    // (The cockpit the ship is in gives it back as it does to any screen that takes its place.)
    if (auto* const cockpit = cockpit_in_hand())
        cockpit->give_way();
    // (It is no more the one there is: a handler of what follows that docks the ship, or says a
    // line, means the one to come.)
    cockpits().cockpit_pages_show().reset();
    cockpits().cockpit_come_to().reset();
    held_at_.reset();
    berth_ahead_.reset();
    travelling().journey() = {};
    travel_part().journey_from = entt::null;
    travelling().drive_frames() = 0;
    travelling().drive_next().reset();
    return reach_system(to);
}

// Flies the legs one after another; a leg may meet someone. Returns the screen that follows: an
// encounter, or the system the ship arrives at.
std::unique_ptr<ui::screen> campaign::fly_on() {
    const auto player = ensure_player(world_);
    auto& cargo = world_.get<trade::ship_cargo>(player);
    auto& vars = world_.get<variables>(player).values;
    const auto& target = world_.get<star_system_info>(travelling().journey().to);
    const std::array<std::int16_t, 3> destination{target.x, target.y, target.z};
    const int stages =
        static_cast<int>(travelling().journey().legs.size()) - 1; // (the last is the remainder)
    while (travelling().journey().active) {
        const int k = static_cast<int>(travelling().journey().next);
        const int leg = travelling().journey().legs[travelling().journey().next++];
        const auto time_before = vars["score.total"];
        vars["score.total"] += leg; // (the time the expedition takes)
        vars["time.since_home"] += leg;
        const auto time_after = vars["score.total"];
        {
            auto seen = view();
            world_event_service().leg_flown(seen, leg);
        }
        publish(hooks::leg_flown{leg});
        publish(hooks::time_passed{time_before, time_after});
        const int burn = fuel_for_leg(*ships().player_model(), leg);
        if (burn > cargo.fuel) {
            // Dry in the middle of nowhere: the tanks are empty and the ship stays where it is.
            cargo.fuel = 0;
            travelling().journey().active = false;
            world_.get<location>(player).system = entt::null;
            end_the_visit();
            // (Adrift: the cockpit, in open space, where the escape pod is.)
            auto adrift = make_cockpit(entt::null);
            if (auto* cockpit = dynamic_cast<screens::combat_screen*>(adrift.get()))
                cockpit->say(travel_words(8));
            if (adrift)
                tell_drive_exit(*adrift, entt::null);
            return adrift;
        }
        cargo.fuel -= burn;
        if (k >= stages) {
            // The last stretch brings the ship to the system.
            travelling().journey().active = false;
            return reach_system(travelling().journey().to);
        }
        travelling().journey().at = journey_step(travelling().journey().at, destination, stages, k);
        travelling().space_position() = travelling().journey().at.whole;
        world_.get<location>(player).system = entt::null;
        end_the_visit();

        // (In the flow of a journey a game that cannot fly a fight meets no one: there is nothing
        // to ambush it with, and no cockpit to meet it in.)
        if (data().rules.journey_meetings && !can_fly_fights())
            continue;
        encounter_world w;
        w.cluster = current_cluster_;
        w.table = data().encounters_of(current_cluster_);
        // (The leg's chance is the program's, drawn before the rules are asked; they may meet
        // someone whatever it says.)
        if (data().rules.journey_meetings)
            w.met = leg_meets_a_fleet();
        w.never_met = [this](int species) {
            const auto* traits = data().traits(species);
            return traits != nullptr && traits->never_met_on_journeys;
        };
        w.random = [this] { return static_cast<int>(rng_.next15()); };
        const auto in_file_order = systems_in_file_order(world_);
        for (const auto e : in_file_order) {
            const auto& s = world_.get<star_system_info>(e);
            w.systems.push_back({s.x, s.y, s.z, s.species, number_of_system(world_, e)});
        }
        w.position = travelling().space_position();
        w.lives = [this](int species) {
            for (const auto e : world_.view<star_system_info>()) {
                const auto& s = world_.get<star_system_info>(e);
                if (s.species == species && s.trailer[3] == 0)
                    return true;
            }
            return false;
        };
        w.signed_treaty = [this](int species) { return treaty_with(species); };
        w.standing = [this](int of, unsigned offset) {
            const auto& now = world_.get<variables>(ensure_player(world_)).values;
            const auto name = data().layout.variable(of, offset);
            return static_cast<int>(now.count(name) ? now.at(name) : 0);
        };
        w.forced = &travel_part().forced_meeting;
        const auto met = travel_service().roll_encounter(w);
        if (met.species == no_meeting)
            continue;
        if (!publish(hooks::before_encounter{met.species, met.level}))
            continue; // (called off: the leg is quiet)
        // Whether the species attacks, by its rule for the cluster (the rule's chance is drawn each
        // time).
        const auto roll_attack = [this, species = met.species] { return attack_rolled(species); };
        const int species = met.species, level = met.level;
        // The meeting is told once it is certain to be: as the screen it is met in has been made
        // (and before it is shown), with what the fleet has decided by then. A fleet that has no
        // screen to be met in, and passes, is not met.
        const auto meet_in = [&](std::unique_ptr<ui::screen> in, bool attacks) {
            if (in)
                publish(hooks::meeting{species, level, attacks});
            return in;
        };
        // A hailable fleet in a game whose meeting may be flown is not rolled for on arrival: the
        // ship may be flown, and what it does decides (see `combat_screen::meet`).
        const bool flown_meeting_wanted = [&] {
            const auto* const traits = data().traits(species);
            return traits && traits->hailable && data().fight_numbers.meeting_still_frames > 0;
        }();
        // In a game whose rules warn first the ship stays in the drive while the fleet is near:
        // the fleet's rule is rolled now, and a fleet that attacks engages the ship partway
        // through the warning (see `warning_in_drive`).
        // In a game whose meetings never block the ship is not held: its own cockpit has the
        // fleet's line up and the ship is flown as ever (see `open_meeting`).
        if (data().rules.journey_meetings) {
            // The flow of a journey (see `open_meeting`): whether the fleet attacks is decided now,
            // once.
            const bool ambush = roll_attack();
            // The ship stays in the drive: it drops out only for a hail or an ambush (see
            // `warp_meeting`).
            if (auto warped = warp_meeting(species, level, ambush))
                return meet_in(std::move(warped), ambush);
            if (auto open = open_meeting(species, level, ambush ? 0 : -1))
                return meet_in(std::move(open), ambush);
            // (No cockpit to meet in: a fleet that attacks ambushes the ship if a fight can be
            // made, and any other lets it go; the journey goes on from the leg.)
            if (ambush)
                if (auto fight = attack_screen(species, level, false))
                    return meet_in(std::move(fight), true);
            continue;
        }
        if (data().rules.meetings_never_block) {
            if (const auto* const traits = data().traits(species); traits && traits->hailable) {
                // (A fleet that attacks engages as the warning would have had it, and attacks
                // when the hold of a ship standing still would have ended: no sooner.)
                const int engage_at = roll_attack() ? data().fight_numbers.meeting_engage_frames +
                                                          data().fight_numbers.meeting_still_frames
                                                    : -1;
                if (auto open = open_meeting(species, level, engage_at))
                    return meet_in(std::move(open), engage_at >= 0);
                if (engage_at >= 0)
                    return meet_in(attack_screen(species, level), true);
                continue; // (no cockpit to meet in: a fleet that does not engage is passed)
            }
        }
        if (flown_meeting_wanted && data().rules.meetings_warn_first) {
            const int engage_at = roll_attack() ? data().fight_numbers.meeting_engage_frames : -1;
            if (auto warned = warning_in_drive(species, level, engage_at))
                return meet_in(std::move(warned), engage_at >= 0);
            if (engage_at < 0)
                continue; // (no cockpit to warn in: a fleet that does not engage is passed)
            if (auto held = flown_meeting(species, level, true))
                return meet_in(std::move(held), true);
            return meet_in(attack_screen(species, level), true);
        }
        const bool attacks = flown_meeting_wanted ? false : roll_attack();
        auto announce = [this, species, level]() -> std::unique_ptr<ui::screen> {
            return attack_screen(species, level);
        };
        // A species that may be hailed holds the ship in its cockpit for a while, whether it
        // attacks or not: a key hails it (its conversation decides between a fight and flying on),
        // and if the moment passes it attacks, or the journey goes on.
        if (const auto* const traits = data().traits(species); traits && traits->hailable) {
            const auto words = content_->fight().hails.find(traits->name);
            const auto none = supply::hail_lines{};
            const auto& lines = words == content_->fight().hails.end() ? none : words->second;
            if (flown_meeting_wanted)
                if (auto held = flown_meeting(species, level))
                    return meet_in(std::move(held), false); // (what the ship does decides)
            if (auto near = stays_after_win(make_combat(species, level, false))) {
                if (auto* cockpit = dynamic_cast<screens::combat_screen*>(near.get())) {
                    cockpit->pass_by(
                        attacks ? lines.closing : lines.passing,
                        [this, species, level, announce] {
                            return hail_fleet(species, level, announce);
                        },
                        attacks ? screens::combat_screen::next_fn(announce)
                                : [this] { return fly_on(); },
                        screens::combat_screen::hail_frames);
                    return meet_in(std::move(near), attacks);
                }
            }
        }
        // (A meeting that was to be flown but got no cockpit to fly it in is decided here by the
        // fleet's rule, as any other is.)
        const bool attacking = flown_meeting_wanted ? roll_attack() : attacks;
        // (A species that attacks on the last of several legs lets the ship through: it is not
        // met.)
        if (attacking && !(stages == 1 || k != stages - 1))
            continue;
        if (!attacking) {
            // A species that does not attack offers the ship the chance to attack it; if the
            // moment passes, the journey goes on.
            auto near = stays_after_win(make_combat(species, level, false));
            if (auto* cockpit = dynamic_cast<screens::combat_screen*>(near.get())) {
                cockpit->pass_by(travel_words(1), announce, [this] { return fly_on(); });
                return meet_in(std::move(near), false);
            }
            return meet_in(std::make_unique<screens::alert_screen>(
                               travel_words(1), 4 * 70, announce, [this] { return fly_on(); }),
                           false);
        }
        return meet_in(announce(), true);
    }
    return nullptr;
}

} // namespace starspeed::games::common
