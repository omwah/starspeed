#include "settings/settings.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>
#include <toml++/toml.hpp>

namespace starspeed::settings {

using core::errc;
using core::fail;

namespace {

template <class T>
core::result<void> read(const toml::table& t, std::string_view section, std::string_view key,
                        T& out) {
    const auto* sec = t[section].as_table();
    if (!sec)
        return {};
    const toml::node* node = sec->get(key);
    if (!node)
        return {};
    if constexpr (std::is_same_v<T, int>) {
        if (auto v = node->value<std::int64_t>())
            return out = static_cast<int>(*v), core::result<void>{};
    } else if constexpr (std::is_same_v<T, double>) {
        if (auto v = node->value<double>())
            return out = *v, core::result<void>{};
    } else if constexpr (std::is_same_v<T, bool>) {
        if (auto v = node->value<bool>())
            return out = *v, core::result<void>{};
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (auto v = node->value<std::string>())
            return out = *v, core::result<void>{};
    }
    return fail(errc::bad_format, "settings: [" + std::string(section) + "] " + std::string(key) +
                                      " has the wrong type");
}

core::result<std::vector<std::string>> strings(const toml::array& arr, const std::string& where) {
    std::vector<std::string> out;
    for (const auto& item : arr) {
        const auto* s = item.as_string();
        if (!s)
            return fail(errc::bad_format, "settings: " + where + " must contain only strings");
        out.push_back(s->get());
    }
    return out;
}

} // namespace

std::string cinematic_word(cinematic_way way) {
    switch (way) {
    case cinematic_way::steer:
        return "steer";
    case cinematic_way::off:
        return "off";
    case cinematic_way::look:
        break;
    }
    return "look";
}

std::string renderer_word(renderer_choice choice) {
    switch (choice) {
    case renderer_choice::gpu:
        return "gpu";
    case renderer_choice::software:
        return "software";
    case renderer_choice::automatic:
        break;
    }
    return "auto";
}

std::optional<renderer_choice> renderer_of(std::string_view word) {
    std::string lower(word);
    for (auto& ch : lower)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    for (const auto choice :
         {renderer_choice::automatic, renderer_choice::gpu, renderer_choice::software})
        if (lower == renderer_word(choice))
            return choice;
    return std::nullopt;
}

std::string lights_word(lights_choice choice) {
    switch (choice) {
    case lights_choice::off:
        return "off";
    case lights_choice::medium:
        return "medium";
    case lights_choice::high:
        return "high";
    case lights_choice::automatic:
        break;
    }
    return "auto";
}

std::optional<lights_choice> lights_of(std::string_view word) {
    std::string lower(word);
    for (auto& ch : lower)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    for (const auto choice :
         {lights_choice::automatic, lights_choice::off, lights_choice::medium, lights_choice::high})
        if (lower == lights_word(choice))
            return choice;
    return std::nullopt;
}

std::string surface_detail_word(detail_choice choice) {
    switch (choice) {
    case detail_choice::on:
        return "on";
    case detail_choice::off:
        return "off";
    case detail_choice::automatic:
        break;
    }
    return "auto";
}

std::optional<detail_choice> surface_detail_of(std::string_view word) {
    std::string lower(word);
    for (auto& ch : lower)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    for (const auto choice : {detail_choice::automatic, detail_choice::on, detail_choice::off})
        if (lower == surface_detail_word(choice))
            return choice;
    return std::nullopt;
}

std::string scaling_word(scaling_choice choice) {
    switch (choice) {
    case scaling_choice::nearest:
        return "nearest";
    case scaling_choice::sharp:
        return "sharp";
    case scaling_choice::linear:
        return "linear";
    case scaling_choice::automatic:
        break;
    }
    return "auto";
}

std::optional<scaling_choice> scaling_of(std::string_view word) {
    std::string lower(word);
    for (auto& ch : lower)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    for (const auto choice : {scaling_choice::automatic, scaling_choice::nearest,
                              scaling_choice::sharp, scaling_choice::linear})
        if (lower == scaling_word(choice))
            return choice;
    return std::nullopt;
}

core::result<settings> parse_settings(std::string_view toml_text) {
    toml::table t;
    try {
        t = toml::parse(toml_text);
    } catch (const toml::parse_error& e) {
        return fail(errc::bad_format, std::string("settings: ") + std::string(e.description()));
    }

    settings s;
    core::result<void> r;
    if (!(r = read(t, "video", "scale", s.video.scale)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "window_percent", s.video.window_percent)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "fullscreen", s.video.fullscreen)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "vsync", s.video.vsync)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "interpolation", s.video.interpolation)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "gpu_models", s.video.gpu_models)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "antialias", s.video.antialias)))
        return std::unexpected(r.error());
    {
        std::string way = "auto";
        if (!(r = read(t, "video", "lights", way)))
            return std::unexpected(r.error());
        const auto lights = lights_of(way);
        if (!lights)
            return fail(errc::invalid,
                        "settings: [video] lights is \"" + way +
                            "\", which is not accepted. Give \"auto\", \"off\", \"medium\" or "
                            "\"high\", for example lights = \"medium\".");
        s.video.lights = *lights;
    }
    {
        std::string way = "auto";
        if (!(r = read(t, "video", "surface_detail", way)))
            return std::unexpected(r.error());
        const auto detail = surface_detail_of(way);
        if (!detail)
            return fail(errc::invalid,
                        "settings: [video] surface_detail is \"" + way +
                            "\", which is not accepted. Give \"auto\", \"on\" or \"off\", for "
                            "example surface_detail = \"on\".");
        s.video.surface_detail = *detail;
    }
    {
        std::string way = "auto";
        if (!(r = read(t, "video", "glass", way)))
            return std::unexpected(r.error());
        const auto glass = surface_detail_of(way);
        if (!glass)
            return fail(errc::invalid, "settings: [video] glass is \"" + way +
                                           "\", which is not accepted. Give \"auto\", \"on\" or "
                                           "\"off\", for example glass = \"on\".");
        s.video.glass = *glass;
    }
    if (!(r = read(t, "video", "detail", s.video.detail)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "field_of_view", s.video.field_of_view)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "hit_effects", s.video.hit_effects)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "view_label", s.video.view_label)))
        return std::unexpected(r.error());
    {
        // (The cinematic views: one of three words, and a switch.)
        std::string way = "look";
        if (!(r = read(t, "video", "cinematic", way)))
            return std::unexpected(r.error());
        if (way == "steer")
            s.video.cinematic = cinematic_way::steer;
        else if (way == "look")
            s.video.cinematic = cinematic_way::look;
        else if (way == "off")
            s.video.cinematic = cinematic_way::off;
        else
            return fail(errc::invalid,
                        "settings: [video] cinematic must be \"steer\", \"look\" or \"off\"");
        if (!(r = read(t, "video", "cinematic_auto", s.video.cinematic_auto)))
            return std::unexpected(r.error());
        if (!(r = read(t, "video", "free_camera", s.video.free_camera)))
            return std::unexpected(r.error());
    }
    if (!(r = read(t, "video", "talks_as_menus", s.video.talks_as_menus)))
        return std::unexpected(r.error());
    if (!(r = read(t, "video", "star_map_turns", s.video.star_map_turns)))
        return std::unexpected(r.error());
    {
        // (The graphics path: one of three words, in any case.)
        std::string word = "auto";
        if (!(r = read(t, "video", "renderer", word)))
            return std::unexpected(r.error());
        const auto choice = renderer_of(word);
        if (!choice)
            return fail(errc::invalid,
                        "settings: [video] renderer must be \"auto\", \"gpu\" or \"software\"");
        s.video.renderer = *choice;
    }
    {
        // (The scaling: one of four words, in any case; and the aspect.)
        std::string word = "auto";
        if (!(r = read(t, "video", "scaling", word)))
            return std::unexpected(r.error());
        const auto choice = scaling_of(word);
        if (!choice)
            return fail(errc::invalid, "settings: [video] scaling must be \"auto\", \"nearest\", "
                                       "\"sharp\" or \"linear\"");
        s.video.scaling = *choice;
        if (!(r = read(t, "video", "correct_aspect", s.video.correct_aspect)))
            return std::unexpected(r.error());
    }
    if (!(r = read(t, "audio", "sound", s.audio.sound)))
        return std::unexpected(r.error());
    if (!(r = read(t, "controls", "airplane", s.controls.airplane)))
        return std::unexpected(r.error());
    if (!(r = read(t, "audio", "volume", s.audio.volume)))
        return std::unexpected(r.error());
    if (!(r = read(t, "audio", "music", s.audio.music)))
        return std::unexpected(r.error());
    if (!(r = read(t, "audio", "effects", s.audio.effects)))
        return std::unexpected(r.error());
    if (!(r = read(t, "audio", "device", s.audio.device)))
        return std::unexpected(r.error());
    if (!(r = read(t, "audio", "mt32_roms", s.audio.mt32_roms)))
        return std::unexpected(r.error());
    if (!(r = read(t, "menus", "new_pages", s.menus.new_pages)))
        return std::unexpected(r.error());
    if (!(r = read(t, "simulation", "tick_rate", s.simulation.tick_rate))) {
        return std::unexpected(r.error());
    }

    if (!(r = read(t, "controls", "flight", s.controls.flight)))
        return std::unexpected(r.error());
    if (!(r = read(t, "controls", "mouse_speed", s.controls.mouse_speed)))
        return std::unexpected(r.error());

    if (s.video.scale < 1 || s.video.scale > 16) {
        return fail(errc::invalid, "settings: [video] scale must be 1..16");
    }
    if (s.video.window_percent != 0 &&
        (s.video.window_percent < 25 || s.video.window_percent > 400)) {
        return fail(errc::invalid, "settings: [video] window_percent must be 25..400");
    }
    if (std::ranges::find(antialias_choices, s.video.antialias) == antialias_choices.end())
        return fail(errc::invalid, "settings: [video] antialias must be 0, 4 or 8");
    if (s.video.detail < 1 || s.video.detail > 3) {
        return fail(errc::invalid, "settings: [video] detail must be 1..3");
    }
    if (s.video.field_of_view != 0 && (s.video.field_of_view < 30 || s.video.field_of_view > 150)) {
        return fail(errc::invalid, "settings: [video] field_of_view must be 30..150");
    }
    if (s.audio.volume < 0.0 || s.audio.volume > 1.0) {
        return fail(errc::invalid, "settings: [audio] volume must be 0.0..1.0");
    }
    if (s.audio.device != "adlib" && s.audio.device != "mt32") {
        return fail(errc::invalid, "settings: [audio] device must be \"adlib\" or \"mt32\"");
    }
    if (!(s.controls.mouse_speed >= 0.25 && s.controls.mouse_speed <= 4.0)) {
        return fail(errc::invalid, "settings: [controls] mouse_speed must be 0.25..4");
    }
    if (s.simulation.tick_rate < 1 || s.simulation.tick_rate > 1000) {
        return fail(errc::invalid, "settings: [simulation] tick_rate must be 1..1000");
    }

    if (const auto* mods = t["mods"].as_table()) {
        if (const auto* en = mods->get("enabled")) {
            const auto* arr = en->as_array();
            if (!arr)
                return fail(errc::bad_format, "settings: [mods] enabled must be an array");
            auto list = strings(*arr, "[mods] enabled");
            if (!list)
                return std::unexpected(list.error());
            s.enabled_mods = std::move(*list);
        }
    }
    if (const auto* b = t["bindings"].as_table()) {
        // An action is named "flight.fire": written quoted, or as the key `fire` in a
        // `[bindings.flight]` table (which is what an unquoted dotted key means in TOML).
        std::optional<core::error> failure;
        auto walk = [&](auto&& self, const toml::table& table, const std::string& prefix) -> void {
            for (const auto& [key, node] : table) {
                const std::string action = prefix + std::string(key.str());
                if (const auto* inner = node.as_table()) {
                    self(self, *inner, action + ".");
                    continue;
                }
                const auto* arr = node.as_array();
                if (!arr) {
                    failure = core::error{errc::bad_format,
                                    "settings: binding '" + action + "' must be an array"};
                    return;
                }
                auto list = strings(*arr, "binding '" + action + "'");
                if (!list) {
                    failure = list.error();
                    return;
                }
                s.binding_overrides.set(action, std::move(*list));
            }
        };
        walk(walk, *b, "");
        if (failure)
            return std::unexpected(*failure);
    }
    return s;
}

std::string to_toml(const settings& s) {
    toml::table t;
    toml::table video{
        {"scale", s.video.scale}, {"fullscreen", s.video.fullscreen}, {"detail", s.video.detail}};
    // (Only a game that names its own size has a percent: the file of the original games is as it
    // was.)
    if (s.video.window_percent != 0)
        video.insert("window_percent", s.video.window_percent);
    // (Likewise the field of view, which only a game that lets it be chosen has.)
    if (s.video.field_of_view != 0)
        video.insert("field_of_view", s.video.field_of_view);
    // (Likewise vsync, which is on unless the player asked for low latency.)
    if (!s.video.vsync)
        video.insert("vsync", s.video.vsync);
    // (And the drawing between the ticks, which is on unless the player turned it off.)
    if (!s.video.interpolation)
        video.insert("interpolation", s.video.interpolation);
    // (Likewise the hit effects, which are on unless the player turned them off.)
    if (!s.video.hit_effects)
        video.insert("hit_effects", s.video.hit_effects);
    // (And the view's label.)
    if (!s.video.view_label)
        video.insert("view_label", s.video.view_label);
    // (And the cinematic views' two choices, written only where they are not the usual ones: the
    // file of a game without views is as it was.)
    if (s.video.cinematic != cinematic_way::look)
        video.insert("cinematic", cinematic_word(s.video.cinematic));
    if (!s.video.cinematic_auto)
        video.insert("cinematic_auto", s.video.cinematic_auto);
    if (!s.video.free_camera)
        video.insert("free_camera", s.video.free_camera);
    // (And talks as menus, written only where asked for: the file of a game without rooms is as
    // it was.)
    if (s.video.talks_as_menus)
        video.insert("talks_as_menus", s.video.talks_as_menus);
    // (And the star map's turning, only where the player switched it off.)
    if (!s.video.star_map_turns)
        video.insert("star_map_turns", s.video.star_map_turns);
    // (And the graphics path, written only where it is not "auto": the usual file is as it was.)
    if (s.video.renderer != renderer_choice::automatic)
        video.insert("renderer", renderer_word(s.video.renderer));
    // (And the scaling and the aspect, likewise only where not the usual ones.)
    if (s.video.scaling != scaling_choice::automatic)
        video.insert("scaling", scaling_word(s.video.scaling));
    if (s.video.correct_aspect)
        video.insert("correct_aspect", s.video.correct_aspect);
    // (And the original games' models drawn by the GPU, only where asked for.)
    if (s.video.gpu_models)
        video.insert("gpu_models", s.video.gpu_models);
    // (And the smoothing of the 3D scenes, written only where asked for.)
    if (s.video.antialias != 0)
        video.insert("antialias", s.video.antialias);
    // (And the lighting, likewise only where the player chose.)
    if (s.video.lights != lights_choice::automatic)
        video.insert("lights", lights_word(s.video.lights));
    if (s.video.surface_detail != detail_choice::automatic)
        video.insert("surface_detail", surface_detail_word(s.video.surface_detail));
    if (s.video.glass != detail_choice::automatic)
        video.insert("glass", surface_detail_word(s.video.glass));
    t.insert("video", std::move(video));
    t.insert("audio", toml::table{{"volume", s.audio.volume},
                                  {"music", s.audio.music},
                                  {"effects", s.audio.effects},
                                  {"sound", s.audio.sound},
                                  {"device", s.audio.device},
                                  {"mt32_roms", s.audio.mt32_roms}});
    // (The menus' pages, written only where the pages of words are asked for.)
    if (!s.menus.new_pages)
        t.insert("menus", toml::table{{"new_pages", s.menus.new_pages}});
    t.insert("simulation", toml::table{{"tick_rate", s.simulation.tick_rate}});
    t.insert("controls", toml::table{{"flight", s.controls.flight},
                                     {"mouse_speed", s.controls.mouse_speed},
                                     {"airplane", s.controls.airplane}});
    if (s.enabled_mods) {
        toml::array mods;
        for (const auto& m : *s.enabled_mods)
            mods.push_back(m);
        t.insert("mods", toml::table{{"enabled", std::move(mods)}});
    }
    toml::table b;
    for (const auto& [action, codes] : s.binding_overrides.all()) {
        toml::array arr;
        for (const auto& c : codes)
            arr.push_back(c);
        b.insert(action, std::move(arr));
    }
    t.insert("bindings", std::move(b));
    std::ostringstream out;
    out << t;
    return out.str();
}

} // namespace starspeed::settings
