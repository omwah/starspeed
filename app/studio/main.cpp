// starspeed-studio: makes and changes a pack's scenes. This is its command line; each command is
// one of studio/core/commands.h, and its answer is one line of JSON.
//
//   starspeed-studio [options] <pack dir> <command> [name=value ...]
//   starspeed-studio [options] <pack dir> session     (one command a line on the input)

#include "studio/core/agent.h"
#include "studio/core/commands.h"
#include "studio/core/json_edit.h"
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
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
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

constexpr std::string_view usage =
    "usage: starspeed-studio [options] <pack dir> <command> [name=value ...]\n"
    "       starspeed-studio [options] <pack dir> session\n"
    "       starspeed-studio [options] <pack dir> agent\n"
    "       starspeed-studio [options] <pack dir> [window [scene=NAME] [tick=N]]\n"
    "       starspeed-studio [options] <pack dir> window talk=NAME [state=NAME]\n"
    "       starspeed-studio [options] <pack dir> window room=NAME [select=ID]\n"
    "       starspeed-studio [options] <pack dir> window encounter=NAME [select=player|ship:N]\n"
    "           [view=behind|cockpit|free] [top=BOX] [bottom=BOX], where BOX is grid, above, "
    "side,\n"
    "           front or composed_edit\n"
    "       starspeed-studio [options] <pack dir> window system=NAME\n"
    "       starspeed-studio [options] <pack dir> window ship=player|CRAFT|PEOPLE/KIND\n"
    "       starspeed-studio [options] <pack dir> window part=NAME\n"
    "       starspeed-studio [options] <pack dir> window words=all|WORDS TO LOOK FOR|FILE#PLACE\n"
    "       starspeed-studio [options] <pack dir> window sound=NAME\n"
    "       starspeed-studio [options] <pack dir> window item=NAME\n"
    "With no command, or `window`, the window opens. `window shot=FILE.png` draws it once into a\n"
    "picture with no window shown (also select=camera:ID, body:ID or clip:NUMBER, width=N,\n"
    "height=N, lights=off, medium, high or no-card, and around=yes, which looks at the body\n"
    "selected from outside).\n"
    "show=ID shows a resource in the Inspector, for example show=model:ships:tug.\n"
    "scale=75, 100, 125, 150, 175 or 200 shows the whole interface at that per cent of its usual\n"
    "size for this run. In the window, View > Interface size and Ctrl plus, Ctrl minus and Ctrl 0\n"
    "change it and keep the choice.\n"
    "language=CODE shows the window in that language, from the file CODE.json; anything the file\n"
    "leaves out stays in English.\n"
    "A value that reads as JSON is taken so (7, [1,2], {\"fov\":40}), else as text.\n"
    "A command that changes the pack saves it at once. `session` reads a line of JSON for each\n"
    "command, {\"command\": \"...\", \"args\": {...}}, and holds the changes until `save`.\n"
    "`agent` serves an AI agent's program: the Model Context Protocol on the input and output.\n"
    "The command `describe` lists the commands.\n"
    "options: --by NAME      whose changes these are (kept in the history)\n"
    "         --game FILE    the starspeed program that draws (else the one beside this one)\n"
    "         --history DIR  where the undo histories are kept\n";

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
#ifdef _WIN32
    wchar_t own[32768];
    const DWORD length = GetModuleFileNameW(nullptr, own, 32768);
    const fs::path self = length > 0 && length < 32768 ? fs::path(own) : fs::path(given);
    return self.parent_path() / "starspeed.exe";
#else
    std::error_code error;
    const fs::path self = fs::read_symlink("/proc/self/exe", error);
    return (error ? fs::absolute(given) : self).parent_path() / "starspeed";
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
                                     "The command " + name +
                                         " failed. The system says: " + thrown.what());
    }
}

starspeed::core::result<json> run_line(studio::studio_session& on, const std::string& line) {
    if (studio::nests_too_deep(line))
        return starspeed::core::fail(
            starspeed::core::errc::bad_format,
            "The line was not read, because its lists and objects go more than 256 deep inside "
            "each other. A command goes a few deep.");
    const json asked = json::parse(line, nullptr, false);
    if (!asked.is_object() || !asked.contains("command") || !asked["command"].is_string())
        return starspeed::core::fail(starspeed::core::errc::bad_format,
                                     "a line is {\"command\": \"...\", \"args\": {...}}");
    return command(on, asked["command"].get<std::string>(),
                   asked.contains("args") ? asked["args"] : json::object());
}

#ifdef STARSPEED_STUDIO_HAS_WINDOW
/// The window, with what `args` from `from` on say of it.
int window(studio::studio_session& on, const std::vector<std::string>& args, std::size_t from) {
    studio::window_options options;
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
            options.language = value;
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
                std::fprintf(stderr,
                             "starspeed-studio: scale=%s is not an interface size. It takes 75, "
                             "100, 125, 150, 175 or 200, for example scale=150.\n",
                             value.c_str());
                return 2;
            }
            options.scale = static_cast<int>(number);
        } else {
            std::fputs(usage.data(), stderr);
            return 2;
        }
    }
    try {
        return studio::run_window(on, options);
    } catch (const std::exception& thrown) {
        std::fprintf(stderr,
                     "starspeed-studio: the window stopped because of an error, and changes that "
                     "were not saved are lost. The system says: %s\n",
                     thrown.what());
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
    std::size_t at = 0;
    for (; at + 1 < args.size() && args[at].starts_with("--"); at += 2) {
        if (args[at] == "--by")
            author = args[at + 1];
        else if (args[at] == "--game")
            game = path_of(args[at + 1]);
        else if (args[at] == "--history")
            history = path_of(args[at + 1]);
        else
            break;
    }
    if (args.size() < at + 1 || args[at].starts_with("--")) {
        std::fputs(usage.data(), stderr);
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
        return window(on, args, at + 2);
#else
        std::fputs("starspeed-studio: this copy was built without its window\n", stderr);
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
            std::fputs(
                "starspeed-studio: the session ended with changes not saved; they are dropped\n",
                stderr);
        return all_right ? 0 : 1;
    }

    json given = json::object();
    for (std::size_t i = at + 2; i < args.size(); ++i) {
        const auto equals = args[i].find('=');
        if (equals == std::string::npos) {
            std::fputs(usage.data(), stderr);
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
