#include "core/words.h"
#include "games/common/audio/cue_names.h"
#include "games/common/campaign/encounter_numbers.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/hooks/page_keys.h"
#include "games/common/preferences.h"
#include "games/common/screens/cockpit_maker.h"
#include "games/common/screens/form_json.h"
#include "games/common/screens/mod_page.h"
#include "games/common/screens/wide_fight_parts.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/ui/ui.h"
#include "games/common/world/species_ids.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::common {

/// A practice fight against the first enemy species (the first species), whose ships, palette and
/// rules are done. Levels 0 and 1 are the fleet fights (a carrier with turrets and an escort), 2
/// and 3 the fights against one or two single ships.
std::shared_ptr<const content::image> campaign::load_cockpit() {
    std::string name;
    if (!fights_part().cockpit_name.empty())
        name = fights_part().cockpit_name;
    else
        return nullptr;
    const auto layout = cockpit_layout_in_use();
    auto [picture, full] = laid_picture_of(name, layout.space, screens::changing_entries(layout));
    // (A picture of another size than the cockpit's layout cannot be drawn in it: none.)
    if (picture && !screens::cockpit_panel::fits(*picture, layout))
        return nullptr;
    // (With both of its pictures in full colour there is no palette picture: the one named so is
    // the cockpit.)
    if (full && !fights_part().cockpit_view_name.empty())
        if (auto named = content_->picture(fights_part().cockpit_view_name);
            named && named->format == content::pixel_format::rgba8)
            full = std::move(named);
    if (picture && !full && !fights_part().cockpit_view && !fights_part().cockpit_view_name.empty())
        if (auto view = content_->picture(fights_part().cockpit_view_name))
            fights_part().cockpit_view =
                std::make_shared<screens::cockpit_picture>(std::move(view));
    // (The pages in the cockpit take their colours from its palette, the pack's own among them.)
    if (picture && picture->pal && !layout.own.empty()) {
        auto shown = std::make_shared<content::image>(*picture);
        for (const auto& own : layout.own)
            shown->pal->colors[static_cast<std::size_t>(own.entry)] = {own.rgb[0], own.rgb[1],
                                                                       own.rgb[2]};
        picture = std::move(shown);
    }
    if (full && !fights_part().cockpit_view)
        fights_part().cockpit_view =
            std::make_shared<screens::cockpit_picture>(std::move(full), true);
    return picture;
}

screens::laid_picture campaign::laid_picture_of(const std::string& name,
                                                const core::layout_space& space,
                                                const std::bitset<256>& changing,
                                                const std::string& over) const {
    auto picture = content_->picture(name);
    if (!picture || picture->format != content::pixel_format::rgba8)
        return {std::move(picture), over.empty() ? nullptr : content_->picture(over)};
    // (Colours that cannot be read have stopped the game already.)
    const auto colours = content_->game_colours();
    auto laid = screens::lay_picture(std::move(picture), space,
                                     colours && *colours ? **colours : content::palette{},
                                     draws_full_colour(), changing);
    // (One named to go over it does so all the same.)
    if (!over.empty())
        if (auto above = content_->picture(over);
            above && above->format == content::pixel_format::rgba8)
            laid.full = std::move(above);
    return laid;
}

std::vector<std::shared_ptr<const content::image>>
campaign::glow_pictures_of(const screens::cockpit_layout& layout) const {
    std::vector<std::shared_ptr<const content::image>> out;
    for (const auto& glow : layout.glows)
        out.push_back(content_->picture(glow.picture));
    return out;
}

std::shared_ptr<const content::image>
campaign::craft_frame_of(const std::string& name, const screens::cockpit_layout& layout) const {
    auto picture = content_->picture(name);
    if (!picture || picture->format != content::pixel_format::rgba8 || draws_full_colour())
        return picture;
    return laid_picture_of(name, layout.space, screens::changing_entries(layout)).entries;
}

void campaign::load_missile_panel() {
    if (fights_part().missile_panel || fights_part().bracket_picture_name.empty())
        return;
    const auto layout = cockpit_layout_in_use();
    auto laid = laid_picture_of(fights_part().bracket_picture_name, layout.space,
                                screens::changing_entries(layout));
    fights_part().missile_panel = std::move(laid.entries);
    if (laid.full)
        fights_part().missile_view =
            std::make_shared<screens::cockpit_picture>(std::move(laid.full), true);
}

screens::cockpit_layout campaign::cockpit_layout_in_use() const {
    auto layout = screens::original_cockpit_layout();
    if (auto own = content_->cockpit_layout())
        layout = std::move(*own);
    // (A weapon the game leaves out has no instrument.)
    const auto& without = data().fight_shape.without;
    layout.meter_shown = layout.meter_shown && !without.gun;
    layout.crosses_shown = layout.crosses_shown && !without.every_craft();
    return layout;
}

bool campaign::cinematic_views_offered() const {
    const auto views = content_->cinematic_layout();
    return views && !views->views.empty();
}

bool campaign::star_map_offered() const {
    return has_subsystem(subsystem_names::chart) &&
           content_->chart_layout().mode == screens::chart_layout::mode_kind::space;
}

bool campaign::view_label_offered() const {
    return common::view_label_offered(data(), cockpit_layout_in_use());
}

std::shared_ptr<const screens::blow_art>
campaign::blow_art_for(const combat::fight_effects& effects) {
    if (!effects.given || effects.sheet.empty())
        return nullptr;
    const auto tell = [&](const std::string& what) {
        if (missing_pictures_.insert("blow:" + what).second)
            std::fputs(core::tr("campaign_screens.sprites_blow", {what}).c_str(), stderr);
        return nullptr;
    };
    const auto picture = content_->picture(effects.sheet);
    if (!picture)
        return tell(core::tr("campaign_screens.there_no_picture_pictures_png", {effects.sheet}));
    const auto cuts = content_->picture_cuts(effects.sheet);
    if (!cuts)
        return tell(core::tr("campaign_screens.there_no_pictures_cuts_json", {effects.sheet}));
    const auto* const parts = wide_fight_parts();
    if (!parts)
        return nullptr;
    std::string wrong;
    std::vector<std::string> lacks;
    auto art = parts->read_blow_art(*cuts, *picture, effects, wrong, lacks);
    if (!art)
        return tell(core::tr("campaign_screens.pictures_cuts_json", {effects.sheet, wrong}));
    for (const auto& what : lacks)
        tell(core::tr("campaign_screens.cuts_have_no", {what}));
    return art;
}

std::vector<std::shared_ptr<const content::image>> campaign::dial_sheets_in_use() const {
    std::vector<std::shared_ptr<const content::image>> out;
    const auto layout = cockpit_layout_in_use();
    for (int i = 0; i < layout.dial_count; ++i) {
        const auto name = std::string(layout.dials[static_cast<std::size_t>(i)].sheet_name());
        auto found = std::ranges::find(dial_sheet_cache_, name, &dial_sheet::name);
        if (found == dial_sheet_cache_.end())
            found =
                dial_sheet_cache_.insert(dial_sheet_cache_.end(), {name, content_->picture(name)});
        out.push_back(found->picture);
    }
    return out;
}

entt::entity campaign::chosen_destination() {
    entt::entity chosen = entt::null;
    for (const auto e : world_.view<variables>())
        if (const auto kept = world_.get<variables>(e).get(world_var::chart_selected); kept > 0)
            if (const auto system = system_numbered(world_, kept - 1); system != entt::null)
                chosen = system;
    if (chosen == entt::null)
        chosen = travelling().journey().to;
    if (chosen == entt::null || !world_.valid(chosen) || !world_.all_of<star_system_info>(chosen))
        return entt::null;
    const auto& there = world_.get<star_system_info>(chosen);
    const auto here = ship_position();
    return there.x == here[0] && there.y == here[1] && there.z == here[2] ? entt::null : chosen;
}

std::optional<std::array<int, 3>> campaign::scenery_direction(std::string name) const {
    return screens::system_direction(fights_part().scenery.directions, name);
}

supply::body_places campaign::body_layout_of(const std::string& name) const {
    const auto letters = [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); };
    for (const auto& layout : content_->body_layouts())
        if (std::ranges::equal(layout.system, name, {}, letters, letters))
            return layout.places;
    return {};
}

screens::system_look campaign::system_look_of(std::string name,
                                              const std::map<std::string, int, std::less<>>& turned,
                                              const supply::body_places& over) const {
    screens::system_look out;
    const auto& look = fights_part().scenery;
    if (!look.models.present || !look.bodies.present)
        return out;
    std::ranges::transform(name, name.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    const auto direction = scenery_direction(name);
    const auto place = look.models.places.find(name);
    const auto* const parts = wide_fight_parts();
    if (!direction || place == look.models.places.end() || !parts)
        return out;
    // (The pack's own layout of the system, and over it what is asked for here.)
    auto moved = over;
    moved.merge(body_layout_of(name));
    // (The second body may have another model as the game goes on; all else of it stays.)
    const auto& models = content_->stood_in().models;
    if (const auto second = look.second.places.find(name);
        second != look.second.places.end() && models.contains(second->second.model)) {
        auto now = look;
        auto& model = now.second.places.at(name).model;
        const auto plain = std::exchange(model, stood_in(models, model));
        out = parts->look_of_system(*content_, now, name, place->second, *direction, turned, moved);
        // (Its lamps are those of the model it stands in for.)
        for (auto& body : out.bodies.items)
            if (body.id == "sys.second")
                body.model = plain;
        return out;
    }
    return parts->look_of_system(*content_, look, name, place->second, *direction, turned, moved);
}

std::shared_ptr<const content::image> campaign::load_bracket() {
    // The target bracket is a 17 x 11 piece of a picture, at (0x74, 0x93).
    constexpr int left = 0x74, top = 0x93, width = 0x11, height = 0x0B;
    if (fights_part().bracket_picture_name.empty())
        return nullptr;
    const auto picture = content_->picture(fights_part().bracket_picture_name);
    if (!picture || (picture->format != content::pixel_format::rgba8 &&
                     (picture->width < left + width || picture->height < top + height)))
        return nullptr;
    content::image piece;
    piece.width = width;
    piece.height = height;
    if (picture->format == content::pixel_format::rgba8) {
        // (Its place is in units of the cockpit's space, which the picture may have finer.)
        const auto layout = cockpit_layout_in_use();
        const auto across = [&](int n) { return n * picture->width / layout.space.width; };
        const auto down = [&](int n) { return n * picture->height / layout.space.height; };
        const render::rect cut{across(left), down(top), across(left + width) - across(left),
                               down(top + height) - down(top)};
        if (cut.x + cut.w > picture->width || cut.y + cut.h > picture->height)
            return nullptr;
        piece = screens::scaled_picture(*picture, cut, width, height,
                                        screens::picture_look::fit::stretch);
        if (!draws_full_colour())
            if (const auto colours = content_->game_colours(); colours && *colours)
                piece =
                    screens::entries_nearest(piece, **colours, screens::changing_entries(layout));
        return std::make_shared<const content::image>(std::move(piece));
    }
    for (int y = 0; y < height; ++y) {
        const auto row = picture->pixels.begin() + (top + y) * picture->width + left;
        piece.pixels.insert(piece.pixels.end(), row, row + width);
    }
    return std::make_shared<const content::image>(std::move(piece));
}

// A species' fleet goes by the files its data names for the level, or by the one file named for its
// short name.
std::string campaign::fleet_stem(int species, int level) const {
    if (const auto* traits = data().traits(species);
        traits && !traits->presentation.fleet_files.empty()) {
        const auto& files = traits->presentation.fleet_files;
        return files[std::min(static_cast<std::size_t>(std::max(level, 0)), files.size() - 1)];
    }
    const auto* short_name = strings_.find("species.short_name." + std::to_string(species - 2));
    if (!short_name)
        return {};
    std::string stem = *short_name;
    for (auto& c : stem)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return stem + "3d";
}

std::string campaign::models_stem(int species, int level) const {
    const auto stem = fleet_stem(species, level);
    const auto* traits = data().traits(species);
    return traits && !traits->presentation.models_file.empty() && !stem.empty()
               ? traits->presentation.models_file
               : stem;
}

std::optional<content::palette> campaign::fleet_palette(std::string_view stem) const {
    const auto colours = content_->colours("fleet." + std::string(stem));
    return colours ? std::optional(colours->colors) : std::nullopt;
}

std::optional<screens::ship_view_screen::fleet> campaign::load_fleet(int species, int level) const {
    if (species == player_species) {
        if (!ship_part().ship_assets)
            return std::nullopt;
        return screens::ship_view_screen::fleet{ship_part().ship_assets->models,
                                                ship_part().ship_assets->palette};
    }
    if (fleet_stem(species, level).empty())
        return std::nullopt;
    const auto models = content_->model_set("fleet." + models_stem(species, level));
    if (!models)
        return std::nullopt;
    auto palette = fleet_palette(fleet_stem(species, level));
    // (In a game with its own rules a fleet with no colours of its own is drawn in the ship's: its
    // meshes share one palette.)
    if (!palette && data().program.own_rules && ship_part().ship_assets)
        palette = ship_part().ship_assets->palette;
    if (!palette)
        return std::nullopt;
    return screens::ship_view_screen::fleet{models, *palette};
}

std::unique_ptr<ui::screen> campaign::make_combat(int species, int level, bool approach,
                                                  entt::entity system, bool empty, bool opening,
                                                  bool scratch) {
    // (While an encounter is on, the cockpit at its place has its ships, however it was asked for:
    // waiting ones where the file has them wait, and a fight where a talk led to one.)
    const bool in_encounter =
        encounter_ && !scratch && system != entt::null && system == encounter_->system;
    // (And so has one that ended at peace, while the ship stays.)
    const auto* const met = scratch ? nullptr : encounter_ships_at(system, species);
    if (met) {
        approach = (approach || empty) && !met->def.fight;
        empty = met->def.ships.empty();
        species = met->species;
        level = 0;
    }
    // (A fleet beaten in this visit is not there again: the cockpit has no ships near.)
    if (!met && approach && !empty && fleet_beaten_at(system))
        return make_cockpit(system);
    if (species == hooks::no_species) {
        species = data().species_of(data().fights.cockpit);
        cockpit_system_ = system;
    }
    if (!ship_part().ship_assets || !fights_part().flight_math || !fights_part().hit_boxes ||
        !fights_part().fight_ready || !fights_part().weapon_stats)
        return nullptr;
    // (A pack whose fights are not flown in the wide world has no cockpit: its cockpits fly no
    // other. The pack's check tells of it.)
    if (services_ && services_->has<screens::cockpit_maker>() &&
        !ext::service_ref<screens::cockpit_maker>(*services_)->flies(data().fight_world.world))
        return nullptr;
    const auto rules =
        fight_service().species(species, {fights_part().ship_stats, fights_part().species_files,
                                          [this](int number) { return data().traits(number); }});
    if (!rules)
        return nullptr;
    // (A wide fight is flown only by a species that has rules for it; the pack's check refuses a
    // game that has another, so this is the last guard.)
    if (!empty && data().fight_world.world == combat::fight_world::kind::wide &&
        !rules->flies_wide())
        return nullptr;
    auto fleet = load_fleet(species, level);
    if (!fleet)
        return nullptr;
    screens::combat_screen::assets a;
    // An encounter's ships are placed one by one, each species by its own script; the one that
    // answers a hail stands for the fight, and the others are its allies.
    std::shared_ptr<const combat::enemy_species> placed;
    if (met && !met->def.ships.empty()) {
        std::vector<combat::placed_species> peoples;
        std::size_t speaks = 0;
        for (const auto& name : met->def.species()) {
            const int number = species_called(name);
            combat::placed_species one;
            one.rules = number == species
                            ? rules
                            : fight_service().species(
                                  number, {fights_part().ship_stats, fights_part().species_files,
                                           [this](int n) { return data().traits(n); }});
            for (const auto& ship : met->def.ships)
                if (ship.species == name)
                    one.ships.push_back(ship.ship);
            if (number == species) {
                speaks = peoples.size();
            } else {
                auto theirs = load_fleet(number, 0);
                if (!theirs)
                    return nullptr;
                screens::combat_screen::assets::ally ally{
                    number, std::move(theirs->models), {}, {}};
                if (const auto* traits = data().traits(number))
                    ally.traits = *traits;
                if (const auto at = static_cast<std::size_t>(number - 2) * ally.salvage.size();
                    at + ally.salvage.size() <= fights_part().salvage_table.size())
                    std::copy_n(fights_part().salvage_table.begin() +
                                    static_cast<std::ptrdiff_t>(at),
                                ally.salvage.size(), ally.salvage.begin());
                a.allies.push_back(std::move(ally));
            }
            peoples.push_back(std::move(one));
        }
        if (services_ && services_->has<screens::cockpit_maker>())
            placed = ext::service_ref<screens::cockpit_maker>(*services_)
                         ->place_ships(std::move(peoples), speaks);
        if (!placed)
            return nullptr;
    }
    a.stars = std::exchange(fights_part().carried_stars, nullptr);
    a.player = *ship_part().ship_assets;
    a.player.presentation = &presentation_service();
    a.enemy = std::move(fleet->models);
    a.enemy_palette = fleet->palette;
    if (const auto* shown = data().traits(species);
        shown && !shown->presentation.cloak_palette.empty())
        a.cloak_palette = fleet_palette(shown->presentation.cloak_palette);
    a.math = fights_part().flight_math;
    a.boxes = fights_part().hit_boxes;
    a.shield_box = fights_part().shield_box;
    a.species = placed ? placed : rules;
    if (met && met->def.player)
        a.player_start = {met->def.player->at, met->def.player->heading, met->def.player->pitch};
    a.weapons = fights_part().weapon_stats;
    a.options = data().rules.fight;
    a.numbers = data().fight_numbers;
    a.shape = data().fight_shape;
    a.world_numbers = data().fight_world;
    // (The game may make its fights faster as a whole; the copies of this fight are taken to it.)
    if (in_encounter)
        number_encounter_world(encounter_->def.numbers, a.world_numbers);
    combat::apply_pace(a.numbers, a.world_numbers, a.shape);
    a.effects = std::make_shared<const combat::fight_effects>(data().fight_effects);
    a.hit_effects_on = hit_effects_;
    if (auto lighting = content_->lighting()) {
        a.lighting = std::make_shared<const supply::pack_lighting>(std::move(*lighting));
        a.lighting_chosen = lights_;
    }
    a.model_names = [this](const std::string& set) {
        std::vector<std::string> names;
        for (const auto& [name, radius] : content_->mesh_names(set))
            names.push_back(name);
        return names;
    };
    // (Each model is read once a game: the cockpits after it find it there.)
    a.model_moves = [this](const std::string& set, const std::string& mesh,
                           bool in_flight) -> std::shared_ptr<const supply::model_moves> {
        if (in_flight && !content_->moves_in_flight(set, mesh))
            return nullptr;
        const auto [at, fresh] = fights_part().model_moves.try_emplace(set + ":" + mesh);
        if (fresh)
            if (auto moves = content_->moves_of_model(set, mesh))
                at->second = std::move(*moves);
        return at->second;
    };
    a.sprites = blow_art_for(data().fight_effects);
    // (A game that gives its own kinds of launched craft has them in place of the program's table.)
    if (!a.shape.launch_types.empty())
        a.weapons = std::make_shared<const combat::weapon_stats>(a.shape.launch_types);
    // (A craft or probe the game names as an item is counted by the ship's spares of it.)
    if (data().items) {
        for (std::size_t i = 0; i < a.shape.launch_types.size() && i < a.launch_items.size(); ++i)
            if (!a.shape.launch_types[i].item.empty())
                a.launch_items[i] = data().items->find(a.shape.launch_types[i].item);
        if (!a.shape.probe_item.empty())
            a.probe_item = data().items->find(a.shape.probe_item);
    }
    if (const auto* traits = data().traits(species))
        a.traits = *traits;
    a.enemy_name = screens::species_name(strings_, species);
    a.level = level;
    if (system != entt::null && world_.valid(system) && world_.all_of<star_system_info>(system))
        a.system_number = world_.get<star_system_info>(system).index;
    a.approach = approach;
    for (const auto e : world_.view<variables>()) {
        const auto& vars = world_.get<variables>(e);
        if (data().traits(species))
            a.treaty = vars.get("treaty." + std::to_string(species)) != 0 ||
                       vars.get(hooks::species_layout::named(species, "treaty")) != 0;
        // (A treaty keeps the peace of a mixed fight only where each of them has one.)
        for (const auto& ally : a.allies)
            a.treaty =
                a.treaty && (vars.get("treaty." + std::to_string(ally.species)) != 0 ||
                             vars.get(hooks::species_layout::named(ally.species, "treaty")) != 0);
    }
    a.messages = fights_part().combat_messages;
    a.message_font = message_font_;
    // (The cockpit of the drive is at no system, where the game's rules say so: the ship may be
    // marked at the one it is bound for already.)
    const bool in_drive =
        (data().rules.arrivals_wait_for_the_drive && travelling().drive_frames() > 0) ||
        journey_cockpit_;
    // (A game may restock the ship while it is at a system, before its cockpit takes it.)
    if (!scratch && !in_drive)
        tell_at_system(false);
    // (A ship of the game's own shape fights with the loose parts and craft the hold holds.)
    if (!scratch && ships().player_model().declared())
        hold_into_spares();
    // (What an encounter changes: lent to the ship once, and to this fight's copies of the
    // numbers, before the pace.)
    if (in_encounter) {
        lend_to_encounter();
        a.turning_percent = encounter_->def.numbers.turning_percent;
    }
    a.ship = scratch ? ships().escape_model() : ships().player_model();
    if (scratch) {
        if (const auto* const kept = practice_ship()) {
            // (A copy of the practice ship as it is fitted, with what it carries besides; its
            // spare parts stay behind, or they would stand between a hit and the ship.)
            a.ship = *kept;
            combat::leave_spare_parts_behind(*a.ship.declared());
        } else if (a.ship.declared()) {
            // (A new ship has the stores a new game's has: its loose parts and craft.)
            give_new_stores(*a.ship.declared());
        }
    }
    if (!fights_part().cockpit)
        fights_part().cockpit = load_cockpit();
    a.cockpit = fights_part().cockpit;
    a.cockpit_view = fights_part().cockpit_view;
    if (auto layout = content_->cockpit_layout())
        a.layout = std::move(*layout);
    if (leaving_bay_) {
        leaving_bay_ = false;
        a.arrival_banner = refit_text_;
        if (auto doors = load_bay_doors()) {
            if (!doors->pal) // (drawn in the colours on show: the ship's own over the top block)
                a.enemy_palette = a.player.palette;
            a.doors = std::move(doors);
            if (auto full = content_->picture(doors_picture_name_);
                full && full->format == content::pixel_format::rgba8)
                a.doors_full = std::move(full);
        }
    }
    if (!fights_part().bracket)
        fights_part().bracket = load_bracket();
    a.bracket = fights_part().bracket;
    load_missile_panel();
    a.missile_panel = fights_part().missile_panel;
    a.missile_view = fights_part().missile_view;
    // (The craft the layout gives places of their own bring their pictures: a name the game has
    // no picture of is the missile's panel, or no frame.)
    for (const auto& craft : a.layout.crafts) {
        screens::combat_screen::assets::craft_pictures art;
        if (!craft.panel.empty()) {
            auto laid =
                laid_picture_of(craft.panel, a.layout.space, screens::changing_entries(a.layout));
            art.panel = std::move(laid.entries);
            if (laid.full)
                art.view = std::make_shared<screens::cockpit_picture>(std::move(laid.full), true);
        }
        if (!craft.frame.empty())
            art.frame = craft_frame_of(craft.frame, a.layout);
        a.craft_art.push_back(std::move(art));
    }
    a.gauge_bars = ship_part().gauge_bars;
    a.system_names = ship_part().system_names;
    for (const auto entity : world_.view<trade::ship_cargo>()) {
        a.fuel = [this, entity] {
            const auto* cargo =
                world_.valid(entity) ? world_.try_get<trade::ship_cargo>(entity) : nullptr;
            return cargo ? gauge_fuel(cargo->fuel) : 0;
        };
        a.missiles = world_.get<trade::ship_cargo>(entity).missiles;
    }
    a.star_tables = fights_part().star_tables;
    a.radar_tables = fights_part().radar_tables;
    a.lights = fights_part().lights;
    a.glow_shades = fights_part().glow_shades;
    a.blink_tables = fights_part().blink_tables;
    a.hull_hit = hull_text_.hit;
    a.hull_low = hull_text_.low;
    a.hull_breached = hull_text_.breached;
    a.on_destroyed = [this, system, in_encounter,
                      who = empty ? hooks::no_species : species]() -> std::unique_ptr<ui::screen> {
        // (An encounter that keeps no losses gives the ship back where it was.)
        const bool given_back = in_encounter && encounter_ && !encounter_->def.keeps.losses;
        if (in_encounter)
            end_encounter("lost");
        if (given_back)
            return make_cockpit(system);
        // (Before the page, which forgets the game.)
        publish(hooks::ship_destroyed{who});
        held_at_.reset();
        berth_ahead_.reset();
        return make_destroyed_page();
    };
    a.on_pod = [this] {
        held_at_.reset(); // (the ship is left where it was docked)
        berth_ahead_.reset();
        bring_pod_home();
    };
    // The pod's way ends at the home base: the docking, then the cockpit (the original's ship
    // destroyed or abandoned goes on to the home base's arrival).
    a.after_pod = [this]() -> std::unique_ptr<ui::screen> {
        // (The pod of an encounter that keeps no losses never left.)
        if (const auto back = std::exchange(encounter_back_to_, entt::entity{entt::null});
            back != entt::null)
            return make_cockpit(back);
        const auto player = ensure_player(world_);
        hooks::flow_event event;
        event.what = hooks::flow_event::kind::ship_lost;
        event.cluster = current_cluster_;
        event.system = world_.get<location>(player).system;
        publish(hooks::ship_lost{});
        if (auto elsewhere = follow_flow(event))
            return elsewhere;
        return make_arrival(world_.get<location>(player).system);
    };
    a.pod_refusal = [this] {
        auto seen = view();
        const int home = world_event_service().pod(seen).home_species;
        for (const auto e : world_.view<star_system_info>())
            if (world_.get<star_system_info>(e).species == home)
                return std::string();
        return ship_part().pod_home_text;
    };
    a.emergency_refusal = [this](const combat::ship_model& ship) {
        aim_at_chosen_system(); // (the cockpit's drive keys go where the chart's cursor was left)
        return emergency_refusal(ship);
    };
    a.on_emergency = [this](bool in_battle, combat::ship_model& ship, int missiles, core::rng& rng,
                            screens::combat_screen& cockpit) {
        return emergency_spindrive(in_battle, ship, missiles, rng, cockpit);
    };
    a.on_drive_trap = [this](combat::ship_model& ship) { return spring_drive_trap(ship); };
    a.empty = empty;
    const auto* approached = data().traits(empty ? 0 : rules->number());
    a.approach_rules_given = combat_service().approach(
        empty ? 0 : rules->number(),
        combat::approach_from(approached ? static_cast<const combat::fight_traits&>(*approached)
                                         : combat::fight_traits{},
                              data().rules.refusal_halts_throttle));
    // (A mixed fight may not be opened only where each species there forbids it.)
    if (a.approach_rules_given && std::ranges::any_of(a.allies, [](const auto& ally) {
            return ally.traits.refuses_combat == combat::refusal::no;
        })) {
        a.approach_rules_given->refuses = combat::refusal::no;
        a.approach_rules_given->halts_throttle = false;
    }
    a.hit_amount = [this](int by, int amount) { return combat_service().hit_amount(by, amount); };
    a.systems_hit = [this](combat::ship_model& ship, int by, combat::hit_effect effect, int amount,
                           core::rng& rng) {
        return combat_service().ship_hit(ship, by, effect, amount, rng);
    };
    // (A scratch fight may be made from a menu with no game begun, which has no score to go by: the
    // game's own unit is asked all the same, or a hit would be weighed as the originals weigh it.)
    if (scratch)
        a.damage_unit = combat_service().damage_unit(current_cluster_, 0);
    for (const auto e : world_.view<variables>())
        a.damage_unit = combat_service().damage_unit(current_cluster_,
                                                     world_.get<variables>(e).get("score.total"));
    if (travelling().drive_frames() > 0) {
        a.drive_frames = travelling().drive_frames();
        if (drive_arrival_)
            a.after_drive = std::exchange(drive_arrival_, {});
        else
            a.after_drive = [this, next = std::move(travelling().drive_next())]() mutable {
                // (What the drive leads to was made before the drive's own cockpit, which has been
                // the one shown since: a cockpit there is the one shown from here on. The original
                // games' pages are drawn as they were without it.)
                if (const auto* const there = dynamic_cast<screens::combat_screen*>(next->get()))
                    (data().fight_world.world == combat::fight_world::kind::wide
                         ? cockpits().cockpit_pages_show()
                         : cockpits().cockpit_come_to()) = there->watch();
                return std::move(*next);
            };
        travelling().drive_frames() = 0;
        travelling().drive_next().reset();
    }
    a.greeting = std::exchange(fights_part().greeting, {});
    // (A game's rules may warn the ship as it stays at a system: the warning is the first line the
    // cockpit says, and comes again while the ship stays. A cockpit that opens a fight (ships
    // near) is not warned: its opening line is the fight's, and the warning would take its place
    // and come again over the fight.)
    if (empty && system != entt::null && world_.valid(system) &&
        world_.all_of<star_system_info>(system)) {
        auto seen = view();
        if (auto warning = world_event_service().cockpit_warning(seen, system); !warning.empty()) {
            a.greeting = warning;
            a.reminder = std::move(warning);
        }
    }
    // (What has come to pass since the last cockpit is said once, over the greeting or the
    // warning. A scratch fight is not told: the game's own cockpit is yet to say it.)
    // (An encounter's own line comes first; what the game has to say follows it, and is not
    // used up unsaid.)
    if (!scratch && !in_drive) {
        const bool told = in_encounter && !encounter_->def.notice.empty();
        auto seen = view();
        auto notice = told ? encounter_->def.notice : world_event_service().cockpit_notice(seen);
        if (!notice.empty()) {
            a.greeting = std::move(notice);
            if (data().rules.notices_follow_each_other)
                a.next_notice = [this] {
                    auto now = view();
                    return world_event_service().cockpit_notice(now);
                };
        }
    }
    a.on_status = [this] { return make_status_page(); };
    // (A game with scenery shows the system it has come to: its bodies, as models in the fight's
    // space or sky.)
    if (system != entt::null && world_.valid(system) && world_.all_of<star_system_info>(system)) {
        // (An encounter may move bodies for as long as it lasts.)
        auto shown = system_look_of(world_.get<star_system_info>(system).key(), {},
                                    in_encounter ? encounter_->def.numbers.body_place
                                                 : supply::body_places{});
        a.scenery_bodies = std::move(shown.bodies);
        a.scenery_sky = std::move(shown.sky);
        if (in_encounter)
            weigh_encounter_bodies(encounter_->def.numbers, a.scenery_bodies, a.scenery_sky);
    }
    // (The compass points at the system chosen on the chart, in the direction its body has.)
    a.dial_sheets = dial_sheets_in_use();
    a.glow_pictures = glow_pictures_of(a.layout);
    a.destination = [this]() -> std::optional<screens::combat_screen::assets::destination_place> {
        const auto to = chosen_destination();
        if (to == entt::null)
            return std::nullopt;
        const auto& name = world_.get<star_system_info>(to).name;
        std::string lower = world_.get<star_system_info>(to).key();
        std::ranges::transform(lower, lower.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        auto direction = scenery_direction(lower);
        if (!direction)
            return std::nullopt;
        // (A world the pack has moved is pointed at where it is.)
        const auto moved = body_layout_of(lower);
        if (const auto world = moved.find("sys.world"); world != moved.end())
            direction = world->second;
        return screens::combat_screen::assets::destination_place{*direction, name};
    };
    a.variable = [this](std::string_view name) { return variable_read(name); };
    a.clock = [this] {
        auto seen = view();
        return world_event_service().cockpit_clock(seen);
    };
    a.music_stage = [this] {
        auto seen = view();
        return world_event_service().music_stage(seen);
    };
    a.airplane_control = airplane_control_;
    a.make_controls = flight_controls_;
    a.controls_now = [this] { return std::pair{controls_serial_, flight_controls_}; };
    a.on_pause = [this](std::shared_ptr<screens::combat_screen::assets::pause_request> asked,
                        bool practice,
                        bool no_save) { return pause_page(std::move(asked), practice, no_save); };
    a.detail = detail_;
    a.field_of_view = field_of_view_;
    if (preferences_)
        a.on_toggle = [this] {
            preferences_->change([this](settings::settings& s) {
                s.controls.airplane = *airplane_control_;
                s.video.detail = *detail_;
            });
            preferences_->save();
        };
    a.detail_text = detail_text_;
    a.frame_rate_text = frame_rate_text_;
    a.on_engine_room = [this](combat::ship_model& ship) {
        return make_engine_room(ship, [this, &ship] {
            ships().player_model() = combat::ship_holder(
                ship.clone()); // (a game saved from this cockpit has the ship as it now is)
            spares_into_hold();
            tell_compared("fitted");
        });
    };
    // (An encounter's ships that stay after it are not kept in a save: it opens the usual cockpit.)
    a.on_file_dialog = [this, species, level, approach, system, empty, kept = met == nullptr](
                           bool saving, std::shared_ptr<std::unique_ptr<ui::screen>> sink,
                           const screens::combat_screen& self) {
        // (A game that does not let the cockpit be saved at has no dialog for saving; loading is
        // not refused.)
        if (saving && !may_save_on("cockpit"))
            return std::unique_ptr<ui::screen>();
        // (A save made in a meeting, or near a fleet that has not turned on the ship, has it again
        // as it was.)
        // (So does one made in a warning in the drive, though its cockpit has nothing near.)
        if (saving && data().saving.declared && kept &&
            (!empty || self.warning() || self.meeting_open())) {
            auto at = cockpit_resume(self, species, level, approach, system);
            if (!at.numbers.empty()) {
                resume_point site{"cockpit", std::move(at), std::nullopt};
                save_site_ = std::move(site);
            }
        }
        // (A call is kept with the save: the speech it is at, and its size.)
        if (auto* const call = saving ? self.call() : nullptr;
            call && data().saving.declared && system != entt::null) {
            auto at = save_site_ ? save_site_->args : hooks::screen_args{};
            at.system = system;
            const auto where = call->where();
            at.numbers["call"] = where == screens::live_call::state::growing ||
                                         where == screens::live_call::state::full
                                     ? 2
                                     : 1;
            if (auto* const talk = call->talk())
                if (const auto* const state = talk->runner().current()) {
                    at.texts["call_state"] = state->id;
                    at.texts["call_previous"] = talk->runner().previous();
                }
            at.numbers["call_species"] = call->species();
            save_site_ = resume_point{"cockpit", std::move(at), std::nullopt};
        }
        // (A ship with a hull is saved as this cockpit has it now: what has worn it since the
        // last fight ended is not left out.)
        if (saving)
            take_ship_of(self);
        auto dialog = file_dialog_page(saving, std::move(sink));
        save_site_.reset();
        return dialog;
    };
    a.no_save_in_battle = dialog_words_.size() > 3 ? dialog_words_[3] : std::string();
    if (!may_save_on("cockpit"))
        a.not_saved_here =
            !data().saving.refusal.empty() ? data().saving.refusal : a.no_save_in_battle;
    if (data().saving.declared) {
        a.save_at_rest_only = true;
        if (a.not_saved_here.empty())
            a.not_saved_here =
                !data().saving.refusal.empty() ? data().saving.refusal : a.no_save_in_battle;
    }
    a.probe_launched = probe_launched_text_;
    if (data().rules.probes_always_spend)
        a.probe_none = probe_none_text_;
    a.hold_on = hold_on_text_;
    a.hold_off = hold_off_text_;
    a.assist_on = assist_on_text_;
    a.assist_off = assist_off_text_;
    a.leash = leash_text_;
    a.recall_on = recall_on_text_;
    a.recall_off = recall_off_text_;
    a.recall_failed = recall_failed_text_;
    // (The line of the turret working by itself names the part that does.)
    if (const auto layout = data().ship_layout; layout && layout->turret_mind >= 0) {
        a.gunner = gunner_text_;
        if (const auto at = a.gunner.find("%s"); at != std::string::npos)
            a.gunner.replace(at, 2, data().items->at(layout->turret_mind).name);
    }
    if (const auto layout = data().ship_layout; layout && layout->fighter_mind >= 0) {
        a.wingman = wingman_text_;
        if (const auto at = a.wingman.find("%s"); at != std::string::npos)
            a.wingman.replace(at, 2, data().items->at(layout->fighter_mind).name);
        a.wingman_tug = wingman_tug_text_;
        if (const auto at = a.wingman_tug.find("%s"); at != std::string::npos)
            a.wingman_tug.replace(at, 2, data().items->at(layout->fighter_mind).name);
    }
    a.docked = docked_text_;
    a.undock_first = undock_first_text_;
    a.port_words = port_words_;
    a.undock_hint = undock_hint_text_;
    a.board_hint = board_hint_text_;
    a.board_refused = fleet_near_text_;
    a.hoist_words = hoist_words_;
    if (!scratch)
        a.on_board = [this](const std::string& room, const std::string& entry) {
            std::string why;
            auto made = make_room(room, std::string(), why, {entry, 0, nullptr});
            if (!made)
                std::fputs(core::tr("campaign_screens.room_cockpit_opens_not_entered", {room, why})
                               .c_str(),
                           stderr);
            return made;
        };
    // (A ship that a docking port held as its last cockpit gave way to a talk or a page is still
    // held there. The drive leaves it behind, and so does coming to another system.)
    if (!scratch) {
        if (!in_drive && held_at_ && held_at_->system == system) {
            a.start_held = {held_at_->body, held_at_->port};
            berth_ahead_.reset();
        }
        held_at_.reset();
        a.on_held = [this, system](const auto& held) {
            held_at_.reset();
            if (held)
                held_at_ = {system, held->body, held->port};
        };
    }
    a.window_views = window_view_text_;
    // (A game with cinematic views has them in its wide fights.)
    if (auto views = content_->cinematic_layout(); views && !views->views.empty()) {
        a.cinematic = std::make_shared<const screens::cinematic_layout>(std::move(*views));
        a.cinematic_chosen = cinematic_choice_;
    }
    // (Only a game with the rule, and windows or a turret to name, has the label.)
    if (view_label_offered()) {
        a.view_words = view_label_text_;
        a.view_label_on = view_label_;
    }
    // The probe's answer: a ship in a fight (or adrift) has no system in reach to read.
    a.probe_reply = [this] { return probe_no_reply_text_; };
    a.hail_by_radio = data().rules.journey_meetings;
    a.hail_reply = [this] { return hail_no_reply_text_; };
    // In a system's reach the probe reads it (one with a species is met only while nothing is
    // hostile).
    if (system != entt::null) {
        // A game whose flow answers the probe has the page it names brought up by the probe; the
        // probe is then out already, and costs no item (unless every probe is paid for).
        a.probe_page = [this, system] { return probe_page_of(system); };
        if (!data().rules.probes_always_spend)
            a.probe_free = [this, system] { return flow_answers_probe(system); };
        else if (!scratch && ships().player_model().declared())
            a.before_probe_answer = [this](const combat::ship_model& ship) {
                ships().player_model() = combat::ship_holder(ship.clone());
                spares_into_hold();
            };
        // A system with no species (or one that is taken) is read: its star and planets show on
        // the chart's information page. One with a species is met (its page).
        a.probe_chart = [this, system]() -> std::unique_ptr<ui::screen> {
            auto& info = world_.get<star_system_info>(system);
            if (info.species == player_species ||
                (info.species != no_species && info.trailer[3] == 0))
                return nullptr; // (nothing answers at the ship's own home)
            // (Where a game hides what is not scanned, a probe in a hostile phase, which the flow
            // does not answer, follows the same scan rule as any other: the layout's `scan_probes`
            // say how many probes it takes.)
            if (content_ && content_->system_view().hide_unscanned)
                scan_system(system);
            else
                info.trailer[2] = 1; // (surveyed)
            auto chart = make_chart();
            if (auto* map = dynamic_cast<screens::starmap_screen*>(chart.get())) {
                map->show_information(system);
                // (A game that says where it may be saved: its page is no place, and says so.)
                map->set_file_dialog(page_file_keys(), page_refusal());
            }
            return chart;
        };
        // One with a species is met: the probe goes down and the ship's translator opens the
        // conversation (the original's probe handler sets the species and asks for the dialog
        // while no enemy is out). Leaving it brings the ship back to its cockpit; "Fight" opens
        // hostilities with the system's defenders.
        a.probe_system = [this, system]() -> std::unique_ptr<ui::screen> {
            auto& info = world_.get<star_system_info>(system);
            // (At the place of an encounter it is those of the encounter who answer.)
            const auto* const met = encounter_ships_at(system, hooks::no_species);
            const int species = met ? met->species : info.species;
            if (!is_alien(species))
                return nullptr;
            const int level =
                met ? 0 : fleet_level(info); // (as on arrival, before the contact is noted)
            note_contact(system);

            talks_part().teleported = false;
            auto contact = make_conversation(species, info.kind, false);
            if (!contact)
                return nullptr; // (no one answers the probe)
            return std::make_unique<then_screen>(
                std::move(contact), [this, system, species, level] {
                    return screen_after_system_talk(after_system_talk(system, species), system,
                                                    species, level);
                });
        };
    }
    if (system != entt::null && holds_live_calls())
        a.make_call = [this, system](screens::combat_screen& cockpit) {
            return make_live_call(system, cockpit);
        };
    // (A call a script offered rings in a cockpit that could hold it.)
    if (system != entt::null && holds_live_calls()) {
        a.ring = [this, system](bool fight) { return ring_call(system, fight); };
        a.answer_offer =
            [this, system](screens::combat_screen& cockpit) -> std::unique_ptr<screens::live_call> {
            const auto species = offered_call();
            if (!species)
                return nullptr;
            auto call = make_live_call(system, cockpit, nullptr, *species);
            // (One that cannot be held does not go on ringing.)
            cancel_call();
            return call;
        };
    }
    if (practising_)
        a.script_notice = [this] {
            if (practice_notices_.empty())
                return std::string();
            auto line = std::move(practice_notices_.front());
            practice_notices_.pop_front();
            return line;
        };
    else if (!scratch && !in_drive)
        a.script_notice = [this] { return take_notice(); };
    a.on_navigate = [this](const combat::ship_model& ship, bool fighting, bool no_save, bool held) {
        return navigate_from_fight(ship, fighting, no_save, held);
    };
    a.adopt_chart = [this](ui::screen& chart, const combat::ship_model& ship, bool fighting,
                           bool no_save, bool held) {
        return chart_from_fight(chart, ship, fighting, no_save, held);
    };
    // What the scripts are told of the docking places and the craft of this cockpit.
    a.on_docking = [this, at = system_number(system)](int what, const std::string& body,
                                                      const std::string& port) {
        if (what == 0)
            publish(hooks::dock_approach{at, body, port});
        else if (what == 1)
            publish(hooks::docked{at, body, port});
        else
            publish(hooks::undocked{at, body, port});
    };
    a.on_craft = [this](bool launched, int type, int index) {
        if (launched)
            publish(hooks::craft_launched{type, index});
        else
            publish(hooks::craft_recalled{type, index});
    };
    if (events_ && events_->heard<hooks::flight_mark>())
        a.on_mark = [this](int index, const std::string& body, const std::string& clip,
                           const std::string& move, const std::string& mark) {
            publish(hooks::flight_mark{index, body, clip, move, mark});
        };
    if (!practising_) // (a practice fight of a game with no ship of its own for it included)
        a.on_clock = [this, at = system_number(system)](int frames, bool ran, bool fight) {
            run_timers();
            if (ran && events_ && events_->heard<hooks::flight_frame>())
                publish(hooks::flight_frame{frames, at, fight});
        };
    // What the scripts are told of the fight as its step goes: the blows on the ship and the
    // enemies destroyed. Only where one hears them: the step does none of it otherwise.
    if (events_ && events_->heard<hooks::ship_hit>())
        a.on_ship_hit = [this](const screens::combat_screen::ship_blow& blow) {
            static constexpr std::array<std::string_view, 5> weapons{"bolt", "missile", "ram",
                                                                     "beam", "ray"};
            const auto how = static_cast<std::size_t>(blow.how);
            using result = screens::combat_screen::ship_blow::result;
            publish(hooks::ship_hit{how < weapons.size() ? weapons[how] : weapons[0], blow.amount,
                                    blow.what == result::shield   ? "shield"
                                    : blow.what == result::turned ? "turned"
                                                                  : "hull",
                                    blow.broken});
        };
    if (events_ && events_->heard<hooks::enemy_destroyed>())
        a.on_enemy_destroyed = [this](int species, int model, int index) {
            publish(hooks::enemy_destroyed{species, model, index});
        };
    a.on_spindrive = [this](const combat::ship_model& ship, int missiles) {
        return plain_spindrive(ship, missiles);
    };
    a.spindrive_in_fight = travel_words(14);
    // (The species of the fight, lowest number first: what is told or changed for one is for
    // each.)
    const std::vector<int> there =
        met && !met->peoples.empty() ? met->peoples : std::vector<int>{species};
    a.on_end = [this, system, species, level, opening, placed_here = met != nullptr,
                there](const combat::ship_model& ship, int missiles, bool won) {
        ships().player_model() = combat::ship_holder(ship.clone());
        spares_into_hold(); // (what was picked up and lost)
        tell_compared("fight");
        // What is left in the store goes with the ship.
        for (const auto entity : world_.view<trade::ship_cargo>())
            world_.get<trade::ship_cargo>(entity).missiles = missiles;
        if (won && !placed_here)
            win_fight(system, species, level, opening);
        // (Winning an encounter is no victory over the place: nothing is taken or filled, and
        // its usual fleet is not marked as beaten.)
        else if (won)
            for (const int one : there)
                if (is_alien(one))
                    take_stock_after_fight(one, level);
    };
    // (What a win's rules put into the stores of a ship of the game's own shape, the cockpit's
    // ship gets too: it was handed over before them, and may be handed over again.)
    a.take_given = [this](combat::ship_model& ship) {
        auto* const flown = ship.declared();
        const auto* const kept = ships().player_model().declared();
        if (!flown || !kept)
            return;
        if (std::exchange(encounter_put_back_, false)) {
            *flown = *kept; // (what an encounter's end put back)
            return;
        }
        for (std::size_t i = 0; i < flown->spares.size() && i < kept->spares.size(); ++i)
            flown->spares[i] = std::max(flown->spares[i], kept->spares[i]);
    };
    // A fight is told of when there is shooting, and its end once: as it is won, or left. A cockpit
    // whose ships stay at peace (as one a probe talks from) is no fight.
    auto fighting = std::make_shared<bool>(false);
    if (!empty)
        a.on_hostilities = [this, there, level, fighting] {
            *fighting = true;
            for (const int one : there)
                publish(hooks::fight_started{one, level});
        };
    // How the fight ended (the cockpit says before it hands the ship back; left by the pod it is
    // lost).
    auto ended = std::make_shared<combat::fight_end>(combat::fight_end::lost);
    a.on_outcome = [ended](combat::fight_end end) { *ended = end; };
    const auto over = [this, there, level, fighting, ended](bool won) {
        if (!std::exchange(*fighting, false))
            return;
        auto tell = [this, there, level, ended, won] {
            for (const int species : there) {
                publish(hooks::fight_ended{species, level, won,
                                           *ended == combat::fight_end::won    ? "won"
                                           : *ended == combat::fight_end::paid ? "paid"
                                                                               : "lost"});
                tell_base_beaten();
                // What the species' data says this end does to its standing and the game's
                // variables.
                if (const auto* traits = data().traits(species))
                    if (const auto& effect = traits->outcomes.of(*ended); !effect.empty())
                        for (const auto entity : world_.view<variables>()) {
                            auto& vars = world_.get<variables>(entity).values;
                            species_bytes bytes(vars, data().program.fight_counts_in_rows);
                            apply_outcome(bytes, vars, species, effect, &data().layout);
                        }
            }
        };
        // (An escape by the emergency spindrive has its damage drawn before the end is told: see
        // `hold_end_told`.)
        if (fight_end_held_)
            held_fight_end_ = std::move(tell);
        else
            tell();
    };
    a.hold_end_told = [this](bool hold) {
        fight_end_held_ = hold;
        if (!hold && held_fight_end_)
            std::exchange(held_fight_end_, {})();
    };
    a.on_end = [this, then = std::move(a.on_end), over, in_encounter,
                ended](const combat::ship_model& ship, int missiles, bool won) {
        // (A base beaten is told after the fight's end: held while the ship is handed back.)
        const bool handing = std::exchange(beaten_after_end_, true);
        // (Only what this end puts back is the cockpit's to take, not what an earlier one did.)
        encounter_put_back_ = false;
        then(ship, missiles, won);
        beaten_after_end_ = handing;
        over(won);
        if (!fight_end_held_ || !held_fight_end_)
            tell_base_beaten();
        // (A ship lost is ended by `on_destroyed`, or the pod.)
        if (in_encounter && (won || *ended != combat::fight_end::lost))
            end_encounter(*ended == combat::fight_end::paid ? "paid" : "won");
    };
    if (!empty && !opening) {
        // Left by going back where it began, the fight's end is told to the game's flow.
        auto won_it = std::make_shared<bool>(false);
        a.on_end = [then = std::move(a.on_end), won_it](const combat::ship_model& ship,
                                                        int missiles, bool won) {
            then(ship, missiles, won);
            *won_it = won;
        };
        a.after_end = [this, system, species, level, won_it]() -> std::unique_ptr<ui::screen> {
            hooks::flow_event event;
            event.what = hooks::flow_event::kind::fight_ended;
            event.cluster = current_cluster_;
            event.species = species;
            event.level = level;
            event.won = *won_it;
            event.system = system;
            return follow_flow(event);
        };
    }
    a.on_pod = [this, then = std::move(a.on_pod), over, system, in_encounter] {
        const bool given_back = in_encounter && encounter_ && !encounter_->def.keeps.losses;
        // (Before the pod's end, which may give the ship up for another.)
        if (in_encounter)
            take_back_from_encounter();
        if (given_back)
            encounter_back_to_ = system;
        else
            then();
        over(false);
        if (in_encounter)
            end_encounter("lost");
    };
    if (const auto at = static_cast<std::size_t>(species - 2) * a.salvage.size();
        is_alien(species) && at + a.salvage.size() <= fights_part().salvage_table.size())
        std::copy_n(fights_part().salvage_table.begin() + static_cast<std::ptrdiff_t>(at),
                    a.salvage.size(), a.salvage.begin());
    if (scratch) {
        // (A fight that leaves nothing: what it does to the ship, the hold, the world and the
        // flow is not done, and it is not told of.)
        a.on_end = {}, a.after_end = {}, a.on_pod = {}, a.after_pod = {}, a.on_outcome = {};
        a.on_destroyed = {}, a.on_docking = {}, a.on_craft = {}, a.adopt_chart = {};
        a.on_ship_hit = {}, a.on_enemy_destroyed = {}, a.on_clock = {}, a.on_mark = {};
        a.on_hostilities = {}, a.on_engine_room = {}, a.on_emergency = {}, a.on_drive_trap = {};
        a.take_given = {};
        a.ring = {}, a.answer_offer = {};
        // (Nor does the drive take the game anywhere with this ship, and nothing is saved from
        // it; a saved game may still be loaded.)
        a.on_spindrive = {}, a.emergency_refusal = {};
        // (A game with a practice ship opens an engine room over the copy of it that the fight
        // flies, with the spare parts of its stock to hand.)
        if (auto* const kept = practice_ship()) {
            auto stock =
                std::make_shared<std::vector<int>>(combat::spare_parts_of(*kept->declared()));
            a.on_engine_room = [this, stock](combat::ship_model& ship) {
                return make_practice_fight_room(ship, stock);
            };
            a.room_in_practice = true;
        }
        a.on_file_dialog = [open = std::move(a.on_file_dialog)](
                               bool saving, std::shared_ptr<std::unique_ptr<ui::screen>> sink,
                               const screens::combat_screen& self) {
            return saving ? std::unique_ptr<ui::screen>() : open(saving, std::move(sink), self);
        };
    }
    auto cockpit = ext::service_ref<screens::cockpit_maker>(*services_)->make(std::move(a), rng_);
    cockpits().cockpit_pages_show() = cockpit->watch();
    if (const auto saved = std::exchange(saved_call_, std::nullopt);
        saved && system != entt::null && system == saved->system && holds_live_calls())
        cockpit->hold_call(make_live_call(system, *cockpit, &*saved));
    // (A cockpit of the drive, a warning or a meeting held in it, is not one come to; nor is a
    // practice fight's.)
    if (!scratch && !untold_ && events_ && events_->heard<hooks::cockpit_opened>())
        cockpit->tell_when_shown(
            screen_told, [this, shown = cockpit.get(), at = system_number(system)] {
                if (!shown->driving() && !shown->practice())
                    publish(hooks::cockpit_opened{at, !shown->holds_a_fight()});
            });
    return cockpit;
}

// What a won fight leaves. A base beaten (the fights of levels 0 and 1) fills the spindrive's fuel
// and, except for a species that takes no system, takes the system; then the species take stock,
// and in a game with arrival events the system sees them again.
void campaign::note_contact(entt::entity system) {
    if (auto* state = world_.try_get<system_state>(system); state && state->bytes[34] != 0xFF) {
        state->bytes[34] = 0xFF;
        if (data().rules.contact_makes_colony)
            world_.get<star_system_info>(system).trailer[5] = 2;
    }
}

bool campaign::holds_live_calls() const {
    const auto& layout = talks_part().talk_layout;
    return has_subsystem(subsystem_names::talks) && layout && layout->call && layout->captions;
}

std::unique_ptr<screens::live_call> campaign::make_live_call(entt::entity system,
                                                             screens::combat_screen& cockpit,
                                                             const hooks::screen_args* saved,
                                                             int offered_species) {
    const auto& info = world_.get<star_system_info>(system);
    // (At the place of an encounter it is those of the encounter who answer.)
    const auto* const met = encounter_ships_at(system, hooks::no_species);
    // (A call a script offered, or one a saved game held, may be another people's than those of
    // the system the ship is at.)
    const int here = met ? met->species : info.species;
    const int species = offered_species >= 0 ? offered_species
                        : saved              ? saved->number("call_species", here)
                                             : here;
    if (!is_alien(species))
        return nullptr;
    const int level = met ? 0 : fleet_level(info); // (as on arrival, before the contact is noted)
    const int key = current_cluster_ * 100 + species;
    // (A call is held in the translator's display: a people with no scene for it is talked with
    // on the plain page.)
    if (talks_part().talk_scenes.count(key) == 0)
        return nullptr;

    // The ship is the cockpit's while it flies and the campaign's while the talk acts on it: it
    // is handed over before, and taken back after.
    const auto give = [this, &cockpit] { take_ship_from_cockpit(cockpit); };
    const auto take = [this, &cockpit] { give_ship_to_cockpit(cockpit); };
    // The talk draws random numbers of its own, so that the flight's are what they would have
    // been: seeded from where the game's are, without drawing one.
    auto own = std::make_shared<core::shared_rng>(rng_.state() * 2654435761U +
                                                  static_cast<std::uint32_t>(key));

    if (species == here)
        note_contact(system);
    talks_part().teleported = false;
    give();
    // (A call a saved game held is made as it opens and put at its speech: what the opening
    // changed in the variables is not done again, as with a talk on its own page.)
    auto& vars = world_.get<variables>(ensure_player(world_));
    const auto before = vars;
    std::swap(rng_, *own);
    auto talk = [&] {
        const bool was = std::exchange(talk_resumed_, saved != nullptr);
        auto made = make_conversation(species, info.kind, false, false, true);
        talk_resumed_ = was;
        return made;
    }();
    std::swap(rng_, *own);
    auto* const conversation = dynamic_cast<screens::conversation_screen*>(talk.get());
    bool lost = false; // (the saved call's speech is not in the talk any more)
    if (saved && conversation) {
        vars.values = before.values;
        vars.texts = before.texts;
        const auto text = [saved](const char* name) {
            const auto found = saved->texts.find(name);
            return found == saved->texts.end() ? std::string() : found->second;
        };
        lost = !conversation->restore(text("call_state"), text("call_previous"));
        talks_part().scenes_over.clear();
        talks_part().scene_after.clear();
        if (untold_)
            conversation->words_told();
    }
    take();
    if (!conversation || lost || !conversation->has_translator())
        return nullptr;
    conversation->around_choices(
        [this, own, give] {
            give();
            std::swap(rng_, *own);
        },
        [this, own, take] {
            std::swap(rng_, *own);
            take();
        });
    // What the talk's end does to the ship (an encounter's end takes back what it lent) is done
    // to the ship as it is flown now, and the cockpit takes it back. A call cut short touches
    // neither: the cockpit may be on its way out, and the campaign's ship another one already.
    conversation->around_end(
        [this, give] {
            if (!call_cut_)
                give();
        },
        [this, take] {
            if (!call_cut_)
                take();
        });

    // (No trading while a fight is on, or a fleet is closing in: the trade page holds the game
    // still.)
    conversation->close_offers("trade",
                               [&cockpit, words = talks_part().talk_layout->call->no_trade_words] {
                                   return cockpit.holds_a_fight() ? words : std::string();
                               });

    screens::live_call::handlers told;
    told.speaker = screens::species_name(strings_, species);
    told.species = species;
    told.hung_up = [this, species](screens::live_call::hang_up how) {
        using enum screens::live_call::hang_up;
        publish(hooks::call_hung_up{species, how == key       ? "key"
                                             : how == dropped ? "dropped"
                                                              : "drive"});
    };
    told.page_closed = take;
    told.cutting = [this] { call_cut_ = true; };
    told.dropped = [this] {
        call_cut_ = false;
        // (A call cut short leads to nothing: what it had begun does not wait for the next.)
        talks_part().teleported = false;
        for (const auto e : world_.view<variables>()) {
            auto& values = world_.get<variables>(e).values;
            if (values["hostile"] == 2)
                values["hostile"] = 0;
        }
    };
    told.conclude = [this, system, species, level, give,
                     &cockpit]() -> std::function<std::unique_ptr<ui::screen>()> {
        give();
        auto end = after_system_talk(system, species);
        // (A fight already on here is the one the talk would have led to.)
        if (end.what == system_talk_end::kind::stay ||
            (end.what == system_talk_end::kind::hostile && cockpit.holds_a_fight()))
            return {};
        auto held = std::make_shared<system_talk_end>(std::move(end));
        return [this, held, system, species, level] {
            return screen_after_system_talk(std::move(*held), system, species, level);
        };
    };
    auto call = std::make_unique<screens::live_call>(
        std::move(talk), *talks_part().talk_layout->call, std::move(told));
    if (saved)
        call->reopen(saved->number("call", 1) == 2);
    return call;
}

campaign::system_talk_end campaign::after_system_talk(entt::entity system, int species) {
    system_talk_end out;
    {
        hooks::flow_event event;
        event.what = hooks::flow_event::kind::talk_ended;
        event.cluster = current_cluster_;
        event.species = species;
        event.system = system;
        if (auto page = follow_flow(event)) {
            out.what = system_talk_end::kind::page;
            out.page = std::move(page);
            return out;
        }
    }
    // The cockpit names the system the talk was at.
    if (const auto* here = world_.try_get<star_system_info>(system))
        out.greeting = here->name;
    // A talk can move the ship: it is then in empty space by another system (and Hyperspeed says
    // so instead).
    if (std::exchange(talks_part().teleported, false)) {
        for (const auto e : world_.view<variables>())
            world_.get<variables>(e).values["hostile"] = 0;
        if (!talks_part().teleported_words.empty())
            out.greeting = talks_part().teleported_words;
        out.what = system_talk_end::kind::moved;
        return out;
    }
    for (const auto e : world_.view<variables>()) {
        auto& v = world_.get<variables>(e).values;
        if (v["hostile"] == 2)
            out.what = system_talk_end::kind::hostile, v["hostile"] = 0;
    }
    return out;
}

std::unique_ptr<ui::screen> campaign::screen_after_system_talk(system_talk_end end,
                                                               entt::entity system, int species,
                                                               int level) {
    using kind = system_talk_end::kind;
    if (end.what == kind::page)
        return std::move(end.page);
    if (end.greeting)
        fights_part().greeting = std::move(*end.greeting);
    if (end.what == kind::moved)
        for (const auto p : world_.view<player_tag, location>())
            return make_cockpit(world_.get<location>(p).system);
    if (end.what == kind::hostile)
        if (auto battle = make_combat(species, level, false, system))
            return stays_after_win(std::move(battle));
    // Leaving the talk brings the ship back to where it was: the species' base and ships are
    // still there.
    if (auto again = make_combat(species, level, true, system))
        return stays_after_win(std::move(again));
    return make_cockpit(system);
}

void campaign::win_fight(entt::entity system, int species, int level, bool opening) {
    // (A fight in open space, at the end of a leg, beats no system's fleet and leaves the mark of
    // the visit as it is.)
    if (data().rules.fleets_stay_gone && !opening && system != entt::null)
        set_fleet_beaten_at(system);
    const bool base = level < 2;
    if (base && system != entt::null)
        for (const auto entity : world_.view<trade::ship_cargo>())
            world_.get<trade::ship_cargo>(entity).fuel = data().numbers.tank;
    bool taken = false;
    if (system != entt::null && fight_takes_system(level, takes_no_system(species))) {
        auto seen = view();
        if (!world_event_service().spares_base(seen, species, system)) {
            take_system(system, species);
            taken = true;
        }
    }
    if (is_alien(species) && !opening)
        take_stock_after_fight(species, level);
    if (base && system != entt::null) {
        {
            auto seen = view();
            world_event_service().base_beaten(seen, system);
        }
        hooks::base_beaten beaten{system_number(system), species, !taken};
        if (beaten_after_end_)
            beaten_untold_ = beaten;
        else
            publish(beaten);
    }
}

static constexpr const char* beaten_variable = "visit.fleet_beaten";

bool campaign::fleet_beaten_at(entt::entity system) const {
    if (!data().rules.fleets_stay_gone || system == entt::null || !world_.valid(system) ||
        !world_.all_of<star_system_info>(system))
        return false;
    const auto index = static_cast<std::int64_t>(world_.get<star_system_info>(system).index) + 1;
    for (const auto e : world_.view<const variables>())
        if (world_.get<variables>(e).get(beaten_variable) == index)
            return true;
    return false;
}

void campaign::end_the_visit() {
    if (data().rules.fleets_stay_gone)
        set_fleet_beaten_at(entt::null);
}

void campaign::set_fleet_beaten_at(entt::entity system) {
    // (One visit is one system's: a fight in open space, or a new arrival, clears it.)
    std::int64_t index = 0;
    if (system != entt::null && world_.valid(system) && world_.all_of<star_system_info>(system))
        index = static_cast<std::int64_t>(world_.get<star_system_info>(system).index) + 1;
    for (const auto e : world_.view<variables>())
        world_.get<variables>(e).values[beaten_variable] = index;
}

bool campaign::takes_no_system(int species) const {
    const auto* traits = data().traits(species);
    return traits && traits->takes_no_system;
}

void campaign::take_stock_after_fight(int species, int level) {
    bool mend = false;
    for (const auto entity : world_.view<variables>()) {
        auto& vars = world_.get<variables>(entity).values;
        species_bytes bytes(vars, data().program.fight_counts_in_rows);
        // (A fight that takes no system is no base's, and nothing but its count follows it.)
        const bool counts = !takes_no_system(species);
        count_fight(bytes, species, level, counts);
        if (current_cluster_ == 1) { // (the first cluster's species take stock)
            auto seen = view();
            species_service().after_fight(seen, vars, species, level);
            species_service().take_stock(seen, vars);
        } else if (counts) {
            auto seen = view();
            mend = world_event_service().fight_won(seen, species, level) || mend;
        }
    }
    if (mend)
        apply_event("1");
}

void campaign::take_system(entt::entity system, int species) {
    (void)species;
    if (!world_.valid(system) || !world_.all_of<star_system_info>(system))
        return;
    auto& info = world_.get<star_system_info>(system);
    mark_taken(info, world_.try_get<system_state>(system), fights_part().former_text,
               data().rules.new_name_for_taken_worlds ? fights_part().new_text : std::string());
    if (data().rules.taken_worlds_keep_their_mark && !species_symbols_.empty())
        info.header_fields[2] = species_symbols_[0]; // (the mark of a world with no species)
}

std::unique_ptr<ui::screen> campaign::make_flight() {
    if (!ship_part().ship_assets || !fights_part().flight_math)
        return nullptr;
    auto view = *ship_part().ship_assets;
    view.presentation = &presentation_service();
    return std::make_unique<screens::flight_screen>(
        screens::flight_screen::assets{std::move(view),
                                       fights_part().flight_math,
                                       // The player's people's ships (0, 1, 2) as the original's
                                       // ship gallery lists them (the other entries are shots,
                                       // impacts and explosion frames, or not traced yet).
                                       {0, 1, 2}});
}

std::unique_ptr<ui::screen> campaign::make_ship_view() {
    screens::ship_view_screen::parade p;
    if (!ship_parade(p))
        return nullptr;
    return std::make_unique<screens::ship_view_screen>(std::move(p), rng_);
}

bool campaign::ship_parade(screens::ship_view_screen::parade& p) {
    if (!ship_part().ship_assets || !fights_part().flight_math ||
        ship_part().viewer_species.empty())
        return false;
    p.trig = ship_part().ship_assets->trig;
    p.presentation = &presentation_service();
    p.math = fights_part().flight_math;
    p.star_tables = fights_part().star_tables;
    p.species_list = ship_part().viewer_species;
    p.pitch = ship_part().viewer_pitch;
    p.space = ship_part().viewer_space;
    p.loop = ship_part().viewer_loop;
    p.hand = ship_part().viewer_hand;
    p.closing_sound = !data().front.silent_viewer_end;
    for (const auto& s : data().species_list) { // (a species' place is the one before its number)
        if (s.number < player_species)
            continue;
        const auto place = static_cast<std::size_t>(s.number - player_species);
        if (p.looks.size() <= place)
            p.looks.resize(place + 1);
        const auto& shown = s.presentation;
        p.looks[place] = {shown.viewer_pitch, shown.viewer_lights, shown.viewer_model_lights};
    }
    p.load = [this](std::size_t at) {
        auto fleet = load_fleet(static_cast<int>(at) + 1, 0);
        if (fleet && at > 0) {
            // A fleet's colours are the top 64, over the player's own.
            auto colours = ship_part().ship_assets->palette;
            for (std::size_t i = 192; i < 256; ++i)
                colours.colors[i] = fleet->palette.colors[i];
            fleet->palette = colours;
        }
        return fleet;
    };
    return true;
}

std::shared_ptr<screens::animated_scene> campaign::title_scene() {
    if (!backdrop_picture_) {
        // The title backdrop: the first terrain picture the program names, a conversation scene
        // whose alien comes from the animation file the program also names.
        const auto* name = strings_.find("terrain.picture.1");
        if (!name)
            return nullptr;
        auto picture = content_->picture(*name);
        if (!picture)
            return nullptr;
        backdrop_picture_ = std::move(picture);
        if (!backdrop_animation_.empty())
            backdrop_pan_ = content_->animation(backdrop_animation_);
    }
    if (!backdrop_pan_)
        return nullptr;
    return std::make_shared<screens::animated_scene>(*backdrop_picture_, backdrop_pan_);
}

std::shared_ptr<const content::image> campaign::backdrop() {
    if (backdrop_)
        return backdrop_;
    if (auto scene = title_scene())
        backdrop_ = std::make_shared<const content::image>(scene->image());
    else if (backdrop_picture_)
        backdrop_ = backdrop_picture_;
    return backdrop_;
}

std::unique_ptr<ui::screen> campaign::make_title_screen() {
    if (auto menu = make_options_menu())
        return menu;
    return make_plain_title_screen();
}

bool campaign::has_cockpit() {
    if (!fights_part().cockpit)
        fights_part().cockpit = load_cockpit();
    return fights_part().cockpit && ship_part().ship_assets;
}

// What the original's menus are drawn on: the cockpit, with its view dark.
bool campaign::menu_assets(screens::cockpit_menu_screen::assets& a) {
    a.layout = content_->window_pages();
    a.layout.in_full_colour = draws_own_colours();
    if (!a.layout.over_cockpit()) {
        // A game laid out without the cockpit: its backdrop (if it names one) and its colours, with
        // the toolkit's own in 240 to 255.
        if (!a.layout.backdrop.empty()) {
            auto laid =
                laid_picture_of(a.layout.backdrop, a.layout.space, {}, a.layout.full_colour);
            a.backdrop = std::move(laid.entries), a.view = std::move(laid.full);
            if (!a.backdrop)
                return false;
        }
        render::indexed_renderer colours;
        ui::install_ui_palette(colours);
        a.palette = colours.palette();
        if (a.backdrop && a.backdrop->pal)
            for (int i = std::max(0, a.backdrop->pal_first);
                 i <= std::min(239, a.backdrop->pal_last); ++i)
                a.palette.colors[static_cast<std::size_t>(i)] =
                    a.backdrop->pal->colors[static_cast<std::size_t>(i)];
        a.font = font_;
        a.star_tables = fights_part().star_tables;
        a.instruments.ship = ships().escape_model().systems();
        a.instruments.model = &*ships().escape_model();
        return true;
    }
    if (!fights_part().cockpit)
        fights_part().cockpit = load_cockpit();
    if (!fights_part().cockpit || !ship_part().ship_assets)
        return false;
    a.cockpit.picture = fights_part().cockpit;
    a.cockpit.view = fights_part().cockpit_view;
    a.cockpit.layout = cockpit_layout_in_use();
    a.cockpit.dial_sheets = dial_sheets_in_use();
    a.cockpit.glow_pictures = glow_pictures_of(a.cockpit.layout);
    a.cockpit.lights = fights_part().lights;
    for (std::size_t i = 0; i < a.cockpit.glow_shades.size(); ++i)
        a.cockpit.glow_shades[i] = static_cast<std::uint16_t>(fights_part().glow_shades[i]);
    a.cockpit.blink_tables = fights_part().blink_tables;
    a.palette = ship_part().ship_assets->palette;
    if (fights_part().cockpit->pal)
        for (std::size_t i = 0; i < 192; ++i)
            a.palette.colors[i] = fights_part().cockpit->pal->colors[i];
    a.palette.colors[0x13] = content::palette::from_vga6(0, 0x3F, 0); // (the menus' green)
    a.font = font_;
    a.star_tables = fights_part().star_tables;
    a.instruments.ship =
        ships()
            .escape_model()
            .systems(); // (a menu over a cockpit shows that cockpit's readings instead)
    a.instruments.model = &*ships().escape_model();
    return true;
}

std::unique_ptr<ui::screen> campaign::make_destroyed_page() {
    // (The game that was is gone at once: nothing of the destroyed ship can be saved.)
    forget_game();
    screens::cockpit_menu_screen::assets a;
    if (!menu_assets(a))
        return title_page();
    const auto said = [](const std::string& words, const std::string& otherwise) {
        return words.empty() ? otherwise : words;
    };
    std::vector<screens::cockpit_menu_screen::item> items{
        {said(hull_text_.load, core::tr("campaign_screens.load_game")), true},
        {said(hull_text_.menu, core::tr("campaign_screens.main_menu")), true},
        {said(hull_text_.quit, core::tr("campaign_screens.quit_game")), true}};
    auto self = std::make_shared<screens::cockpit_menu_screen*>(nullptr);
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        "destroyed", std::move(a),
        said(hull_text_.title, core::tr("campaign_screens.your_ship_destroyed")), std::move(items),
        [this, self](std::size_t i) -> ui::screen_action {
            if (i == 1)
                return ui::screen_action::restart(title_page());
            if (i == 2)
                return ui::ask_to_quit(false, content_->window_pages().prompt);
            auto sink = std::make_shared<std::unique_ptr<ui::screen>>();
            auto dialog = file_dialog_page(false, sink);
            if (!dialog)
                return ui::screen_action::none();
            // (A game read takes this page's place, with the main menu under it as the main
            // menu's own loading has it.)
            (*self)->leave_for_what_comes(std::move(sink), [this](
                                                               std::unique_ptr<ui::screen> loaded) {
                auto title = title_page();
                if (auto* const main = dynamic_cast<screens::cockpit_menu_screen*>(title.get())) {
                    auto read = std::make_shared<std::unique_ptr<ui::screen>>(std::move(loaded));
                    main->leave_for_what_comes(std::move(read));
                    return ui::screen_action::restart(std::move(title));
                }
                return ui::screen_action::restart(std::make_unique<then_screen>(
                    std::move(loaded), [this] { return title_page(); }));
            });
            return ui::screen_action::push(std::move(dialog));
        },
        rng_);
    menu->set_back(ui::screen_action::quit()); // (as the main menu has it: asked about first)
    *self = menu.get();
    return menu;
}

// The first menu of the game: the cockpit's view with the title,
// and the choices below it.
std::unique_ptr<ui::screen> campaign::make_options_menu() {
    screens::cockpit_menu_screen::assets a;
    const auto& list = menu_words_;
    const auto* words = &list;
    if (!menu_assets(a) || list.size() < 13)
        return nullptr;
    std::vector<screens::cockpit_menu_screen::item> items;
    const bool fights = fights_part().hit_boxes && fights_part().fight_ready &&
                        ship_part().ship_assets && fights_part().weapon_stats;
    items.push_back({(*words)[1], true});
    items.push_back({(*words)[2], content_->has_cluster(2)});
    items.push_back({(*words)[3], true});
    items.push_back(
        {has_port_menus() ? core::tr("campaign_screens.practice_combat") : (*words)[4], fights});
    items.push_back({has_port_menus() ? core::tr("campaign_screens.view_ships") : (*words)[5],
                     ship_part().ship_assets.has_value()});
    auto self = std::make_shared<screens::cockpit_menu_screen*>(nullptr);
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        "main_menu", std::move(a), (*words)[0], std::move(items),
        [this, self](std::size_t i) -> ui::screen_action {
            switch (i) {
            case 0:
                return (*self)->leave_for(ui::screen_action::push(begin_new_game_from(**self, 1)));
            case 1:
                return (*self)->leave_for(ui::screen_action::push(begin_new_game_from(**self, 2)));
            case 2: {
                auto sink = std::make_shared<std::unique_ptr<ui::screen>>();
                auto dialog = file_dialog_page(false, sink);
                if (!dialog)
                    return ui::screen_action::none();
                (*self)->leave_for_what_comes(std::move(sink));
                return ui::screen_action::push(std::move(dialog));
            }
            case 3: {
                auto picker = has_port_menus() ? make_practice_clusters() : make_alien_menu();
                return picker ? ui::screen_action::push(std::move(picker))
                              : ui::screen_action::none();
            }
            default: {
                auto viewer = has_port_menus() ? make_view_clusters() : make_ship_view();
                return viewer ? ui::screen_action::push(std::move(viewer))
                              : ui::screen_action::none();
            }
            }
        },
        rng_);
    menu->set_back(ui::screen_action::quit()); // (the original has no way out; a window needs one)
    *self = menu.get();
    set_menu_departure(*menu);
    add_menu_lines(*menu);
    if (has_port_menus())
        menu->set_seven_lines(); // (five of the original's lines and the port's two)
    return menu;
}

std::vector<hooks::menu_line> campaign::original_menu_lines(std::string_view menu) {
    if (menu != "main_menu" || !has_port_menus())
        return {};
    return {{{"Settings", true},
             [this] {
                 auto page = settings_page();
                 return page ? ui::screen_action::push(std::move(page)) : ui::screen_action::none();
             }},
            {{core::tr("campaign_screens.quit_game"), true},
             [this] { return ui::ask_to_quit(false, content_->window_pages().prompt); }}};
}

void campaign::add_menu_lines(screens::cockpit_menu_screen& menu) {
    auto seen = view();
    for (auto& line : menu_lines_service().below(seen, menu.name()))
        menu.add_line(std::move(line.item), std::move(line.choose));
}

std::unique_ptr<ui::screen> campaign::make_mod_page(screens::page_source source) {
    screens::cockpit_menu_screen::assets a;
    if (!menu_assets(a))
        return nullptr;
    if (mod_variables())
        a.instruments = instruments();
    // (A form is read from the game's files and pictures.)
    screens::form_sources forms;
    forms.in_full_colour = draws_own_colours();
    if (const auto* names = content_->colour_names())
        forms.names = std::make_shared<const ui::colour_names>(*names);
    forms.files = [this](const std::string& path) -> std::optional<std::vector<std::uint8_t>> {
        auto bytes = files().read(path);
        if (!bytes)
            return std::nullopt;
        return std::move(*bytes);
    };
    // (Each picture is read once while the page is up, which asks for all of them at every change.)
    forms.pictures = [this, read = screens::once_each([this](std::string_view name) {
                                return content_->picture(name);
                            })](std::string_view name) {
        // (Another picture may stand in for it: content/stand_ins.json.)
        return read(stood_in(content_->stood_in().pictures, std::string(name)));
    };
    // (A form may keep Escape for the Pause menu, as a room does: not in a practice fight, whose
    // menu leaves the fight, which only the cockpit can do.)
    if (!source.over_menu)
        source.pause = [this]() -> std::unique_ptr<ui::screen> {
            const auto* const cockpit = cockpit_in_hand();
            if (cockpit && cockpit->practice())
                return nullptr;
            auto asked = std::make_shared<screens::pause_request>();
            asked->over_room = true; // (nothing under the page carries out what is chosen)
            asked->may_save = false;
            asked->over_page = true;
            // (A page's key works in a fight too: no game is loaded there, as from the cockpit.)
            return pause_page(std::move(asked), false, cockpit && cockpit->save_refused());
        };
    return std::make_unique<screens::mod_page_screen>(std::move(a), std::move(source),
                                                      std::move(forms));
}

std::vector<std::unique_ptr<ui::screen>> campaign::mod_pages() {
    auto seen = view();
    std::vector<std::unique_ptr<ui::screen>> out;
    const auto add = [&out](std::unique_ptr<ui::screen> page) {
        if (page && std::ranges::none_of(
                        out, [&](const auto& other) { return other->name() == page->name(); }))
            out.push_back(std::move(page));
    };
    for (auto& page : ext::service_ref<hooks::page_keys>(*services_)->all(seen))
        add(std::move(page));
    for (const char* const menu : {"main_menu", "pause_menu"})
        for (const auto& line :
             ext::service_ref<hooks::menu_lines>(*services_)->below(seen, menu)) {
            auto opened = line.choose ? line.choose() : ui::screen_action::none();
            if (opened.next && opened.next->name().starts_with("mod."))
                add(std::move(opened.next));
        }
    return out;
}

std::unique_ptr<ui::screen> campaign::page_for_keys(const input::input_state& in) {
    auto seen = view();
    return ext::service_ref<hooks::page_keys>(*services_)->pressed(seen, in);
}

void campaign::set_menu_departure(screens::cockpit_menu_screen& menu) const {
    menu.set_departure(
        {cues::menu_departure, data().front.menu_star_rush, fights_part().flight_math.get()});
}

// Practice combat's second menu: which alien to fight (the first cluster's six species).
// The original's save and load dialog, in the cockpit's dark view.
std::unique_ptr<ui::screen>
campaign::make_file_dialog(bool saving, std::shared_ptr<std::unique_ptr<ui::screen>> sink) {
    screens::cockpit_menu_screen::assets menu;
    if (!menu_assets(menu) || dialog_words_.size() < supply::file_dialog_words)
        return nullptr;
    screens::file_dialog_screen::assets a;
    a.cockpit = menu.cockpit;
    a.palette = menu.palette;
    a.layout = menu.layout;
    a.backdrop = menu.backdrop;
    a.view = menu.view;
    a.font = menu.layout.over_cockpit() ? message_font_ : menu.font;
    // (From the first menu there is no cockpit under the dialog: it shows what that menu does. So
    // it does over the cockpit the drive has led to in the original games.)
    a.instruments = cockpits().cockpit_pages_show().expired() ? menu.instruments : instruments();
    // (A game that has a pilot shows each saved game's pilot beside it.)
    if (const auto page = content_->pilot())
        a.note = [this, page](const std::string& name) { return saved_pilot(name); };
    const std::string title = dialog_words_[saving ? 4 : 6];
    // (Where it saves from: the screen that asked, else the cockpit.)
    const auto site = std::exchange(save_site_, std::nullopt);
    const std::string new_name = a.layout.dialog.case_names != 0 ? "save" : "SAVE";
    auto dialog = std::make_unique<screens::file_dialog_screen>(
        std::move(a), title, dialog_words_[0], saved_names(),
        [this, saving, site](const std::string& name) -> screens::file_dialog_screen::outcome {
            if (name.empty())
                return {dialog_words_[2], nullptr}; // (no name: it cannot be opened)
            auto file = save_file_named(name);
            if (saving && has_original_saves() && name.size() > 4 &&
                (name.ends_with(".SAV") || name.ends_with(".sav")))
                file = save_dir_ / name; // (a name typed with .SAV asks for the original's format)
            if (saving) {
                const auto ext = file.extension().string();
                if (has_original_saves() &&
                    (ext == ".SAV" ||
                     ext ==
                         ".sav")) { // (typing a name that ends .SAV writes the original's format)
                    if (!export_original_save(file))
                        return {dialog_words_.size() > 10 ? dialog_words_[10] : dialog_words_[2],
                                nullptr};
                    return {};
                }
                if (file.extension() != ".json")
                    file.replace_extension(
                        ".json"); // (a saved game of the original is not written over)
                if (!save_at_site(site, file))
                    return {dialog_words_.size() > 10 ? dialog_words_[10] : dialog_words_[2],
                            nullptr};
                return {};
            }
            auto loaded = load_from(file);
            if (!loaded) {
                // A file that is not there cannot be opened; one that is there but is no saved game
                // is a bad one.
                const bool there = std::filesystem::exists(file);
                return {there && dialog_words_.size() > 8 ? dialog_words_[8] : dialog_words_[2],
                        nullptr};
            }
            return {"", std::move(*loaded)};
        },
        std::move(sink));
    if (saving)
        dialog->set_new_name(new_name); // (a gamepad types no name)
    return dialog;
}

/// The system the ship is at, which a save from a screen resumes at (the one the cockpit was last
/// made in where the ship is at none).
entt::entity campaign::ship_system() {
    for (const auto player : world_.view<player_tag, location>()) {
        const auto at = world_.get<location>(player).system;
        if (at != entt::null && world_.valid(at) && world_.all_of<star_system_info>(at))
            return at;
    }
    return cockpit_system_;
}

/// The dialog's keys for the chart and a system's page: where the game says it may be saved, a
/// save from the screen resumes at the checkpoint it is or is inside, at the system it shows;
/// loading is asked for anywhere the keys work. A game that does not say has no such keys.
screens::file_keys::opener campaign::page_file_keys(std::function<hooks::screen_args()> extra) {
    if (!data().saving.declared)
        return {};
    return [this, extra = std::move(extra)](
               bool saving, std::string_view screen, entt::entity system,
               std::shared_ptr<std::unique_ptr<ui::screen>> sink) -> std::unique_ptr<ui::screen> {
        if (saving) {
            if (!may_save_on(screen))
                return nullptr;
            resume_point site{std::string(screen), extra ? extra() : hooks::screen_args{},
                              std::nullopt};
            // (A screen that is not a system's page is saved at the system the ship is at.)
            site.args.system = system != entt::null ? system : ship_system();
            save_site_ = std::move(site);
        }
        auto dialog = file_dialog_page(saving, std::move(sink));
        save_site_.reset();
        return dialog;
    };
}

/// What a save from a cockpit resumes with besides the system: in a meeting on a journey, the
/// journey (where it began, how far it had come) and the meeting's state; near a fleet that has not
/// turned on the ship, the fleet. Nothing at a cockpit with nothing near it.
hooks::screen_args campaign::cockpit_resume(const screens::combat_screen& cockpit, int species,
                                            int level, bool approach, entt::entity system) {
    hooks::screen_args at;
    if (const auto meeting = cockpit.meeting_now()) {
        const auto& journey = travelling().journey();
        if (!journey.active || journey.to == entt::null || !is_alien(species))
            return {};
        at.system = journey.to;
        at.numbers = {{"meeting", 1},
                      {"species", species},
                      {"level", level},
                      {"next", static_cast<int>(journey.next)},
                      {"start_x", journey.start[0]},
                      {"start_y", journey.start[1]},
                      {"start_z", journey.start[2]},
                      {"still", meeting->still},
                      {"approach_left", meeting->approach_left},
                      {"stood", meeting->stood ? 1 : 0},
                      {"speed", meeting->speed},
                      {"throttle", meeting->throttle},
                      {"least", meeting->least}};
        if (meeting->engaged)
            at.numbers["engaged"] = 1;
        return at;
    }
    if (const auto warned = cockpit.warning_now()) {
        // (A warning in the drive: the cockpit is the empty one of the rush, and the warning says
        // who is near.)
        const auto& journey = travelling().journey();
        if (!journey.active || journey.to == entt::null || !is_alien(warned->species))
            return {};
        at.system = journey.to;
        at.numbers = {{"warning", 1},
                      {"species", warned->species},
                      {"level", warned->level},
                      {"next", static_cast<int>(journey.next)},
                      {"start_x", journey.start[0]},
                      {"start_y", journey.start[1]},
                      {"start_z", journey.start[2]},
                      {"engage_at", warned->engage_at},
                      {"run", warned->frames}};
        // (An open meeting keeps how long it lasts, as the rules said when it began, and whether a
        // hail was made.)
        if (warned->length > 0)
            at.numbers["length"] = warned->length;
        if (warned->hailed)
            at.numbers["hailed"] = 1;
        if (warned->warp)
            at.numbers["warp"] = 1; // (held in the drive: the load is in it)
        return at;
    }
    if (approach && system != entt::null && world_.valid(system) && is_alien(species)) {
        at.system = system;
        at.numbers = {{"approach", 1}, {"species", species}, {"level", level}};
    }
    return at;
}

/// The line for a save key where the game does not let the screen be saved at.
std::string campaign::page_refusal() const {
    if (!data().saving.refusal.empty())
        return data().saving.refusal;
    return dialog_words_.size() > 3 ? dialog_words_[3] : std::string();
}

std::unique_ptr<ui::screen> campaign::make_cockpit(entt::entity system) {
    return make_combat(hooks::no_species, 2, false, system, true);
}

std::unique_ptr<ui::screen> campaign::make_practice(int species, int level) {
    // (A new ship, as the original's practice gives, and the hardest of the species' fights unless
    // a level is asked for. A game with its own rules fights in a ship of its own and leaves its
    // game as it is.)
    const bool scratch = data().program.own_rules;
    if (!scratch)
        ships().player_model() = ships().escape_model();
    practice_notices_.clear();
    practising_ = true;
    auto fight = make_combat(species, level, false, entt::null, false, false, scratch);
    practising_ = false;
    if (!fight)
        return nullptr;
    if (auto* screen = dynamic_cast<screens::combat_screen*>(fight.get()))
        screen->set_practice(true);
    return fight;
}

std::unique_ptr<ui::screen> campaign::make_alien_menu() {
    screens::cockpit_menu_screen::assets a;
    const auto& list = menu_words_;
    const auto* words = &list;
    if (!menu_assets(a) || list.size() < 13)
        return nullptr;
    std::vector<screens::cockpit_menu_screen::item> items;
    for (std::size_t i = 7; i < 13; ++i)
        items.push_back({(*words)[i], true});
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        "alien_menu", std::move(a), (*words)[6], std::move(items),
        [this](std::size_t i) -> ui::screen_action {
            auto fight = make_practice(static_cast<int>(i) + 2);
            return fight ? ui::screen_action::replace(std::move(fight)) : ui::screen_action::none();
        },
        rng_);
    menu->set_back(ui::screen_action::pop());
    return menu;
}

std::unique_ptr<ui::screen> campaign::make_plain_title_screen() {
    std::vector<screens::title_screen::entry> entries;
    const auto& named = data().fights.development;
    const int first = named.empty() ? hooks::no_species : data().species_of(named[0]);
    const int second = named.size() < 2 ? hooks::no_species : data().species_of(named[1]);
    auto label = [&](int i) { return strings_.get("menu.title." + std::to_string(i)); };
    entries.push_back(
        {label(0), true, [this] { return ui::screen_action::push(begin_new_game(1)); }});
    entries.push_back({label(1), content_->has_cluster(2),
                       [this] { return ui::screen_action::push(begin_new_game(2)); }});
    entries.push_back({label(2), has_save(), [this]() -> ui::screen_action {
                           auto loaded = load_game();
                           return loaded ? ui::screen_action::push(std::move(*loaded))
                                         : ui::screen_action::none();
                       }});
    entries.push_back(
        {label(3),
         fights_part().hit_boxes && fights_part().fight_ready && ship_part().ship_assets &&
             fights_part().weapon_stats && first != hooks::no_species,
         [this, first]() -> ui::screen_action {
             auto fight = make_combat(first, 2);
             return fight ? ui::screen_action::push(std::move(fight)) : ui::screen_action::none();
         }});
    entries.push_back(
        {label(4), ship_part().ship_assets.has_value(), [this]() -> ui::screen_action {
             auto viewer = make_ship_view();
             return viewer ? ui::screen_action::push(std::move(viewer)) : ui::screen_action::none();
         }});
    // Not one of the original's menu entries: the fleet fight, named here.
    entries.push_back(
        {core::tr("campaign_screens.fleet_fight"),
         fights_part().hit_boxes && fights_part().fight_ready && ship_part().ship_assets &&
             fights_part().weapon_stats && first != hooks::no_species,
         [this, first]() -> ui::screen_action {
             auto fight = make_combat(first, 0);
             return fight ? ui::screen_action::push(std::move(fight)) : ui::screen_action::none();
         }});
    for (const int level : {2, 0}) {
        if (second == hooks::no_species)
            break;
        entries.push_back(
            {screens::species_name(strings_, second) + (level == 2 ? " FIGHT" : " FLEET"),
             fights_part().hit_boxes && ship_part().ship_assets && fights_part().flight_math &&
                 fights_part().weapon_stats,
             [this, level, second]() -> ui::screen_action {
                 auto fight = make_combat(second, level);
                 return fight ? ui::screen_action::push(std::move(fight))
                              : ui::screen_action::none();
             }});
    }
    auto menu = std::make_unique<screens::title_screen>("STARSPEED", std::move(entries), backdrop(),
                                                        title_scene());
    menu->set_name("development_title");
    return menu;
}

std::unique_ptr<ui::screen> campaign::make_intro() {
    if (intro_pictures_.empty())
        return nullptr;
    std::vector<std::shared_ptr<const content::image>> pictures;
    for (const auto& name : intro_pictures_) {
        auto picture = content_->picture(name);
        if (!picture)
            return nullptr;
        pictures.push_back(std::move(picture));
    }
    return std::make_unique<screens::intro_screen>(std::move(pictures));
}

namespace {
/// `scene` for the opening, which is put together in entries of `colours`: sprites in full colour
/// are in the entries nearest to them (it would show nothing of them otherwise).
std::shared_ptr<const formats::pan_file>
scene_in_entries(std::shared_ptr<const formats::pan_file> scene, const content::palette& colours) {
    const auto full = [](const content::image& sprite) {
        return sprite.format == content::pixel_format::rgba8;
    };
    if (!scene || std::ranges::none_of(scene->sprites, full))
        return scene;
    auto out = std::make_shared<formats::pan_file>(*scene);
    for (auto& sprite : out->sprites)
        if (full(sprite))
            sprite = screens::entries_nearest(sprite, colours, {});
    return out;
}
} // namespace

std::unique_ptr<ui::screen> campaign::make_opening() {
    if (!ship_part().ship_assets || !fights_part().flight_math)
        return nullptr;
    const auto models = content_->model_set("title");
    const auto logo = content_->picture("title.logo");
    if (!models || !logo || !logo->pal)
        return nullptr;
    screens::opening_parts a;
    a.models = models;
    a.trig = ship_part().ship_assets->trig;
    a.presentation = &presentation_service();
    a.math = fights_part().flight_math;
    a.star_tables = fights_part().star_tables;
    a.palette = *logo->pal;
    a.title_animation = scene_in_entries(content_->animation("title.scene"), a.palette);
    if (auto pan = content_->animation("bay"); pan && pan->background)
        a.bay_animation = std::move(pan);
    a.cockpit = load_cockpit();
    a.cockpit_view = fights_part().cockpit_view;
    const auto& inside = a.cockpit && a.cockpit->pal ? *a.cockpit->pal : a.palette;
    a.doors_animation = scene_in_entries(content_->animation("title.doors"), inside);
    a.credits_animation = scene_in_entries(content_->animation("title.credits"), inside);
    a.glow_shades = fights_part().glow_shades;
    a.blink_tables = fights_part().blink_tables;
    a.logo_picture = logo; // (the title is cut from it)
    const auto* const openings = opening_maker();
    if (!openings)
        return nullptr;
    auto made = openings->make(std::move(a), rng_, false);
    auto movie = std::move(made.screen);
    const auto left = std::move(made.left);
    // The credits follow, in the cockpit as the bay's doors open, unless the title was cut short.
    return std::make_unique<then_screen>(std::move(movie),
                                         [this, left]() -> std::unique_ptr<ui::screen> {
                                             if (left->title_skipped)
                                                 return nullptr;
                                             auto credits = make_credits();
                                             if (credits && left->key_waiting)
                                                 credits->leave_at_next_page();
                                             return credits;
                                         });
}

std::unique_ptr<screens::credits_screen> campaign::make_credits() {
    constexpr std::size_t credit_pages = 5;
    screens::cockpit_menu_screen::assets a;
    auto doors = load_bay_doors();
    if (word_pages_.size() < credit_pages || !doors || !menu_assets(a))
        return nullptr;
    std::vector<screens::credits_screen::page> pages;
    for (std::size_t i = 0; i < credit_pages; ++i) {
        const auto& words = word_pages_[i];
        if (words.size() < 2)
            return nullptr;
        pages.push_back({words[0], {words.begin() + 2, words.end()}});
    }
    // (The opening's colours are still on show: the doors take theirs, not the ship's.)
    if (fights_part().cockpit->pal)
        for (std::size_t i = 192; i < 256; ++i)
            a.palette.colors[i] = fights_part().cockpit->pal->colors[i];
    a.drawn_over = ui::entries_used(*doors);
    auto credits = std::make_unique<screens::credits_screen>(std::move(a), std::move(pages), rng_);
    std::shared_ptr<const content::image> doors_full = content_->picture(doors_picture_name_);
    if (doors_full && doors_full->format != content::pixel_format::rgba8)
        doors_full.reset();
    credits->open_with({std::move(doors),
                        std::move(doors_full),
                        {cues::engines_quiet, cues::bay_doors},
                        cues::bay_doors_open,
                        cues::stop});
    return credits;
}

std::shared_ptr<content::image> campaign::load_bay_doors() {
    if (doors_picture_name_.empty())
        return nullptr;
    const auto loaded = content_->picture(doors_picture_name_);
    if (!loaded)
        return nullptr;
    auto picture = std::make_shared<content::image>(*loaded);
    if (loaded->format == content::pixel_format::rgba8)
        if (const auto colours = content_->game_colours(); colours && *colours)
            *picture = screens::entries_nearest(*loaded, **colours,
                                                screens::changing_entries(cockpit_layout_in_use()));
    if (!data().front.own_door_colours) // (drawn in the colours on show)
        picture->pal.reset();
    return picture;
}

// The whole arrival: the docking movie, then the cockpit the ship leaves the bay into.
std::unique_ptr<ui::screen> campaign::make_arrival(entt::entity home,
                                                   std::optional<std::uint32_t> chance) {
    auto docking = make_docking(chance);
    if (!docking)
        return nullptr;
    return std::make_unique<then_screen>(
        std::move(docking), [this, home]() -> std::unique_ptr<ui::screen> {
            // (The ship is in the home's bay as the movie ends, and leaves it as the cockpit
            // comes.)
            const int at = system_number(home);
            publish(hooks::docked{at, "sys.bay", ""});
            leaving_bay_ = true;
            auto next = make_cockpit(home);
            if (!next)
                next = make_system_screen(home);
            if (next && events_ && !untold_ && events_->heard<hooks::undocked>())
                next->tell_when_shown(dock_told,
                                      [this, at] { publish(hooks::undocked{at, "sys.bay", ""}); });
            return next;
        });
}

// The ship's arrival at the home base: the movie's last stretch (no title) with the station and the
// ship flying in, the bay (refit.pan), and the doors of the cockpit sliding apart. It is the
// fights' (as the catalogue files the screen): a game without them has none, whatever ship, cockpit
// picture and models it gives, and its arrival at home is what an arrival elsewhere is.
std::unique_ptr<ui::screen> campaign::make_docking(std::optional<std::uint32_t> chance) {
    if (!has_subsystem(subsystem_names::fights) || !ship_part().ship_assets ||
        !fights_part().flight_math)
        return nullptr;
    const auto models = content_->model_set("title");
    const auto cockpit = load_cockpit();
    if (!models || !cockpit || !cockpit->pal)
        return nullptr;
    const auto* const openings = opening_maker();
    if (!openings)
        return nullptr;
    screens::opening_parts a;
    a.models = models;
    a.trig = ship_part().ship_assets->trig;
    a.presentation = &presentation_service();
    a.later_rounding = data().rules.fight.later_rounding;
    a.math = fights_part().flight_math;
    a.star_tables = fights_part().star_tables;
    // The colours: the ships' (the catalog's US3D) under the cockpit's own.
    a.palette = ship_part().ship_assets->palette;
    for (std::size_t i = 0; i < 192; ++i)
        a.palette.colors[i] = cockpit->pal->colors[i];
    if (auto pan = content_->animation("bay"); pan && pan->background)
        a.bay_animation = std::move(pan);
    a.cockpit = cockpit;
    a.cockpit_view = fights_part().cockpit_view;
    a.glow_shades = fights_part().glow_shades;
    a.blink_tables = fights_part().blink_tables;
    a.bay_sounds = true;
    // (A number of its own, if one is asked for: the caller's picture, apart from the game's
    // stream.)
    return openings->make(std::move(a), chance ? core::shared_rng(*chance) : rng_, true).screen;
}

} // namespace starspeed::games::common
