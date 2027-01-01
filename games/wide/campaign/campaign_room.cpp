// The campaign's rooms: the screen of a room a script registered, with its set file read, its
// backdrop and its objects' sprites taken from the game's files.
#include "core/words.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/talks_subsystem.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/preferences.h"
#include "games/common/screens/pilot_screen.h"
#include "games/wide/campaign/wide_campaign.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/scene3d/scene3d_world.h"
#include "games/wide/screens/outside_view.h"
#include "games/wide/screens/wide_combat_screen.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/pack_palette.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <variant>

namespace starspeed::games::common {

namespace {

/// Whether a source of the cue plays until it is stopped.
bool cue_loops(const audio::cue_map& cues, std::string_view name) {
    const auto* cue = cues.find(name);
    if (!cue)
        return false;
    for (const auto& source : cue->sources)
        if (std::visit(
                [](const auto& s) {
                    if constexpr (requires { s.loop; })
                        return s.loop;
                    else
                        return false;
                },
                source))
            return true;
    return false;
}

/// The room's own seed: its script's, its set's and how many times it has been entered, mixed in
/// whole numbers (so that each entry plays its own numbers, the same in a replay).
std::uint32_t room_seed(std::int64_t script, std::int64_t set, std::int64_t entered) {
    std::uint64_t mixed = static_cast<std::uint64_t>(script) * 0x9E3779B97F4A7C15ULL;
    mixed ^= static_cast<std::uint64_t>(set) + 0x632BE59BD9B4E019ULL + (mixed << 6) + (mixed >> 2);
    mixed ^= static_cast<std::uint64_t>(entered) * 0xD6E8FEB86659FD93ULL;
    mixed ^= mixed >> 29;
    return static_cast<std::uint32_t>(mixed ^ (mixed >> 32));
}

/// The depth of `value`'s arrays and objects inside each other, counted to `most` + 1 at most.
int depth_of(const nlohmann::json& value, int most) {
    if (!value.is_structured())
        return 0;
    if (most < 0)
        return 1;
    int deepest = 0;
    for (const auto& item : value)
        deepest = std::max(deepest, depth_of(item, most - 1));
    return deepest + 1;
}

/// What the pilot of `chosen` wears in a room: every suit in the colours the game holds for it.
room::pilot_worn worn_by(const screens::pilot_page& page, const screens::pilot_choice& chosen) {
    room::pilot_worn out;
    for (std::size_t i = 0; i < page.suits.size(); ++i) {
        const auto& suit = page.suits[i];
        if (i == chosen.suit || !out.dyes.contains(suit.costume))
            out.dyes[suit.costume] = screens::pilot_dye(suit, i == chosen.suit ? chosen.scheme : 0);
    }
    out.costume = page.suits[chosen.suit].costume;
    return out;
}

/// The ship's place in `world` where a port of the system holds it (none: held by none there).
std::optional<screens::outside_host>
held_at_port(scene3d::world& world, const screens::system_look& look, std::string_view port_name) {
    const auto port_id = port_name.substr(std::min(port_name.find('.'), port_name.size()));
    for (const auto& body : look.bodies.items)
        for (std::size_t k = 0; k < body.ports.size(); ++k)
            if (body.ports[k].clamp && port_id == "." + body.ports[k].id)
                if (const auto dock = world.fight().world_ref().dock_place_of(
                        world.slot_of(body.id), static_cast<int>(k)))
                    return screens::outside_host{-1, dock->at, dock->facing};
    return std::nullopt;
}

} // namespace

std::optional<content::image> wide_campaign_scenes::outside_of(campaign& game,
                                                               const room::window_record& window,
                                                               int width, int height) {
    campaign* const self = &game;
    const auto& ship = self->ship_part().ship_assets;
    if (self->data().fight_world.world != combat::fight_world::kind::wide || !ship || !ship->trig ||
        !self->fights_part().flight_math || !self->fights_part().hit_boxes)
        return std::nullopt;
    const screens::outside_look place{window.eye,  window.right, window.up,
                                      window.wide, width,        height};
    const auto lower = [](std::string words) {
        std::ranges::transform(words, words.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        return words;
    };
    std::string here;
    if (const auto at = self->ship_system();
        at != entt::null && self->world().valid(at) && self->world().all_of<star_system_info>(at))
        here = self->world().get<star_system_info>(at).key();
    const bool elsewhere = !window.system.empty() && lower(window.system) != lower(here);
    // The flight that waits under the room, as it stands.
    if (!elsewhere)
        if (auto* const flight =
                dynamic_cast<screens::wide_combat_screen*>(self->cockpit_in_hand()))
            if (auto made = flight->outside_picture(window.on, place))
                return made;
    // With no flight, or none there: the system with nobody in it, the ship at the port that
    // holds it or else where a ship arrives.
    if (elsewhere && window.on == "ship")
        return std::nullopt;
    screens::system_look look;
    if (const auto& name = elsewhere ? window.system : here; !name.empty())
        look = self->system_look_of(name, {});
    scene3d::world world(
        [&] {
            combat::environment env;
            env.math = self->fights_part().flight_math.get();
            env.trig = ship->trig.get();
            env.boxes = self->fights_part().hit_boxes.get();
            return env;
        }(),
        1, self->data().fight_world.scenery_bodies, self->data().fight_world.sky_bodies);
    const bool placed = world.place_system(look, 0);
    screens::outside_host host;
    if (window.on != "ship") {
        host.body = placed ? world.slot_of(window.on) : -1;
        if (host.body < 0)
            return std::nullopt;
    } else if (placed) {
        if (const auto held = held_at_port(world, look, self->docked_port_name()))
            host = *held;
    }
    const auto layout = self->cockpit_layout_in_use();
    screens::outside_assets with;
    with.view.catalogs = {ship->models.get()};
    with.view.layout = &layout;
    if (placed) {
        with.view.scenery_bodies = &look.bodies;
        with.view.scenery_sky = &look.sky;
        with.view.scenery_index = &world.scenery_shown();
        with.view.sky_index = &world.sky_index();
    }
    with.presentation = &self->presentation_service();
    with.trig = ship->trig.get();
    with.colours = ship->palette;
    if (auto lighting = self->content_->lighting()) {
        with.lights.lighting = std::make_shared<const supply::pack_lighting>(std::move(*lighting));
        with.lights.chosen = self->lights_;
        with.lights.drawing = with.presentation;
        with.lights.catalogs = with.view.catalogs;
        with.lights.names = [self](const std::string& set) {
            std::vector<std::string> names;
            for (const auto& [name, radius] : self->content_->mesh_names(set))
                names.push_back(name);
            return names;
        };
    }
    return screens::outside_view(world.fight(), with, host, place);
}

core::result<saved_room> read_saved_room(const nlohmann::json& in) {
    const auto bad = [](const std::string& why) -> core::result<saved_room> {
        return core::fail(core::errc::invalid, why);
    };
    if (!in.is_object())
        return bad(core::tr("campaign_room.must_object_name_args_state"));
    // (Its depth first: what is too deep is not written out to be measured.)
    if (depth_of(in, room::ceilings::saved_depth + 2) > room::ceilings::saved_depth + 2)
        return bad(core::tr("campaign_room.tables_go_more_than_deep",
                            {std::to_string(room::ceilings::saved_depth)}));
    if (in.dump().size() > room::ceilings::saved_bytes)
        return bad(core::tr("campaign_room.comes_more_than_mib_technical",
                            {std::to_string(room::ceilings::saved_bytes >> 20)}));
    for (const auto& [key, value] : in.items())
        if (key != "name" && key != "args" && key != "state")
            return bad(core::tr("campaign_room.there_nothing_called", {key.substr(0, 32)}));
    saved_room out;
    const auto name = in.find("name");
    if (name == in.end() || !name->is_string() || !room::room_name(name->get<std::string>()))
        return bad(core::tr("campaign_room.name_must_name_room"));
    out.name = name->get<std::string>();
    if (const auto args = in.find("args"); args != in.end()) {
        if (!args->is_object() && !args->is_array())
            return bad(core::tr("campaign_room.args_must_table_plain_values"));
        if (depth_of(*args, room::ceilings::saved_depth) > room::ceilings::saved_depth)
            return bad(core::tr("campaign_room.args_tables_go_more_than",
                                {std::to_string(room::ceilings::saved_depth)}));
        out.args = args->dump();
    }
    const auto state = in.find("state");
    if (state == in.end())
        return bad(core::tr("campaign_room.state_needed"));
    auto kept = room::kept_from_json(*state);
    if (!kept)
        return bad("\"state\": " + kept.error().message);
    out.state = std::make_shared<const room::kept_room>(std::move(*kept));
    return out;
}

std::unique_ptr<ui::screen> wide_campaign_scenes::room_screen_of(campaign& game,
                                                                 std::string_view name,
                                                                 const std::string& arguments,
                                                                 std::string& why,
                                                                 const room_entering& how) {
    campaign* const self = &game;
    auto script =
        ext::service_ref<hooks::room_scripts>(*self->services_)->play(name, arguments, why);
    if (!script)
        return nullptr;
    const std::string room_name(name);
    // The set file, where the room has one.
    room::room_set set;
    if (const auto& named = script->options().set) {
        const std::string path = room::set_path(*named);
        const auto bytes = self->files().read(path);
        if (!bytes) {
            why = core::tr("campaign_room.room_has_no_set_file", {room_name, path});
            return nullptr;
        }
        auto read = room::read_set(
            std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), path,
            self->content_->colour_names());
        if (!read) {
            why = read.error().message;
            return nullptr;
        }
        set = std::move(*read);
    }
    room::screen::assets a;
    if (!set.backdrop.empty()) {
        // (Another picture may stand in for it: content/stand_ins.json.)
        const auto shown = self->stood_in(self->content_->stood_in().pictures, set.backdrop);
        a.backdrop = self->content_->picture(shown);
        if (!a.backdrop) {
            why = core::tr("campaign_room.backdrop_game_has_no_picture",
                           {room::set_path(script->options().set.value_or(room_name)), shown});
            return nullptr;
        }
        // (One in full colour has no palette for the sprites and the words: they take the game's.)
        if (a.backdrop->format == content::pixel_format::rgba8) {
            const auto pal = supply::game_palette_in(self->files());
            if (!pal) {
                why = pal.error().message;
                return nullptr;
            }
            if (*pal)
                a.colours = (*pal)->colours, a.stated = (*pal)->stated;
        }
    }
    // The windows, each with the mask of its glass.
    for (const auto& window : set.windows) {
        room::screen::assets::glazing one{window, nullptr};
        if (!window.glass.empty()) {
            const auto glass = self->stood_in(self->content_->stood_in().pictures, window.glass);
            one.glass = self->content_->picture(glass);
            const auto at =
                core::tr("campaign_room.window",
                         {room::set_path(script->options().set.value_or(room_name)), window.id});
            if (!one.glass) {
                why = core::tr("campaign_room.glass_names_picture_pictures_png", {at, glass});
                return nullptr;
            }
            if (const auto wrong = room::mask_fault(window, *one.glass); !wrong.empty()) {
                why =
                    core::tr("campaign_room.glass_picture_pictures_png_cannot", {at, glass, wrong});
                return nullptr;
            }
        }
        a.windows.push_back(std::move(one));
    }
    a.outside = [self](const room::window_record& window, int width, int height) {
        return outside_of(*self, window, width, height);
    };
    a.colour = set.colour;
    a.outline = set.outline;
    a.arrows_walk = set.arrows_walk;
    a.keys_play = set.keys_play;
    // (Its space: the set's, or else its backdrop's size, or else the original games'.)
    room::room_setup setup;
    if (set.space_given)
        setup.space = set.space;
    else if (a.backdrop)
        setup.space = {a.backdrop->width, a.backdrop->height, set.space.shape};
    std::int64_t entered = 0;
    if (auto* const vars = self->mod_variables())
        if (const auto at = vars->find("room." + room_name + ".entered"); at != vars->end())
            entered = at->second;
    auto own_seed = script->options().seed;
    // (Drawn as it is entered alone: a load puts the room's numbers back where they stood.)
    if (script->options().seed_of_game && !how.kept) {
        const std::int64_t high = self->rng_.next15();
        own_seed = (high << 15) | self->rng_.next15();
    }
    setup.seed = room_seed(own_seed, set.seed, entered);
    // (Each sprite read once a room, however many of its objects show it.)
    setup.sprite =
        [self, read = std::make_shared<std::map<
                   std::string, core::result<std::shared_ptr<const animation::sprite_sheet>>>>()](
            const std::string& sprite)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> {
        if (const auto at = read->find(sprite); at != read->end())
            return at->second;
        return read->emplace(sprite, self->content_->sprite(sprite)).first->second;
    };
    setup.model = [store = std::make_shared<room::figure_store>(*self->content_)](
                      const std::string& model, const room::figure_ask& ask) {
        return store->find(model, ask);
    };
    // (The pilot's suits, each in the colours the game holds for it, and which one is worn.)
    if (const auto page = self->content_->pilot()) {
        screens::pilot_choice chosen;
        for (const auto [e, kept] : self->world().view<const variables, player_tag>().each())
            chosen = screens::pilot_chosen(*page, kept.values, kept.texts);
        auto worn = worn_by(*page, chosen);
        setup.pilot_costume = std::move(worn.costume);
        setup.dyes = std::move(worn.dyes);
    }
    setup.cue_loops = [self](std::string_view cue) { return cue_loops(self->data().cues, cue); };
    // The words' and the strip's boxes: the pack's, each font they name one of the game's.
    if (const auto* boxes = self->content_->boxes())
        setup.boxes = *boxes;
    const auto font_of =
        [self, read = std::make_shared<
                   std::map<std::string, std::shared_ptr<const content::font>, std::less<>>>()](
            std::string_view font) -> std::shared_ptr<const content::font> {
        if (const auto at = read->find(font); at != read->end())
            return at->second;
        std::shared_ptr<const content::font> found;
        if (auto fonts = self->content_->fonts(font); fonts && !fonts->empty())
            found = std::make_shared<const content::font>(std::move(fonts->front()));
        read->emplace(std::string(font), found);
        return found;
    };
    if (!set.font.empty() && !font_of(set.font)) {
        why = core::tr("campaign_room.font_game_has_none",
                       {room::set_path(script->options().set.value_or(room_name)), set.font});
        return nullptr;
    }
    a.words_in = set.font;
    if (const auto* names = self->content_->colour_names())
        setup.colour_names = std::make_shared<const ui::colour_names>(*names);
    setup.has_font = [font_of](std::string_view font) { return font_of(font) != nullptr; };
    auto director = std::make_unique<room::director>(std::move(setup));
    if (auto taken = director->take_set(set); !taken) {
        why = room::set_path(script->options().set.value_or(room_name)) + ": " +
              taken.error().message;
        return nullptr;
    }
    // (Loaded, it stands as the saved game kept it; else entered by an entry, where one is named.)
    if (how.kept) {
        director->restore(*how.kept);
    } else if (!how.entry.empty()) {
        if (auto entered = director->enter_by(set, how.entry); !entered) {
            why = room::set_path(script->options().set.value_or(room_name)) + ": " +
                  entered.error().message;
            return nullptr;
        }
    }
    const bool restored = how.kept != nullptr;
    a.room = std::move(director);
    a.arguments = arguments;
    a.chain = how.chain;
    a.alone = how.alone;
    a.go = [self, unsaved = how.unsaved, over = how.over, alone = how.alone,
            over_room = how.over_room](const room::going_on& next, int chain,
                                       std::string& why_not) {
        return self->make_room(next.room, next.args, why_not,
                               {next.entry, chain, nullptr, unsaved, over, alone, over_room});
    };
    a.visit = [self, unsaved = how.unsaved, over = how.over](
                  const room::going_on& to, std::string& why_not) -> std::unique_ptr<ui::screen> {
        why_not = self->room_over_refusal();
        if (!why_not.empty())
            return nullptr;
        return self->make_room(to.room, to.args, why_not,
                               {to.entry, 0, nullptr, unsaved, over, false, true});
    };
    a.tunes = self->room_tunes_;
    a.script = std::move(script);
    const bool in_game = self->mod_variables() != nullptr;
    // (Counted while its screen lives.)
    struct counted {
        std::shared_ptr<int> open;
        explicit counted(std::shared_ptr<int> o) : open(std::move(o)) { ++*open; }
        ~counted() { --*open; }
        counted(const counted&) = delete;
        counted& operator=(const counted&) = delete;
    };
    // (The room shown, for a talk's `room_state:`, until its screen goes.)
    struct shown {
        std::shared_ptr<campaign::room_shown> now;
        room::director* room;
        room::room_script* script;
        ~shown() { now->leave(room); }
    };
    auto showing = std::make_shared<shown>(shown{self->room_shown_, a.room.get(), a.script.get()});
    a.entered = [self, room_name, in_game, restored, showing, unsaved = how.unsaved,
                 alive = std::make_shared<counted>(self->rooms_open_)] {
        showing->now->enter({showing->room, room_name, unsaved, showing->script, {}});
        // (Counted as it is entered, and kept with the game: the next entry seeds its own numbers.
        // A room a saved game is loaded in was counted as it was first entered.)
        if (in_game && !restored)
            if (auto* const vars = self->mod_variables())
                ++(*vars)["room." + room_name + ".entered"];
        self->publish(hooks::room_entered{room_name});
    };
    a.clicked = [self, room_name](const std::string& object) {
        self->publish(hooks::room_clicked{room_name, object});
    };
    a.left = [self, room_name] { self->publish(hooks::room_left{room_name}); };
    a.chose = [self, room_name](const std::string& choice, int answer) {
        self->publish(hooks::room_choice{room_name, choice, answer});
    };
    a.font = font_of;
    // (As large as on the pages the game is laid out with, however fine the room's units are.)
    if (self->default_pages_)
        a.words = room::words_scale_for(*self->default_pages_, self->font_, a.room->setup().space);
    a.menu_scheme = self->menu_scheme();
    a.talk = [self, room = a.room.get()](const room::talk_asked& asked,
                                         std::shared_ptr<screens::talk_presenter> presenter,
                                         std::string& why) -> std::unique_ptr<ui::screen> {
        campaign::talked_with with;
        if (asked.object >= 0 && asked.object < room->count()) {
            const auto& record = room->at(asked.object).record;
            with = {record.id, asked.called.empty() ? record.name.value_or("") : asked.called};
        }
        if (asked.talk.empty())
            return self->make_room_talk(asked.species, std::move(presenter), why, std::move(with));
        const int named = self->named_talk(asked.talk);
        if (named == 0) {
            why = core::tr("campaign_room.game_has_no_talk_named", {asked.talk});
            return nullptr;
        }
        return self->make_room_talk(named, std::move(presenter), why, std::move(with));
    };
    a.talks_as_menus = [kept = self->preferences_] {
        return kept && kept->values().video.talks_as_menus;
    };
    a.trade = [self](int species, std::string& why_not) -> std::unique_ptr<ui::screen> {
        // (As a talk's `trade` action opens it: the species' prices, the page over the room.)
        if (!self->mod_variables()) {
            why_not = core::tr("campaign_room.no_game_being_played");
            return nullptr;
        }
        if (!self->has_subsystem(subsystem_names::trade)) {
            why_not = core::tr("campaign_room.game_has_no_trade");
            return nullptr;
        }
        auto page = self->make_trade(species);
        if (!page)
            why_not =
                core::tr("campaign_room.species_has_no_prices_trade", {std::to_string(species)});
        return page;
    };
    a.looks = [self](std::shared_ptr<std::optional<room::pilot_worn>> kept,
                     std::string& why_not) -> std::unique_ptr<ui::screen> {
        const auto page = self->content_->pilot();
        if (!page) {
            why_not = core::tr("campaign_room.game_has_no_pilot_change");
            return nullptr;
        }
        const auto view = self->world().view<variables, player_tag>();
        if (view.begin() == view.end()) {
            why_not = core::tr("campaign_room.no_game_being_played");
            return nullptr;
        }
        const auto& now = view.get<variables>(*view.begin());
        auto held = screens::pilot_chosen(*page, now.values, now.texts);
        held.name = screens::pilot_name_held(now.values, now.texts,
                                             page->names.empty() ? "Pilot" : page->names.front());
        return std::make_unique<screens::pilot_screen>(
            page, std::move(held),
            [self, page, kept](const screens::pilot_choice& chosen) -> std::unique_ptr<ui::screen> {
                for (const auto [e, vars] : self->world().view<variables, player_tag>().each())
                    screens::keep_pilot_looks(*page, chosen, vars.values, vars.texts);
                *kept = worn_by(*page, chosen);
                return nullptr;
            });
    };
    if (auto views = self->content_->cinematic_layout()) {
        a.views = std::make_shared<const screens::cinematic_layout>(std::move(*views));
        a.camera_choice = self->cinematic_choice_;
    }
    a.presentation = &self->presentation_service();
    // How its people are drawn: as the room has it, else as the game's lighting does.
    a.lights = self->lights_;
    const auto usual = self->content_->lighting().value_or(supply::pack_lighting{});
    a.people = {set.people_shadow.value_or(usual.people_shadow),
                set.people_light.value_or(usual.people_light)};
    // What gives off particles in it, where the game asks for lighting.
    if (auto lighting = self->content_->lighting(); lighting && !set.emitters.empty()) {
        for (const auto& e : set.emitters)
            if (const auto kind = lighting->effects.find(e.effect);
                kind == lighting->effects.end() || kind->second.rate <= 0)
                std::fputs(core::tr("campaign_room.emitter_gives_nothing_off_because",
                                    {room::set_path(a.script->options().set.value_or(room_name)),
                                     e.id, std::string(supply::particles_path), e.effect})
                               .c_str(),
                           stderr);
        a.emitters = set.emitters;
        a.lighting = std::make_shared<const supply::pack_lighting>(std::move(*lighting));
    }
    a.deals = [self] { return self->deals_made_; };
    a.pause = [self](std::shared_ptr<screens::pause_request> asked) {
        return self->pause_page(std::move(asked), false, false);
    };
    a.may_save = [self] { return self->may_save_on("room"); };
    // (The save and load keys, in a game that says where it may be saved: a save from the room
    // resumes in it, over the checkpoint the game names it inside.)
    if (self->data().saving.declared)
        a.files = [self, over = how.over](bool saving, const nlohmann::json& kept,
                                          std::shared_ptr<std::unique_ptr<ui::screen>> sink,
                                          std::string& refusal) -> std::unique_ptr<ui::screen> {
            if (saving) {
                refusal = self->room_save_refusal();
                if (refusal.empty() && !self->mod_variables())
                    refusal = self->page_refusal();
                if (!refusal.empty())
                    return nullptr;
                // (Over a cockpit, the ship is saved as that has it now, as a save there does.)
                if (const auto* const cockpit = self->cockpit_in_hand())
                    self->take_ship_of(*cockpit);
                hooks::screen_args at;
                at.system = self->ship_system();
                // (Member by member: MSVC does not take the braced form here.)
                campaign::resume_point site;
                site.screen = "room";
                site.args = std::move(at);
                site.room = kept;
                site.room_over = over;
                self->save_site_ = std::move(site);
            }
            auto dialog = self->file_dialog_page(saving, std::move(sink));
            self->save_site_.reset();
            return dialog;
        };
    a.answers = self->room_answers_;
    if (!how.over_room)
        a.done = self->room_done_;
    return std::make_unique<room::screen>(std::move(a));
}

} // namespace starspeed::games::common
