#include "games/common/pack/pack_manifest.h"

#include "games/common/module/builtin_module.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <toml++/toml.hpp>
#include <utility>
#include <vector>

namespace starspeed::games::pack {

namespace {

bool good_id(const std::string& id) {
    return !id.empty() && id.size() <= 40 && std::ranges::all_of(id, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}

} // namespace

bool stays_in_pack(std::string_view path) {
    if (path.empty() || path.size() > 200 || path.front() == '/')
        return false;
    if (path.find_first_of("\\:") != std::string_view::npos)
        return false;
    std::size_t at = 0;
    while (at <= path.size()) {
        auto end = path.find('/', at);
        if (end == std::string_view::npos)
            end = path.size();
        const auto part = path.substr(at, end - at);
        if (part.empty() || part == ".." || part == ".")
            return false;
        at = end + 1;
    }
    return true;
}

core::result<pack_manifest> read_pack_manifest(std::string_view text,
                                               std::span<const std::string_view> game_modules) {
    toml::table table;
    try {
        table = toml::parse(text);
    } catch (const toml::parse_error& e) {
        return core::fail(core::errc::bad_format,
                          std::string("game.toml: ") + std::string(e.description()));
    }
    // The format comes first: a pack written for a later one is refused for that, whatever else in
    // it this program does not know.
    int format_given = 0;
    if (const auto* format = table.get("format")) {
        const auto n = format->value_exact<std::int64_t>();
        if (!n || *n < 1)
            return core::fail(core::errc::invalid, "game.toml: 'format' must be a whole number from 1");
        if (*n > pack_format)
            return core::fail(core::errc::invalid,
                              "game.toml: this game needs pack format " + std::to_string(*n) +
                                  ", and this starspeed reads packs up to format " +
                                  std::to_string(pack_format) + ": use a newer starspeed");
        format_given = static_cast<int>(*n);
    }
    const auto text_of = [&](const char* key, std::string& into) -> core::result<void> {
        const auto* node = table.get(key);
        if (!node)
            return {};
        if (!node->is_string())
            return core::fail(core::errc::invalid,
                              std::string("game.toml: '") + key + "' must be text");
        into = node->as_string()->get();
        return {};
    };
    pack_manifest out;
    out.format = format_given;
    out.runs_on = std::string(common_module_id);
    if (auto ok = text_of("id", out.id); !ok)
        return std::unexpected(ok.error());
    if (auto ok = text_of("name", out.name); !ok)
        return std::unexpected(ok.error());
    if (auto ok = text_of("module", out.runs_on); !ok)
        return std::unexpected(ok.error());
    if (out.runs_on != common_module_id &&
        std::ranges::find(game_modules, std::string_view(out.runs_on)) == game_modules.end()) {
        std::string names = "\"" + std::string(common_module_id) + "\"";
        for (const auto name : game_modules)
            names += ", \"" + std::string(name) + "\"";
        return core::fail(core::errc::invalid,
                          "game.toml: 'module' is \"" + out.runs_on +
                              "\", which is not a module a game may run on (one of " + names + ")");
    }
    if (auto ok = text_of("script", out.script); !ok)
        return std::unexpected(ok.error());
    if (table.contains("script") && (!stays_in_pack(out.script) || !out.script.ends_with(".lua")))
        return core::fail(core::errc::invalid,
                          "game.toml: 'script' must name a .lua file inside the pack");
    if (const auto* own = table.get("own_rules")) {
        const auto b = own->value_exact<bool>();
        if (!b)
            return core::fail(core::errc::invalid, "game.toml: 'own_rules' must be true or false");
        out.own_rules = *b;
    }
    if (const auto* parts = table.get("subsystems")) {
        const auto* list = parts->as_array();
        if (!list)
            return core::fail(core::errc::invalid,
                              "game.toml: 'subsystems' must be a list of the names of subsystems");
        constexpr std::string_view known[] = {"chart", "travel", "ship",  "fights",
                                              "trade", "mining", "talks", "ending"};
        std::vector<std::string> names;
        for (const auto& entry : *list) {
            const auto* name = entry.as_string();
            if (!name || std::ranges::find(known, std::string_view(name->get())) == std::end(known))
                return core::fail(
                    core::errc::invalid,
                    std::string("game.toml: 'subsystems' lists ") +
                        (name ? "'" + name->get().substr(0, 40) + "'"
                              : std::string("something that is not a name")) +
                        ", which is not a subsystem (one of chart, travel, ship, fights, trade, "
                        "mining, talks, ending)");
            if (std::ranges::find(names, name->get()) != names.end())
                return core::fail(core::errc::invalid,
                                  "game.toml: 'subsystems' names '" + name->get() + "' twice");
            names.push_back(name->get());
        }
        // (A subsystem and what it cannot do without.)
        for (const auto& [part, needed] :
             {std::pair<std::string_view, std::string_view>{"fights", "ship"}, {"mining", "trade"}})
            if (std::ranges::find(names, std::string(part)) != names.end() &&
                std::ranges::find(names, std::string(needed)) == names.end())
                return core::fail(core::errc::invalid,
                                  "game.toml: the subsystem '" + std::string(part) + "' needs '" +
                                      std::string(needed) + "', which 'subsystems' leaves out");
        out.subsystems = std::move(names);
    }
    if (const auto* mods = table.get("mods")) {
        const auto* list = mods->as_array();
        if (!list)
            return core::fail(core::errc::invalid,
                              "game.toml: 'mods' must be a list of directories of the pack");
        if (list->size() > most_bundled_mods)
            return core::fail(core::errc::invalid, "game.toml: 'mods' names more than " +
                                                       std::to_string(most_bundled_mods) + " mods");
        for (const auto& entry : *list) {
            const auto* name = entry.as_string();
            if (!name || !stays_in_pack(name->get()))
                return core::fail(
                    core::errc::invalid,
                    "game.toml: each of 'mods' must name a directory inside the pack");
            if (std::ranges::find(out.bundled_mods, name->get()) != out.bundled_mods.end())
                return core::fail(core::errc::invalid,
                                  "game.toml: 'mods' names '" + name->get() + "' twice");
            out.bundled_mods.push_back(name->get());
        }
    }
    if (!good_id(out.id))
        return core::fail(core::errc::invalid,
                          "game.toml: 'id' must be 1 to 40 lower-case letters, digits, '-' or '_'");
    if (out.name.empty())
        return core::fail(core::errc::invalid, "game.toml: 'name' is needed");
    const auto* api = table.get("api");
    if (!api || !api->is_integer() || api->as_integer()->get() != 1)
        return core::fail(core::errc::invalid, "game.toml: 'api' must be 1");
    if (const auto* shown = table.get("display")) {
        const auto* t = shown->as_table();
        if (!t)
            return core::fail(core::errc::invalid, "game.toml: 'display' must be a table");
        pack_display display;
        for (const auto& [key, value] : *t) {
            const std::string name(key.str());
            const auto number = [&](int& into) -> core::result<void> {
                const auto n = value.value_exact<std::int64_t>();
                if (!n || *n < pack_display::smallest || *n > pack_display::largest)
                    return core::fail(core::errc::invalid,
                                      "game.toml: display." + name +
                                          " must be a whole number from " +
                                          std::to_string(pack_display::smallest) + " to " +
                                          std::to_string(pack_display::largest));
                into = static_cast<int>(*n);
                return {};
            };
            core::result<void> ok;
            if (name == "width")
                ok = number(display.width);
            else if (name == "height")
                ok = number(display.height);
            else if (name == "truecolour") {
                const auto b = value.value_exact<bool>();
                if (!b)
                    return core::fail(core::errc::invalid,
                                      "game.toml: display.truecolour must be true or false");
                display.truecolour = *b;
            } else if (name == "soft_text" || name == "smooth") {
                const auto b = value.value_exact<bool>();
                if (!b)
                    return core::fail(core::errc::invalid,
                                      "game.toml: display." + name + " must be true or false");
                (name == "smooth" ? display.smooth : display.soft_text) = *b;
            } else
                return core::fail(core::errc::invalid,
                                  "game.toml: there is nothing called 'display." + name + "'");
            if (!ok)
                return std::unexpected(ok.error());
        }
        out.display = display;
    }
    // The tables left are the game's options, given to the data reader as a game.json.
    toml::table options;
    for (const auto& [key, value] : table) {
        const std::string name(key.str());
        if (name == "id" || name == "name" || name == "api" || name == "module" ||
            name == "display" || name == "script" || name == "mods" || name == "own_rules" ||
            name == "subsystems" || name == "format")
            continue;
        if (!value.is_table())
            return core::fail(core::errc::invalid,
                              "game.toml: there is nothing called '" + name + "'");
        options.insert(name, *value.as_table());
    }
    std::ostringstream json;
    json << toml::json_formatter{options};
    out.options = json.str();
    return out;
}

} // namespace starspeed::games::pack
