#include "games/common/campaign/game_internal.h"
#include "games/common/controls/catalog.h"
#include "games/common/preferences.h"
#include "games/common/screens/cockpit_menu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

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

/// The next of `count` values from `at`, going round.
int round_about(int at, int way, int count) { return ((at + way) % count + count) % count; }

} // namespace

std::unique_ptr<ui::screen> campaign::make_settings_page(const std::string& title, std::vector<settings_line> lines) {
    screens::cockpit_menu_screen::assets a;
    if (!preferences_ || !menu_assets(a))
        return nullptr;
    const auto shared = std::make_shared<std::vector<settings_line>>(std::move(lines));
    const auto kept = preferences_;
    const auto alter = [shared, kept](std::size_t i, int way) {
        if (const auto& change = (*shared)[i].change) {
            kept->change([&](settings::settings& s) { change(s, way); });
            kept->save();
        }
    };
    const auto items = [shared, kept] {
        std::vector<screens::cockpit_menu_screen::item> out;
        for (const auto& l : *shared)
            out.push_back({l.words(kept->values()), true});
        return out;
    };
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        std::move(a), title, items(), [shared, alter](std::size_t i) -> ui::screen_action {
            if (const auto& open = (*shared)[i].open) {
                auto next = open();
                return next ? ui::screen_action::push(std::move(next)) : ui::screen_action::none();
            }
            alter(i, 1);
            return ui::screen_action::none();
        });
    menu->set_live_items(items);
    menu->set_adjust(alter);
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
    top.push_back(page("Controls", [] {
        return std::vector<settings_line>{
            {[](const settings::settings& s) {
                 std::string name = s.controls.flight;
                 if (!name.empty())
                     name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
                 return "Flight controls: " + name;
             },
             [](settings::settings& s, int way) {
                 const auto layers = controls::flight_layers();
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
    top.push_back(page("Sound", [] {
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
        };
    }));
    top.push_back(page("Display", [this] {
        return std::vector<settings_line>{
            {[](const settings::settings& s) { return "Window size: x" + std::to_string(s.video.scale); },
             [kept = preferences_](settings::settings& s, int way) {
                 const int largest = std::max(1, kept->largest_scale());
                 s.video.scale = round_about(std::min(s.video.scale, largest) - 1, way, largest) + 1;
             }},
            {[](const settings::settings& s) { return "Full screen: " + on_off(s.video.fullscreen); },
             [](settings::settings& s, int) { s.video.fullscreen = !s.video.fullscreen; }},
            {[](const settings::settings& s) { return "Graphics detail: " + std::to_string(s.video.detail); },
             [](settings::settings& s, int way) { s.video.detail = round_about(s.video.detail - 1, way, 3) + 1; }},
        };
    }));
    // (What the menu does not show, the speed of the game and the mods, stays as it is.)
    top.push_back({named("Restore all defaults"), [](settings::settings& s, int) {
                       const settings::settings usual;
                       s.video = usual.video;
                       s.audio = usual.audio;
                       s.controls = usual.controls;
                       s.binding_overrides = usual.binding_overrides;
                   }});
    return make_settings_page("Settings", std::move(top));
}

} // namespace starspeed::games::common
