#include "games/common/campaign/game_internal.h"
#include "games/common/controls/catalog.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/hooks/scene3d_scripts.h"
#include "games/common/preferences.h"
#include "games/common/present/graphics_report.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

/// The Settings pages: the port's own, in the look of the original's menus. Every choice takes effect, and is
/// written to the settings file, as it is made.
namespace starspeed::games::common {
namespace {

/// A line of a settings page: what it reads now, and what choosing it does (`way` 1 forward, -1 back, for the lines
/// that go through values; Return and a click go forward).
struct line {
    std::function<std::string(const settings::settings&)> words;
    std::function<void(settings::settings&, int way)> change;
};

std::string on_off(bool on) { return on ? "On" : "Off"; }

/// How a page's lines are fitted to the menu's text area: a line wider than it, in the menu's own font, is cut at the
/// end (a card's or a file's name is the end of its line) and finished with "...".
struct fit {
    std::shared_ptr<const content::font> font;
    int width = 0;
    std::string operator()(std::string words) const {
        return present::ellipsize_to_width(words, *font, width);
    }
};

/// An action's line: its name and keys, and what else on the same screens has one of them, in at
/// most `line_room` letters (what a line of the view holds) where it can be.
std::string key_line(const ui::action_registry& known, const settings::settings& s,
                     const std::string& action, std::size_t line_room) {
    auto bound = known.defaults();
    bound.apply_overrides(s.binding_overrides);
    const auto& codes = bound.codes(action);
    std::string clash;
    if (const auto others = ui::actions_sharing(bound, action, known.table()); !others.empty())
        clash = " (also: " + ui::binding_label(others.front()) + (others.size() > 1 ? ", ..." : "") + ")";
    // (As many of the keys as there is room for.)
    for (std::size_t shown = codes.size(); shown > 0; --shown) {
        std::string words = ui::binding_label(action) + ": ";
        for (std::size_t i = 0; i < shown; ++i)
            words += (i ? ", " : "") + ui::code_words(codes[i]);
        if (shown < codes.size())
            words += " +" + std::to_string(codes.size() - shown);
        if (words.size() + clash.size() <= line_room || shown == 1)
            return words + clash;
    }
    return ui::binding_label(action) + ": none" + clash;
}

/// Gives `action` these codes: an override only where they are not the usual ones.
void bind(const ui::action_registry& known, settings::settings& s, const std::string& action,
          std::vector<input::input_code> codes) {
    if (codes == known.defaults().codes(action))
        s.binding_overrides.erase(action);
    else
        s.binding_overrides.set(action, std::move(codes));
}

/// The window sizes a game that names its own picture size offers, in percent of it, up to what the
/// screen holds (the smallest always).
std::vector<int> window_percents(int largest) {
    std::vector<int> out;
    for (const int step : {25, 50, 75, 100, 125, 150, 200, 300, 400})
        if (out.empty() || step <= largest)
            out.push_back(step);
    return out;
}

/// The fields of view the Settings offer, in degrees across the window: from 60 to 120 in steps of
/// 5, 90 until the player chooses.
constexpr int field_of_view_smallest = 60, field_of_view_largest = 120, field_of_view_step = 5,
              field_of_view_usual = 90;

/// The field of view `s` says, in degrees (the usual one while none is chosen).
int field_of_view_chosen(const settings::settings& s) {
    return s.video.field_of_view > 0 ? s.video.field_of_view : field_of_view_usual;
}

/// What a Settings line says of the way the cinematic views are used.
const char* cinematic_name(settings::cinematic_way way) {
    switch (way) {
    case settings::cinematic_way::steer:
        return "Steer";
    case settings::cinematic_way::off:
        return "Off";
    case settings::cinematic_way::look:
        break;
    }
    return "Look only";
}

/// What a Settings line says of the graphics path chosen.
const char* renderer_name(settings::renderer_choice choice) {
    switch (choice) {
    case settings::renderer_choice::gpu:
        return "GPU";
    case settings::renderer_choice::software:
        return "Software";
    case settings::renderer_choice::automatic:
        break;
    }
    return "Auto";
}

/// What a Settings line says of the scaling chosen.
const char* scaling_name(settings::scaling_choice choice) {
    switch (choice) {
    case settings::scaling_choice::nearest:
        return "Nearest";
    case settings::scaling_choice::sharp:
        return "Sharp";
    case settings::scaling_choice::linear:
        return "Smooth";
    case settings::scaling_choice::automatic:
        break;
    }
    return "Auto";
}

/// The next of `count` values from `at`, going round.
int round_about(int at, int way, int count) { return ((at + way) % count + count) % count; }

} // namespace

std::unique_ptr<ui::screen> campaign::make_settings_page(const std::string& title, std::vector<settings_line> lines) {
    screens::cockpit_menu_screen::assets a;
    if (!preferences_ || !menu_assets(a))
        return nullptr;
    if (!cockpits().cockpit_shown().expired())
        a.instruments = instruments();
    const auto shared = std::make_shared<std::vector<settings_line>>(std::move(lines));
    const auto kept = preferences_;
    const fit fitted{std::make_shared<const content::font>(a.font),
                     screens::cockpit_menu_screen::line_width(a.layout, shared->size())};
    const auto alter = [shared, kept](std::size_t i, int way) {
        if (const auto& change = (*shared)[i].change) {
            kept->change([&](settings::settings& s) { change(s, way); });
            kept->save();
        }
    };
    const auto items = [shared, kept, fitted] {
        std::vector<screens::cockpit_menu_screen::item> out;
        for (const auto& l : *shared)
            out.push_back({fitted(l.words(kept->values())), true});
        return out;
    };
    auto menu = std::make_unique<screens::cockpit_menu_screen>("settings", std::move(a), title, items(), [shared, alter](std::size_t i) -> ui::screen_action {
            if (const auto& open = (*shared)[i].open) {
                auto next = open();
                return next ? ui::screen_action::push(std::move(next)) : ui::screen_action::none();
            }
            alter(i, (*shared)[i].chosen_way);
            return ui::screen_action::none();
        });
    menu->set_live_items(items);
    menu->set_adjust(alter);
    menu->set_back(ui::screen_action::pop());
    return menu;
}

std::unique_ptr<ui::screen> campaign::make_keys_page(const std::string& title, const std::string& group) {
    screens::cockpit_menu_screen::assets a;
    if (!preferences_ || !menu_assets(a))
        return nullptr;
    if (!cockpits().cockpit_shown().expired())
        a.instruments = instruments();
    // (The window, hold, assist, thruster and Ctrl keys are offered only where the game has them.)
    const auto& world = data().fight_world;
    ui::keys_offer offer;
    offer.windows = cockpit_layout_in_use().window_count > 0;
    offer.hoist = cockpit_layout_in_use().hoist.has_value();
    offer.cinematic = cinematic_views_offered();
    offer.hold = world.hold_torque > 0;
    offer.meetings = data().rules.journey_meetings;
    if (const auto* const ports = content_->ports()) {
        offer.undock = std::ranges::any_of(
            ports->ports, [](const auto& port) { return port.second.clamp.value_or(false); });
        offer.board = std::ranges::any_of(
            ports->ports, [](const auto& port) { return !port.second.board_room.empty(); });
    }
    offer.thrust = world.thrust_accel > 0;
    offer.thrusters = (offer.thrust && (world.thruster_sway > 0 || world.thruster_heave > 0 ||
                                        world.thruster_roll > 0 || world.thruster_surge > 0)) ||
                      world.craft_thruster_sway > 0 || world.craft_thruster_heave > 0 ||
                      world.craft_thruster_surge > 0 || world.craft_thruster_roll > 0;
    auto bound = actions_->defaults();
    bound.apply_overrides(preferences_->values().binding_overrides);
    const auto actions = ui::keys_page_actions(actions_->table(), bound, group, offer);
    const auto kept = preferences_;
    // (Fewer letters to a line where the lines leave room for a scroll bar.)
    const int width = screens::cockpit_menu_screen::line_width(a.layout, actions.size() + 1);
    const auto room = static_cast<std::size_t>(
        std::max(1, a.layout.menu.line_room * width / std::max(1, a.layout.menu.text_w)));
    const fit fitted{std::make_shared<const content::font>(a.font), width};
    const auto items = [known = actions_, kept, actions, room, fitted] {
        std::vector<screens::cockpit_menu_screen::item> out;
        for (const auto& action : actions)
            out.push_back({fitted(key_line(*known, kept->values(), action, room)), true});
        out.push_back({"Restore defaults", true});
        return out;
    };
    const auto self = std::make_shared<screens::cockpit_menu_screen*>(nullptr);
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        "settings_keys", std::move(a), title, items(),
        [known = actions_, kept, actions, self](std::size_t i) -> ui::screen_action {
            if (i == actions.size()) {
                kept->change([&](settings::settings& s) {
                    for (const auto& action : actions)
                        s.binding_overrides.erase(action);
                });
                kept->save();
                return ui::screen_action::none();
            }
            const auto action = actions[i];
            (*self)->capture(
                ui::binding_label(action), [known, kept, action](const input::input_code& code) {
                    kept->change([&](settings::settings& s) {
                        auto bound = known->defaults();
                        bound.apply_overrides(s.binding_overrides);
                        bind(*known, s, action, ui::rebound(action, bound.codes(action), code));
                    });
                    kept->save();
                });
            return ui::screen_action::none();
        });
    *self = menu.get();
    menu->set_live_items(items);
    menu->set_back(ui::screen_action::pop());
    return menu;
}

std::unique_ptr<ui::screen> campaign::make_settings_menu() {
    if (!preferences_)
        return nullptr;
    const auto named = [](std::string words) { return [words](const settings::settings&) { return words; }; };
    const auto page = [this, named](const std::string& name, std::function<std::vector<settings_line>()> lines) {
        return settings_line{named(name), {}, [this, name, lines] { return make_settings_page(name, lines()); }};
    };
    std::vector<settings_line> top;
    top.push_back(page("Controls", [catalog = flight_layers_] {
        return std::vector<settings_line>{
            {[](const settings::settings& s) {
                 std::string name = s.controls.flight;
                 if (!name.empty())
                     name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
                 return "Flight controls: " + name;
             },
             [catalog](settings::settings& s, int way) {
                 const auto layers = catalog->layers();
                 const int count = static_cast<int>(layers.size());
                 int at = 0;
                 for (int i = 0; i < count; ++i)
                     if (layers[static_cast<std::size_t>(i)].name == s.controls.flight)
                         at = i;
                 s.controls.flight = layers[static_cast<std::size_t>(round_about(at, way, count))].name;
             }},
            {[](const settings::settings& s) {
                 char words[32];
                 std::snprintf(words, sizeof words, "Mouse speed (Quick): %.2f", s.controls.mouse_speed);
                 return std::string(words);
             },
             // (In steps of a quarter, from 0.25 to 4.)
             [](settings::settings& s, int way) {
                 const int at = static_cast<int>(std::lround(s.controls.mouse_speed * 4)) - 1;
                 s.controls.mouse_speed = (round_about(at, way, 16) + 1) / 4.0;
             }},
            {[](const settings::settings& s) { return "Airplane control: " + on_off(s.controls.airplane); },
             [](settings::settings& s, int) { s.controls.airplane = !s.controls.airplane; }},
        };
    }));
    top.push_back(page("Keys", [this, named] {
        std::vector<settings_line> groups;
        for (const auto& [name, group] : {std::pair{"Menus", "ui."}, {"Chart", "chart."}, {"Trading", "trade."},
                                          {"Fight", "flight."}})
            groups.push_back({named(name), {}, [this, name = std::string(name), group = std::string(group)] {
                                  return make_keys_page(name + " keys", group);
                              }});
        // (The rooms' keys, only in a game with rooms, as the switch of their talks is.)
        if (const auto* rooms = room_scripts(); rooms && !rooms->names().empty())
            groups.push_back(
                {named("Rooms"), {}, [this] { return make_keys_page("Rooms keys", "room."); }});
        // (The actions mods have added, where there are any.)
        if (std::any_of(actions_->table().begin(), actions_->table().end(),
                        [](const auto& e) { return e.action.starts_with("mod."); }))
            groups.push_back(
                {named("Mods"), {}, [this] { return make_keys_page("Mods keys", "mod."); }});
        return groups;
    }));
    top.push_back(page("Sound", [this] {
        return std::vector<settings_line>{
            {[](const settings::settings& s) { return "Sound: " + on_off(s.audio.sound); },
             [](settings::settings& s, int) { s.audio.sound = !s.audio.sound; }},
            {[](const settings::settings& s) {
                 return "Volume: " + std::to_string(std::lround(s.audio.volume * 100)) + "%";
             },
             [](settings::settings& s, int way) {
                 const int at = static_cast<int>(std::lround(s.audio.volume * 10));
                 s.audio.volume = round_about(at, way, 11) / 10.0;
             }},
            {[](const settings::settings& s) { return "Music: " + on_off(s.audio.music); },
             [](settings::settings& s, int) { s.audio.music = !s.audio.music; }},
            {[](const settings::settings& s) { return "Effects: " + on_off(s.audio.effects); },
             [](settings::settings& s, int) { s.audio.effects = !s.audio.effects; }},
            // (AdLib plays while the MT-32 cannot; what was chosen is kept for when it can.)
            {[kept = preferences_](const settings::settings& s) {
                 if (const auto& why = kept->mt32_missing(); !why.empty())
                     return "Device: AdLib (" + why + ")";
                 return std::string(s.audio.device == "mt32" ? "Device: Roland MT-32" : "Device: AdLib");
             },
             [kept = preferences_](settings::settings& s, int) {
                 if (kept->mt32_missing().empty())
                     s.audio.device = s.audio.device == "mt32" ? "adlib" : "mt32";
             }},
        };
    }));
    top.push_back(page("Display", [this] {
        // (A game that names its own picture size has a window that is a percent of it; the
        // originals' is a multiple of 320 x 200.)
        settings_line size = {
            [](const settings::settings& s) {
                return "Window size: x" + std::to_string(s.video.scale);
            },
            [kept = preferences_](settings::settings& s, int way) {
                const int largest = std::max(1, kept->largest_scale());
                s.video.scale = round_about(std::min(s.video.scale, largest) - 1, way, largest) + 1;
            }};
        if (preferences_->largest_percent() > 0)
            size = {[](const settings::settings& s) {
                        return "Window size: " +
                               std::to_string(s.video.window_percent > 0 ? s.video.window_percent
                                                                         : 50) +
                               "%";
                    },
                    [kept = preferences_](settings::settings& s, int way) {
                        const auto sizes = window_percents(kept->largest_percent());
                        const int now = s.video.window_percent > 0 ? s.video.window_percent : 50;
                        // (The step the size is at, or the largest one below it.)
                        int at = 0;
                        for (std::size_t i = 0; i < sizes.size(); ++i)
                            if (sizes[i] <= now)
                                at = static_cast<int>(i);
                        s.video.window_percent = sizes[static_cast<std::size_t>(
                            round_about(at, way, static_cast<int>(sizes.size())))];
                    }};
        // (Only told: choosing it changes nothing.)
        settings_line graphics = {[kept = preferences_](const settings::settings&) {
                                      const auto path = kept->graphics();
                                      return "Graphics: " +
                                             (path.empty() ? std::string("software") : path);
                                  },
                                  [](settings::settings&, int) {}};
        std::vector<settings_line> lines{
            std::move(size),
            std::move(graphics),
            {[](const settings::settings& s) {
                 return "Full screen: " + on_off(s.video.fullscreen);
             },
             [](settings::settings& s, int) { s.video.fullscreen = !s.video.fullscreen; }},
            {[](const settings::settings& s) {
                 return "Detail: " + std::string(screens::detail_name(s.video.detail));
             },
             [](settings::settings& s, int way) {
                 s.video.detail = round_about(s.video.detail - 1, way, 3) + 1;
             },
             {},
             -1},
        };
        // (Only a game that shows what a blow does has the switch for it.)
        if (data().fight_effects.given)
            lines.push_back(
                {[](const settings::settings& s) {
                     return "Hit effects: " + on_off(s.video.hit_effects);
                 },
                 [](settings::settings& s, int) { s.video.hit_effects = !s.video.hit_effects; }});
        // (Only a game that names the views of its fights has the switch for it.)
        if (view_label_offered())
            lines.push_back(
                {[](const settings::settings& s) { return "View label: " + on_off(s.video.view_label); },
                 [](settings::settings& s, int) { s.video.view_label = !s.video.view_label; }});
        // (Only a game whose cockpit lets the player choose it has the field of view.)
        if (cockpit_layout_in_use().field_of_view_setting)
            lines.push_back(
                {[](const settings::settings& s) {
                     return "Field of view: " + std::to_string(field_of_view_chosen(s)) +
                            " degrees";
                 },
                 [](settings::settings& s, int way) {
                     const int steps =
                         (field_of_view_largest - field_of_view_smallest) / field_of_view_step + 1;
                     const int at = (std::clamp(field_of_view_chosen(s), field_of_view_smallest,
                                                field_of_view_largest) -
                                     field_of_view_smallest) /
                                    field_of_view_step;
                     s.video.field_of_view =
                         field_of_view_smallest + round_about(at, way, steps) * field_of_view_step;
                 }});
        // (Only a game that has cinematic views has the choices of them: how they are used while
        // shown, and whether some come by themselves.)
        if (cinematic_views_offered()) {
            lines.push_back(
                {[](const settings::settings& s) {
                     return "Cinematic views: " + std::string(cinematic_name(s.video.cinematic));
                 },
                 [](settings::settings& s, int way) {
                     s.video.cinematic = static_cast<settings::cinematic_way>(
                         round_about(static_cast<int>(s.video.cinematic), way, 3));
                 }});
            lines.push_back({[](const settings::settings& s) {
                                 return "Automatic shots: " + on_off(s.video.cinematic_auto);
                             },
                             [](settings::settings& s, int) {
                                 s.video.cinematic_auto = !s.video.cinematic_auto;
                             }});
        }
        // (Only a game with rooms has the switch for the talks they show: on the talk's own page,
        // or said in the room with the choices in a strip.)
        if (const auto* rooms = room_scripts(); rooms && !rooms->names().empty())
            lines.push_back({[](const settings::settings& s) {
                                 return "Talks as menus: " + on_off(s.video.talks_as_menus);
                             },
                             [](settings::settings& s, int) {
                                 s.video.talks_as_menus = !s.video.talks_as_menus;
                             }});
        // (Only a run with a window has pictures to pace. It is the last line, so that the others
        // are where they are with a window and without: a recording made in one plays the same in
        // a run with none.)
        if (preferences_->vsync_offered())
            lines.push_back({[](const settings::settings& s) {
                                 return std::string(s.video.vsync ? "Vsync: On" : "Vsync: Low latency");
                             },
                             [](settings::settings& s, int) { s.video.vsync = !s.video.vsync; }});
        // (Likewise the drawing between the ticks, which only a window does.)
        if (preferences_->vsync_offered())
            lines.push_back({[](const settings::settings& s) {
                                 return "Smooth motion: " + on_off(s.video.interpolation);
                             },
                             [](settings::settings& s, int) {
                                 s.video.interpolation = !s.video.interpolation;
                             }});
        // (Likewise the graphics path, only in a run with a window of a game that draws on the
        // GPU, after the others. It holds from the next start: until then the line says so.)
        if (const auto started = preferences_->renderer_started())
            lines.push_back({[started = *started](const settings::settings& s) {
                                 std::string words =
                                     "Renderer: " + std::string(renderer_name(s.video.renderer));
                                 if (s.video.renderer != started)
                                     words += " (next start)";
                                 return words;
                             },
                             [](settings::settings& s, int way) {
                                 s.video.renderer = static_cast<settings::renderer_choice>(
                                     round_about(static_cast<int>(s.video.renderer), way, 3));
                             }});
        // (Likewise the picture's scaling, and for a 320x200 picture its aspect, in a run with a
        // window, after the others. Both are taken at once.)
        if (preferences_->scaling_offered())
            lines.push_back({[](const settings::settings& s) {
                                 return "Scaling: " + std::string(scaling_name(s.video.scaling));
                             },
                             [](settings::settings& s, int way) {
                                 s.video.scaling = static_cast<settings::scaling_choice>(
                                     round_about(static_cast<int>(s.video.scaling), way, 4));
                             }});
        if (preferences_->aspect_offered())
            lines.push_back({[](const settings::settings& s) {
                                 return std::string(s.video.correct_aspect
                                                        ? "Aspect: 4:3"
                                                        : "Aspect: Square pixels");
                             },
                             [](settings::settings& s, int) {
                                 s.video.correct_aspect = !s.video.correct_aspect;
                             }});
        // (Likewise the original games' models drawn by the GPU, where there is one. Taken at the
        // next picture; where it cannot be had after all, the line says so.)
        if (preferences_->gpu_models_offered())
            lines.push_back(
                {[kept = preferences_](const settings::settings& s) {
                     return "GPU-drawn models: " + on_off(s.video.gpu_models) +
                            (s.video.gpu_models && kept->gpu_models_failed() ? " (not available)"
                                                                             : "");
                 },
                 [](settings::settings& s, int) { s.video.gpu_models = !s.video.gpu_models; }});
        // (Likewise the smoothing of the 3D scenes, in a run with a window of a game that has any
        // and draws meshes. Taken at the scene's next picture.)
        if (const auto* scenes = scene3d_scripts();
            preferences_->renderer_started() && scenes && !scenes->names().empty())
            lines.push_back(
                {[](const settings::settings& s) {
                     return "Scene anti-aliasing: " +
                            (s.video.antialias == 0 ? std::string("Off")
                                                    : std::to_string(s.video.antialias) + "x");
                 },
                 [](settings::settings& s, int way) {
                     const auto& all = settings::antialias_choices;
                     const auto now = std::ranges::find(all, s.video.antialias);
                     const int at = now == all.end() ? 0 : static_cast<int>(now - all.begin());
                     s.video.antialias = all[static_cast<std::size_t>(
                         round_about(at, way, static_cast<int>(all.size())))];
                 }});
        return lines;
    }));
    // (What the menu does not show, the speed of the game and the mods, stays as it is.)
    top.push_back({named("Restore all defaults"), [](settings::settings& s, int) {
                       const settings::settings usual;
                       s.video = usual.video;
                       const auto roms = s.audio.mt32_roms; // (where they are is not a choice of the menu)
                       s.audio = usual.audio;
                       s.audio.mt32_roms = roms;
                       s.controls = usual.controls;
                       s.binding_overrides = usual.binding_overrides;
                   }});
    return make_settings_page("Settings", std::move(top));
}

} // namespace starspeed::games::common
