#include "games/wide/pack/pack_manifest.h"

#include "core/words.h"
#include "games/common/module/builtin_module.h"
#include "games/original_module_ids.h"
#include "settings/settings.h"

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
                          core::tr("pack_manifest.game_toml", {std::string(e.description())}));
    }
    // The format comes first: a pack written for a later one is refused for that, whatever else in
    // it this program does not know.
    int format_given = 0;
    if (const auto* format = table.get("format")) {
        const auto n = format->value_exact<std::int64_t>();
        if (!n || *n < 1)
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_format_must_whole"));
        if (*n > pack_format)
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_game_needs_pack",
                                       {std::to_string(*n), std::to_string(pack_format)}));
        format_given = static_cast<int>(*n);
    }
    const auto text_of = [&](const char* key, std::string& into) -> core::result<void> {
        const auto* node = table.get(key);
        if (!node)
            return {};
        if (!node->is_string())
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_must_text", {key}));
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
        return core::fail(core::errc::invalid, core::tr("pack_manifest.game_toml_module_which_not",
                                                        {out.runs_on, names}));
    }
    if (auto ok = text_of("script", out.script); !ok)
        return std::unexpected(ok.error());
    if (table.contains("script") && (!stays_in_pack(out.script) || !out.script.ends_with(".lua")))
        return core::fail(core::errc::invalid,
                          core::tr("pack_manifest.game_toml_script_must_name"));
    if (const auto* most = table.get("script_instructions")) {
        const auto n = most->value_exact<std::int64_t>();
        if (!n || *n < pack_manifest::fewest_script_instructions)
            return core::fail(
                core::errc::invalid,
                core::tr("pack_manifest.game_toml_script_instructions",
                         {std::to_string(pack_manifest::fewest_script_instructions)}));
        out.script_instructions = static_cast<std::uint64_t>(*n);
    }
    if (const auto* own = table.get("own_rules")) {
        const auto b = own->value_exact<bool>();
        if (!b)
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_own_rules_must"));
        out.own_rules = *b;
    }
    if (const auto* parts = table.get("subsystems")) {
        const auto* list = parts->as_array();
        if (!list)
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_subsystems_must_list"));
        constexpr std::string_view known[] = {"chart", "travel", "ship",  "fights",
                                              "trade", "mining", "talks", "ending"};
        std::vector<std::string> names;
        for (const auto& entry : *list) {
            const auto* name = entry.as_string();
            if (!name || std::ranges::find(known, std::string_view(name->get())) == std::end(known))
                return core::fail(
                    core::errc::invalid,
                    core::tr("pack_manifest.game_toml_subsystems_lists_which",
                             {(name ? "'" + name->get().substr(0, 40) + "'"
                                    : core::tr("pack_manifest.something_not_name"))}));
            if (std::ranges::find(names, name->get()) != names.end())
                return core::fail(
                    core::errc::invalid,
                    core::tr("pack_manifest.game_toml_subsystems_names_twice", {name->get()}));
            names.push_back(name->get());
        }
        // (A subsystem and what it cannot do without.)
        for (const auto& [part, needed] :
             {std::pair<std::string_view, std::string_view>{"fights", "ship"}, {"mining", "trade"}})
            if (std::ranges::find(names, std::string(part)) != names.end() &&
                std::ranges::find(names, std::string(needed)) == names.end())
                return core::fail(core::errc::invalid,
                                  core::tr("pack_manifest.game_toml_subsystem_needs_which",
                                           {std::string(part), std::string(needed)}));
        out.subsystems = std::move(names);
    }
    if (const auto* mods = table.get("mods")) {
        const auto* list = mods->as_array();
        if (!list)
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_mods_must_list"));
        if (list->size() > most_bundled_mods)
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_mods_names_more",
                                       {std::to_string(most_bundled_mods)}));
        for (const auto& entry : *list) {
            const auto* name = entry.as_string();
            if (!name || !stays_in_pack(name->get()))
                return core::fail(core::errc::invalid,
                                  core::tr("pack_manifest.game_toml_each_mods_must"));
            if (std::ranges::find(out.bundled_mods, name->get()) != out.bundled_mods.end())
                return core::fail(
                    core::errc::invalid,
                    core::tr("pack_manifest.game_toml_mods_names_twice", {name->get()}));
            out.bundled_mods.push_back(name->get());
        }
    }
    if (!good_id(out.id))
        return core::fail(core::errc::invalid, core::tr("pack_manifest.game_toml_id_must_1"));
    if (out.name.empty())
        return core::fail(core::errc::invalid, core::tr("pack_manifest.game_toml_name_needed"));
    const auto* api = table.get("api");
    if (!api || !api->is_integer() || api->as_integer()->get() != 1)
        return core::fail(core::errc::invalid, core::tr("pack_manifest.game_toml_api_must_1"));
    // A game is in true colour, whatever its format, unless it says it is not. (One on an original
    // game's module shows that game's own models, which true colour does not: it is where it asks.)
    const bool full_colour =
        std::ranges::find(original_module_ids, std::string_view(out.runs_on)) ==
        std::end(original_module_ids);
    if (full_colour) {
        auto& unsaid = out.display.emplace();
        unsaid.truecolour = true;
        unsaid.own_size = false;
    }
    if (const auto* shown = table.get("display")) {
        const auto* t = shown->as_table();
        if (!t)
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_display_must_table"));
        pack_display display;
        display.truecolour = full_colour;
        for (const auto& [key, value] : *t) {
            const std::string name(key.str());
            const auto number = [&](int& into) -> core::result<void> {
                const auto n = value.value_exact<std::int64_t>();
                if (!n || *n < pack_display::smallest || *n > pack_display::largest)
                    return core::fail(core::errc::invalid,
                                      core::tr("pack_manifest.game_toml_display_must_whole",
                                               {name, std::to_string(pack_display::smallest),
                                                std::to_string(pack_display::largest)}));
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
                                      core::tr("pack_manifest.game_toml_display_truecolour_must"));
                display.truecolour = *b;
            } else if (name == "soft_text" || name == "smooth") {
                const auto b = value.value_exact<bool>();
                if (!b)
                    return core::fail(
                        core::errc::invalid,
                        core::tr("pack_manifest.game_toml_display_must_true", {name}));
                (name == "smooth" ? display.smooth : display.soft_text) = *b;
            } else
                return core::fail(core::errc::invalid,
                                  core::tr("pack_manifest.game_toml_there_nothing_called", {name}));
            if (!ok)
                return std::unexpected(ok.error());
        }
        out.display = display;
    }
    if (const auto* given = table.get("bindings")) {
        const auto* t = given->as_table();
        if (!t)
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_bindings_must_table"));
        // (Read as a settings file with nothing else in it, so that the two have one form.)
        std::ostringstream alone;
        alone << toml::table{{"bindings", *t}};
        auto read = settings::parse_settings(alone.str());
        if (!read)
            return core::fail(core::errc::invalid, core::tr("pack_manifest.game_toml_bindings_form",
                                                            {read.error().message}));
        out.bindings = std::move(read->binding_overrides);
    }
    if (const auto* given = table.get("shared_keys")) {
        const auto refused = [] {
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_shared_keys_form"));
        };
        const auto* t = given->as_table();
        if (!t)
            return refused();
        for (const auto& [code, list] : *t) {
            const auto* const names = list.as_array();
            auto& actions = out.shared_keys[std::string(code.str())];
            if (!names)
                return refused();
            for (const auto& entry : *names) {
                const auto* const name = entry.as_string();
                if (!name || name->get().empty())
                    return refused();
                actions.push_back(name->get());
            }
            if (actions.size() < 2)
                return refused();
        }
    }
    // The tables left are the game's options, given to the data reader as a game.json.
    toml::table options;
    for (const auto& [key, value] : table) {
        const std::string name(key.str());
        if (name == "id" || name == "name" || name == "api" || name == "module" ||
            name == "display" || name == "script" || name == "mods" || name == "own_rules" ||
            name == "subsystems" || name == "format" || name == "bindings" ||
            name == "shared_keys" || name == "script_instructions")
            continue;
        if (!value.is_table())
            return core::fail(core::errc::invalid,
                              core::tr("pack_manifest.game_toml_there_nothing_called_2", {name}));
        options.insert(name, *value.as_table());
    }
    std::ostringstream json;
    json << toml::json_formatter{options};
    out.options = json.str();
    return out;
}

} // namespace starspeed::games::pack
