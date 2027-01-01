#include "core/words.h"
#include "games/common/audio/cue_names.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/ship_mirror.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/species_layout.h"
#include "games/common/screens/page_draw.h"
#include "games/common/world/species_ids.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::common {

namespace {

/// Holds every species' standing within bounds: the original's own (1 to 24) in a game laid out
/// as the originals are, and the range the game's own field gives in a game that declares its
/// species' fields (a standing of 0 is then a standing of 0).
void hold_standings(std::map<std::string, std::int64_t>& vars, const hooks::game_data& data) {
    if (data.layout.positional) {
        species_bytes bytes(vars);
        clamp_standings(bytes, data.last_species());
        return;
    }
    for (int species = data.layout.first_alien; species <= data.layout.last_species(); ++species)
        if (const auto found = vars.find(hooks::species_layout::named(species, "standing"));
            found != vars.end())
            found->second = data.layout.clamped("standing", static_cast<int>(found->second));
}

/// The scene of a speaker that is a sprite: no actors (the sprite is drawn over it), the sprite's
/// colours.
formats::pan_file sprite_scene(const animation::sprite_sheet& sheet) {
    formats::pan_file pan;
    if (sheet.palette)
        pan.palette = formats::palette_range{sheet.pal_first, sheet.pal_last, *sheet.palette};
    pan.control = {static_cast<std::uint8_t>(animation::control_op::halt)};
    return pan;
}

} // namespace

/// Fills the variables a conversation asks the world for: `systems.free.A+B` counts the cluster's
/// systems owned by species A or B whose contact flag is still clear.
void campaign::fill_world_inputs(const dialog::conversation& conversation,
                                 std::map<std::string, std::int64_t>& vars) {
    constexpr std::string_view prefix = "systems.free.";
    int drawn = -1;
    for (const auto& name : conversation.world_inputs) {
        {
            auto seen = view();
            std::int64_t value = 0;
            if (talk_service().world_input(seen, name, value)) {
                vars[name] = value;
                continue;
            }
        }
        if (const auto at = name.find("species_color.");
            at == 0 || (at == 3 && name.starts_with("hs_"))) {
            // The colour of a species' systems on the chart, for a talk that hands one over.
            const auto species = static_cast<std::size_t>(std::atoi(name.c_str() + at + 14));
            vars[name] = species < species_symbols_.size() ? species_symbols_[species] : 0;
            continue;
        }
        if (name == "ship.away") {
            // Whether the ship is anywhere but the home base (the first system of the cluster): the
            // original compares the system it is at with the base's.
            vars[name] = 0;
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at != entt::null && world_.all_of<star_system_info>(at) &&
                    world_.get<star_system_info>(at).index != 0)
                    vars[name] = 1;
            }
            continue;
        }
        if (name.starts_with("rand.")) {
            // A number from the original's random generator, taken modulo the one named (its
            // routines choose a first node by `rand() % n`). (One draw per conversation, however
            // many moduli its rules ask for: the original draws once.)
            if (drawn < 0)
                drawn = static_cast<int>(rng_.next15());
            const int n = std::max(1, std::atoi(name.c_str() + 5));
            vars[name] = drawn % n;
            continue;
        }
        if (name == "score.gain") {
            // How far the player's score has moved on since it was last marked.
            vars[name] = vars["score.total"] - vars["score.last"];
            continue;
        }
        if (name == "system.row") {
            // The row of the system the ship is at (the byte in its header that indexes its state).
            vars[name] = 0;
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at != entt::null && world_.all_of<star_system_info>(at))
                    vars[name] = world_.get<star_system_info>(at).header_fields[1];
            }
            continue;
        }
        // What the ship carries and does not fit: the ship counts it as its own tables do (a ship
        // of the game's own shape by its refit roles).
        if (name == "ship.parts" || name == "ship.kept" || name == "ship.cleared") {
            vars[name] = ships().player_model()->unfitted(
                name == "ship.parts"  ? combat::unfitted_count::parts
                : name == "ship.kept" ? combat::unfitted_count::kept
                                      : combat::unfitted_count::cleared);
            continue;
        }
        if (name.starts_with("system.is_named:") || name == "system.visit_mark") {
            // Whether the system talked at bears the name given (its key), and the mark in its
            // header that a conversation reads (the conversation may move it on).
            vars[name] = 0;
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at == entt::null || !world_.all_of<star_system_info>(at))
                    continue;
                const auto& info = world_.get<star_system_info>(at);
                if (name == "system.visit_mark") {
                    vars[name] = info.trailer[4];
                } else {
                    std::string text = info.key();
                    for (auto& ch : text)
                        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                    vars[name] = text == name.substr(16);
                }
            }
            continue;
        }
        if (name == "systems.met") {
            // How many of the cluster's systems have their contact flag set (the original looks for
            // the first).
            std::int64_t met = 0;
            for (auto e : world_.view<star_system_info>())
                if (world_.get<star_system_info>(e).trailer[3] != 0)
                    ++met;
            vars[name] = met;
            continue;
        }
        if (!name.starts_with(prefix))
            continue;
        std::vector<int> species_list;
        std::stringstream parts(name.substr(prefix.size()));
        for (std::string part; std::getline(parts, part, '+');)
            species_list.push_back(std::stoi(part));
        std::int64_t count = 0;
        for (auto e : world_.view<star_system_info>()) {
            const auto& s = world_.get<star_system_info>(e);
            if (s.trailer[3] == 0 && std::find(species_list.begin(), species_list.end(),
                                               s.species) != species_list.end())
                ++count;
        }
        vars[name] = count;
    }
}

// The original's translator display for a species: the terrain picture its system's record names,
// the species' animation over it, the buttons' sprites and the two fonts.
std::optional<screens::conversation_screen::translator>
campaign::make_translator(int key, int kind, bool between_ships) {
    const auto scene = talks_part().talk_scenes.find(key);
    if (scene == talks_part().talk_scenes.end() || scene->second.empty())
        return std::nullopt;
    // (A conversation may name its terrain picture; else the system's kind chooses it.)
    const auto named_terrain = talks_part().talk_terrains.find(key);
    const bool named = named_terrain != talks_part().talk_terrains.end();
    // (A call between ships is held over the ship terrain, where the conversation has one.)
    const auto ship_terrain = talks_part().talk_ship_terrains.find(key);
    const bool ship =
        between_ships && named && ship_terrain != talks_part().talk_ship_terrains.end();
    const auto* terrain =
        named ? nullptr : strings_.find("terrain.picture." + std::to_string(2 * kind + 1));
    if (!terrain && !named)
        return std::nullopt;
    if (!talks_part().talk_view) {
        if (!talks_part().talk_layout)
            return std::nullopt;
        auto fonts = content_->fonts("talk");
        const auto buttons = content_->picture(talks_part().talk_layout->buttons_picture);
        if (!fonts || fonts->empty() || !buttons)
            return std::nullopt;
        screens::conversation_screen::translator t;
        t.buttons = buttons;
        talks_part().talk_fonts = std::move(*fonts);
        t.text_font = talks_part().talk_fonts[0];
        t.layout = *talks_part().talk_layout;
        t.label_font = t.layout.label_font == 1 ? font_ : message_font_;
        talks_part().talk_view = std::move(t);
    }
    const std::string shown = ship ? ship_terrain->second
                              : named
                                  ? stood_in(content_->stood_in().terrains, named_terrain->second)
                                  : std::string();
    // (The sprites first: the terrain's own reading of them then finds them there.)
    auto moving =
        named ? content_->terrain_sprites(shown) : std::vector<animation::placed_sprite>{};
    auto pic = named ? content_->terrain(shown) : content_->picture(*terrain);
    // (A speaker that is a sprite has a scene of no actors, which carries the sprite's colours.)
    auto loaded = content_->animation(scene->second);
    const auto sprite = loaded ? nullptr : content_->sprite_speaker(scene->second);
    if (sprite)
        loaded = std::make_shared<const formats::pan_file>(sprite_scene(*sprite->sheet));
    if (!pic || !loaded)
        return std::nullopt;
    auto pan = std::make_shared<formats::pan_file>(*loaded);
    // (The animation's own colours take only the layout's first entries: the others stay the
    // terrain picture's.)
    if (const int last = talks_part().talk_view->layout.scene_colours - 1;
        pan->palette && pic->pal && pan->palette->last > last)
        pan->palette->last = last;
    auto t = *talks_part().talk_view;
    const auto font_at = talks_part().talk_font.find(key);
    t.text_font = talks_part().talk_fonts[std::min<std::size_t>(
        static_cast<std::size_t>(
            std::max(font_at == talks_part().talk_font.end() ? key % 100 - 2 : font_at->second, 0)),
        talks_part().talk_fonts.size() - 1)];
    t.backdrop = std::move(pic);
    t.pan = std::move(pan);
    t.terrain = kind;
    t.ship_talk = ship;
    t.sprite = sprite;
    t.terrain_sprites = std::move(moving);
    if (const auto number = talks_part().talk_terrain_numbers.find(key);
        number != talks_part().talk_terrain_numbers.end())
        t.terrain = number->second;
    return t;
}

bool campaign::has_talk_with(int species) const {
    if (!has_subsystem(subsystem_names::talks))
        return false;
    const int key = talks_subsystem::key_of(current_cluster_, species);
    return talks_part().conversations.count(key) != 0 && talks_part().dialog_files.count(key) != 0;
}

namespace {

/// Whether the conversation asks who it is with (`talk.with`, `talk.with.name`).
bool asks_who(const dialog::conversation& c) {
    const auto it_is = [](const std::string& variable) {
        return variable == talk_with_variable || variable == talk_with_name_variable;
    };
    return std::ranges::any_of(c.inserts,
                               [&](const auto& one) { return it_is(one.second.variable); }) ||
           std::ranges::any_of(dialog::variable_uses(c), [&](const auto& use) {
               return it_is(use.variable) || it_is(use.other);
           });
}

} // namespace

std::unique_ptr<ui::screen> campaign::make_conversation(int whose, int kind, bool flow_after,
                                                        bool between_ships, bool in_call) {
    // (A game without talks has no conversations, whatever its data files list.)
    if (!has_subsystem(subsystem_names::talks))
        return nullptr;
    // (A talk that belongs to a name of its own is with no species: nothing of a species' is done.)
    const int key = talks_subsystem::key_of(current_cluster_, whose);
    const int species = whose < 0 ? hooks::no_species : whose;
    const std::string own_name = talks_part().own_name(whose);
    // (Of this talk alone, and of none that is made while it opens.)
    const auto* const with = std::exchange(talk_with_, nullptr);
    auto it = talks_part().conversations.find(key);
    auto bin = talks_part().dialog_files.find(key);
    if (it == talks_part().conversations.end() || bin == talks_part().dialog_files.end())
        return nullptr;
    // (A talk over a cockpit, in a room entered from it or asked for by a script, acts on the ship
    // the cockpit has. A call sees to that itself.)
    if (!in_call)
        take_ship_from_beneath();
    const auto player = ensure_player(world_);
    if (own_name.empty()) {
        auto seen = view();
        talk_service().opened(seen, species);
    }
    // (The original does it as a conversation's screen opens, for each of its species: Hyperspeed's
    // are 29.)
    hold_standings(world_.get<variables>(player).values, data());
    fill_world_inputs(*it->second, world_.get<variables>(player).values);
    // Who it is with, for a conversation that several share: the object of the room that shows it,
    // and a name. (Out of a room only a conversation that asks for them has them.)
    const std::string told_name = own_name.empty() ? screens::species_name(strings_, species)
                                  : bin->second->speaker.empty() ? own_name
                                                                 : bin->second->speaker;
    const bool named_by_insert = told_name.find('{') != std::string::npos;
    const bool tells_with = with != nullptr || asks_who(*it->second);
    if (tells_with) {
        auto& held = world_.get<variables>(player);
        const std::string plain = named_by_insert ? own_name : told_name;
        for (const auto& [variable, text] :
             {std::pair{talk_with_variable, with ? with->id : std::string()},
              std::pair{talk_with_name_variable, with && !with->name.empty() ? with->name : plain}})
            if (const auto why = set_text(held.values, held.texts, variable, text); !why.empty())
                std::fputs(core::tr("campaign_talk.who_talk_is_with", {variable, why}).c_str(),
                           stderr);
    }
    // What the ramming has broken on the ship's panels (the conversations speak of it).
    world_.get<variables>(player).values[world_var::panels_broken] =
        ships().player_model()->panels_broken();
    // Hyperspeed's talks read and change what the ship carries (its tank, hold, spares and pods) as
    // variables.
    auto mirror = std::make_shared<ship_mirror>();
    const auto exchange = [this, mirror, player, tried = tried_talk_](bool after) {
        if (after) {
            apply_system_changes(world_, world_.get<variables>(player).values);
        } else {
            // (What the game's own conversations read of the ship is made afresh; in a talk that is
            // tried, what was given for it stays as the talk has it.)
            auto& values = world_.get<variables>(player).values;
            std::map<std::string, std::int64_t> kept;
            if (tried)
                for (const auto& given : tried->values)
                    // (One the talk no longer has, a system's that was applied, is not made again.)
                    if (const auto held = values.find(given.first); held != values.end())
                        kept.insert(*held);
            auto seen = view();
            talk_service().refresh(seen, values);
            for (const auto& [name, value] : kept)
                values[name] = value;
        }
        if (!data().program.talks_carry_ship_stores)
            return;
        auto& cargo = world_.get_or_emplace<trade::ship_cargo>(player, fresh_cargo());
        auto& hold = mining_hold_of(player);
        auto& values = world_.get<variables>(player).values;
        if (auto* const original = ships().player_model().systems()) {
            const ship_stores stores{cargo, hold, original->spares, ship_part().spare_cell};
            if (after)
                mirror->store(values, stores);
            else
                mirror->load(values, stores);
            return;
        }
        // A ship of the game's own shape keeps its spares by item; the mirror reads them through
        // a row of cells, the fitted items in their order.
        auto& ship = *ships().player_model().declared();
        // (One cell for each part the ship fits, however many there are: at most what a count
        // of spares may be.)
        const auto& items = *data().items;
        // (The money is not a part: it has no cell, and stays in the hold.)
        std::vector<std::size_t> cell_item; // the item number of each cell
        std::array<std::size_t, trade::component_count> places{};
        for (std::size_t i = 0; i < items.fitted_count(); ++i) {
            const auto item = static_cast<std::size_t>(items.fitted_item(i));
            const bool money = items.fitted_item(i) == items.currency_item();
            if (i < places.size())
                places[i] = money ? items.fitted_count() : cell_item.size();
            if (!money)
                cell_item.push_back(item);
        }
        std::vector<std::int16_t> cells(cell_item.size());
        for (std::size_t i = 0; i < cells.size(); ++i)
            cells[i] = static_cast<std::int16_t>(ship.spares[cell_item[i]]);
        const ship_stores stores{cargo, hold, cells, places};
        if (after)
            mirror->store(values, stores);
        else
            mirror->load(values, stores);
        for (std::size_t i = 0; i < cells.size(); ++i)
            ship.spares[cell_item[i]] =
                std::clamp<int>(cells[i], 0, combat::ship_shape::most_count);
    };
    // (What the talk has changed of the ship, the hold and the world is told as it goes in.)
    const auto sync = [this, exchange](bool after) {
        exchange(after);
        if (after)
            tell_compared("talk");
    };
    // (In a talk that is tried, what was given holds over what the game says, until it has opened.)
    const auto give_tried = [this, player] {
        if (!tried_talk_)
            return;
        auto& held = world_.get<variables>(player);
        for (const auto& [name, value] : tried_talk_->values)
            held.values[name] = value;
        for (const auto& [name, value] : tried_talk_->texts)
            held.texts[name] = value;
    };
    // (After what the ship carries is read: what was given of it goes into the ship as a change the
    // talk makes.)
    sync(false);
    give_tried();
    // The words may write the pilot's name (`{pilot}`): the game's text variable `pilot.name`,
    // and where the game holds none the first name of its pilot page, else "Pilot".
    const auto pilot_name = [this, player, page = content_->pilot()] {
        const auto& kept = world_.get<variables>(player);
        return screens::pilot_name_held(kept.values, kept.texts,
                                        page ? page->names.front() : std::string("Pilot"));
    };
    // (The name as the talk opens; the screen fills it anew at each state.)
    auto name = told_name;
    if (named_by_insert) {
        const auto& held = world_.get<variables>(player);
        auto names = dialog::names_of(*it->second, held.values, held.texts);
        names.emplace("pilot", pilot_name());
        name = dialog::fill_names(told_name, names);
    }
    const auto at = world_.get<location>(player).system;
    const auto* const here = world_.valid(at) ? world_.try_get<star_system_info>(at) : nullptr;
    const std::string graph_name = talks_part().talk_graph[key];
    const auto time = world_.get<variables>(player).values["score.total"];
    // (A talk a saved game being loaded opens again tells nothing as it is made: the saved game
    // holds what was told before.)
    if (!untold_ && own_name.empty())
        call_answered(species);
    if (!untold_)
        publish(hooks::talk_opened{species, current_cluster_,
                                   here ? hooks::system_index{here->index} : hooks::system_index{},
                                   graph_name, time, name, here ? here->name : std::string()});
    // (Each of the talk's actions is told of when it has run; some run as the screen is made.)
    const auto told = [this](screens::conversation_screen::action_handler run) {
        return screens::conversation_screen::action_handler(
            [this, run = std::move(run)](const std::string& action,
                                         std::map<std::string, std::int64_t>& vars) {
                if (talk_resumed_)
                    return std::unique_ptr<ui::screen>();
                auto next = run(action, vars);
                const auto colon = action.find(':');
                if (!untold_)
                    publish(hooks::talk_action{
                        action.substr(0, colon),
                        colon == std::string::npos ? std::string() : action.substr(colon + 1)});
                return next;
            });
    };
    // (What a talk's actions ask to have played over it or after it are its own: its opening's
    // actions, run as it is made, among them.)
    talks_part().scene_after.clear();
    talks_part().scenes_over.clear();
    auto talk = std::make_unique<screens::conversation_screen>(
        it->second, bin->second, world_.get<variables>(player).values, told_name,
        told([this, whose, sync, between_ships,
              give_tried](const std::string& action, std::map<std::string, std::int64_t>& vars) {
            // (A room its action enters is never saved in where the talk is between ships.)
            const bool before = std::exchange(talk_between_ships_, between_ships);
            auto made = talk_action(whose, action, vars, sync);
            talk_between_ships_ = before;
            give_tried();
            return made;
        }),
        &world_.get<variables>(player).texts,
        // (What a choice has changed of the ship goes into it first, for the script to read.)
        [this, species, own_name, graph_name, exchange](const std::string& from,
                                                        const std::string& state) {
            exchange(true);
            const auto colon = from.find(':');
            const std::string asked = from.substr(0, colon);
            auto seen = view();
            const auto lent = lend_room();
            auto given = talk_service().answers(
                seen, {species, own_name, graph_name, state, asked,
                       colon == std::string::npos ? std::string() : from.substr(colon + 1)});
            if (!given && talks_part().unknown_actions.insert(asked).second)
                std::fputs(core::tr("campaign_talk.conversation_asks_answers_nothing_gives",
                                    {graph_name, state, asked})
                               .c_str(),
                           stderr);
            return given.value_or(std::vector<dialog::given_answer>());
        });
    talk->draw_from(rng_);
    if (const auto metrics = default_page_metrics()) {
        talk->set_page_metrics(*metrics);
        talk->set_menu_scheme(menu_scheme());
        // (The scene frame of the plain page holds the picture the pack has for the speaker,
        // pictures/talk/<name>.png (in lower case, or its plain form), or else for the system the
        // talk is at, pictures/systems/<name>.png, as the system's page finds it.)
        auto picture = screens::find_named_picture(*content_, "talk", name);
        if (!picture && !own_name.empty())
            picture = screens::find_named_picture(*content_, "talk", own_name);
        if (!picture && here && !between_ships)
            picture = system_picture("systems", here->key());
        talk->set_scene_picture(std::move(picture));
        // (A conversation whose scene is a sprite speaker has the speaker in the frame.)
        if (const auto scene = talks_part().talk_scenes.find(key);
            scene != talks_part().talk_scenes.end() && !scene->second.empty())
            talk->set_scene_sprite(content_->sprite_speaker(scene->second));
    }
    // (A game that says where it may be saved has the keys in a talk, which a game loaded from
    // there opens again at the state it was in; a call between ships on a journey is not one to
    // resume.)
    if (data().saving.declared && !between_ships && !in_call)
        talk->set_file_dialog(page_file_keys([species, own_name, kind, shown = talk.get()] {
                                  hooks::screen_args at;
                                  if (own_name.empty())
                                      at.numbers["species"] = species;
                                  else
                                      at.texts["name"] = own_name;
                                  at.numbers["kind"] = kind;
                                  if (const auto* const state = shown->runner().current()) {
                                      at.texts["state"] = state->id;
                                      at.texts["previous"] = shown->runner().previous();
                                  }
                                  return at;
                              }),
                              page_refusal());
    using talk_screen = screens::conversation_screen;
    talk->set_pilot_name(pilot_name);
    // A talk left before its end tells where it was left (one a load opens again tells nothing as
    // it goes: the session tells nothing of such a screen's leaving).
    const bool tells_left = events_ && !untold_ && events_->heard<hooks::talk_left>();
    auto left_at = std::make_shared<std::string>(
        talk->runner().current() ? talk->runner().current()->id : std::string());
    auto talked_out = std::make_shared<bool>(false);
    if (tells_left)
        talk->tell_when_closed([this, species, graph_name, left_at, talked_out] {
            if (!*talked_out)
                publish(hooks::talk_left{species, *left_at, graph_name});
        });
    talk->set_observer(
        {[this] { return events_ && !untold_ && events_->heard<hooks::talk_said>(); },
         [this] { return events_ && !untold_ && events_->heard<hooks::talk_chose>(); },
         [this, species, graph_name](talk_screen::shown_words w) {
             publish(hooks::talk_said{species, graph_name, std::move(w.state), w.node,
                                      std::move(w.text), std::move(w.words)});
         },
         [this, species, graph_name](talk_screen::taken_choice c) {
             publish(hooks::talk_chose{species, graph_name, std::move(c.state), c.option, c.text_id,
                                       std::move(c.text)});
         },
         tells_left ? std::function<void(const std::string&)>([left_at](const std::string& state) {
             if (*left_at != state)
                 *left_at = state;
         })
                    : nullptr});
    if (!talk_resumed_)
        sync(true); // (what the talk's opening changed)
    talk->set_sync(sync);
    // After it the species is one the ship has met (the chart and the lines of an approach name
    // only those), and the standings are held within their bounds again.
    // (Counted while its screen lives: a room opens no talk over another.)
    struct counted {
        std::shared_ptr<int> open;
        explicit counted(std::shared_ptr<int> o) : open(std::move(o)) { ++*open; }
        ~counted() { --*open; }
        counted(const counted&) = delete;
        counted& operator=(const counted&) = delete;
    };
    talk->set_ended([this, species, own_name, graph_name, player, talked_out, tells_with,
                     alive = std::make_shared<counted>(talks_part().talks_open)] {
        *talked_out = true;
        auto& values = world_.get<variables>(player).values;
        hold_standings(values, data());
        if (own_name.empty())
            values[hooks::species_layout::named(species, "met")] = 1;
        else
            values["talk." + own_name + ".met"] = 1;
        if (tells_with)
            for (const char* const variable : {talk_with_variable, talk_with_name_variable})
                world_.get<variables>(player).texts.erase(variable);
        publish(hooks::talk_closed{species, {}, graph_name});
        if (!own_name.empty())
            return;
        // (A talk with those of an encounter that ends in no fight ends the encounter. A call
        // cut short has not ended: the fight, the loss or the departure that cut it ends the
        // encounter in its own way.)
        const auto hostile = values.find("hostile");
        const auto meeting = values.find(hooks::journey_meeting_variable);
        if (encounter_ && !call_cut_ && species == encounter_->species &&
            (hostile == values.end() || hostile->second != 2) &&
            (meeting == values.end() || meeting->second == 0))
            end_encounter("peace");
    });
    // (What the talk's end leads to: the flow's answer; a 3D scene an action asked to have played
    // after the talk comes first, and the flow is asked once it has ended. A talk that ends in a
    // page of its own has the scene before that page.)
    talk->set_ends_in_page([this](std::unique_ptr<ui::screen> page) -> std::unique_ptr<ui::screen> {
        auto scene = scene_after_talk();
        if (!scene)
            return page;
        auto held = std::make_shared<std::unique_ptr<ui::screen>>(std::move(page));
        return std::make_unique<then_screen>(std::move(scene), [held] { return std::move(*held); });
    });
    // (The 3D scenes an action asked to have played over the talk, one after another.)
    talk->set_pages_over([this]() -> std::unique_ptr<ui::screen> {
        auto& waiting = talks_part().scenes_over;
        while (!waiting.empty()) {
            const auto scene_name = waiting.front();
            waiting.erase(waiting.begin());
            std::string why;
            if (auto scene = make_scene3d(scene_name, std::string(), why))
                return scene;
            std::fputs(
                core::tr("campaign_talk.conversations_3d_scene_not_played", {scene_name, why})
                    .c_str(),
                stderr);
        }
        return nullptr;
    });
    talk->set_after([this, species,
                     flow_after = flow_after && own_name.empty()]() -> std::unique_ptr<ui::screen> {
        const auto flow = [this, species, flow_after]() -> std::unique_ptr<ui::screen> {
            if (!flow_after)
                return nullptr;
            hooks::flow_event event;
            event.what = hooks::flow_event::kind::talk_ended;
            event.cluster = current_cluster_;
            event.species = species;
            for (const auto p : world_.view<player_tag, location>())
                event.system = world_.get<location>(p).system;
            return follow_flow(event);
        };
        auto scene = scene_after_talk();
        if (!scene)
            return flow();
        return std::make_unique<then_screen>(std::move(scene), flow);
    });
    {
        talks_part().opening_graph = it->second;
        auto seen = view();
        if (auto words = own_name.empty() ? talk_service().insert(seen, species)
                                          : original_talk_insert_for(species, {}))
            talk->set_insert(std::move(words));
        talks_part().opening_graph.reset();
    }
    // Each species has its own tune, and the first effect stops it when the conversation is left.
    const auto number = [&](std::string_view name) {
        const auto* const cue = data().cues.find(name);
        return cue ? cue->effect : 0;
    };
    const auto* const traits = own_name.empty() ? data().traits(species) : nullptr;
    const auto shown = traits ? traits->presentation : hooks::presentation_traits{};
    const int own = traits             ? number(std::string(cues::talk_prefix) + traits->name)
                    : own_name.empty() ? 0
                                       : number(std::string(cues::talk_prefix) + own_name);
    talk->set_tunes(shown.talk_tune.value_or(own), number(cues::silence));
    if (auto translator = make_translator(key, kind, between_ships)) {
        // (Some conversations never set the flag the original reads, and the port gives them none:
        // they always offer FIGHT.)
        if (own_name.empty() &&
            (!traits || !traits->flagless_in_clusters.contains(current_cluster_)))
            translator->fight_flag = hooks::species_layout::named(species, "treaty");
        translator->centred = shown.centred_translator;
        if (shown.translator_shows_standing) { // as the standing is when the talk opens
            auto seen = view();
            translator->recolour = talk_service().recolour(seen, species);
        }
        const int terrain = translator->terrain;
        talk->set_translator(std::move(*translator), terrain);
    }
    if (!in_call && cockpit_beneath()) {
        give_ship_to_beneath(); // (what the opening changed)
        const auto nothing = [] {};
        const auto give_back = [this] { give_ship_to_beneath(); };
        talk->around_choices(nothing, give_back);
        talk->around_end(nothing, give_back);
    }
    return talk;
}

std::unique_ptr<ui::screen> campaign::try_talk(const std::string& name, const std::string& given,
                                               std::string& why) {
    if (!has_subsystem(subsystem_names::talks)) {
        why = core::tr("campaign_talk.game_has_no_conversations_cannot", {name});
        return nullptr;
    }
    auto tried = std::make_shared<variables>();
    if (!given.empty()) {
        const auto read = nlohmann::json::parse(given, nullptr, false);
        bool good = read.is_object();
        if (good)
            for (const auto& [key, value] : read.items()) {
                if (value.is_number_integer())
                    tried->values[key] = value.get<std::int64_t>();
                else if (value.is_string())
                    tried->texts[key] = value.get<std::string>();
                else
                    good = false;
            }
        if (!good) {
            why = core::tr("campaign_talk.values_try_conversation_not_read", {name});
            return nullptr;
        }
    }
    const auto& graphs = talks_part().talk_graph;
    const auto found =
        std::ranges::find_if(graphs, [&](const auto& one) { return one.second == name; });
    if (found == graphs.end()) {
        std::string known;
        for (const auto& one : graphs)
            known += (known.empty() ? "" : ", ") + one.second;
        why = core::tr(
            "campaign_talk.game_has_no_conversation_named",
            {name, (known.empty()
                        ? core::tr("campaign_talk.has_no_conversations")
                        : core::tr("campaign_talk.conversations_one_left_out_where", {known}))});
        return nullptr;
    }
    const bool named = found->first < 0;
    const int cluster = named ? 1 : found->first / 100;
    const int species = named ? found->first : found->first % 100;
    if (!content_->has_cluster(cluster)) {
        why = core::tr("campaign_talk.conversation_cluster_which_game_does",
                       {name, std::to_string(cluster)});
        return nullptr;
    }
    static_cast<void>(start_new_game(cluster));
    throwaway_ = true;
    // At the people's home, else at another system of theirs, else where a new game starts.
    entt::entity there = entt::null;
    int kind = 1;
    for (const auto [e, info] : world_.view<const star_system_info>().each()) {
        if (info.species != species)
            continue;
        const bool home = info.kind == 2;
        if (there == entt::null || (home && kind != 2)) {
            there = e;
            kind = home ? 2 : 1;
        }
    }
    const auto player = ensure_player(world_);
    if (auto* const at = world_.try_get<location>(player); at && there != entt::null) {
        at->system = there;
        travelling().ship_adrift() = false;
        const auto& info = world_.get<star_system_info>(there);
        travelling().space_position() = {info.x, info.y, info.z};
    }
    tried_talk_ = std::move(tried);
    auto made = make_conversation(species, kind, false);
    tried_talk_.reset();
    const auto* const talk = dynamic_cast<const screens::conversation_screen*>(made.get());
    if (!talk) {
        why = core::tr("campaign_talk.conversation_could_not_opened_game", {name});
        return nullptr;
    }
    if (talk->runner().finished()) {
        why = core::tr("campaign_talk.these_values_conversation_ends_before", {name});
        return nullptr;
    }
    return made;
}

std::function<std::string(int)>
campaign::original_talk_insert_for(hooks::species_number, std::function<std::string(int)> words) {
    // The nodes that name a species the talk has chosen (the graph says which, and where its place
    // is kept).
    if (talks_part().opening_graph && !talks_part().opening_graph->insert_species.empty()) {
        const auto player = ensure_player(world_);
        return [this, player, graph = talks_part().opening_graph](int node) {
            const auto found = graph->insert_species.find(node);
            if (found == graph->insert_species.end())
                return std::string();
            const auto& v = world_.get<variables>(player).values;
            const auto at = v.find(found->second);
            return screens::species_name(strings_,
                                         (at == v.end() ? 0 : static_cast<int>(at->second)) + 2);
        };
    }
    return words;
}

std::shared_ptr<void> campaign::lend_room() {
    const auto* const rooms = scenes_and_rooms_held();
    return rooms ? rooms->lend_room(*this) : nullptr;
}

std::unique_ptr<ui::screen> campaign::talk_action(int whose, const std::string& action,
                                                  std::map<std::string, std::int64_t>& vars,
                                                  const std::function<void(bool)>& sync) {
    const int species = whose < 0 ? hooks::no_species : whose;
    const auto colon = action.find(':');
    hooks::talk_call call{species, action.substr(0, colon),
                          colon == std::string::npos ? std::string() : action.substr(colon + 1),
                          &vars, [&sync](bool before_change) { sync(before_change); }};
    auto seen = view();
    auto result = [&] {
        const auto lent = lend_room();
        return talk_service().run(seen, call);
    }();
    tell_compared("talk");
    // A 3D scene, by its name, where no layer of the game's took the action: played over the talk,
    // which goes on after it; or after the talk, when it has been talked to its end (before what
    // the game's flow opens then).
    if (!result.handled && (call.name == "scene3d" || call.name == "scene3d_after")) {
        result = {true, call.name, {}};
        result.follow_args.texts["name"] = call.arg;
    }
    // A room, by its name, where no layer of the game's took the action: entered over the talk,
    // which goes on as it is left.
    if (!result.handled && call.name == "room") {
        result = {true, call.name, {}};
        result.follow_args.texts["name"] = call.arg;
    }
    // The room the talk is shown in (or over), changed: a variable of its, or an object.
    if (!result.handled && call.name == "room_state") {
        result = {true, {}, {}};
        if (const auto* const rooms = scenes_and_rooms_held())
            rooms->room_state(*this, call.arg, call.vars);
        else
            std::fputs(
                core::tr("campaign_talk.conversations_action_room_state_does", {call.arg}).c_str(),
                stderr);
    }
    if (!result.handled && talks_part().unknown_actions.insert(call.name).second)
        std::fputs(
            core::tr("campaign_talk.conversation_asks_action_nothing_knows", {call.name}).c_str(),
            stderr);
    // (The trade page is a species': one who is of none opens it by a room's script.)
    if (whose < 0 && result.follow_up.starts_with("trade")) {
        if (refused_screens_.insert(talks_part().own_name(whose) + " " + result.follow_up).second)
            std::fputs(core::tr("campaign_talk.conversation_of_name_trades_with_none",
                                {talks_part().own_name(whose), action})
                           .c_str(),
                       stderr);
        return nullptr;
    }
    return follow_up_screen(species, result);
}

std::unique_ptr<ui::screen> campaign::follow_up_screen(int species,
                                                       const hooks::talk_result& result) {
    // The screens a name stands for must be of a part the game has.
    {
        const std::string screen = result.follow_up.starts_with("trade_special:")
                                       ? std::string("trade")
                                       : result.follow_up;
        if (const auto owner = screen_left_out_by(screen); !owner.empty()) {
            if (refused_screens_.insert(result.follow_up).second)
                std::fputs(core::tr("campaign_talk.conversation_hands_over_screen_cannot",
                                    {std::string(owner), screen})
                               .c_str(),
                           stderr);
            return nullptr;
        }
    }
    if (result.follow_up == "ending") {
        const auto named = result.follow_args.texts.find("outcome");
        return make_ending(named == result.follow_args.texts.end() ? std::string() : named->second);
    }
    if (result.follow_up == "trade")
        return make_trade(species);
    if (result.follow_up.starts_with("trade_special:")) {
        const auto offer = result.follow_up.substr(14);
        const auto& tables = trading().special_tables();
        const auto table = tables.find("special." + offer);
        if (table == tables.end()) {
            // (A game with its own rules names its tables in `talk_prices.json`: one missing there
            // opens no page. The originals' page opens at the species' own row, as it always has.)
            if (data().program.own_rules) {
                if (refused_screens_.insert(result.follow_up).second)
                    std::fputs(
                        core::tr("campaign_talk.conversation_opens_trade_page_table", {offer})
                            .c_str(),
                        stderr);
                return nullptr;
            }
            return make_trade(species, {}, data().one_table_offers.contains(offer));
        }
        return make_trade(species, table->second, data().one_table_offers.contains(offer), offer);
    }
    // (A 3D scene kept for the talk to put over itself, which goes on as it ends, as it opens or
    // after the choice that asked for it, its last included; or one kept for the talk's end.)
    if (result.follow_up == "scene3d" || result.follow_up == "scene3d_after") {
        const auto named = result.follow_args.texts.find("name");
        const std::string scene_name =
            named == result.follow_args.texts.end() ? std::string() : named->second;
        if (result.follow_up == "scene3d_after")
            talks_part().scene_after = scene_name;
        else
            talks_part().scenes_over.push_back(scene_name);
        return nullptr;
    }
    if (result.follow_up == "room") {
        const auto named = result.follow_args.texts.find("name");
        std::string room_name =
            named == result.follow_args.texts.end() ? std::string() : named->second;
        // (`room:<name>:<entry>`: entered by an entry of its set file.)
        std::string entry;
        if (const auto colon = room_name.find(':'); colon != std::string::npos) {
            entry = room_name.substr(colon + 1);
            room_name.resize(colon);
        }
        // (From a talk a room shows, it opens over that room.)
        std::string why = room_over_refusal();
        if (why.empty()) {
            room_entering how{entry, 0, nullptr, talk_between_ships_};
            how.over_room = *rooms_open_ > 0;
            if (auto room = make_room(room_name, std::string(), why, how))
                return room;
        }
        std::fputs(
            core::tr("campaign_talk.conversations_room_not_entered", {room_name, why}).c_str(),
            stderr);
        return nullptr;
    }
    if (result.follow_up == "talk") {
        // (A conversation that hands over to a conversation would make a second one while the
        // first runs, and overwrite what the first keeps.)
        if (refused_screens_.insert(result.follow_up).second)
            std::fputs(core::tr("campaign_talk.conversation_hands_over_screen_cannot_made").c_str(),
                       stderr);
        return nullptr;
    }
    if (!result.follow_up.empty()) {
        hooks::flow_step step{result.follow_up, result.follow_args};
        step.args.numbers.emplace("species", species);
        std::string why;
        if (auto screen = screen_of_step(step, why))
            return screen;
        if (refused_screens_.insert(result.follow_up).second)
            std::fputs(core::tr("campaign_talk.conversation_hands_over_screen_cannot_made_2", {why})
                           .c_str(),
                       stderr);
    }
    return nullptr;
}

std::unique_ptr<ui::screen> campaign::scene_after_talk() {
    const auto scene_name = std::exchange(talks_part().scene_after, std::string());
    if (scene_name.empty())
        return nullptr;
    std::string why;
    auto scene = make_scene3d(scene_name, std::string(), why);
    if (!scene)
        std::fputs(
            core::tr("campaign_talk.conversations_3d_scene_not_played", {scene_name, why}).c_str(),
            stderr);
    return scene;
}

hooks::talk_result campaign::original_talk_action(int species, const std::string& action,
                                                  std::map<std::string, std::int64_t>& vars,
                                                  const std::function<void(bool)>& exchange_ship) {
    // The species take stock of what the ship has done to them (the first cluster's: their
    // standing, and the stage each conversation is at; for a species that signs a treaty,
    // signed or enough contacts to be ready to sign).
    if (action == "species_events") {
        // (Where the rules say so, stock is taken wherever it is asked for; else in the first
        // cluster.)
        if (current_cluster_ == 1 || data().program.stock_taken_everywhere) {
            auto seen = view();
            species_service().take_stock(seen, vars);
        }
        return {true, {}, {}};
    }
    if (action.starts_with("settle:")) {
        auto seen = view();
        species_service().settle_tally(seen, vars, std::atoi(action.c_str() + 7));
        return {true, {}, {}};
    }
    // What a talk does to the ship itself. What it has already changed as variables goes in first,
    // and the variables are read afresh afterwards.
    if (action == "ship_renew" || action == "ship_remove_four" ||
        action.starts_with("ship_restore:") || action.starts_with("ship_take:") ||
        action.starts_with("ship_strip:")) {
        exchange_ship(true);
        if (action == "ship_renew")
            ships().player_model() = ships().escape_model();
        else if (action == "ship_remove_four")
            ships().player_model()->surrender();
        else if (action.starts_with("ship_take:")) { // (the group and the slot, joined by '.')
            const auto dot = action.find('.');
            if (dot != std::string::npos)
                ships().player_model()->take(std::atoi(action.c_str() + 10),
                                             std::atoi(action.c_str() + dot + 1));
        } else if (action.starts_with("ship_strip:"))
            ships().player_model()->strip_bay(std::atoi(action.c_str() + 11));
        else
            ships().player_model()->restore(std::atoi(action.c_str() + 13));
        // The components in the hold are spares of the engine room: they follow what became of
        // those.
        if (action == "ship_renew" || action == "ship_remove_four")
            spares_into_hold();
        exchange_ship(false);
        return {true, {}, {}};
    }
    if (action.starts_with("abandon_system:")) {
        emptied_system left = talks_part().emptied;
        if (const auto name = talks_part().talk_names.find(action.substr(15));
            name != talks_part().talk_names.end())
            left.name = name->second;
        for (const auto p : world_.view<player_tag, location>()) {
            const auto at = world_.get<location>(p).system;
            if (at != entt::null && world_.all_of<star_system_info>(at))
                abandon_system(world_.get<star_system_info>(at), left);
        }
        return {true, {}, {}};
    }
    if (rename_system(world_, action, talks_part().talk_names))
        return {true, {}, {}};
    if (action.starts_with("event:")) {
        apply_event(action.substr(6));
        return {true, {}, {}};
    }
    if (action.starts_with("draw:rand.")) {
        // A state that draws afresh each time it is entered (the original's routine draws again
        // when it comes back to it).
        const std::string name = action.substr(5);
        vars[name] =
            static_cast<std::int64_t>(rng_.next15()) % std::max(1, std::atoi(name.c_str() + 5));
        return {true, {}, {}};
    }
    if (action == "clamp_standings") { // (a talk that has just moved a standing holds them
                                       // all within bounds)
        hold_standings(vars, data());
        return {true, {}, {}};
    }
    if (action.starts_with("mark_system:")) {
        for (const auto p : world_.view<player_tag, location>()) {
            const auto at = world_.get<location>(p).system;
            if (at != entt::null && world_.all_of<star_system_info>(at))
                world_.get<star_system_info>(at).trailer[4] =
                    static_cast<std::uint8_t>(std::atoi(action.c_str() + 12));
        }
        return {true, {}, {}};
    }
    if (action == "signal_colony_ship")
        return {true, "ending", {}};
    if (action.starts_with("gift:")) {
        give_gift(std::atoi(action.c_str() + 5));
        return {true, {}, {}};
    }
    if (action.starts_with(
            "gift_components:")) { // (so many of what the species' wrecks leave, by chance)
        exchange_ship(true);
        give_components(species, std::atoi(action.c_str() + 16));
        exchange_ship(false);
        return {true, {}, {}};
    }
    if (action == "gift_resources") { // (one of each, into the hold)
        exchange_ship(true);
        for (const auto p : world_.view<player_tag>()) {
            auto& cargo = world_.get_or_emplace<trade::ship_cargo>(p, fresh_cargo());
            for (auto& held : cargo.goods.resources)
                ++held;
        }
        exchange_ship(false);
        return {true, {}, {}};
    }
    if (action.starts_with("reshuffle_prices:")) {
        const auto row = static_cast<std::size_t>(std::atoi(action.c_str() + 17));
        if (!trading().prices_reshuffled() && row < trading().prices().size()) {
            trade::reshuffle_prices(trading().prices()[row],
                                    trading().special_tables()["reshuffle.items"],
                                    trading().special_tables()["reshuffle.prices"], rng_);
            trading().prices_reshuffled() = action.ends_with(":once");
        }
        return {true, {}, {}};
    }
    if (action.starts_with("trade_special:"))
        return {true, "trade_special:" + action.substr(14), {}};
    if (action.starts_with("trade"))
        return {true, "trade", {}};
    return {};
}

namespace {
/// What a trade page is made with when a saved game resumes at it: the species, and the special
/// table of a talk's offer, if it is one.
hooks::screen_args trade_args(int species, const std::string& table) {
    hooks::screen_args at;
    at.numbers["species"] = species;
    if (!table.empty())
        at.texts["table"] = table;
    return at;
}
} // namespace

screens::trade_extra_ways campaign::trade_button_ways(int species) {
    screens::trade_extra_ways ways;
    ways.open = [this, species](const std::string& page) -> std::unique_ptr<ui::screen> {
        // (The page is the one the game opens by that name, for the species being traded with and
        // the system the ship is at.)
        hooks::screen_args args;
        args.numbers["species"] = species;
        for (const auto p : world_.view<player_tag, location>())
            args.system = world_.get<location>(p).system;
        auto made = make_named(page, args);
        if (!made && refused_screens_.insert("trade_button:" + page).second)
            std::fputs(core::tr("campaign_talk.button_trade_page_cannot_open", {page}).c_str(),
                       stderr);
        return made;
    };
    ways.act = [this, species](const std::string& action) {
        publish(hooks::trade_button{species, action});
    };
    if (events_ && events_->heard<hooks::trade_refused>())
        ways.refused = [this, species](int item, std::string_view why) {
            const auto& items = *data().items;
            publish(hooks::trade_refused{
                species, items.valid(item) ? items.at(item).id : std::string(), why});
        };
    return ways;
}

void campaign::tell_trade_shown(ui::screen& page, int species) {
    // (A page a saved game being loaded opens again tells neither.)
    if (!events_ || untold_)
        return;
    if (events_->heard<hooks::trade_opened>())
        page.tell_when_shown(screen_told,
                             [this, species] { publish(hooks::trade_opened{species}); });
    if (events_->heard<hooks::trade_closed>())
        page.tell_when_closed([this, species] { publish(hooks::trade_closed{species}); });
}

trade::price_row campaign::prices_here(int row) {
    const auto& prices = trading().prices()[static_cast<std::size_t>(row)];
    // (A fleet met between the systems trades at its people's own row.)
    if (data().system_prices.empty() ||
        (has_subsystem(subsystem_names::travel) &&
         (travelling().journey().active || travelling().ship_adrift())))
        return prices;
    for (const auto player : world_.view<player_tag, location>()) {
        const auto at = world_.get<location>(player).system;
        if (!world_.valid(at) || !world_.all_of<star_system_info>(at))
            continue;
        const auto found =
            data().system_prices.find(trade::system_key(world_.get<star_system_info>(at).key()));
        if (found != data().system_prices.end())
            return trade::at_system(prices, found->second);
    }
    return prices;
}

std::unique_ptr<ui::screen> campaign::make_trade(int species, std::span<const std::uint8_t> special,
                                                 bool one_table, std::string table_name) {
    // (A game without trade has no trade page, whatever prices its data files give.)
    if (!has_subsystem(subsystem_names::trade))
        return nullptr;
    // A species' price row is indexed by its number less 2 (the first alien species is number 2).
    const int row = species - 2;
    if (row < 0 || static_cast<std::size_t>(row) >= trading().prices().size())
        return nullptr;
    // (Over a cockpit the ship and its hold are as the cockpit has them, and each deal is given to
    // it: else what was bought would be lost, and what was sold come back, as it gives its ship
    // back.)
    take_ship_from_beneath();
    // (The people's row as the system the ship is at has it, then the game's rule, then a talk's
    // offer.)
    const auto standard = prices_here(row);
    auto prices = trade::with_special_prices(trade_service().prices(species, standard), special);
    // (Parts an encounter lends are not the player's to sell: while they are aboard, nothing of
    // their kind is bought.)
    if (encounter_ && encounter_->own && data().items)
        for (const auto& [bay, ids] : encounter_->def.numbers.fitted)
            for (const auto& id : ids)
                if (const int item = id.empty() ? -1 : data().items->find(id);
                    item >= 0 && static_cast<std::size_t>(item) < prices.buys.size())
                    prices.buys[static_cast<std::size_t>(item)] = 0;
    const bool trades =
        std::any_of(prices.sells.begin(), prices.sells.end(), [](auto p) { return p != 0; }) ||
        std::any_of(prices.buys.begin(), prices.buys.end(), [](auto p) { return p != 0; });
    if (!trades) {
        // (A game with its own rules that gives no prices has a row of zeros for each species, and
        // a table may be all zeros: the page does not open, and says so once.)
        if (data().program.own_rules &&
            refused_screens_.insert("trade:" + std::to_string(species)).second)
            std::fputs(core::tr("campaign_talk.trade_page_does_not_open", {species}).c_str(),
                       stderr);
        return nullptr;
    }
    const auto player = ensure_player(world_);
    if (!world_.all_of<trade::ship_cargo>(player))
        world_.emplace<trade::ship_cargo>(player, fresh_cargo());
    const auto on_deal = [this, row](const trade::deal& deal) {
        ++deals_made_;
        publish(hooks::trade_completed{row + 2, deal.given, deal.received});
        if (trade::allows_another_reshuffle(row, deal.received))
            trading().prices_reshuffled() = false;
        auto& vars = world_.get<variables>(ensure_player(world_)).values;
        ++vars["trade.deals"];
        hold_into_spares();
        give_ship_to_beneath();
        tell_compared("trade");
    };
    const trade::deal_rule judge = [this](int offered, int requested) {
        return trade_service().acceptable(offered, requested);
    };
    // What the species will not trade by what is on the table: the game's own rows, and then
    // whatever its rules make of them. Asked only by a page of one table.
    const trade::refusal_rule refuses = [this, species](const std::vector<int>& offered,
                                                        const std::vector<int>& requested) {
        return trade_service().refusals(species, offered, requested,
                                        trade::refusals_by(content_->trading().refusals, offered));
    };
    // The original's page when the program has it; otherwise the slice's own.
    if (trade_part().trade_ui) {
        if (!trade_part().trade_page) {
            auto page = *trade_part().trade_ui;
            page.in_full_colour = draws_own_colours();
            // (A display of 256 colours shows the pictures in the nearest of the page's.)
            if (!draws_full_colour())
                for (auto* const picture : {&page.sheet, &page.backdrop})
                    if ((*picture)->format == content::pixel_format::rgba8)
                        *picture = std::make_shared<const content::image>(
                            screens::entries_nearest(**picture, page.palette, {}));
            trade_part().trade_page = std::make_shared<const screens::trade_page>(std::move(page));
        }
        // The species whose values the ship knows: those it has traded with (the original marks a
        // species' record as the page opens), and those a conversation has told it of.
        constexpr unsigned values_known = 12; // the byte of a species' record that says so
        world_.get<variables>(player).values[species_field(species, values_known)] = 1;
        auto known = [this, player, row, standard]() {
            std::vector<screens::original_trade_screen::known_species> out;
            const auto& vars = world_.get<variables>(player).values;
            for (std::size_t i = 0; i < trading().prices().size(); ++i) {
                const auto at = vars.find(species_field(static_cast<int>(i) + 2, values_known));
                if (at != vars.end() && at->second != 0)
                    out.push_back({static_cast<int>(i),
                                   screens::species_name(strings_, static_cast<int>(i) + 2),
                                   trade_service().prices(static_cast<int>(i) + 2,
                                                          static_cast<int>(i) == row
                                                              ? standard
                                                              : trading().prices()[i])});
            }
            return out;
        };
        std::function<std::unique_ptr<ui::screen>()> engine;
        if (ship_part().engine_ui)
            engine = [this]() -> std::unique_ptr<ui::screen> {
                // (A cockpit under the page has the ship in hand: the room is that ship's. Not so
                // while a call held in the cockpit has the page up: the cockpit takes the game's
                // own ship as the page goes, with what was bought on it.)
                if (auto* const cockpit = cockpit_in_hand();
                    cockpit && !(cockpit->call() && cockpit->call()->page_out()))
                    return cockpit->engine_room();
                auto room = make_engine_room(*ships().player_model(), [this] {
                    spares_into_hold();
                    tell_compared("fitted");
                });
                if (room) // (the hold moves into the spares only for a room that opens)
                    hold_into_spares();
                return room;
            };
        auto page = std::make_unique<screens::original_trade_screen>(
            trade_part().trade_page, screens::species_name(strings_, species), prices,
            world_.get<trade::ship_cargo>(player), on_deal, known, row, engine, data().numbers);
        page->set_deal_rule(judge);
        page->set_one_table(one_table);
        page->set_refusals(refuses); // (only a page of one page takes it)
        page->set_extra_ways(trade_button_ways(species));
        if (data().saving.declared)
            page->set_file_dialog(
                page_file_keys([species, table_name] { return trade_args(species, table_name); }),
                page_refusal());
        tell_trade_shown(*page, species);
        return page;
    }
    auto table = std::make_unique<screens::trade_screen>(
        strings_, screens::species_name(strings_, species), prices,
        world_.get<trade::ship_cargo>(player), on_deal, data().numbers);
    table->set_deal_rule(judge);
    if (const auto metrics = default_page_metrics()) {
        table->set_page_metrics(*metrics);
        table->set_menu_scheme(menu_scheme());
        table->set_words(content_->screens().trade_page);
        // (Fuel is told where the game burns it, or these people sell it.)
        const int tank = data().items ? data().items->tank_item() : trade::fuel_item;
        table->set_tells_fuel(has_subsystem(subsystem_names::travel) ||
                              (tank >= 0 && prices.sells[static_cast<std::size_t>(tank)] != 0));
        table->set_item_pictures([this](const trade::item& one) {
            return screens::find_named_picture(*content_, "goods", one.id);
        });
        std::vector<std::string> refusal_words;
        for (const auto& row : content_->trading().refusals)
            refusal_words.push_back(row.message);
        table->set_refusal_words(refusal_words);
        table->set_refusals(refuses);
    }
    table->set_extra_buttons(content_->trading().default_extra_buttons, trade_button_ways(species));
    if (data().saving.declared)
        table->set_file_dialog(
            page_file_keys([species, table_name] { return trade_args(species, table_name); }),
            page_refusal());
    tell_trade_shown(*table, species);
    return table;
}

std::unique_ptr<screens::engine_room_screen>
campaign::engine_room_screen_over(combat::ship_model& ship, std::function<void()> on_leave) {
    // (The room is laid out for the original games' ship, or for the game's own: a ship the room
    // was not laid out for has none.)
    if (!ship_part().engine_ui)
        return nullptr;
    if (ship.declared()
            ? !data().ship_layout || !ship_part().engine_ui->fits(*data().ship_layout).empty()
            : !ship.systems())
        return nullptr;
    if (!ship_part().engine_room) {
        // (What the display draws is known only now: the pictures were read before it was, and
        // those in full colour are read again for a display of 256 colours.)
        const auto& room = *ship_part().engine_ui;
        const bool coloured =
            room.view ||
            std::ranges::any_of(std::array{room.sheet_a, room.sheet_b, room.fan_sheet},
                                [](const auto& sheet) {
                                    return sheet && sheet->format == content::pixel_format::rgba8;
                                });
        if (coloured && !draws_full_colour())
            load_engine_room(false);
        auto parts = *ship_part().engine_ui;
        parts.in_full_colour = draws_own_colours();
        ship_part().engine_room = std::make_shared<const screens::engine_room>(std::move(parts));
    }
    return std::make_unique<screens::engine_room_screen>(ship_part().engine_room, ship,
                                                         std::move(on_leave));
}

namespace {

/// A room's gauge of the hull, for a ship that has one: it shows the ship's, and a click mends it
/// with a piece of the ship's plating once that is chosen in the rack.
void give_hull_to(screens::engine_room_screen& room, combat::declared_ship* ship) {
    if (!ship || !ship->layout || !ship->layout->hull)
        return;
    room.set_hull(
        [ship] { return ship->hull; },
        [ship] { return combat::standard_ship::mend_hull(*ship) ? cues::confirm : cues::name{}; },
        [ship] { return combat::standard_ship::can_mend_hull(*ship); },
        ship->layout->hull->plating);
}

} // namespace

std::unique_ptr<ui::screen> campaign::make_engine_room(combat::ship_model& ship,
                                                       std::function<void()> on_leave) {
    auto room = engine_room_screen_over(ship, on_leave);
    if (!room)
        return nullptr;
    give_hull_to(*room, ship.declared());
    // (What the record shows as kept is what the ship holds of those items: a loose part of a ship
    // of the game's own shape is in its spares, which the hold may lag behind in a fight, and the
    // tank's item is the fuel aboard.)
    if (!ship_part().engine_room->data().keepsakes.slots.empty())
        room->set_keepsakes([this, &ship](const std::string& id) {
            const int item = data().items ? data().items->find(id) : -1;
            if (item < 0)
                return 0;
            const auto& items = *data().items;
            if (items.is_tank(item)) {
                for (const auto p : world_.view<player_tag>())
                    if (const auto* cargo = world_.try_get<trade::ship_cargo>(p))
                        return static_cast<int>(std::clamp<long long>(cargo->fuel, 0, 999999));
                return 0;
            }
            if (const auto* const declared = ship.declared();
                declared && items.at(item).kind == trade::item_kind::fitted &&
                item != items.currency_item())
                return declared->spares[static_cast<std::size_t>(item)];
            auto seen = view();
            return static_cast<int>(std::min<long long>(seen.cargo().count(item), 999999));
        });
    // (A game saved in the room has the ship as the room has it now, as leaving it would leave it.)
    if (data().saving.declared)
        room->set_file_dialog(page_file_keys([on_leave = std::move(on_leave)] {
                                  if (on_leave)
                                      on_leave();
                                  return hooks::screen_args{};
                              }),
                              page_refusal());
    return room;
}

void campaign::give_new_stores(combat::declared_ship& ship) {
    if (!data().items)
        return;
    const auto& items = *data().items;
    const auto& stores = trading().starting_goods().components;
    for (std::size_t slot = 0; slot < stores.size() && slot < items.fitted_count(); ++slot)
        if (items.fitted_item(slot) != items.currency_item())
            ship.spares[static_cast<std::size_t>(items.fitted_item(slot))] =
                std::clamp(static_cast<int>(stores[slot]), 0, combat::ship_shape::most_count);
}

bool campaign::has_practice_room() const {
    // (A game without rules of its own practises in the player's own ship, as the originals do.)
    const auto& layout = data().ship_layout;
    return data().program.own_rules && data().items && layout && layout->practice;
}

combat::ship_holder* campaign::practice_ship() {
    if (!has_practice_room())
        return nullptr;
    auto& kept = ship_part().practice_ship;
    if (!kept) {
        kept.emplace(ships().escape_model()); // (a new ship, as a new game's)
        auto& ship = *kept->declared();
        give_new_stores(ship);
        std::vector<int> craft; // (every kind of craft the game's fights launch from the hold)
        for (const auto& type : data().fight_shape.launch_types)
            if (!type.item.empty())
                craft.push_back(data().items->find(type.item));
        combat::stock_for_practice(ship, craft);
    }
    return &*kept;
}

std::unique_ptr<ui::screen>
campaign::make_practice_fight_room(combat::ship_model& flown,
                                   std::shared_ptr<std::vector<int>> stock) {
    auto* const ship = flown.declared();
    if (!ship || !practice_ship() || !stock)
        return nullptr;
    // (What the fight has broken is seen in the room and mended only with parts of the stock: the
    // craft, the plating and what the hits have done short of breaking a part stay as they are.)
    auto before = std::make_shared<combat::declared_ship>(*ship);
    combat::lend_spare_parts(*ship, *stock);
    auto room = engine_room_screen_over(flown, [this, ship, stock, before] {
        if (auto* const kept = practice_ship())
            combat::keep_refit(*kept->declared(), *before, *ship);
        *stock = combat::spare_parts_of(*ship);
        combat::leave_spare_parts_behind(*ship);
    });
    if (!room) {
        combat::leave_spare_parts_behind(*ship);
        return nullptr;
    }
    room->set_name("practice_engine_room");
    give_hull_to(*room, ship);
    // (Only what the ship flown holds is shown: nothing of a game's hold or tank.)
    if (!ship_part().engine_room->data().keepsakes.slots.empty())
        room->set_keepsakes([this, ship](const std::string& id) {
            const int item = data().items->find(id);
            if (item < 0 || static_cast<std::size_t>(item) >= ship->spares.size() ||
                item == data().items->currency_item())
                return 0;
            return ship->spares[static_cast<std::size_t>(item)];
        });
    // (The ship flown is fitted as new from the stock, and the practice ship that the next fight
    // copies is made as at first.)
    room->set_refit([this, ship, before] {
        ship_part().practice_ship.reset();
        practice_ship();
        combat::refit_as_new(*ship);
        ship->hull = combat::ship_shape::full_hull;
        *before = *ship;
    });
    return room;
}

void campaign::give_components(int species, int count) {
    constexpr std::size_t kinds = 8; // a species' row of the salvage table
    const auto at = static_cast<std::size_t>(species - 2) * kinds;
    if (!is_alien(species) || at + kinds > fights_part().salvage_table.size())
        return;
    hold_into_spares();
    for (int i = 0; i < count; ++i)
        ships().player_model()->add_spare(
            fights_part().salvage_table[at + (rng_.next15() & (kinds - 1))], 1);
    spares_into_hold();
}

void campaign::hold_into_spares() {
    if (auto* const ship = ships().player_model().declared()) {
        // (One store of loose parts for a ship of the game's own shape: the hold's counts are the
        // spares.)
        const auto& items = *data().items;
        for (const auto p : world_.view<player_tag>())
            if (const auto* cargo = world_.try_get<trade::ship_cargo>(p))
                for (std::size_t slot = 0;
                     slot < cargo->goods.components.size() && slot < items.fitted_count(); ++slot)
                    if (items.fitted_item(slot) != items.currency_item()) // (the money is no part)
                        ship->spares[static_cast<std::size_t>(items.fitted_item(slot))] =
                            std::clamp(static_cast<int>(cargo->goods.components[slot]), 0,
                                       combat::ship_shape::most_count);
        return;
    }
    for (const auto p : world_.view<player_tag>())
        if (const auto* cargo = world_.try_get<trade::ship_cargo>(p))
            for (std::size_t item = 0; item < cargo->goods.components.size(); ++item)
                ships().player_ship().spares[ship_part().spare_cell[item]] =
                    static_cast<std::int16_t>(cargo->goods.components[item]);
}

void campaign::spares_into_hold() {
    if (const auto* const ship = ships().player_model().declared()) {
        const auto& items = *data().items;
        for (const auto p : world_.view<player_tag>())
            if (auto* cargo = world_.try_get<trade::ship_cargo>(p))
                for (std::size_t slot = 0;
                     slot < cargo->goods.components.size() && slot < items.fitted_count(); ++slot)
                    if (items.fitted_item(slot) != items.currency_item()) // (the money is no part)
                        cargo->goods.components[slot] =
                            ship->spares[static_cast<std::size_t>(items.fitted_item(slot))];
        return;
    }
    for (const auto p : world_.view<player_tag>())
        if (auto* cargo = world_.try_get<trade::ship_cargo>(p))
            for (std::size_t item = 0; item < cargo->goods.components.size(); ++item)
                cargo->goods.components[item] =
                    ships().player_ship().spares[ship_part().spare_cell[item]];
}

} // namespace starspeed::games::common
