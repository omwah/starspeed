#include "games/common/pack/pack_manifest.h"

#include "games/common/module/builtin_module.h"

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <string>
#include <toml++/toml.hpp>

namespace starspeed::games::pack {

namespace {

bool good_id(const std::string& id) {
    return !id.empty() && id.size() <= 40 && std::ranges::all_of(id, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}

} // namespace

core::result<pack_manifest> read_pack_manifest(std::string_view text) {
    toml::table table;
    try {
        table = toml::parse(text);
    } catch (const toml::parse_error& e) {
        return core::fail(core::errc::bad_format,
                          std::string("game.toml: ") + std::string(e.description()));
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
    out.runs_on = std::string(common_module_id);
    if (auto ok = text_of("id", out.id); !ok)
        return std::unexpected(ok.error());
    if (auto ok = text_of("name", out.name); !ok)
        return std::unexpected(ok.error());
    if (auto ok = text_of("module", out.runs_on); !ok)
        return std::unexpected(ok.error());
    if (out.runs_on != common_module_id)
        return core::fail(
            core::errc::invalid,
            "game.toml: 'module' must be \"starspeed.common\" (a pack runs on the common module)");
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
            name == "display")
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
