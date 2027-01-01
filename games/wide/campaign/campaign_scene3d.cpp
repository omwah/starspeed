// The campaign's 3D scenes: the screen of a scene a script plays, made from the game's models,
// layout and pictures, with the scene's set file read and its bodies made.
#include "core/words.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/hooks/scene3d_scripts.h"
#include "games/common/screens/control_skin_json.h"
#include "games/wide/campaign/wide_campaign.h"
#include "games/wide/pack/palette_pictures.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/screens/cockpit_layout_json.h"
#include "games/wide/screens/system_look.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <variant>

namespace starspeed::games::common {

namespace {

/// Whether a source of the cue plays until it is stopped.
bool cue_may_loop(const audio::cue_map& cues, std::string_view name) {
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

/// `text` in lower case.
std::string lower(std::string text) {
    std::ranges::transform(text, text.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return text;
}

} // namespace

core::result<screens::system_look>
wide_campaign_scenes::system_for_scene(campaign& game, const scene3d::system_record& system,
                                       std::optional<std::int64_t> trigger) {
    campaign* const self = &game;
    using at_kind = scene3d::system_record::at_kind;
    std::string name;
    const auto named_at = [self](entt::entity e) -> std::string {
        return e != entt::null && self->world_.valid(e) && self->world_.all_of<star_system_info>(e)
                   ? self->world_.get<star_system_info>(e).key()
                   : std::string();
    };
    switch (system.at) {
    case at_kind::name:
        for (const auto& cluster : self->data().clusters) {
            const auto found = self->content_->cluster(cluster.number);
            if (!found || !*found)
                continue;
            for (const auto& one : (**found).systems)
                if (name.empty() && lower(one.key()) == lower(system.name))
                    name = one.key();
        }
        if (name.empty())
            return core::fail(
                core::errc::not_found,
                core::tr("campaign_scene3d.no_cluster_game_has_system", {system.name}));
        break;
    case at_kind::place: {
        const auto found = self->content_->cluster(system.cluster);
        if (!found || !*found)
            return core::fail(
                core::errc::not_found,
                core::tr("campaign_scene3d.game_has_no_cluster", {std::to_string(system.cluster)}));
        if (static_cast<std::size_t>(system.index) >= (**found).systems.size())
            return core::fail(
                core::errc::not_found,
                core::tr("campaign_scene3d.cluster_has_systems_none_place",
                         {std::to_string(system.cluster), std::to_string((**found).systems.size()),
                          std::to_string(system.index)}));
        name = (**found).systems[static_cast<std::size_t>(system.index)].key();
        break;
    }
    case at_kind::here:
        if (self->scene3d_stand_in_) {
            name = self->system_key_of(*self->scene3d_stand_in_).value_or(std::string());
            if (!name.empty())
                break;
        }
        for (const auto p : self->world_.view<player_tag, location>())
            name = named_at(self->world_.get<location>(p).system);
        if (name.empty())
            return core::fail(core::errc::not_found,
                              core::tr("campaign_scene3d.here_system_ship_none_no"));
        break;
    case at_kind::bound:
        if (self->scene3d_stand_in_) {
            name = self->system_key_of(*self->scene3d_stand_in_).value_or(std::string());
            if (!name.empty())
                break;
        }
        if (!self->world_.view<player_tag>().empty())
            name = named_at(self->travelling().journey().to);
        if (name.empty())
            return core::fail(core::errc::not_found,
                              core::tr("campaign_scene3d.bound_system_ships_journey_bound"));
        break;
    case at_kind::trigger: {
        if (!trigger)
            return core::fail(core::errc::not_found,
                              core::tr("campaign_scene3d.trigger_system_scene_played_arguments"));
        const auto found = *trigger >= 0 && *trigger <= 2147483647
                               ? self->system_key_of(static_cast<int>(*trigger))
                               : std::nullopt;
        if (!found)
            return core::fail(core::errc::not_found,
                              core::tr("campaign_scene3d.scene_played_system_arguments_system",
                                       {std::to_string(*trigger)}));
        name = *found;
        break;
    }
    }
    return self->system_look_of(name, system.turned, system.moved);
}

bool wide_campaign_scenes::scene_model_found(const campaign& game, std::string_view model) {
    const campaign* const self = &game;
    const auto colon = model.find(':');
    if (colon == std::string_view::npos)
        return false;
    // (Found as a scene's bodies find theirs.)
    scene3d::model_table table(scene3d::model_table::source{
        [self](std::string_view set_name) -> std::shared_ptr<const formats::model_catalog> {
            return self->content_->has_models(set_name) ? self->content_->model_set(set_name)
                                                        : nullptr;
        },
        [self](std::string_view set_name) { return self->content_->mesh_names(set_name); },
        [self](std::string_view set_name) { return self->content_->model_set_fault(set_name); }});
    return table.find(model.substr(0, colon), model.substr(colon + 1)).has_value();
}

std::unique_ptr<ui::screen> wide_campaign_scenes::scene3d_screen_of(
    campaign& game, std::shared_ptr<scene3d::scene_script> script, std::string& why) {
    campaign* const self = &game;
    const std::string& name = script->name();
    if (self->data().fight_world.world != combat::fight_world::kind::wide) {
        why = core::tr("campaign_scene3d.3d_scenes_played_wide_world");
        return nullptr;
    }
    const auto& ship = self->ship_part().ship_assets;
    if (!ship || !ship->trig || !self->fights_part().flight_math ||
        !self->fights_part().hit_boxes) {
        why = core::tr("campaign_scene3d.game_has_not_what_3d");
        return nullptr;
    }
    // The set file, where the scene has one.
    scene3d::set_record set;
    if (const auto& named = script->options().set) {
        const std::string path = scene3d::set_path(*named);
        const auto bytes = self->files().read(path);
        if (!bytes) {
            why = core::tr("campaign_scene3d.3d_scene_has_no_set", {name, path});
            return nullptr;
        }
        auto read = scene3d::read_set(
            std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), path,
            self->content_->colour_names());
        if (!read) {
            why = read.error().message;
            return nullptr;
        }
        set = std::move(*read);
    }
    // The models: any set of the game's, each given a place in the painter's table as it is named.
    auto models = std::make_shared<scene3d::model_table>(scene3d::model_table::source{
        [self](std::string_view set_name) -> std::shared_ptr<const formats::model_catalog> {
            return self->content_->has_models(set_name) ? self->content_->model_set(set_name)
                                                        : nullptr;
        },
        [self](std::string_view set_name) { return self->content_->mesh_names(set_name); },
        [self](std::string_view set_name) { return self->content_->model_set_fault(set_name); },
        [self](std::string_view set_name, std::string_view mesh) {
            return self->content_->moves_of_model(set_name, mesh);
        }});
    scene3d::director_setup setup;
    setup.env.math = self->fights_part().flight_math.get();
    setup.env.trig = ship->trig.get();
    setup.env.boxes = self->fights_part().hit_boxes.get();
    setup.ticks_per_second = std::max(1, self->cinematic_choice_->ticks_per_second);
    setup.seed = script->options().seed ^ set.seed;
    setup.models = models->finder();
    setup.moves = [models](std::string_view set_name, std::string_view mesh) {
        return models->moves(set_name, mesh);
    };
    setup.space =
        set.space ? *set.space : self->cockpit_layout_in_use().space; // (as the screen's below)
    setup.cue_loops = [self](std::string_view cue) { return cue_may_loop(self->data().cues, cue); };
    // The hulls cameras are kept out of: the boxes of the ship's own models for its set, and a
    // species' for its fleet's sets where the body is of that species (others: spheres).
    setup.hulls = [boxes = self->fights_part().hit_boxes, self](const scene3d::body_record& body,
                                                                const scene3d::found_model& model) {
        const auto object = static_cast<std::uint16_t>(model.model & 0x7F);
        if (body.set == "ships")
            return boxes->boxes_for(object, 0);
        if (body.set.starts_with("fleet."))
            if (const auto species = self->data().species_of(body.owner);
                species != hooks::no_species)
                return boxes->boxes_for(static_cast<std::uint16_t>(0x100 | object), species);
        return std::vector<combat::hit_box>{};
    };
    // The views of layouts/cinematic.json, for the cameras made from one.
    setup.cinematic = [views = std::make_shared<const std::optional<screens::cinematic_layout>>(
                           self->content_->cinematic_layout())](
                          std::string_view id) -> const screens::cinematic_view* {
        return *views ? (*views)->find(id) : nullptr;
    };
    // The cockpits: the game's own, or one of layouts/cockpits/ with its picture.
    const auto panel_of =
        [self, cockpits_of = scene3d::set_path(script->options().set.value_or(name))](
            const scene3d::cockpit_record& c) -> core::result<screens::cockpit_panel::assets> {
        screens::cockpit_panel::assets a;
        const auto game_layout = self->cockpit_layout_in_use();
        if (c.layout == scene3d::cockpit_record::layout_kind::ship) {
            if (!self->fights_part().cockpit)
                self->fights_part().cockpit = self->load_cockpit();
            if (!self->fights_part().cockpit)
                return core::fail(core::errc::not_found,
                                  core::tr("campaign_scene3d.layout_ship_games_cockpit_game"));
            a.picture = self->fights_part().cockpit;
            a.view = self->fights_part().cockpit_view;
            a.layout = game_layout;
            a.dial_sheets = self->dial_sheets_in_use();
            a.glow_pictures = self->glow_pictures_of(a.layout);
            a.lights = self->fights_part().lights;
            for (std::size_t i = 0; i < a.glow_shades.size(); ++i)
                a.glow_shades[i] = static_cast<std::uint16_t>(self->fights_part().glow_shades[i]);
            a.blink_tables = self->fights_part().blink_tables;
            return a;
        }
        const std::string path = "layouts/cockpits/" + c.layout_name + ".json";
        const auto bytes = self->files().read(path);
        if (!bytes)
            return core::fail(core::errc::not_found,
                              core::tr("campaign_scene3d.game_has_no", {path}));
        auto layout = screens::read_cockpit_layout(
            std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), path,
            {self->content_->colour_names(),
             [self](int own) { return self->content_->fight_entry(own); }});
        if (!layout)
            return std::unexpected(layout.error());
        layout->own = self->content_->fight_colours();
        if (layout->space.width != game_layout.space.width ||
            layout->space.height != game_layout.space.height)
            return core::fail(core::errc::invalid,
                              core::tr("campaign_scene3d.laid_out_space_scenes_picture",
                                       {path, std::to_string(layout->space.width),
                                        std::to_string(layout->space.height),
                                        std::to_string(game_layout.space.width),
                                        std::to_string(game_layout.space.height)}));
        if (!c.picture.empty()) {
            auto [picture, full] =
                self->laid_picture_of(c.picture, layout->space, screens::changing_entries(*layout));
            if (!picture)
                return core::fail(
                    core::errc::not_found,
                    core::tr("campaign_scene3d.game_has_no_picture_pictures", {c.picture}));
            if (!screens::cockpit_panel::fits(*picture, *layout))
                return core::fail(
                    core::errc::invalid,
                    core::tr("campaign_scene3d.pictures_png_not_size_space", {c.picture, path}));
            a.picture = std::move(picture);
            if (full)
                a.view = std::make_shared<screens::cockpit_picture>(std::move(full), true);
        }
        for (int i = 0; i < layout->dial_count; ++i)
            a.dial_sheets.push_back(self->content_->picture(
                std::string(layout->dials[static_cast<std::size_t>(i)].sheet_name())));
        a.glow_pictures = self->glow_pictures_of(*layout);
        a.blink_tables = self->fights_part().blink_tables;
        a.layout = std::move(*layout);
        return a;
    };
    setup.look_of_cockpit =
        [self, panel_of](const scene3d::cockpit_record& c) -> core::result<scene3d::cockpit_look> {
        scene3d::cockpit_look look;
        if (c.layout == scene3d::cockpit_record::layout_kind::craft) {
            // (A craft is looked out of from its middle, over its own panel or the missile's.)
            const auto layout = self->cockpit_layout_in_use();
            const auto whole = [&](const std::shared_ptr<const content::image>& picture) {
                return picture && (picture->format == content::pixel_format::rgba8 ||
                                   (picture->width == layout.space.width &&
                                    picture->height == layout.space.height));
            };
            if (const auto* own = layout.craft_of(c.craft);
                c.craft >= 0 && own && !own->panel.empty() &&
                whole(self->content_->picture(own->panel)))
                return look;
            self->load_missile_panel();
            if (!whole(self->fights_part().missile_panel))
                return core::fail(
                    core::errc::not_found,
                    core::tr("campaign_scene3d.layout_craft_crafts_panel_game",
                             {(c.craft >= 0 ? core::tr("campaign_scene3d.nor_panel_own_craft",
                                                       {std::to_string(c.craft)})
                                            : std::string())}));
            return look;
        }
        if (c.layout == scene3d::cockpit_record::layout_kind::none) {
            const auto eye = self->cockpit_layout_in_use().eye;
            look.eye = {eye.x, eye.y, eye.z};
            return look;
        }
        const auto art = panel_of(c);
        if (!art)
            return std::unexpected(art.error());
        const auto& l = art->layout;
        look.eye = {l.eye.x, l.eye.y, l.eye.z};
        if (c.window >= 0) {
            if (c.window >= l.window_count)
                return core::fail(
                    core::errc::invalid,
                    core::tr("campaign_scene3d.window_no_window_layout_which",
                             {std::to_string(c.window), std::to_string(l.window_count)}));
            const auto& w = l.windows[static_cast<std::size_t>(c.window)];
            combat::wide::view_window window;
            window.offset = {w.x, w.y, w.z};
            window.yaw = static_cast<std::uint16_t>(w.yaw);
            window.pitch = static_cast<std::uint16_t>(w.pitch);
            look.window = window;
        }
        return look;
    };
    // The star system a set or the script names: as a flight there shows it.
    setup.system = [self, trigger = script->trigger_system()](
                       const scene3d::system_record& system) -> core::result<screens::system_look> {
        // (Arguments whose 'system' is not a whole number: refused where the set asks for it.)
        if (!trigger)
            return system.at == scene3d::system_record::at_kind::trigger
                       ? core::result<screens::system_look>(std::unexpected(trigger.error()))
                       : system_for_scene(*self, system, std::nullopt);
        return system_for_scene(*self, system, *trigger);
    };
    setup.warn = [name](const std::string& words) {
        std::fprintf(stderr, "3D scene '%s': %s\n", name.c_str(), words.c_str());
    };
    setup.scenery_bodies = self->data().fight_world.scenery_bodies;
    setup.sky_bodies = self->data().fight_world.sky_bodies;
    // The effects of blows and blasts: the fights' numbers at the game's pace (a blast's life),
    // the pack's effects, the sound of a fight's blast, the ship's glows.
    {
        auto numbers = self->data().fight_numbers;
        auto world = self->data().fight_world;
        auto shape = self->data().fight_shape;
        combat::apply_pace(numbers, world, shape);
        setup.env.numbers = numbers;
        setup.effects = std::make_shared<const combat::fight_effects>(self->data().fight_effects);
        if (const auto* blast = self->data().cues.by_number(9))
            setup.blast_cue = blast->name;
        if (const auto& views = self->content_->cinematic_layout()) {
            setup.glows = views->glows;
            setup.burn_glow = views->burn_glow;
        }
    }
    if (auto lighting = self->content_->lighting()) {
        setup.looks = std::move(lighting->looks);
        setup.particles = std::move(lighting->effects);
        setup.emitters = std::move(lighting->emitters);
    }
    setup.log = static_cast<bool>(self->scene3d_log_);
    // The words and choice boxes: the pack's, each font they and the set's name one of the game's.
    if (const auto* boxes = self->content_->boxes())
        setup.boxes = *boxes;
    // (Each font read once a scene: the first of those kept under its name.)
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
    if (const auto* names = self->content_->colour_names())
        setup.colour_names = std::make_shared<const ui::colour_names>(*names);
    setup.has_font = [font_of](std::string_view font) { return font_of(font) != nullptr; };
    auto scene = std::make_unique<scene3d::director>(std::move(setup));
    if (auto taken = scene->take_set(set); !taken) {
        why =
            scene3d::set_path(script->options().set.value_or(name)) + ": " + taken.error().message;
        return nullptr;
    }
    scene3d::screen::assets a;
    a.scene = std::move(scene);
    a.script = script;
    a.models = std::move(models);
    if (auto layout = self->content_->cockpit_layout())
        a.layout = std::move(*layout);
    else
        a.layout = screens::original_cockpit_layout();
    a.space = set.space ? *set.space : a.layout.space;
    a.presentation = &self->presentation_service();
    a.menu_scheme = self->menu_scheme();
    a.trig = ship->trig;
    a.antialias = self->antialias_;
    a.lights = self->lights_;
    a.lighting = self->content_->lighting();
    if (a.lighting && set.light)
        set.light->over(*a.lighting);
    if (auto views = self->content_->cinematic_layout()) {
        a.views = std::make_shared<const screens::cinematic_layout>(std::move(*views));
        a.camera_choice = self->cinematic_choice_;
    }
    // The bodies' colours: the ships', with the fleet of the scene's species over its top block.
    content::palette colours = ship->palette;
    if (!set.palette_species.empty()) {
        const auto species = self->data().species_of(set.palette_species);
        if (species == hooks::no_species) {
            why = core::tr("campaign_scene3d.palette_species_names_which_no",
                           {scene3d::set_path(*script->options().set), set.palette_species});
            return nullptr;
        }
        if (const auto fleet = self->load_fleet(species, 3))
            for (std::size_t i = 192; i < 240; ++i)
                colours.colors[i] = fleet->palette.colors[i];
    }
    a.palette = colours;
    // (Each is read once: the scene asks for those it lays over the view at every drawing.)
    a.picture = screens::once_each(
        [self](std::string_view picture) { return self->content_->picture(picture); });
    const bool in_game = self->mod_variables() != nullptr;
    a.began = [self, name, in_game] {
        // (Seen once it begins, and kept with the game: a scene played once a game is not asked
        // for again.)
        if (in_game)
            if (auto* const vars = self->mod_variables())
                (*vars)["scene3d." + name + ".seen"] = 1;
        self->publish(hooks::scene3d_started{name});
    };
    a.ended = [self, name](bool skipped) { self->publish(hooks::scene3d_ended{name, skipped}); };
    a.chose = [self, name](const std::string& choice, int answer) {
        self->publish(hooks::scene3d_choice{name, choice, answer});
    };
    a.font = font_of;
    a.answers = self->scene3d_answers_;
    a.log = self->scene3d_log_;
    a.done = self->scene3d_done_;
    a.cockpit.panel = panel_of;
    a.cockpit.ship = [self](bool new_ship) -> std::shared_ptr<const combat::ship_model> {
        const auto& holder = new_ship ? self->ships().escape_model() : self->ships().player_model();
        return std::shared_ptr<const combat::ship_model>(holder->clone());
    };
    if (!self->fights_part().bracket)
        self->fights_part().bracket = self->load_bracket();
    a.cockpit.bracket = self->fights_part().bracket;
    a.cockpit.radar = self->fights_part().radar_tables;
    a.cockpit.pace_percent = self->data().fight_world.pace_percent;
    a.effects.sprites = self->blow_art_for(self->data().fight_effects);
    a.effects.shield_box = self->fights_part().shield_box;
    a.effects.blows = self->data().fight_world.hit_effects != 0;
    a.effects.blows_on = self->hit_effects_;
    a.effects.shake_most = self->data().fight_world.shake_most;
    a.cockpit.math = self->fights_part().flight_math;
    // The craft's panels (a picture not the size of the cockpit's space is not used).
    {
        const auto layout = self->cockpit_layout_in_use();
        const auto fits = [&](std::shared_ptr<const content::image> picture) {
            return picture && (picture->format == content::pixel_format::rgba8 ||
                               (picture->width == layout.space.width &&
                                picture->height == layout.space.height))
                       ? picture
                       : nullptr;
        };
        self->load_missile_panel();
        a.cockpit.missile_panel = fits(self->fights_part().missile_panel);
        a.cockpit.missile_view = self->fights_part().missile_view;
        for (const auto& craft : layout.crafts) {
            scene3d::screen::assets::cockpit_art::craft_pictures art;
            if (!craft.panel.empty()) {
                auto laid = self->laid_picture_of(craft.panel, layout.space,
                                                  screens::changing_entries(layout));
                art.panel = fits(std::move(laid.entries));
                if (laid.full)
                    art.view =
                        std::make_shared<screens::cockpit_picture>(std::move(laid.full), true);
            }
            if (!craft.frame.empty())
                art.frame = fits(self->craft_frame_of(craft.frame, layout));
            a.cockpit.crafts.push_back(std::move(art));
        }
        if (!self->fights_part().cockpit)
            self->fights_part().cockpit = self->load_cockpit();
        if (self->fights_part().cockpit && self->fights_part().cockpit->pal)
            a.cockpit.colours = *self->fights_part().cockpit->pal;
        a.cockpit.gauge_bars = self->ship_part().gauge_bars;
    }
    return std::make_unique<scene3d::screen>(std::move(a));
}

} // namespace starspeed::games::common
