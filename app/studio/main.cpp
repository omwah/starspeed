// starspeed-studio: makes and changes a pack's scenes. This is its command line; each command is
// one of studio/core/commands.h, and its answer is one line of JSON.
//
//   starspeed-studio [options] <pack dir> <command> [name=value ...]
//   starspeed-studio [options] <pack dir> session     (one command a line on the input)

#include "core/program_folder.h"
#include "core/script_watch.h"
#include "core/words.h"
#include "studio/core/agent.h"
#include "studio/core/commands.h"
#include "studio/core/json_edit.h"
#include "studio/core/strings.h"
#ifdef STARSPEED_STUDIO_HAS_WINDOW
#include "studio/window/encounter_picture.h"
#include "studio/window/layout_view.h"
#include "studio/window/map_scene.h"
#include "studio/window/resource_picture.h"
#include "studio/window/talk_stage.h"
#include "studio/window/theme.h"
#include "studio/window/window.h"
#endif

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// clang-format off
// (shellapi.h needs windows.h before it.)
#include <windows.h>
#include <shellapi.h>
// clang-format on
#endif

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

#ifdef _WIN32
std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}
#endif

fs::path path_of(const std::string& text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

/// The arguments in UTF-8.
std::vector<std::string> arguments(int argc, char** argv) {
    std::vector<std::string> out;
#ifdef _WIN32
    int count = 0;
    if (wchar_t** wide = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i < count; ++i)
            out.push_back(utf8(fs::path(wide[i])));
        LocalFree(wide);
        return out;
    }
#endif
    for (int i = 1; i < argc; ++i)
        out.emplace_back(argv[i]);
    return out;
}

/// The game's program beside this one.
fs::path game_beside(const char* given) {
    auto folder = starspeed::core::program_folder();
    if (folder.empty())
        folder = fs::absolute(given).parent_path();
#ifdef _WIN32
    return folder / "starspeed.exe";
#else
    return folder / "starspeed";
#endif
}

/// Prints one answer, `{"ok": true, "result": ...}` or `{"ok": false, "error": ...}`.
void answer(const starspeed::core::result<json>& done) {
    const json line = done ? json{{"ok", true}, {"result", *done}}
                           : json{{"ok", false}, {"error", done.error().message}};
    std::cout << line.dump(-1, ' ', false, json::error_handler_t::replace) << std::endl;
}

/// The command's answer; what it throws (the standard library does) is told as its error.
starspeed::core::result<json> command(studio::studio_session& on, const std::string& name,
                                      const json& args) {
    try {
        return studio::run_command(on, name, args);
    } catch (const std::exception& thrown) {
        return starspeed::core::fail(starspeed::core::errc::io,
                                     studio::tr("studio.command_failed", {name, thrown.what()}));
    }
}

starspeed::core::result<json> run_line(studio::studio_session& on, const std::string& line) {
    if (studio::nests_too_deep(line))
        return starspeed::core::fail(starspeed::core::errc::bad_format,
                                     studio::tr("studio.line_too_deep"));
    const json asked = json::parse(line, nullptr, false);
    if (!asked.is_object() || !asked.contains("command") || !asked["command"].is_string())
        return starspeed::core::fail(starspeed::core::errc::bad_format,
                                     studio::tr("studio.what_a_line_is"));
    return command(on, asked["command"].get<std::string>(),
                   asked.contains("args") ? asked["args"] : json::object());
}

/// Takes the words of `language` from the files beside this program, and prints what is wrong with
/// them. The game's program, which this one runs, takes the same.
std::vector<std::string> take_language(const std::string& language) {
#ifdef _WIN32
    _putenv_s("STARSPEED_LANGUAGE", language.c_str());
#else
    setenv("STARSPEED_LANGUAGE", language.c_str(), 1);
#endif
    auto troubles = studio::load_language(starspeed::core::program_folder(), language);
    for (const auto& trouble : troubles)
        std::fprintf(stderr, "starspeed-studio: %s\n", trouble.c_str());
    return troubles;
}

/// Limits the calls into scripts, here and in the programs this one runs.
void take_script_limit(std::uint64_t instructions) {
    starspeed::core::set_tool_script_limit(instructions);
    const auto text = std::to_string(instructions);
#ifdef _WIN32
    _putenv_s("STARSPEED_SCRIPT_LIMIT", text.c_str());
#else
    setenv("STARSPEED_SCRIPT_LIMIT", text.c_str(), 1);
#endif
}

#ifdef STARSPEED_STUDIO_HAS_WINDOW
/// The window, with what `args` from `from` on say of it. `troubles` is what it says as it opens.
int window(studio::studio_session& on, const std::vector<std::string>& args, std::size_t from,
           std::vector<std::string> troubles) {
    studio::window_options options;
    options.troubles = std::move(troubles);
    for (std::size_t i = from; i < args.size(); ++i) {
        const auto equals = args[i].find('=');
        const std::string key = args[i].substr(0, equals);
        const std::string value =
            equals == std::string::npos ? std::string() : args[i].substr(equals + 1);
        const auto number = std::atoll(value.c_str());
        if (key == "scene")
            options.scene = value;
        else if (key == "room")
            options.room = value;
        else if (key == "encounter")
            options.encounter = value;
        else if (key == "view" && studio::look_called(value))
            options.view = value;
        else if ((key == "top" || key == "bottom") && studio::box_called(value))
            options.boxes[key == "top" ? 0 : 1] = value;
        else if (key == "system")
            options.system = value;
        else if (key == "ship")
            options.ship = value;
        else if (key == "part")
            options.part = value;
        else if (key == "words")
            options.words = value;
        else if (key == "sound")
            options.sound = value;
        else if (key == "item")
            options.item = value;
        else if (key == "tick")
            options.tick = number;
        else if (key == "talk")
            options.talk = value;
        else if (key == "state")
            options.state = value;
        else if (key == "select")
            options.select = value;
        else if (key == "lights" &&
                 (value == "off" || value == "medium" || value == "high" || value == "no-card"))
            options.lights = value;
        else if (key == "around" && value == "yes")
            options.around = true;
        else if (key == "show")
            options.shown = value;
        else if (key == "language")
            options.troubles = take_language(value);
        else if (key == "shot")
            options.shot = path_of(value);
        else if (key == "width" && number >= 640 && number <= 8192)
            options.width = static_cast<int>(number);
        else if (key == "height" && number >= 480 && number <= 8192)
            options.height = static_cast<int>(number);
        else if (key == "scale") {
            if (std::ranges::find(studio::interface_sizes, number) ==
                    studio::interface_sizes.end() ||
                value != std::to_string(number)) {
                std::fputs(studio::tr("studio.scale", {value}).c_str(), stderr);
                return 2;
            }
            options.scale = static_cast<int>(number);
        } else {
            std::fputs(studio::tr("studio.usage").c_str(), stderr);
            return 2;
        }
    }
    try {
        return studio::run_window(on, options);
    } catch (const std::exception& thrown) {
        std::fputs(studio::tr("studio.window_stopped", {thrown.what()}).c_str(), stderr);
        return 1;
    }
}
#endif

} // namespace

int main(int argc, char** argv) {
    const auto args = arguments(argc, argv);
    fs::path history = studio::default_state_dir();
    fs::path game = game_beside(argv[0]);
    std::string author = "command line";
    std::string language;
    std::optional<std::uint64_t> script_limit;
    std::size_t at = 0;
    for (; at + 1 < args.size() && args[at].starts_with("--"); at += 2) {
        if (args[at] == "--by")
            author = args[at + 1];
        else if (args[at] == "--game")
            game = path_of(args[at + 1]);
        else if (args[at] == "--history")
            history = path_of(args[at + 1]);
        else if (args[at] == "--language")
            language = args[at + 1];
        else if (args[at] == "--script-limit") {
            script_limit = starspeed::core::script_limit_of(args[at + 1]);
            if (!script_limit) {
                std::fputs(starspeed::core::tr("run.script_limit", {args[at + 1]}).c_str(), stderr);
                return 2;
            }
        } else
            break;
    }
    // (The studio runs the pack's scripts, here and with the game's program, which takes the same
    // limit: one that never ends is a fault it tells.)
    take_script_limit(starspeed::core::tool_script_limit_for(script_limit));
    [[maybe_unused]] auto troubles = take_language(starspeed::core::language_asked(language));
    if (args.size() < at + 1 || args[at].starts_with("--")) {
        std::fputs(studio::tr("studio.usage").c_str(), stderr);
        return 2;
    }
    auto pack = studio::project::open(path_of(args[at]), history);
    if (!pack) {
        answer(std::unexpected(pack.error()));
        return 1;
    }
    studio::studio_session on{std::move(*pack), std::move(game), std::move(author)};
#ifdef STARSPEED_STUDIO_HAS_WINDOW
    on.draw_talk = studio::draw_talk;
    on.draw_resource = studio::draw_resource;
    on.draw_star_map = studio::draw_star_map;
    on.draw_sun = studio::draw_sun;
    on.look_at_encounter = studio::look_at_encounter;
#endif
    const std::string name = args.size() > at + 1 ? args[at + 1] : "window";

    if (name == "window") {
#ifdef STARSPEED_STUDIO_HAS_WINDOW
        if (on.author == "command line")
            on.author = "window";
        on.stays = true;
        return window(on, args, at + 2, std::move(troubles));
#else
        std::fputs(studio::tr("studio.no_window").c_str(), stderr);
        return 2;
#endif
    }

    if (name == "agent") {
        if (on.author == "command line")
            on.author = "agent";
        on.stays = true;
        for (std::string line; std::getline(std::cin, line);)
            if (const auto reply = studio::agent_reply(on, line))
                std::cout << *reply << std::endl;
        return 0;
    }

    if (name == "session") {
        on.stays = true;
        bool all_right = true;
        for (std::string line; std::getline(std::cin, line);) {
            if (line.find_first_not_of(" \t\r") == std::string::npos)
                continue;
            const auto done = run_line(on, line);
            all_right = all_right && done.has_value();
            answer(done);
        }
        if (on.pack.unsaved())
            std::fputs(studio::tr("studio.session_dropped").c_str(), stderr);
        return all_right ? 0 : 1;
    }

    json given = json::object();
    for (std::size_t i = at + 2; i < args.size(); ++i) {
        const auto equals = args[i].find('=');
        if (equals == std::string::npos) {
            std::fputs(studio::tr("studio.usage").c_str(), stderr);
            return 2;
        }
        const std::string text = args[i].substr(equals + 1);
        json value = studio::nests_too_deep(text) ? json(json::value_t::discarded)
                                                  : json::parse(text, nullptr, false);
        given[args[i].substr(0, equals)] = value.is_discarded() ? json(text) : std::move(value);
    }
    auto done = command(on, name, given);
    // (One command: what it changed is saved at once, and the pack checked.)
    if (done && on.pack.unsaved()) {
        const auto saved = command(on, "save", json::object());
        if (!saved)
            done = std::unexpected(saved.error());
        else
            (*done)["problems"] = (*saved)["problems"];
    }
    answer(done);
    return done ? 0 : 1;
}
