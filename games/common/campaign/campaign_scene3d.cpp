// The campaign's 3D scenes: the screen of a scene a script plays, made from the game's models,
// layout and pictures, with the scene's set file read and its bodies made.
#include "games/common/campaign/game_internal.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/hooks/scene3d_scripts.h"
#include "games/common/scene3d/scene3d_screen.h"
#include "games/common/scene3d/scene3d_set.h"
#include "games/common/screens/cockpit_layout_json.h"
#include "games/common/screens/system_look.h"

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

std::optional<std::string> campaign::system_name_of(int index) {
    if (index < 0)
        return std::nullopt;
    // (The game's own systems, or, with none begun, those of the cluster it would begin in.)
    const auto systems = systems_in_file_order(world_);
    if (!systems.empty()) {
        if (static_cast<std::size_t>(index) >= systems.size())
            return std::nullopt;
        return world_.get<star_system_info>(systems[static_cast<std::size_t>(index)]).name;
    }
    const auto found = content_->cluster(current_cluster_);
    if (!found || !*found || static_cast<std::size_t>(index) >= (**found).systems.size())
        return std::nullopt;
    return (**found).systems[static_cast<std::size_t>(index)].name;
}

std::optional<bool> campaign::system_visited_of(int index) {
    const auto systems = systems_in_file_order(world_);
    if (index < 0 || static_cast<std::size_t>(index) >= systems.size())
        return std::nullopt;
    // (The byte the conversations' `system.<n>.visited` reads and writes.)
    return world_.get<star_system_info>(systems[static_cast<std::size_t>(index)]).trailer[1] != 0;
}

std::optional<int> campaign::ship_system_index() {
    const auto systems = systems_in_file_order(world_);
    for (const auto p : world_.view<player_tag, location>()) {
        const auto at = world_.get<location>(p).system;
        for (std::size_t i = 0; i < systems.size(); ++i)
            if (systems[i] == at)
                return static_cast<int>(i);
        return -1;
    }
    return std::nullopt;
}

core::result<screens::system_look> campaign::system_for_scene(const scene3d::system_record& system,
                                                              std::optional<std::int64_t> trigger) {
    using at_kind = scene3d::system_record::at_kind;
    std::string name;
    const auto named_at = [this](entt::entity e) -> std::string {
        return e != entt::null && world_.valid(e) && world_.all_of<star_system_info>(e)
                   ? world_.get<star_system_info>(e).name
                   : std::string();
    };
    switch (system.at) {
    case at_kind::name:
        for (const auto& cluster : data().clusters) {
            const auto found = content_->cluster(cluster.number);
            if (!found || !*found)
                continue;
            for (const auto& one : (**found).systems)
                if (name.empty() && lower(one.name) == lower(system.name))
                    name = one.name;
        }
        if (name.empty())
            return core::fail(core::errc::not_found,
                              "no cluster of the game has a system called \"" + system.name + "\"");
        break;
    case at_kind::place: {
        const auto found = content_->cluster(system.cluster);
        if (!found || !*found)
            return core::fail(core::errc::not_found,
                              "the game has no cluster " + std::to_string(system.cluster));
        if (static_cast<std::size_t>(system.index) >= (**found).systems.size())
            return core::fail(core::errc::not_found,
                              "cluster " + std::to_string(system.cluster) + " has " +
                                  std::to_string((**found).systems.size()) +
                                  " systems, and none at the place " +
                                  std::to_string(system.index) + " (from 0)");
        name = (**found).systems[static_cast<std::size_t>(system.index)].name;
        break;
    }
    case at_kind::here:
        if (scene3d_stand_in_) {
            name = system_name_of(*scene3d_stand_in_).value_or(std::string());
            if (!name.empty())
                break;
        }
        for (const auto p : world_.view<player_tag, location>())
            name = named_at(world_.get<location>(p).system);
        if (name.empty())
            return core::fail(core::errc::not_found,
                              "'here' is the system the ship is at, and it is at none (or no "
                              "game is being played)");
        break;
    case at_kind::bound:
        if (scene3d_stand_in_) {
            name = system_name_of(*scene3d_stand_in_).value_or(std::string());
            if (!name.empty())
                break;
        }
        if (!world_.view<player_tag>().empty())
            name = named_at(travelling().journey().to);
        if (name.empty())
            return core::fail(core::errc::not_found,
                              "'bound' is the system the ship's journey is bound for, and it is "
                              "bound for none (or no game is being played)");
        break;
    case at_kind::trigger: {
        if (!trigger)
            return core::fail(core::errc::not_found,
                              "'trigger' is the system the scene was played for, its arguments' "
                              "'system', and it was played with none");
        const auto found = *trigger >= 0 && *trigger <= 2147483647
                               ? system_name_of(static_cast<int>(*trigger))
                               : std::nullopt;
        if (!found)
            return core::fail(core::errc::not_found,
                              "the scene was played for the system " + std::to_string(*trigger) +
                                  " (its arguments' 'system'), and the cluster has no system at "
                                  "that place");
        name = *found;
        break;
    }
    }
    return system_look_of(name, system.turned);
}

const hooks::scene3d_scripts* campaign::scene3d_scripts() const {
    return services_ && services_->has<hooks::scene3d_scripts>()
               ? &*ext::service_ref<hooks::scene3d_scripts>(*services_)
               : nullptr;
}

bool campaign::has_scene_model(std::string_view model) const {
    const auto colon = model.find(':');
    if (colon == std::string_view::npos)
        return false;
    // (Found as a scene's bodies find theirs.)
    scene3d::model_table table(scene3d::model_table::source{
        [this](std::string_view set_name) -> std::shared_ptr<const formats::model_catalog> {
            return content_->has_models(set_name) ? content_->model_set(set_name) : nullptr;
        },
        [this](std::string_view set_name) { return content_->mesh_names(set_name); }});
    return table.find(model.substr(0, colon), model.substr(colon + 1)).has_value();
}

std::unique_ptr<ui::screen> campaign::make_scene3d(std::string_view name,
                                                   const std::string& arguments,
                                                   std::string& why) {
    if (!services_ || !services_->has<hooks::scene3d_scripts>()) {
        why = "this program runs no scripts, and so no 3D scenes";
        return nullptr;
    }
    auto script = ext::service_ref<hooks::scene3d_scripts>(*services_)->play(name, arguments, why);
    if (!script)
        return nullptr;
    return make_scene3d(std::move(script), why);
}

std::unique_ptr<ui::screen> campaign::make_scene3d(std::shared_ptr<scene3d::scene_script> script,
                                                   std::string& why) {
    const std::string& name = script->name();
    if (data().fight_world.world != combat::fight_world::kind::wide) {
        why = "3D scenes are played in the wide world, and the game's fights are not "
              "(rules/fight_world.json)";
        return nullptr;
    }
    const auto& ship = ship_part().ship_assets;
    if (!ship || !ship->trig || !fights_part().flight_math || !fights_part().hit_boxes) {
        why = "the game has not what a 3D scene is drawn with (its ships' models and the fights' "
              "tables)";
        return nullptr;
    }
    // The set file, where the scene has one.
    scene3d::set_record set;
    if (const auto& named = script->options().set) {
        const std::string path = scene3d::set_path(*named);
        const auto bytes = files().read(path);
        if (!bytes) {
            why = "the 3D scene '" + name + "' has no set file " + path +
                  " (a scene without one says set = false)";
            return nullptr;
        }
        auto read = scene3d::read_set(std::string_view(reinterpret_cast<const char*>(bytes->data()),
                                                       bytes->size()),
                                      path);
        if (!read) {
            why = read.error().message;
            return nullptr;
        }
        set = std::move(*read);
    }
    // The models: any set of the game's, each given a place in the painter's table as it is named.
    auto models = std::make_shared<scene3d::model_table>(scene3d::model_table::source{
        [this](std::string_view set_name) -> std::shared_ptr<const formats::model_catalog> {
            return content_->has_models(set_name) ? content_->model_set(set_name) : nullptr;
        },
        [this](std::string_view set_name) { return content_->mesh_names(set_name); }});
    scene3d::director_setup setup;
    setup.env.math = fights_part().flight_math.get();
    setup.env.trig = ship->trig.get();
    setup.env.boxes = fights_part().hit_boxes.get();
    setup.ticks_per_second = std::max(1, cinematic_choice_->ticks_per_second);
    setup.seed = script->options().seed ^ set.seed;
    setup.models = models->finder();
    setup.space = set.space ? *set.space : cockpit_layout_in_use().space; // (as the screen's below)
    setup.cue_loops = [this](std::string_view cue) { return cue_may_loop(data().cues, cue); };
    // The hulls cameras are kept out of: the boxes of the ship's own models for its set, and a
    // species' for its fleet's sets where the body is of that species (others: spheres).
    setup.hulls = [boxes = fights_part().hit_boxes, this](const scene3d::body_record& body,
                                                          const scene3d::found_model& model) {
        const auto object = static_cast<std::uint16_t>(model.model & 0x7F);
        if (body.set == "ships")
            return boxes->boxes_for(object, 0);
        if (body.set.starts_with("fleet."))
            if (const auto species = data().species_of(body.owner); species != hooks::no_species)
                return boxes->boxes_for(static_cast<std::uint16_t>(0x100 | object), species);
        return std::vector<combat::hit_box>{};
    };
    // The views of layouts/cinematic.json, for the cameras made from one.
    setup.cinematic =
        [views = std::make_shared<const std::optional<screens::cinematic_layout>>(
             content_->cinematic_layout())](std::string_view id) -> const screens::cinematic_view* {
        return *views ? (*views)->find(id) : nullptr;
    };
    // The cockpits: the game's own, or one of layouts/cockpits/ with its picture.
    const auto panel_of =
        [this](const scene3d::cockpit_record& c) -> core::result<screens::cockpit_panel::assets> {
        screens::cockpit_panel::assets a;
        const auto game_layout = cockpit_layout_in_use();
        if (c.layout == scene3d::cockpit_record::layout_kind::ship) {
            if (!fights_part().cockpit)
                fights_part().cockpit = load_cockpit();
            if (!fights_part().cockpit)
                return core::fail(core::errc::not_found,
                                  "'layout' \"ship\" is the game's cockpit, and the game has "
                                  "no cockpit picture");
            a.picture = fights_part().cockpit;
            a.layout = game_layout;
            a.dial_sheets = dial_sheets_in_use();
            a.lights = fights_part().lights;
            for (std::size_t i = 0; i < a.glow_shades.size(); ++i)
                a.glow_shades[i] = static_cast<std::uint16_t>(fights_part().glow_shades[i]);
            a.blink_tables = fights_part().blink_tables;
            return a;
        }
        const std::string path = "layouts/cockpits/" + c.layout_name + ".json";
        const auto bytes = files().read(path);
        if (!bytes)
            return core::fail(core::errc::not_found, "the game has no " + path);
        auto layout = screens::read_cockpit_layout(
            std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), path);
        if (!layout)
            return std::unexpected(layout.error());
        if (layout->space.width != game_layout.space.width ||
            layout->space.height != game_layout.space.height)
            return core::fail(core::errc::invalid,
                              path + " is laid out in a space of " +
                                  std::to_string(layout->space.width) + " by " +
                                  std::to_string(layout->space.height) +
                                  ", and the scene's picture is the game's cockpit's, " +
                                  std::to_string(game_layout.space.width) + " by " +
                                  std::to_string(game_layout.space.height));
        if (!c.picture.empty()) {
            auto picture = content_->picture(c.picture);
            if (!picture)
                return core::fail(core::errc::not_found,
                                  "the game has no picture pictures/" + c.picture + ".png");
            if (!screens::cockpit_panel::fits(*picture, *layout))
                return core::fail(core::errc::invalid, "pictures/" + c.picture +
                                                           ".png is not the size of the space of " +
                                                           path);
            a.picture = std::move(picture);
        }
        for (int i = 0; i < layout->dial_count; ++i)
            a.dial_sheets.push_back(content_->picture(
                std::string(layout->dials[static_cast<std::size_t>(i)].sheet_name())));
        a.blink_tables = fights_part().blink_tables;
        a.layout = std::move(*layout);
        return a;
    };
    setup.look_of_cockpit =
        [this, panel_of](const scene3d::cockpit_record& c) -> core::result<scene3d::cockpit_look> {
        scene3d::cockpit_look look;
        if (c.layout == scene3d::cockpit_record::layout_kind::craft) {
            // (A craft is looked out of from its middle, over its own panel or the missile's.)
            const auto layout = cockpit_layout_in_use();
            const auto whole = [&](const std::shared_ptr<const content::image>& picture) {
                return picture && picture->width == layout.space.width &&
                       picture->height == layout.space.height;
            };
            if (const auto* own = layout.craft_of(c.craft);
                c.craft >= 0 && own && !own->panel.empty() &&
                whole(content_->picture(own->panel)))
                return look;
            if (!fights_part().missile_panel && !fights_part().bracket_picture_name.empty())
                fights_part().missile_panel = content_->picture(fights_part().bracket_picture_name);
            if (!whole(fights_part().missile_panel))
                return core::fail(core::errc::not_found,
                                  "'layout' \"craft\" is a craft's panel, and the game has no "
                                  "missile's panel the size of its cockpit's space" +
                                      (c.craft >= 0 ? " nor a panel of its own for craft " +
                                                          std::to_string(c.craft)
                                                    : std::string()));
            return look;
        }
        if (c.layout == scene3d::cockpit_record::layout_kind::none) {
            const auto eye = cockpit_layout_in_use().eye;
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
                return core::fail(core::errc::invalid,
                                  "'window' " + std::to_string(c.window) +
                                      " is no window of its layout, which has " +
                                      std::to_string(l.window_count));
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
    setup.system = [this, trigger = script->trigger_system()](
                       const scene3d::system_record& system) -> core::result<screens::system_look> {
        // (Arguments whose 'system' is not a whole number: refused where the set asks for it.)
        if (!trigger)
            return system.at == scene3d::system_record::at_kind::trigger
                       ? core::result<screens::system_look>(std::unexpected(trigger.error()))
                       : system_for_scene(system, std::nullopt);
        return system_for_scene(system, *trigger);
    };
    setup.warn = [name](const std::string& words) {
        std::fprintf(stderr, "3D scene '%s': %s\n", name.c_str(), words.c_str());
    };
    setup.scenery_bodies = data().fight_world.scenery_bodies;
    setup.sky_bodies = data().fight_world.sky_bodies;
    // The effects of blows and blasts: the fights' numbers at the game's pace (a blast's life),
    // the pack's effects, the sound of a fight's blast, the ship's glows.
    {
        auto numbers = data().fight_numbers;
        auto world = data().fight_world;
        auto shape = data().fight_shape;
        combat::apply_pace(numbers, world, shape);
        setup.env.numbers = numbers;
        setup.effects = std::make_shared<const combat::fight_effects>(data().fight_effects);
        if (const auto* blast = data().cues.by_number(9))
            setup.blast_cue = blast->name;
        if (const auto& views = content_->cinematic_layout()) {
            setup.glows = views->glows;
            setup.burn_glow = views->burn_glow;
        }
    }
    setup.log = static_cast<bool>(scene3d_log_);
    // The words and choice boxes: the pack's, each font they and the set's name one of the game's.
    if (const auto* boxes = content_->boxes())
        setup.boxes = *boxes;
    // (Each font read once a scene: the first of those kept under its name.)
    const auto font_of =
        [this, read = std::make_shared<
                   std::map<std::string, std::shared_ptr<const content::font>, std::less<>>>()](
            std::string_view font) -> std::shared_ptr<const content::font> {
        if (const auto at = read->find(font); at != read->end())
            return at->second;
        std::shared_ptr<const content::font> found;
        if (auto fonts = content_->fonts(font); fonts && !fonts->empty())
            found = std::make_shared<const content::font>(std::move(fonts->front()));
        read->emplace(std::string(font), found);
        return found;
    };
    setup.has_font = [font_of](std::string_view font) { return font_of(font) != nullptr; };
    auto scene = std::make_unique<scene3d::director>(std::move(setup));
    if (auto taken = scene->take_set(set); !taken) {
        why = scene3d::set_path(script->options().set.value_or(name)) + ": " +
              taken.error().message;
        return nullptr;
    }
    scene3d::screen::assets a;
    a.scene = std::move(scene);
    a.script = script;
    a.models = std::move(models);
    if (auto layout = content_->cockpit_layout())
        a.layout = std::move(*layout);
    else
        a.layout = screens::original_cockpit_layout();
    a.space = set.space ? *set.space : a.layout.space;
    a.presentation = &presentation_service();
    a.trig = ship->trig;
    // The bodies' colours: the ships', with the fleet of the scene's species over its top block.
    content::palette colours = ship->palette;
    if (!set.palette_species.empty()) {
        const auto species = data().species_of(set.palette_species);
        if (species == hooks::no_species) {
            why = scene3d::set_path(*script->options().set) + ": 'palette_species' names \"" +
                  set.palette_species + "\", which is no species of the game";
            return nullptr;
        }
        if (const auto fleet = load_fleet(species, 3))
            for (std::size_t i = 192; i < 240; ++i)
                colours.colors[i] = fleet->palette.colors[i];
    }
    a.palette = colours;
    a.picture = [this](std::string_view picture) { return content_->picture(picture); };
    const bool in_game = mod_variables() != nullptr;
    a.began = [this, name, in_game] {
        // (Seen once it begins, and kept with the game: a scene played once a game is not asked
        // for again.)
        if (in_game)
            if (auto* const vars = mod_variables())
                (*vars)["scene3d." + name + ".seen"] = 1;
        publish(hooks::scene3d_started{name});
    };
    a.ended = [this, name](bool skipped) { publish(hooks::scene3d_ended{name, skipped}); };
    a.chose = [this, name](const std::string& choice, int answer) {
        publish(hooks::scene3d_choice{name, choice, answer});
    };
    a.font = font_of;
    a.answers = scene3d_answers_;
    a.log = scene3d_log_;
    a.done = scene3d_done_;
    a.cockpit.panel = panel_of;
    a.cockpit.ship = [this](bool new_ship) -> std::shared_ptr<const combat::ship_model> {
        const auto& holder = new_ship ? ships().escape_model() : ships().player_model();
        return std::shared_ptr<const combat::ship_model>(holder->clone());
    };
    if (!fights_part().bracket)
        fights_part().bracket = load_bracket();
    a.cockpit.bracket = fights_part().bracket;
    a.cockpit.radar = fights_part().radar_tables;
    a.cockpit.pace_percent = data().fight_world.pace_percent;
    a.effects.sprites = blow_art_for(data().fight_effects);
    a.effects.shield_box = fights_part().shield_box;
    a.effects.blows = data().fight_world.hit_effects != 0;
    a.effects.blows_on = hit_effects_;
    a.effects.shake_most = data().fight_world.shake_most;
    a.cockpit.math = fights_part().flight_math;
    // The craft's panels (a picture not the size of the cockpit's space is not used).
    {
        const auto layout = cockpit_layout_in_use();
        const auto fits = [&](std::shared_ptr<const content::image> picture) {
            return picture && picture->width == layout.space.width &&
                           picture->height == layout.space.height
                       ? picture
                       : nullptr;
        };
        if (!fights_part().missile_panel && !fights_part().bracket_picture_name.empty())
            fights_part().missile_panel = content_->picture(fights_part().bracket_picture_name);
        a.cockpit.missile_panel = fits(fights_part().missile_panel);
        for (const auto& craft : layout.crafts)
            a.cockpit.crafts.push_back(
                {craft.panel.empty() ? nullptr : fits(content_->picture(craft.panel)),
                 craft.frame.empty() ? nullptr : fits(content_->picture(craft.frame))});
        if (!fights_part().cockpit)
            fights_part().cockpit = load_cockpit();
        if (fights_part().cockpit && fights_part().cockpit->pal)
            a.cockpit.colours = *fights_part().cockpit->pal;
        a.cockpit.gauge_bars = ship_part().gauge_bars;
    }
    return std::make_unique<scene3d::screen>(std::move(a));
}

} // namespace starspeed::games::common
