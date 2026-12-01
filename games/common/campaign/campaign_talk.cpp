#include "games/common/audio/cue_names.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/ship_mirror.h"
#include "games/common/campaign/species_vars_of.h"
#include "games/common/campaign/world_vars.h"
#include "games/common/dialog/colony.h"
#include "games/common/world/species_ids.h"

namespace starspeed::games::common {

/// Fills the variables a conversation asks the world for: `systems.free.A+B` counts the cluster's
/// systems owned by species A or B whose contact flag is still clear.
void campaign::fill_world_inputs(const dialog::conversation& conversation,
                                        std::map<std::string, std::int64_t>& vars) {
    constexpr std::string_view prefix = "systems.free.";
    int drawn = -1;
    for (const auto& name : conversation.world_inputs) {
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
                if (at != entt::null && world_.all_of<star_system_info>(at) && world_.get<star_system_info>(at).index != 0)
                    vars[name] = 1;
            }
            continue;
        }
        if (name.starts_with("rand.")) {
            // A number from the original's random generator, taken modulo the one named (its routines
            // choose a first node by `rand() % n`).
            // (One draw per conversation, however many moduli its rules ask for: the original draws once.)
            if (drawn < 0)
                drawn = static_cast<int>(rng_.next15());
            const int n = std::max(1, std::atoi(name.c_str() + 5));
            vars[name] = drawn % n;
            continue;
        }
        if (name == "score.gain" || name == "score.gain.jot") {
            // How far the player's score has moved on since it was last marked (the Jot keep a mark of their own).
            vars[name] = vars["score.total"] - vars[name == "score.gain" ? "score.last" : "jot.last_contact"];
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
        if (name == "ship.parts") {
            // How many of the ship's armour and engine parts are carried and not fitted (the original counts
            // the third table's twelve and the fifth's thirteen places, the latter running past its seven).
            std::int64_t count = 0;
            for (std::size_t i = 0; i < 12; ++i)
                if (player_ship_.raw[66 + i] != 0 && player_ship_.raw[66 + 26 + i] == 0)
                    ++count;
            for (std::size_t i = 0; i < 13; ++i) {
                const auto present = 146 + i < player_ship_.raw.size() ? player_ship_.raw[146 + i] : 0;
                const auto fitted = 160 + i < player_ship_.raw.size() ? player_ship_.raw[160 + i] : 0;
                if (present != 0 && fitted == 0)
                    ++count;
            }
            vars[name] = count;
            continue;
        }
        if (name == "system.home") {
            // Which of the zeveult home worlds the ship is at (1 to 3), or none (0).
            vars[name] = 0;
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at == entt::null || !world_.all_of<star_system_info>(at))
                    continue;
                std::string text = world_.get<star_system_info>(at).name;
                for (auto& ch : text)
                    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                for (int k = 1; k <= 3; ++k)
                    if (text == "ZEVEULT HOME " + std::to_string(k))
                        vars[name] = k;
            }
            continue;
        }
        if (name == "ship.kept" || name == "ship.cleared") {
            // What the ship carries that is not fitted, with its spares: the original counts, in each of five
            // tables (of 10, 12, 13, 13 and 7 items), a present byte whose fitted byte is clear, and adds the
            // spares' words. Taking the parts off for a refit (a conversation does) clears the third and fifth
            // tables and four of the spares; `ship.cleared` is what that takes away, `ship.kept` the rest.
            struct table {
                std::size_t at, fitted_at, count;
                bool cleared;
            };
            constexpr table tables[] = {{0, 20, 10, false}, {30, 24, 12, false}, {66, 26, 13, true},
                                        {106, 26, 13, false}, {146, 14, 7, true}};
            const bool want_cleared = name == "ship.cleared";
            std::int64_t count = 0;
            for (const auto& t : tables)
                if (t.cleared == want_cleared)
                    for (std::size_t i = 0; i < t.count; ++i)
                        if (player_ship_.raw[t.at + i] != 0 && player_ship_.raw[t.at + t.fitted_at + i] == 0)
                            ++count;
            for (std::size_t k = 0; k < player_ship_.spares.size(); ++k) {
                const bool cleared = k == 3 || k == 8 || k == 14 || k == 25;
                if (cleared == want_cleared)
                    count += player_ship_.spares[k];
            }
            vars[name] = count;
            continue;
        }
        if (name.starts_with("system.is_named:") || name == "system.visit_mark") {
            // Whether the system talked at bears the name given, and the mark in its header that a
            // conversation reads (the conversation may move it on).
            vars[name] = 0;
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at == entt::null || !world_.all_of<star_system_info>(at))
                    continue;
                const auto& info = world_.get<star_system_info>(at);
                if (name == "system.visit_mark") {
                    vars[name] = info.trailer[4];
                } else {
                    std::string text = info.name;
                    for (auto& ch : text)
                        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                    vars[name] = text == name.substr(16);
                }
            }
            continue;
        }
        if (name == "systems.met") {
            // How many of the cluster's systems have their contact flag set (the original looks for the first).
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
            if (s.trailer[3] == 0 && std::find(species_list.begin(), species_list.end(), s.species) != species_list.end())
                ++count;
        }
        vars[name] = count;
    }
}

// The original's translator display for a species: the terrain picture its system's record names, the
// species' animation over it, the buttons' sprites and the two fonts.
std::optional<screens::conversation_screen::translator> campaign::make_translator(int key, int kind) {
    const auto scene = talk_scenes_.find(key);
    if (scene == talk_scenes_.end() || scene->second.empty())
        return std::nullopt;
    const auto* terrain = strings_.find("terrain.picture." + std::to_string(2 * kind + 1));
    if (!terrain)
        return std::nullopt;
    if (!talk_view_) {
        auto fonts_bytes = files_->read("aliens.fnt");
        auto buttons_bytes = files_->read("buttons.pic");
        if (!fonts_bytes || !buttons_bytes)
            return std::nullopt;
        auto fonts = formats::parse_fnt(*fonts_bytes);
        auto buttons = formats::load_pic_image(*buttons_bytes);
        if (!fonts || fonts->size() < 4 || !buttons)
            return std::nullopt;
        screens::conversation_screen::translator t;
        t.buttons = std::make_shared<const content::image>(std::move(*buttons));
        talk_fonts_ = std::move(*fonts);
        t.text_font = talk_fonts_[0];
        t.label_font = message_font_;
        t.regions = talk_regions_, t.places = talk_places_, t.classes = talk_classes_, t.navigation = talk_navigation_;
        if (t.regions.size() < 154 || t.classes.size() < 20 || t.navigation.size() < 840)
            return std::nullopt;
        talk_view_ = std::move(t);
    }
    auto pic_bytes = files_->read(*terrain);
    auto pan_bytes = files_->read(scene->second);
    if (!pic_bytes || !pan_bytes)
        return std::nullopt;
    auto pic = formats::load_pic_image(*pic_bytes);
    auto pan = formats::parse_pan(*pan_bytes);
    if (!pic || !pan)
        return std::nullopt;
    // (The original keeps only the animation's first 128 colours: the others stay the terrain picture's.)
    if (pan->palette && pic->pal && pan->palette->last > 127)
        pan->palette->last = 127;
    auto t = *talk_view_;
    const auto font_at = talk_font_.find(key);
    t.text_font = talk_fonts_[std::min<std::size_t>(static_cast<std::size_t>(std::max(font_at == talk_font_.end() ? key % 100 - 2 : font_at->second, 0)), talk_fonts_.size() - 1)];
    t.backdrop = std::make_shared<const content::image>(std::move(*pic));
    t.pan = std::make_shared<const formats::pan_file>(std::move(*pan));
    return t;
}

std::unique_ptr<ui::screen> campaign::make_conversation(int species, int kind) {
    const int key = current_cluster_ * 100 + species;
    auto it = conversations_.find(key);
    auto bin = dialog_files_.find(key);
    if (it == conversations_.end() || bin == dialog_files_.end())
        return nullptr;
    const auto player = ensure_player(world_);
    {
        auto seen = view();
        talk_service().opened(seen, species);
    }
    species_bytes standings(world_.get<variables>(player).values);
    // (The original does it as a conversation's screen opens, for each of its species: Hyperspeed's are 29.)
    clamp_standings(standings, data().last_species());
    fill_world_inputs(*it->second, world_.get<variables>(player).values);
    // What the ramming has broken on the ship's panels (the conversations speak of it).
    world_.get<variables>(player).values[world_var::panels_broken] = player_ship_.panels_broken;
    // Hyperspeed's talks read and change what the ship carries (its tank, hold, spares and pods) as variables.
    auto mirror = std::make_shared<ship_mirror>();
    const auto sync = [this, mirror, player](bool after) {
        if (after)
            apply_system_changes(world_, world_.get<variables>(player).values);
        if (!data().program.talks_carry_ship_stores)
            return;
        auto& cargo = world_.get_or_emplace<trade::ship_cargo>(player,
                                                               trade::ship_cargo{starting_goods_, trade::full_fuel});
        auto& hold = world_.get_or_emplace<survey::mining_hold>(player);
        auto& values = world_.get<variables>(player).values;
        const ship_stores stores{cargo, hold, player_ship_.spares, spare_cell_};
        if (after)
            mirror->store(values, stores);
        else
            mirror->load(values, stores);
    };
    sync(false);
    const auto name = screens::species_name(strings_, species);
    const auto at = world_.get<location>(player).system;
    const auto* const here = world_.valid(at) ? world_.try_get<star_system_info>(at) : nullptr;
    const std::string graph_name = talk_graph_[key];
    const auto time = world_.get<variables>(player).values["score.total"];
    publish(hooks::talk_opened{species, current_cluster_,
                               here ? hooks::system_index{here->index} : hooks::system_index{},
                               graph_name, time, name, here ? here->name : std::string()});
    // (Each of the talk's actions is told of when it has run; some run as the screen is made.)
    const auto told = [this](screens::conversation_screen::action_handler run) {
        return screens::conversation_screen::action_handler(
            [this, run = std::move(run)](const std::string& action, std::map<std::string, std::int64_t>& vars) {
                auto next = run(action, vars);
                const auto colon = action.find(':');
                publish(hooks::talk_action{action.substr(0, colon),
                                           colon == std::string::npos ? std::string() : action.substr(colon + 1)});
                return next;
            });
    };
    auto talk = std::make_unique<screens::conversation_screen>(
        it->second, bin->second, world_.get<variables>(player).values, name,
        told([this, species, sync](const std::string& action,
                                   std::map<std::string, std::int64_t>& vars) {
            return talk_action(species, action, vars, sync);
        }));
    talk->draw_from(rng_);
    using talk_screen = screens::conversation_screen;
    talk->set_observer({[this] { return events_ && events_->heard<hooks::talk_said>(); },
                        [this] { return events_ && events_->heard<hooks::talk_chose>(); },
                        [this, species, graph_name](talk_screen::shown_words w) {
                            publish(hooks::talk_said{species, graph_name, std::move(w.state),
                                                     w.node, std::move(w.text),
                                                     std::move(w.words)});
                        },
                        [this, species, graph_name](talk_screen::taken_choice c) {
                            publish(hooks::talk_chose{species, graph_name, std::move(c.state),
                                                      c.option, c.text_id, std::move(c.text)});
                        }});
    sync(true); // (what the talk's opening changed)
    talk->set_sync(sync);
    // After it the species is one the ship has met (the chart and the lines of an approach name
    // only those), and the standings are held within their bounds again.
    talk->set_ended([this, species, player] {
        auto& values = world_.get<variables>(player).values;
        species_bytes after(values);
        clamp_standings(after, data().last_species());
        values[species_field(species, 10)] = 1;
        publish(hooks::talk_closed{species});
    });
    {
        opening_graph_ = it->second;
        auto seen = view();
        if (auto words = talk_service().insert(seen, species))
            talk->set_insert(std::move(words));
        opening_graph_.reset();
    }
    // Each species has its own tune, and the first effect stops it when the conversation is left.
    const auto number = [&](std::string_view name) {
        const auto* const cue = data().cues.find(name);
        return cue ? cue->effect : 0;
    };
    const auto* const traits = data().traits(species);
    const auto shown = traits ? traits->presentation : hooks::presentation_traits{};
    const int own = traits ? number(std::string(cues::talk_prefix) + traits->name) : 0;
    talk->set_tunes(shown.talk_tune.value_or(own), number(cues::silence));
    if (auto translator = make_translator(key, kind)) {
        // (Some conversations never set the flag the original reads, and the port gives them none:
        // they always offer FIGHT.)
        if (!traits || !traits->flagless_in_clusters.contains(current_cluster_))
            translator->fight_flag = treaty_variable(static_cast<std::size_t>(species - 2));
        translator->centred = shown.centred_translator;
        if ((current_cluster_ == 1 || current_cluster_ == 2) &&
            shown.translator_shows_standing) // as the standing is when the talk opens
            translator->recolour = dialog::standing_colours(
                static_cast<std::uint8_t>(species_bytes(world_.get<variables>(player).values)
                                              .get(species_record(species, 1))));
        talk->set_translator(std::move(*translator), kind);
    }
    return talk;
}

std::function<std::string(int)> campaign::original_talk_insert_for(hooks::species_number species) {
    // The species' own words are made first, whether or not they are the ones used (making them may
    // draw).
    const auto* const traits = data().traits(species);
    auto words = traits && !traits->talk_insert.empty() ? original_talk_insert(traits->talk_insert)
                                                        : std::function<std::string(int)>();
    // The nodes that name a species the talk has chosen (the graph says which, and where its place
    // is kept).
    if (opening_graph_ && !opening_graph_->insert_species.empty()) {
        const auto player = ensure_player(world_);
        return [this, player, graph = opening_graph_](int node) {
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

std::function<std::string(int)> campaign::original_talk_insert(const std::string& handler) {
    const auto player = ensure_player(world_);
    if (current_cluster_ == 2) {
        // What the "%s" of a second-cluster conversation stands for: the words the original sets
        // into the text as the node is called.
        const auto word = [](const std::vector<std::string>& words, std::size_t i) {
            return i < words.size() ? words[i] : std::string();
        };
        if (handler == "named_species") {
            // (The nodes that speak of the species the Athdalde named.)
            return [this, player](int node) {
                if (node != 1 && node != 9)
                    return std::string();
                const auto& v = world_.get<variables>(player).values;
                const auto at = v.find(world_var::named_species);
                return screens::species_name(
                    strings_, (at == v.end() ? 0 : static_cast<int>(at->second)) + 2);
            };
        } else if (handler == "alliance_end") {
            // The Broodmasters' end of an alliance: the word set by their standing with the ship.
            return [this, player, word](int node) {
                if (node != 9)
                    return std::string();
                species_bytes bytes(world_.get<variables>(player).values);
                const int kind = bytes.get(species_record(data().species_of("brood"), 0));
                return kind == 1   ? word(talk_words_, 0)
                       : kind == 2 ? word(talk_words_, 1)
                                   : std::string();
            };
        } else if (handler == "touched_species") {
            // The Cicisbeo's word of the species the ship has been in touch with (the Halicot, else
            // the Monad).
            return [this, player, word](int node) {
                if (node != 15)
                    return std::string();
                species_bytes bytes(world_.get<variables>(player).values);
                return bytes.get(species_record(data().species_of("cicisbeo"), 13)) != 0
                           ? word(cicis_words_, 1)
                       : bytes.get(species_record(data().species_of("cicisbeo"), 16)) != 0
                           ? word(cicis_words_, 0)
                           : std::string();
            };
        } else if (handler == "worlds_ahead") {
            // The number of worlds the Broodmasters hold above the Dacians.
            return [this](int node) {
                return node == 10 ? std::to_string(live_worlds(data().species_of("brood")) -
                                                   live_worlds(data().species_of("dacian")))
                                  : std::string();
            };
        } else if (handler == "title_and_world") {
            // The Dignee take a title as the talk begins (the homeworld's ruler is always the
            // Potentate Supreme), and name a world.
            int row = 0; // the header byte of the system the ship is at
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at != entt::null && world_.all_of<star_system_info>(at))
                    row = world_.get<star_system_info>(at).header_fields[1];
            }
            std::string title;
            if (row == 0x16)
                title = word(dignee_titles_, 0);
            else
                title = word(dignee_titles_, 1 + static_cast<std::size_t>(rng_.next15()) % 3);
            return [title, world = word(dignee_world_, 0)](int node) {
                return node == 13 ? world : (node <= 7 || node == 10) ? title : std::string();
            };
        }
    }
    if (current_cluster_ == 3 && handler == "sought") {
        // The Thoth name the species they send the ship after.
        return [this, player](int node) {
            if (node != 13)
                return std::string();
            const auto& v = world_.get<variables>(player).values;
            const auto at = v.find(species_vars_of(data())("thoth", "f0e"));
            return at == v.end() ? std::string()
                                 : screens::species_name(strings_, static_cast<int>(at->second));
        };
    }
    if (current_cluster_ == 4 && handler == "sought") {
        // Here it is a system they send the ship to, and they name it.
        return [this, player](int node) {
            if (node != 3 && node != 13 && node != 15)
                return std::string();
            const auto& v = world_.get<variables>(player).values;
            const auto at = v.find(species_vars_of(data())("thoth", "f0e"));
            const auto systems = systems_in_file_order(world_);
            if (at == v.end() || at->second < 0 ||
                static_cast<std::size_t>(at->second) >= systems.size())
                return std::string();
            return world_.get<star_system_info>(systems[static_cast<std::size_t>(at->second)]).name;
        };
    }
    return {};
}

std::unique_ptr<ui::screen> campaign::talk_action(int species, const std::string& action,
                                                  std::map<std::string, std::int64_t>& vars,
                                                  const std::function<void(bool)>& sync) {
    const auto colon = action.find(':');
    hooks::talk_call call{species, action.substr(0, colon),
                          colon == std::string::npos ? std::string() : action.substr(colon + 1),
                          &vars, [&sync](bool before_change) { sync(before_change); }};
    auto seen = view();
    const auto result = talk_service().run(seen, call);
    if (!result.handled && unknown_actions_.insert(call.name).second)
        std::fprintf(stderr, "a conversation asks for an action nothing knows: %s\n",
                     call.name.c_str());
    if (result.follow_up == "ending")
        return make_ending();
    if (result.follow_up == "trade")
        return make_trade(species);
    if (result.follow_up.starts_with("trade_special:"))
        return make_trade(species, trade_tables_["special." + result.follow_up.substr(14)]);
    return nullptr;
}

hooks::talk_result campaign::original_talk_action(int species, const std::string& action,
                                                  std::map<std::string, std::int64_t>& vars,
                                                  const std::function<void(bool)>& exchange_ship) {
    // The species take stock of what the ship has done to them (the first cluster's: their
    // standing, and the stage each conversation is at; for the Fel, signed or enough
    // contacts to be ready to sign).
    if (action == "species_events" || action == "update_treaty:fel") {
        // (Where the rules say so, stock is taken wherever it is asked for; else in the first
        // cluster.)
        if (current_cluster_ == 1 ||
            (action == "species_events" && data().program.stock_taken_everywhere)) {
            auto seen = view();
            species_service().take_stock(seen, vars);
        }
        return {true, {}};
    }
    if (action.starts_with("settle:")) {
        auto seen = view();
        species_service().settle_tally(seen, vars, std::atoi(action.c_str() + 7));
        return {true, {}};
    }
    // What a talk does to the ship itself. What it has already changed as variables goes in first,
    // and the variables are read afresh afterwards.
    if (action == "ship_renew" || action == "ship_remove_four" ||
        action.starts_with("ship_restore:") || action.starts_with("ship_take:") ||
        action.starts_with("ship_strip:")) {
        exchange_ship(true);
        if (action == "ship_renew")
            player_ship_ = new_ship_;
        else if (action == "ship_remove_four")
            player_ship_.surrender_set();
        else if (action.starts_with("ship_take:")) { // (the group and the slot, joined by '.')
            const auto dot = action.find('.');
            if (dot != std::string::npos)
                player_ship_.take(std::atoi(action.c_str() + 10),
                                  std::atoi(action.c_str() + dot + 1));
        } else if (action.starts_with("ship_strip:"))
            player_ship_.strip_group(std::atoi(action.c_str() + 11));
        else
            player_ship_.restore(std::atoi(action.c_str() + 13));
        // The components in the hold are spares of the engine room: they follow what became of
        // those.
        if (action == "ship_renew" || action == "ship_remove_four")
            spares_into_hold();
        exchange_ship(false);
        return {true, {}};
    }
    if (action.starts_with("abandon_system:")) {
        emptied_system left = emptied_;
        if (const auto name = talk_names_.find(action.substr(15)); name != talk_names_.end())
            left.name = name->second;
        for (const auto p : world_.view<player_tag, location>()) {
            const auto at = world_.get<location>(p).system;
            if (at != entt::null && world_.all_of<star_system_info>(at))
                abandon_system(world_.get<star_system_info>(at), left);
        }
        return {true, {}};
    }
    if (rename_system(world_, action, talk_names_))
        return {true, {}};
    if (action.starts_with("event:")) {
        apply_event(action.substr(6));
        return {true, {}};
    }
    if (action.starts_with("draw:rand.")) {
        // A state that draws afresh each time it is entered (the original's routine draws again
        // when it comes back to it).
        const std::string name = action.substr(5);
        vars[name] =
            static_cast<std::int64_t>(rng_.next15()) % std::max(1, std::atoi(name.c_str() + 5));
        return {true, {}};
    }
    if (action == "clamp_standings") { // (a talk that has just moved a standing holds them
                                       // all within bounds)
        species_bytes bytes(vars);
        clamp_standings(bytes, data().last_species());
        return {true, {}};
    }
    if (action == "pick_scout_target") {
        std::vector<dialog::seen_system> seen;
        for (const auto e : systems_in_file_order(world_)) {
            const auto& s = world_.get<star_system_info>(e);
            seen.push_back({s.species, s.trailer[3] == 0, s.trailer[5]});
        }
        const int found = dialog::draw_scout_target(
            seen, [this] { return static_cast<unsigned>(rng_.next15()); });
        if (found >= 0)
            vars[species_vars_of(data())("thoth", "f0e")] = found;
        return {true, {}};
    }
    if (action.starts_with("pick_next_system:")) { // (the species it may be of are joined by '+')
        std::vector<int> wanted;
        for (std::size_t at = 17; at < action.size();
             at = std::min(action.find('+', at), action.size()) + 1)
            wanted.push_back(std::atoi(action.c_str() + at));
        std::vector<dialog::seen_system> seen;
        for (const auto e : systems_in_file_order(world_)) {
            const auto& s = world_.get<star_system_info>(e);
            seen.push_back({s.species, s.trailer[3] == 0, s.trailer[5]});
        }
        const int found = dialog::next_target_system(
            seen, static_cast<int>(vars[species_vars_of(data())("thoth", "f11")]), wanted);
        if (found >= 0)
            vars[species_vars_of(data())("thoth", "f11")] =
                vars[species_vars_of(data())("thoth", "f0e")] = found;
        return {true, {}};
    }
    if (action.starts_with("pick_other_species:")) { // (drawn once in a talk; the species' places
                                                     // are joined by '+')
        if (vars["zor_talk.found"] != 0)
            return {true, {}};
        std::vector<int> unnamed;
        for (std::size_t at = std::string_view("pick_other_species:").size(); at < action.size();
             at = std::min(action.find('+', at), action.size()) + 1)
            unnamed.push_back(std::atoi(action.c_str() + at));
        std::vector<dialog::seen_system> seen;
        for (const auto e : systems_in_file_order(world_)) {
            const auto& s = world_.get<star_system_info>(e);
            seen.push_back({s.species, s.trailer[3] == 0, s.trailer[5]});
        }
        const int found = dialog::draw_other_species(
            seen, unnamed, 501, [this] { return static_cast<unsigned>(rng_.next15()); });
        vars["zor_talk.named_species"] =
            found < 0 ? -1 : found - 2; // (its place in the list of names)
        vars["zor_talk.found"] = found < 0 ? 0 : 1;
        return {true, {}};
    }
    if (action.starts_with("mark_system:")) {
        for (const auto p : world_.view<player_tag, location>()) {
            const auto at = world_.get<location>(p).system;
            if (at != entt::null && world_.all_of<star_system_info>(at))
                world_.get<star_system_info>(at).trailer[4] =
                    static_cast<std::uint8_t>(std::atoi(action.c_str() + 12));
        }
        return {true, {}};
    }
    if (action.starts_with("colony:")) {
        dialog::colony_action(std::string_view(action).substr(7), vars, species_vars_of(data()));
        return {true, {}};
    }
    if (action == "signal_colony_ship")
        return {true, "ending"};
    if (action.starts_with("gift:")) {
        give_gift(std::atoi(action.c_str() + 5));
        return {true, {}};
    }
    if (action == "pick_named_species") {
        pick_named_species(vars);
        return {true, {}};
    }
    if (action == "mark_score" || action == "mark_score:jot") {
        vars[action == "mark_score" ? "score.last" : "jot.last_contact"] = vars["score.total"];
        return {true, {}};
    }
    if (action == "found_didin_colony") {
        found_didin_colony();
        return {true, {}};
    }
    if (action.starts_with(
            "gift_components:")) { // (so many of what the species' wrecks leave, by chance)
        exchange_ship(true);
        give_components(species, std::atoi(action.c_str() + 16));
        exchange_ship(false);
        return {true, {}};
    }
    if (action == "gift_resources") { // (one of each, into the hold)
        exchange_ship(true);
        for (const auto p : world_.view<player_tag>()) {
            auto& cargo = world_.get_or_emplace<trade::ship_cargo>(
                p, trade::ship_cargo{starting_goods_, trade::full_fuel});
            for (auto& held : cargo.goods.resources)
                ++held;
        }
        exchange_ship(false);
        return {true, {}};
    }
    if (action.starts_with("reshuffle_prices:")) {
        const auto row = static_cast<std::size_t>(std::atoi(action.c_str() + 17));
        if (!prices_reshuffled_ && row < prices_.size()) {
            trade::reshuffle_prices(prices_[row], trade_tables_["reshuffle.items"],
                                    trade_tables_["reshuffle.prices"], rng_);
            prices_reshuffled_ = action.ends_with(":once");
        }
        return {true, {}};
    }
    if (action.starts_with("trade_special:"))
        return {true, "trade_special:" + action.substr(14)};
    if (action.starts_with("trade"))
        return {true, "trade"};
    return {};
}

std::unique_ptr<ui::screen> campaign::make_trade(int species, std::span<const std::uint8_t> special) {
    // A species' price row is indexed by its number less 2 (the first alien species is number 2).
    const int row = species - 2;
    if (row < 0 || static_cast<std::size_t>(row) >= prices_.size())
        return nullptr;
    const auto prices = trade::with_special_prices(
        trade_service().prices(species, prices_[static_cast<std::size_t>(row)]), special);
    const bool trades =
        std::any_of(prices.sells.begin(), prices.sells.end(), [](auto p) { return p != 0; }) ||
        std::any_of(prices.buys.begin(), prices.buys.end(), [](auto p) { return p != 0; });
    if (!trades)
        return nullptr;
    const auto player = ensure_player(world_);
    if (!world_.all_of<trade::ship_cargo>(player))
        world_.emplace<trade::ship_cargo>(player,
                                          trade::ship_cargo{starting_goods_, trade::full_fuel});
    const auto on_deal = [this, row](const trade::deal& deal) {
        publish(hooks::trade_completed{row + 2, deal.given, deal.received});
        if (trade::allows_another_reshuffle(row, deal.received))
            prices_reshuffled_ = false;
        auto& vars = world_.get<variables>(ensure_player(world_)).values;
        ++vars["trade.deals"];
        hold_into_spares();
    };
    const trade::deal_rule judge = [this](int offered, int requested) {
        return trade_service().acceptable(offered, requested);
    };
    // The original's page when the program has it; otherwise the slice's own.
    if (trade_ui_) {
        if (!trade_page_)
            trade_page_ = std::make_shared<const screens::trade_page>(*trade_ui_);
        // The species whose values the ship knows: those it has traded with (the original marks a species' record as
        // the page opens), and those a conversation has told it of.
        constexpr unsigned values_known = 12; // the byte of a species' record that says so
        world_.get<variables>(player).values[species_field(species, values_known)] = 1;
        auto known = [this, player]() {
            std::vector<screens::original_trade_screen::known_species> out;
            const auto& vars = world_.get<variables>(player).values;
            for (std::size_t i = 0; i < prices_.size(); ++i) {
                const auto at = vars.find(species_field(static_cast<int>(i) + 2, values_known));
                if (at != vars.end() && at->second != 0)
                    out.push_back({static_cast<int>(i), screens::species_name(strings_, static_cast<int>(i) + 2),
                                   trade_service().prices(static_cast<int>(i) + 2, prices_[i])});
            }
            return out;
        };
        std::function<std::unique_ptr<ui::screen>()> engine;
        if (engine_ui_)
            engine = [this]() -> std::unique_ptr<ui::screen> {
                hold_into_spares();
                return make_engine_room(player_ship_, [this] { spares_into_hold(); });
            };
        auto page = std::make_unique<screens::original_trade_screen>(
            trade_page_, screens::species_name(strings_, species), prices, world_.get<trade::ship_cargo>(player), on_deal,
            known, row, engine);
        page->set_deal_rule(judge);
        return page;
    }
    auto table = std::make_unique<screens::trade_screen>(
        strings_, screens::species_name(strings_, species), prices, world_.get<trade::ship_cargo>(player), on_deal);
    table->set_deal_rule(judge);
    return table;
}

std::unique_ptr<ui::screen> campaign::make_engine_room(combat::ship_systems& ship,
                                                       std::function<void()> on_leave) {
    if (!engine_ui_)
        return nullptr;
    if (!engine_room_)
        engine_room_ = std::make_shared<const screens::engine_room>(*engine_ui_);
    return std::make_unique<screens::engine_room_screen>(engine_room_, ship, std::move(on_leave));
}

void campaign::found_didin_colony() {
    constexpr int didin = 4;
    for (const auto e : systems_in_file_order(world_)) {
        auto& info = world_.get<star_system_info>(e);
        if (info.trailer[3] == 0)
            continue;
        const auto mark = static_cast<std::size_t>(didin) < species_symbols_.size() ? species_symbols_[didin] : info.header_fields[2];
        settle_colony(info, didin, {didin_colony_name_, mark});
        return;
    }
}

void campaign::give_components(int species, int count) {
    constexpr std::size_t kinds = 8; // a species' row of the salvage table
    const auto at = static_cast<std::size_t>(species - 2) * kinds;
    if (!is_alien(species) || at + kinds > salvage_table_.size())
        return;
    hold_into_spares();
    for (int i = 0; i < count; ++i)
        player_ship_.add_spare(salvage_table_[at + (rng_.next15() & (kinds - 1))], 1);
    spares_into_hold();
}

void campaign::hold_into_spares() {
    for (const auto p : world_.view<player_tag>())
        if (const auto* cargo = world_.try_get<trade::ship_cargo>(p))
            for (std::size_t item = 0; item < cargo->goods.components.size(); ++item)
                player_ship_.spares[spare_cell_[item]] = static_cast<std::int16_t>(cargo->goods.components[item]);
}

void campaign::spares_into_hold() {
    for (const auto p : world_.view<player_tag>())
        if (auto* cargo = world_.try_get<trade::ship_cargo>(p))
            for (std::size_t item = 0; item < cargo->goods.components.size(); ++item)
                cargo->goods.components[item] = player_ship_.spares[spare_cell_[item]];
}

} // namespace starspeed::games::common
