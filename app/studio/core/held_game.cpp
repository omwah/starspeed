#include "studio/core/held_game.h"

#include "ext/mod_discovery.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/save_description.h"
#include "games/common/campaign/travel.h"
#include "games/common/old_names.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_game.h"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <utility>

namespace starspeed::studio {

namespace {

namespace gp = games::pack;
using nlohmann::json;

/// The files of a pack with the changes held.
class held_source final : public vfs::file_source {
public:
    held_source(const project& pack, std::map<std::string, std::string> with)
        : pack_(pack), with_(std::move(with)) {
        for (const auto& path : pack.files())
            files_.emplace(vfs::normalise_path(path), path);
        for (const auto& [path, text] : with_)
            files_.emplace(vfs::normalise_path(path), path);
    }
    bool exists(const std::string& path) const override { return files_.contains(path); }
    core::result<vfs::bytes> read(const std::string& path) const override {
        const auto found = files_.find(path);
        if (found == files_.end())
            return core::fail(core::errc::not_found, "there is no " + path);
        if (const auto given = with_.find(found->second); given != with_.end())
            return vfs::bytes(given->second.begin(), given->second.end());
        const auto text = pack_.read(found->second);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            return core::fail(core::errc::not_found, "there is no " + path);
        return vfs::bytes((*text)->begin(), (*text)->end());
    }
    std::vector<std::string> list() const override {
        std::vector<std::string> out;
        for (const auto& [path, real] : files_)
            out.push_back(path);
        return out;
    }

private:
    const project& pack_;
    std::map<std::string, std::string> with_;
    std::map<std::string, std::string> files_; ///< by the path the game asks for
};

/// The number `<n>` of `clusters/<n>.json`, or -1.
int cluster_number(std::string_view path) {
    constexpr std::string_view folder = "clusters/", ending = ".json";
    if (!path.starts_with(folder) || !path.ends_with(ending) ||
        path.size() <= folder.size() + ending.size())
        return -1;
    const auto digits = path.substr(folder.size(), path.size() - folder.size() - ending.size());
    int number = -1;
    const auto read = std::from_chars(digits.data(), digits.data() + digits.size(), number);
    return read.ec == std::errc() && read.ptr == digits.data() + digits.size() && number > 0
               ? number
               : -1;
}

} // namespace

bool is_data_file(std::string_view path) {
    for (const std::string_view one : {"species.json", "clusters.json", "encounters.json",
                                       "prices.json", "talk_prices.json", "game.json"})
        if (path == one)
            return true;
    if (cluster_number(path) > 0)
        return true;
    for (const std::string_view folder : {"rules/", "content/"})
        if (path.starts_with(folder) && path.ends_with(".json") &&
            path.size() > folder.size() + 5 &&
            path.find('/', folder.size()) == std::string_view::npos)
            return true;
    return false;
}

bool is_system_words_file(std::string_view path, std::string_view text) {
    if (path != "words/screens.json")
        return false;
    const auto doc = json::parse(text.begin(), text.end(), nullptr, false);
    return doc.is_object() && doc.contains("systems") && doc.at("systems").is_array();
}

std::string held_game::species_name(int number) const {
    if (number == 0)
        return "nobody";
    if (const auto* const found = data().traits(number))
        return found->name;
    return number == 1 ? "the player's people" : "species " + std::to_string(number);
}

std::vector<int> held_game::legs(int number, int distance) const {
    if (!data().rules.journey_meetings)
        return games::common::journey_legs(distance);
    const auto* const met = data().encounters_of(number);
    return games::common::even_journey_legs(
        distance, met ? met->leg_length : games::common::encounter_table{}.leg_length);
}

core::result<held_game> read_held_game(const project& pack,
                                       const std::map<std::string, std::string>& with) {
    held_game out;
    out.files = std::make_unique<vfs::vfs>();
    out.files->mount("pack", std::make_unique<held_source>(pack, with));
    std::vector<vfs::file_read> asked;
    out.files->log_reads(&asked);
    std::vector<std::string_view> modules;
    for (const auto& module : games::builtin_modules())
        if (module.for_packs)
            modules.push_back(module.id);
    const auto manifest = gp::read_manifest(*out.files, modules);
    if (!manifest)
        return std::unexpected(manifest.error());

    // (The pack's scripts and bundled mods, as the program finds them.)
    ext::player_mods mods;
    auto script = gp::own_script_mod(pack.dir(), *manifest);
    if (!script)
        return std::unexpected(script.error());
    const auto dirs = gp::bundled_mod_dirs(pack.dir(), *manifest);
    if (!dirs)
        return std::unexpected(dirs.error());
    if (!dirs->empty() || script->has_value()) {
        ext::builtin_names builtins;
        for (const auto& module : games::builtin_modules())
            builtins.known.emplace_back(module.id);
        builtins.running = {std::string(games::common_module_id), gp::module_of(*manifest)};
        auto found = ext::find_player_mods(pack.dir() / "no-player-mods", std::nullopt,
                                           games::old_names::files, builtins, *dirs);
        if (!found)
            return std::unexpected(found.error());
        mods = std::move(*found);
        if (auto added = gp::add_own_script(mods, std::move(*script)); !added)
            return std::unexpected(added.error());
        if (auto mounted = ext::mount_player_mods(*out.files, mods); !mounted)
            return std::unexpected(mounted.error());
    }

    out.host = games::host::game_host::open_pack(*out.files, gp::module_of(*manifest));
    auto& data = out.host->data_to_set();
    std::vector<std::string> warnings;
    if (auto ok = gp::apply_pack_options(data, *manifest); !ok)
        return std::unexpected(ok.error());
    if (auto ok = gp::read_pack_cues(*out.files, data, warnings); !ok)
        return std::unexpected(ok.error());
    for (const auto read : {&gp::read_pack_numbers, &gp::read_pack_species_fields,
                            &gp::read_pack_systems, &gp::read_pack_game_data})
        if (auto ok = read(*out.files, data); !ok)
            return std::unexpected(ok.error());
    if (auto ok = out.host->load_modules(games::builtin_modules(), mods); !ok)
        return std::unexpected(ok.error());

    auto content = gp::read_pack_content(*out.files, data.items, data.ship_layout,
                                         data.fight_shape.launch_types.size());
    if (!content)
        return std::unexpected(content.error());
    out.content = std::move(*content);
    for (const auto& path : out.files->list()) {
        const int number = cluster_number(path);
        if (number < 0)
            continue;
        auto cluster = out.content->cluster(number);
        if (!cluster)
            continue;
        if (!*cluster)
            return std::unexpected(cluster->error());
        out.clusters.emplace(number, std::move(**cluster));
    }
    // (Every system is held by a species the game has, as the checker asks.)
    if (!data.species_list.empty())
        for (const auto& [number, cluster] : out.clusters)
            for (const auto& system : cluster.systems)
                if (system.species > 1 && !data.traits(system.species))
                    return core::fail(core::errc::invalid,
                                      "clusters/" + std::to_string(number) +
                                          ".json: " + system.name + " is held by species " +
                                          std::to_string(system.species) +
                                          ", which species.json does not have");
    out.files->log_reads(nullptr);
    for (const auto& one : asked)
        out.asked.insert(one.path);
    return out;
}

std::vector<std::string> what_saves_lack(const held_game& before, const held_game& after) {
    using namespace games::common;
    json was = without_subsystems(describe_game(before.data(), {}));
    json is = without_subsystems(describe_game(after.data(), {}));
    accept_earlier(was, is, after.data());
    return description_differences(was, is);
}

} // namespace starspeed::studio
