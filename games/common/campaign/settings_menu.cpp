#include "core/words.h"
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

/// The Settings pages: the port's own, in the look of the original's menus. Every choice takes
/// effect, and is written to the settings file, as it is made.
namespace starspeed::games::common {
namespace {

/// A line of a settings page: what it reads now, and what choosing it does (`way` 1 forward, -1
/// back, for the lines that go through values; Return and a click go forward).
std::string on_off(bool on) {
    return on ? "On" : "Off";
}

/// How a page's lines are fitted to the menu's text area: a line wider than it, in the menu's own
/// font, is cut at the end (a card's or a file's name is the end of its line) and finished with
/// "...".
struct fit {
    std::shared_ptr<const content::font> font;
    int width = 0;
    std::string operator()(std::string words) const {
        return present::ellipsize_to_width(words, *font, width);
    }
};

// The lines as controls of the new pages: each shows the value `get` reads and hands what the
// player makes of it to the line's `set`.
using get_int = std::function<int(const settings::settings&)>;
using get_words = std::function<std::string(const settings::settings&)>;

auto toggle_of(std::string name, std::function<bool(const settings::settings&)> on) {
    return [name = std::move(name), on = std::move(on)](
               ui::control_page& page, const settings::settings& s, const std::string& id,
               const render::renderer&, const content::font&) {
        page.toggle(name, on(s), {.id = id});
        return true;
    };
}

auto choice_of(std::string name,
               std::function<std::vector<std::string>(const settings::settings&)> names,
               get_int at) {
    return [name = std::move(name), names = std::move(names), at = std::move(at)](
               ui::control_page& page, const settings::settings& s, const std::string& id,
               const render::renderer&, const content::font&) {
        auto all = names(s);
        const int now = std::clamp(at(s), 0, static_cast<int>(all.size()) - 1);
        page.choice(name, std::move(all), now, {.id = id});
        return true;
    };
}

auto names_of(std::vector<std::string> names) {
    return [names = std::move(names)](const settings::settings&) { return names; };
}

/// A slider from `low` to `high`; `shows` writes a value, `widest` is the longest it writes.
auto slider_of(std::string name, int low, int high, int step, get_int get, get_words shows,
               std::string widest) {
    return [=](ui::control_page& page, const settings::settings& s, const std::string& id,
               const render::renderer& r, const content::font& font) {
        ui::control_options o;
        o.id = id;
        o.shows = shows(s);
        o.value_room = r.text_width(font, widest) + font.rows_in_units() / 2;
        o.label_room = r.text_width(font, name) + font.rows_in_units();
        page.slider(name, std::clamp(get(s), low, high), low, high, step, std::move(o));
        return true;
    };
}

/// An action's line: its name and keys, and what else on the same screens has one of them, in at
/// most `line_room` letters (what a line of the view holds) where it can be.
std::string key_line(const ui::action_registry& known, const settings::settings& s,
                     const std::string& action, std::size_t line_room) {
    auto bound = known.defaults();
    bound.apply_overrides(s.binding_overrides);
    const auto& codes = bound.codes(action);
    std::string clash;
    if (const auto others = ui::actions_sharing(bound, action, known.table()); !others.empty())
        clash =
            " (also: " + known.label_of(others.front()) + (others.size() > 1 ? ", ..." : "") + ")";
    // (As many of the keys as there is room for.)
    for (std::size_t shown = codes.size(); shown > 0; --shown) {
        std::string words = known.label_of(action) + ": ";
        for (std::size_t i = 0; i < shown; ++i)
            words += (i ? ", " : "") + ui::code_words(codes[i]);
        if (shown < codes.size())
            words += " +" + std::to_string(codes.size() - shown);
        if (words.size() + clash.size() <= line_room || shown == 1)
            return words + clash;
    }
    return known.label_of(action) + ": none" + clash;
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
    return core::tr("settings_menu.look_only").c_str();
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
int round_about(int at, int way, int count) {
    return ((at + way) % count + count) % count;
}

} // namespace

std::unique_ptr<ui::screen> campaign::make_settings_page(const std::string& title,
                                                         std::vector<settings_line> lines,
                                                         bool grows_in_a_window) {
    screens::cockpit_menu_screen::assets a;
    if (!preferences_ || !menu_assets(a))
        return nullptr;
    // (Drawn as the menu's own over the cockpit the drive has led to in the original games.)
    if (!cockpits().cockpit_pages_show().expired())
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
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        "settings", std::move(a), title, items(),
        [shared, alter](std::size_t i) -> ui::screen_action {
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
    if (new_menus()) {
        screens::cockpit_menu_screen::controls_form form;
        form.describe = [shared, kept](std::size_t i, ui::control_page& page, const std::string& id,
                                       const render::renderer& r, const content::font& font) {
            const auto& l = (*shared)[i];
            if (l.control && l.control(page, kept->values(), id, r, font))
                return true;
            // (A line that only tells, such as the graphics path, may be longer than the panel:
            // pointed at, it is shown whole.)
            page.button(l.words(kept->values()),
                        {.id = id, .tip = l.open ? "" : l.words(kept->values())});
            return true;
        };
        form.changed = [shared, kept](std::size_t i, int value) {
            if (const auto& set = (*shared)[i].set) {
                kept->change([&](settings::settings& s) { set(s, value); });
                kept->save();
            }
        };
        // (A page with lines that only a window has is as high without them, and does not go round,
        // so that a recording made in a window plays the same in a run with none. Which page that
        // is cannot be told by how many lines it has, which differs between the two.)
        const bool long_page = grows_in_a_window || shared->size() > 7;
        form.full_height = long_page;
        form.stops = long_page;
        menu->use_controls(std::move(form));
    }
    return menu;
}

std::unique_ptr<ui::screen> campaign::make_keys_page(const std::string& title,
                                                     const std::string& group) {
    screens::cockpit_menu_screen::assets a;
    if (!preferences_ || !menu_assets(a))
        return nullptr;
    // (As in `make_settings_page`.)
    if (!cockpits().cockpit_pages_show().expired())
        a.instruments = instruments();
    // (The window, hold, assist, thruster and Ctrl keys are offered only where the game has them.)
    const auto& world = data().fight_world;
    ui::keys_offer offer;
    offer.windows = cockpit_layout_in_use().window_count > 0;
    offer.hoist = cockpit_layout_in_use().hoist.has_value();
    offer.cinematic = cinematic_views_offered();
    if (const auto* const rooms = room_scripts())
        offer.played_rooms = rooms->played_by_keys([this](const std::string& path) {
            const auto bytes = files().read(path);
            return bytes ? std::string(bytes->begin(), bytes->end()) : std::string();
        });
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
        out.push_back({core::tr("settings_menu.restore_defaults"), true});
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
                known->label_of(action), [known, kept, action](const input::input_code& code) {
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
    if (new_menus()) {
        screens::cockpit_menu_screen::controls_form form;
        // (An action's line has its name and its keys side by side; the whole is in its tip.)
        form.describe = [known = actions_, kept,
                         actions](std::size_t i, ui::control_page& page, const std::string& id,
                                  const render::renderer&, const content::font&) {
            if (i >= actions.size())
                return false;
            // (As many keys as fit, then how many more: the whole is in the tip.)
            const auto words = key_line(*known, kept->values(), actions[i], 30);
            // (Told by the name itself: it may have a colon of its own, as may what is after it,
            // where another action has the same key.)
            const auto name = known->label_of(actions[i]);
            page.line(id, {name, words.substr(name.size() + 2)}, {1, 2},
                      {.tip = key_line(*known, kept->values(), actions[i], 200)});
            return true;
        };
        menu->use_controls(std::move(form));
    }
    return menu;
}

std::unique_ptr<ui::screen> campaign::make_settings_menu() {
    if (!preferences_)
        return nullptr;
    const auto named = [](std::string words) {
        return [words](const settings::settings&) { return words; };
    };
    const auto page = [this, named](const std::string& name,
                                    std::function<std::vector<settings_line>()> lines) {
        // (The Display page has lines that only a run with a window has.)
        return settings_line{named(name), {}, [this, name, lines] {
                                 return make_settings_page(name, lines(), name == "Display");
                             }};
    };
    std::vector<settings_line> top;
    top.push_back(page("Controls", [catalog = flight_layers_] {
        return std::vector<settings_line>{
            {[](const settings::settings& s) {
                 std::string name = s.controls.flight;
                 if (!name.empty())
                     name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
                 return core::tr("settings_menu.flight_controls", {name});
             },
             [catalog](settings::settings& s, int way) {
                 const auto layers = catalog->layers();
                 const int count = static_cast<int>(layers.size());
                 int at = 0;
                 for (int i = 0; i < count; ++i)
                     if (layers[static_cast<std::size_t>(i)].name == s.controls.flight)
                         at = i;
                 s.controls.flight =
                     layers[static_cast<std::size_t>(round_about(at, way, count))].name;
             },
             {},
             1,
             choice_of(
                 core::tr("settings_menu.flight_controls_2"),
                 [catalog](const settings::settings&) {
                     std::vector<std::string> names;
                     for (const auto& layer : catalog->layers()) {
                         std::string name = layer.name;
                         if (!name.empty())
                             name[0] = static_cast<char>(
                                 std::toupper(static_cast<unsigned char>(name[0])));
                         names.push_back(std::move(name));
                     }
                     return names;
                 },
                 [catalog](const settings::settings& s) {
                     const auto layers = catalog->layers();
                     for (std::size_t i = 0; i < layers.size(); ++i)
                         if (layers[i].name == s.controls.flight)
                             return static_cast<int>(i);
                     return 0;
                 }),
             [catalog](settings::settings& s, int value) {
                 s.controls.flight = catalog->layers()[static_cast<std::size_t>(value)].name;
             }},
            {[](const settings::settings& s) {
                 char speed[16];
                 std::snprintf(speed, sizeof speed, "%.2f", s.controls.mouse_speed);
                 return core::tr("settings_menu.mouse_speed_quick_2", {std::string_view(speed)});
             },
             // (In steps of a quarter, from 0.25 to 4.)
             [](settings::settings& s, int way) {
                 const int at = static_cast<int>(std::lround(s.controls.mouse_speed * 4)) - 1;
                 s.controls.mouse_speed = (round_about(at, way, 16) + 1) / 4.0;
             },
             {},
             1,
             slider_of(
                 core::tr("settings_menu.mouse_speed_quick"), 1, 16, 1,
                 [](const settings::settings& s) {
                     return static_cast<int>(std::lround(s.controls.mouse_speed * 4));
                 },
                 [](const settings::settings& s) {
                     char words[16];
                     std::snprintf(words, sizeof words, "%.2f", s.controls.mouse_speed);
                     return std::string(words);
                 },
                 "0.00"),
             [](settings::settings& s, int value) { s.controls.mouse_speed = value / 4.0; }},
            {[](const settings::settings& s) {
                 return core::tr("settings_menu.airplane_control", {on_off(s.controls.airplane)});
             },
             [](settings::settings& s, int) { s.controls.airplane = !s.controls.airplane; },
             {},
             1,
             toggle_of(core::tr("settings_menu.airplane_control_2"),
                       [](const settings::settings& s) { return s.controls.airplane; }),
             [](settings::settings& s, int value) { s.controls.airplane = value != 0; }},
        };
    }));
    top.push_back(page("Keys", [this, named] {
        std::vector<settings_line> groups;
        // (The star map in three dimensions has keys of its own.)
        const char* const chart_group = star_map_offered() ? "starmap." : "chart.";
        for (const auto& [name, group] : {std::pair{"Menus", "ui."},
                                          {"Chart", chart_group},
                                          {"Trading", "trade."},
                                          {"Fight", "flight."}})
            groups.push_back(
                {named(name), {}, [this, name = std::string(name), group = std::string(group)] {
                     return make_keys_page(name + " keys", group);
                 }});
        // (The rooms' keys, only in a game with rooms, as the switch of their talks is.)
        if (const auto* rooms = room_scripts(); rooms && !rooms->names().empty())
            groups.push_back({named("Rooms"), {}, [this] {
                                  return make_keys_page(core::tr("settings_menu.rooms_keys"),
                                                        "room.");
                              }});
        // (The free camera's and photo mode's own keys, in a game that has them.)
        if (cinematic_views_offered())
            groups.push_back({named(core::tr("settings_menu.free_camera")), {}, [this] {
                                  return make_keys_page(core::tr("settings_menu.free_camera_keys"),
                                                        "camera.");
                              }});
        // (The actions mods have added, where there are any.)
        if (std::any_of(actions_->table().begin(), actions_->table().end(),
                        [](const auto& e) { return e.action.starts_with("mod."); }))
            groups.push_back({named("Mods"), {}, [this] {
                                  return make_keys_page(core::tr("settings_menu.mods_keys"),
                                                        "mod.");
                              }});
        return groups;
    }));
    top.push_back(page("Sound", [this] {
        return std::vector<settings_line>{
            {[](const settings::settings& s) {
                 return core::tr("settings_menu.sound", {on_off(s.audio.sound)});
             },
             [](settings::settings& s, int) { s.audio.sound = !s.audio.sound; },
             {},
             1,
             toggle_of("Sound", [](const settings::settings& s) { return s.audio.sound; }),
             [](settings::settings& s, int value) { s.audio.sound = value != 0; }},
            {[](const settings::settings& s) {
                 return core::tr("settings_menu.volume",
                                 {std::to_string(std::lround(s.audio.volume * 100))});
             },
             [](settings::settings& s, int way) {
                 const int at = static_cast<int>(std::lround(s.audio.volume * 10));
                 s.audio.volume = round_about(at, way, 11) / 10.0;
             },
             {},
             1,
             slider_of(
                 "Volume", 0, 100, 10,
                 [](const settings::settings& s) {
                     return static_cast<int>(std::lround(s.audio.volume * 100));
                 },
                 [](const settings::settings& s) {
                     return std::to_string(std::lround(s.audio.volume * 100)) + "%";
                 },
                 "100%"),
             [](settings::settings& s, int value) { s.audio.volume = value / 100.0; }},
            {[](const settings::settings& s) {
                 return core::tr("settings_menu.music", {on_off(s.audio.music)});
             },
             [](settings::settings& s, int) { s.audio.music = !s.audio.music; },
             {},
             1,
             toggle_of("Music", [](const settings::settings& s) { return s.audio.music; }),
             [](settings::settings& s, int value) { s.audio.music = value != 0; }},
            {[](const settings::settings& s) {
                 return core::tr("settings_menu.effects", {on_off(s.audio.effects)});
             },
             [](settings::settings& s, int) { s.audio.effects = !s.audio.effects; },
             {},
             1,
             toggle_of("Effects", [](const settings::settings& s) { return s.audio.effects; }),
             [](settings::settings& s, int value) { s.audio.effects = value != 0; }},
            // (AdLib plays while the MT-32 cannot; what was chosen is kept for when it can.)
            {[kept = preferences_](const settings::settings& s) {
                 if (const auto& why = kept->mt32_missing(); !why.empty())
                     return core::tr("settings_menu.device_adlib", {why});
                 return std::string(s.audio.device == "mt32"
                                        ? core::tr("settings_menu.device_roland_mt_32")
                                        : core::tr("settings_menu.device_adlib_2"));
             },
             [kept = preferences_](settings::settings& s, int) {
                 if (kept->mt32_missing().empty())
                     s.audio.device = s.audio.device == "mt32" ? "adlib" : "mt32";
             },
             {},
             1,
             // (While the MT-32 cannot be had the line says why, as it does on the old page.)
             [kept = preferences_,
              chosen = choice_of(
                  "Device", names_of({"AdLib", core::tr("settings_menu.roland_mt_32")}),
                  [](const settings::settings& s) { return s.audio.device == "mt32" ? 1 : 0; })](
                 ui::control_page& page, const settings::settings& s, const std::string& id,
                 const render::renderer& r, const content::font& font) {
                 return kept->mt32_missing().empty() && chosen(page, s, id, r, font);
             },
             [](settings::settings& s, int value) { s.audio.device = value ? "mt32" : "adlib"; }},
        };
    }));
    top.push_back(page("Display", [this] {
        // (A game that names its own picture size has a window that is a percent of it; the
        // originals' is a multiple of 320 x 200.)
        settings_line size = {
            [](const settings::settings& s) {
                return core::tr("settings_menu.window_size_x", {std::to_string(s.video.scale)});
            },
            [kept = preferences_](settings::settings& s, int way) {
                const int largest = std::max(1, kept->largest_scale());
                s.video.scale = round_about(std::min(s.video.scale, largest) - 1, way, largest) + 1;
            },
            {},
            1,
            choice_of(
                core::tr("settings_menu.window_size"),
                [kept = preferences_](const settings::settings&) {
                    std::vector<std::string> names;
                    for (int i = 1; i <= std::max(1, kept->largest_scale()); ++i)
                        names.push_back("x" + std::to_string(i));
                    return names;
                },
                [](const settings::settings& s) { return s.video.scale - 1; }),
            [](settings::settings& s, int value) { s.video.scale = value + 1; }};
        if (preferences_->largest_percent() > 0)
            size = {
                [](const settings::settings& s) {
                    return core::tr(
                        "settings_menu.window_size_2",
                        {std::to_string(s.video.window_percent > 0 ? s.video.window_percent : 50)});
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
                },
                {},
                1,
                choice_of(
                    core::tr("settings_menu.window_size"),
                    [kept = preferences_](const settings::settings&) {
                        std::vector<std::string> names;
                        for (const int size : window_percents(kept->largest_percent()))
                            names.push_back(std::to_string(size) + "%");
                        return names;
                    },
                    // (The step the size is at, or the largest one below it.)
                    [kept = preferences_](const settings::settings& s) {
                        const auto sizes = window_percents(kept->largest_percent());
                        const int now = s.video.window_percent > 0 ? s.video.window_percent : 50;
                        int at = 0;
                        for (std::size_t i = 0; i < sizes.size(); ++i)
                            if (sizes[i] <= now)
                                at = static_cast<int>(i);
                        return at;
                    }),
                [kept = preferences_](settings::settings& s, int value) {
                    s.video.window_percent =
                        window_percents(kept->largest_percent())[static_cast<std::size_t>(value)];
                }};
        // (Only told: choosing it changes nothing.)
        settings_line graphics = {
            [kept = preferences_](const settings::settings&) {
                const auto path = kept->graphics();
                return core::tr("settings_menu.graphics",
                                {(path.empty() ? core::tr("settings_menu.software") : path)});
            },
            [](settings::settings&, int) {}};
        std::vector<settings_line> lines{
            std::move(size),
            std::move(graphics),
            {[](const settings::settings& s) {
                 return core::tr("settings_menu.full_screen", {on_off(s.video.fullscreen)});
             },
             [](settings::settings& s, int) { s.video.fullscreen = !s.video.fullscreen; },
             {},
             1,
             toggle_of(core::tr("settings_menu.full_screen_2"),
                       [](const settings::settings& s) { return s.video.fullscreen; }),
             [](settings::settings& s, int value) { s.video.fullscreen = value != 0; }},
            {[](const settings::settings& s) {
                 return core::tr("settings_menu.detail", {screens::detail_name(s.video.detail)});
             },
             [](settings::settings& s, int way) {
                 s.video.detail = round_about(s.video.detail - 1, way, 3) + 1;
             },
             {},
             -1,
             choice_of("Detail",
                       names_of({screens::detail_name(1), screens::detail_name(2),
                                 screens::detail_name(3)}),
                       [](const settings::settings& s) { return s.video.detail - 1; }),
             [](settings::settings& s, int value) { s.video.detail = value + 1; }},
        };
        // (Only a game that shows what a blow does has the switch for it.)
        if (data().fight_effects.given)
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr("settings_menu.hit_effects", {on_off(s.video.hit_effects)});
                 },
                 [](settings::settings& s, int) { s.video.hit_effects = !s.video.hit_effects; },
                 {},
                 1,
                 toggle_of(core::tr("settings_menu.hit_effects_2"),
                           [](const settings::settings& s) { return s.video.hit_effects; }),
                 [](settings::settings& s, int value) { s.video.hit_effects = value != 0; }});
        // (Only a game that names the views of its fights has the switch for it.)
        if (view_label_offered())
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr("settings_menu.view_label", {on_off(s.video.view_label)});
                 },
                 [](settings::settings& s, int) { s.video.view_label = !s.video.view_label; },
                 {},
                 1,
                 toggle_of(core::tr("settings_menu.view_label_2"),
                           [](const settings::settings& s) { return s.video.view_label; }),
                 [](settings::settings& s, int value) { s.video.view_label = value != 0; }});
        // (Only a game whose cockpit lets the player choose it has the field of view.)
        if (cockpit_layout_in_use().field_of_view_setting)
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr("settings_menu.field_view_degrees",
                                     {std::to_string(field_of_view_chosen(s))});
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
                 },
                 {},
                 1,
                 slider_of(
                     core::tr("settings_menu.field_view"), field_of_view_smallest,
                     field_of_view_largest, field_of_view_step, field_of_view_chosen,
                     [](const settings::settings& s) {
                         return std::to_string(field_of_view_chosen(s)) + " degrees";
                     },
                     "000 degrees"),
                 [](settings::settings& s, int value) { s.video.field_of_view = value; }});
        // (Only a game that has cinematic views has the choices of them: how they are used while
        // shown, and whether some come by themselves.)
        if (cinematic_views_offered()) {
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr("settings_menu.cinematic_views",
                                     {std::string(cinematic_name(s.video.cinematic))});
                 },
                 [](settings::settings& s, int way) {
                     s.video.cinematic = static_cast<settings::cinematic_way>(
                         round_about(static_cast<int>(s.video.cinematic), way, 3));
                 },
                 {},
                 1,
                 choice_of(core::tr("settings_menu.cinematic_views_2"),
                           names_of({"Steer", core::tr("settings_menu.look_only"), "Off"}),
                           [](const settings::settings& s) {
                               return static_cast<int>(s.video.cinematic);
                           }),
                 [](settings::settings& s, int value) {
                     s.video.cinematic = static_cast<settings::cinematic_way>(value);
                 }});
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr("settings_menu.automatic_shots",
                                     {on_off(s.video.cinematic_auto)});
                 },
                 [](settings::settings& s, int) {
                     s.video.cinematic_auto = !s.video.cinematic_auto;
                 },
                 {},
                 1,
                 toggle_of(core::tr("settings_menu.automatic_shots_2"),
                           [](const settings::settings& s) { return s.video.cinematic_auto; }),
                 [](settings::settings& s, int value) { s.video.cinematic_auto = value != 0; }});
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr("settings_menu.free_camera_2", {on_off(s.video.free_camera)});
                 },
                 [](settings::settings& s, int) { s.video.free_camera = !s.video.free_camera; },
                 {},
                 1,
                 toggle_of(core::tr("settings_menu.free_camera"),
                           [](const settings::settings& s) { return s.video.free_camera; }),
                 [](settings::settings& s, int value) { s.video.free_camera = value != 0; }});
        }
        // (Only a game with rooms has the switch for the talks they show: on the talk's own page,
        // or said in the room with the choices in a strip.)
        if (const auto* rooms = room_scripts(); rooms && !rooms->names().empty())
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr("settings_menu.talks_menus", {on_off(s.video.talks_as_menus)});
                 },
                 [](settings::settings& s, int) {
                     s.video.talks_as_menus = !s.video.talks_as_menus;
                 },
                 {},
                 1,
                 toggle_of(core::tr("settings_menu.talks_menus_2"),
                           [](const settings::settings& s) { return s.video.talks_as_menus; }),
                 [](settings::settings& s, int value) { s.video.talks_as_menus = value != 0; }});
        // (Only a game whose chart is the star map in three dimensions has the switch for its
        // turning.)
        if (star_map_offered())
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr("settings_menu.star_map_turns_itself",
                                     {on_off(s.video.star_map_turns)});
                 },
                 [](settings::settings& s, int) {
                     s.video.star_map_turns = !s.video.star_map_turns;
                 },
                 {},
                 1,
                 toggle_of(core::tr("settings_menu.star_map_turns"),
                           [](const settings::settings& s) { return s.video.star_map_turns; }),
                 [](settings::settings& s, int value) { s.video.star_map_turns = value != 0; }});
        // (Only a run with a window has pictures to pace. It is the last line, so that the others
        // are where they are with a window and without: a recording made in one plays the same in
        // a run with none.)
        if (preferences_->vsync_offered())
            lines.push_back(
                {[](const settings::settings& s) {
                     return std::string(s.video.vsync
                                            ? core::tr("settings_menu.vsync_on")
                                            : core::tr("settings_menu.vsync_low_latency"));
                 },
                 [](settings::settings& s, int) { s.video.vsync = !s.video.vsync; },
                 {},
                 1,
                 choice_of("Vsync", names_of({core::tr("settings_menu.low_latency"), "On"}),
                           [](const settings::settings& s) { return s.video.vsync ? 1 : 0; }),
                 [](settings::settings& s, int value) { s.video.vsync = value != 0; }});
        // (Likewise the drawing between the ticks, which only a window does.)
        if (preferences_->vsync_offered())
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr("settings_menu.smooth_motion",
                                     {on_off(s.video.interpolation)});
                 },
                 [](settings::settings& s, int) { s.video.interpolation = !s.video.interpolation; },
                 {},
                 1,
                 toggle_of(core::tr("settings_menu.smooth_motion_2"),
                           [](const settings::settings& s) { return s.video.interpolation; }),
                 [](settings::settings& s, int value) { s.video.interpolation = value != 0; }});
        // (Likewise the graphics path, only in a run with a window of a game that draws on the
        // GPU, after the others. It holds from the next start: until then the line says so.)
        if (const auto started = preferences_->renderer_started())
            lines.push_back({[started = *started](const settings::settings& s) {
                                 std::string words =
                                     core::tr("settings_menu.renderer",
                                              {std::string(renderer_name(s.video.renderer))});
                                 if (s.video.renderer != started)
                                     words += core::tr("settings_menu.next_start");
                                 return words;
                             },
                             [](settings::settings& s, int way) {
                                 s.video.renderer = static_cast<settings::renderer_choice>(
                                     round_about(static_cast<int>(s.video.renderer), way, 3));
                             },
                             {},
                             1,
                             choice_of(
                                 "Renderer",
                                 [started = *started](const settings::settings&) {
                                     std::vector<std::string> names;
                                     for (int i = 0; i < 3; ++i) {
                                         const auto way = static_cast<settings::renderer_choice>(i);
                                         names.push_back(renderer_name(way));
                                         if (way != started)
                                             names.back() += core::tr("settings_menu.next_start");
                                     }
                                     return names;
                                 },
                                 [](const settings::settings& s) {
                                     return static_cast<int>(s.video.renderer);
                                 }),
                             [](settings::settings& s, int value) {
                                 s.video.renderer = static_cast<settings::renderer_choice>(value);
                             }});
        // (Likewise the picture's scaling, and for a 320x200 picture its aspect, in a run with a
        // window, after the others. Both are taken at once.)
        if (preferences_->scaling_offered())
            lines.push_back({[](const settings::settings& s) {
                                 return core::tr("settings_menu.scaling",
                                                 {std::string(scaling_name(s.video.scaling))});
                             },
                             [](settings::settings& s, int way) {
                                 s.video.scaling = static_cast<settings::scaling_choice>(
                                     round_about(static_cast<int>(s.video.scaling), way, 4));
                             },
                             {},
                             1,
                             choice_of("Scaling", names_of({"Auto", "Nearest", "Sharp", "Smooth"}),
                                       [](const settings::settings& s) {
                                           return static_cast<int>(s.video.scaling);
                                       }),
                             [](settings::settings& s, int value) {
                                 s.video.scaling = static_cast<settings::scaling_choice>(value);
                             }});
        if (preferences_->aspect_offered())
            lines.push_back(
                {[](const settings::settings& s) {
                     return std::string(s.video.correct_aspect
                                            ? core::tr("settings_menu.aspect_4_3")
                                            : core::tr("settings_menu.aspect_square_pixels"));
                 },
                 [](settings::settings& s, int) {
                     s.video.correct_aspect = !s.video.correct_aspect;
                 },
                 {},
                 1,
                 choice_of(
                     "Aspect", names_of({core::tr("settings_menu.square_pixels"), "4:3"}),
                     [](const settings::settings& s) { return s.video.correct_aspect ? 1 : 0; }),
                 [](settings::settings& s, int value) { s.video.correct_aspect = value != 0; }});
        // (Likewise the original games' models drawn by the GPU, where there is one. Taken at the
        // next picture; where it cannot be had after all, the line says so.)
        if (preferences_->gpu_models_offered())
            lines.push_back(
                {[kept = preferences_](const settings::settings& s) {
                     return core::tr("settings_menu.gpu_drawn_models",
                                     {on_off(s.video.gpu_models),
                                      (s.video.gpu_models && kept->gpu_models_failed()
                                           ? core::tr("settings_menu.not_available")
                                           : "")});
                 },
                 [](settings::settings& s, int) { s.video.gpu_models = !s.video.gpu_models; },
                 {},
                 1,
                 [kept = preferences_](ui::control_page& page, const settings::settings& s,
                                       const std::string& id, const render::renderer&,
                                       const content::font&) {
                     page.toggle(s.video.gpu_models && kept->gpu_models_failed()
                                     ? core::tr("settings_menu.gpu_drawn_models_not_available")
                                     : core::tr("settings_menu.gpu_drawn_models_2"),
                                 s.video.gpu_models, {.id = id});
                     return true;
                 },
                 [](settings::settings& s, int value) { s.video.gpu_models = value != 0; }});
        // (Likewise the smoothing of the 3D scenes, in a run with a window of a game that has any
        // and draws meshes. Taken at the scene's next picture.)
        if (const auto* scenes = scene3d_scripts();
            preferences_->renderer_started() && scenes && !scenes->names().empty())
            lines.push_back(
                {[](const settings::settings& s) {
                     return core::tr(
                         "settings_menu.scene_anti_aliasing",
                         {(s.video.antialias == 0 ? core::tr("settings_menu.off")
                                                  : std::to_string(s.video.antialias) + "x")});
                 },
                 [](settings::settings& s, int way) {
                     const auto& all = settings::antialias_choices;
                     const auto now = std::ranges::find(all, s.video.antialias);
                     const int at = now == all.end() ? 0 : static_cast<int>(now - all.begin());
                     s.video.antialias = all[static_cast<std::size_t>(
                         round_about(at, way, static_cast<int>(all.size())))];
                 },
                 {},
                 1,
                 choice_of(core::tr("settings_menu.scene_anti_aliasing_2"),
                           names_of({"Off", "4x", "8x"}),
                           [](const settings::settings& s) {
                               const auto& all = settings::antialias_choices;
                               const auto now = std::ranges::find(all, s.video.antialias);
                               return now == all.end() ? 0 : static_cast<int>(now - all.begin());
                           }),
                 [](settings::settings& s, int value) {
                     s.video.antialias =
                         settings::antialias_choices[static_cast<std::size_t>(value)];
                 }});
        // (The lighting, in a run with a window of a game that asks for it. Taken at the next
        // picture.)
        if (preferences_->renderer_started() && content_->lighting()) {
            const bool card = preferences_->card();
            // (Off, Medium or High: what "auto" draws here is what the line shows.)
            const auto shown = [card](const settings::settings& s) {
                return static_cast<int>(settings::lights_drawn(s.video.lights, card)) - 1;
            };
            const auto take = [](settings::settings& s, int value) {
                s.video.lights = static_cast<settings::lights_choice>(value + 1);
            };
            lines.push_back({[shown](const settings::settings& s) {
                                 constexpr const char* names[] = {"Off", "Medium", "High"};
                                 return core::tr("settings_menu.lights_particles",
                                                 {names[shown(s)]});
                             },
                             [shown, take](settings::settings& s, int way) {
                                 take(s, round_about(shown(s), way, 3));
                             },
                             {},
                             1,
                             choice_of(core::tr("settings_menu.lights_particles_2"),
                                       names_of({"Off", "Medium", "High"}), shown),
                             take});
        }
        // (The patterns and markings on the models, and their glass, in a run with a window of a
        // game that has any. Taken at the next picture.)
        using video_settings = decltype(settings::settings::video);
        const auto offer = [&](const std::string& words,
                               settings::detail_choice video_settings::* which) {
            const bool card = preferences_->card();
            const auto shown = [card, which](const settings::settings& s) {
                return settings::detail_drawn(s.video.*which, card);
            };
            const auto take = [which](settings::settings& s, bool on) {
                s.video.*which = on ? settings::detail_choice::on : settings::detail_choice::off;
            };
            lines.push_back({[words, shown](const settings::settings& s) {
                                 return words + ": " + on_off(shown(s));
                             },
                             [shown, take](settings::settings& s, int) { take(s, !shown(s)); },
                             {},
                             1,
                             [words, shown](ui::control_page& page, const settings::settings& s,
                                            const std::string& id, const render::renderer&,
                                            const content::font&) {
                                 page.toggle(words, shown(s), {.id = id});
                                 return true;
                             },
                             [take](settings::settings& s, int value) { take(s, value != 0); }});
        };
        if (preferences_->renderer_started() && content_->textured())
            offer(core::tr("settings_menu.surface_detail"), &video_settings::surface_detail);
        if (preferences_->renderer_started() && content_->glazed())
            offer(core::tr("settings_menu.see_through_glass"), &video_settings::glass);
        return lines;
    }));
    // (What the menu does not show, the speed of the game and the mods, stays as it is.)
    top.push_back(
        {named(core::tr("settings_menu.restore_all_defaults")), [](settings::settings& s, int) {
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
