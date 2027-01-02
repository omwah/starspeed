#include "studio/core/held_game.h"

#include "ext/mod_discovery.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/save_description.h"
#include "games/common/campaign/travel.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/old_names.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/room/room_script.h"
#include "studio/core/own_data.h"
#include "studio/core/strings.h"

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
    held_source(const project& pack, std::map<std::string, std::string> with,
                std::shared_ptr<std::map<std::string, std::string>> texts)
        : pack_(pack), with_(std::move(with)), texts_(std::move(texts)) {
        for (const auto& path : pack.files())
            files_.emplace(vfs::normalise_path(path), path);
        for (const auto& [path, text] : with_)
            files_.emplace(vfs::normalise_path(path), path);
    }
    bool exists(const std::string& path) const override { return files_.contains(path); }
    core::result<vfs::bytes> read(const std::string& path) const override {
        const auto found = files_.find(path);
        if (found == files_.end())
            return core::fail(core::errc::not_found, tr("held_game.there_no", {path}));
        if (const auto given = with_.find(found->second); given != with_.end()) {
            texts_->emplace(found->second, given->second);
            return vfs::bytes(given->second.begin(), given->second.end());
        }
        const auto text = pack_.read(found->second);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            return core::fail(core::errc::not_found, tr("held_game.there_no", {path}));
        texts_->emplace(found->second, **text);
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
    std::shared_ptr<std::map<std::string, std::string>> texts_;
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

/// The files of the pack that are links to a file, which the program reads and the studio does not.
std::vector<std::string> linked_files(const std::filesystem::path& dir) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(
             dir, fs::directory_options::skip_permission_denied, error);
         !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->is_symlink(ignored) && it->is_regular_file(ignored)) {
            const auto name = it->path().lexically_relative(dir).generic_u8string();
            out.emplace_back(name.begin(), name.end());
        }
    }
    return out;
}

} // namespace

bool is_data_file(std::string_view path) {
    for (const std::string_view one : {"species.json", "clusters.json", "encounters.json",
                                       "prices.json", "talk_prices.json", "game.json", "cues.json"})
        if (path == one)
            return true;
    if (cluster_number(path) > 0)
        return true;
    for (const std::string_view folder : {"rules/", "content/"})
        if (path.starts_with(folder) && path.ends_with(".json") &&
            path.size() > folder.size() + 5 &&
            path.find('/', folder.size()) == std::string_view::npos)
            return true;
    return is_own_data_file(path);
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
    return number == 1 ? "the player's people" : tr("held_game.species", {std::to_string(number)});
}

std::vector<int> held_game::legs(int number, int distance) const {
    if (!data().rules.journey_meetings)
        return games::common::journey_legs(distance);
    const auto* const met = data().encounters_of(number);
    return games::common::even_journey_legs(
        distance, met ? met->leg_length : games::common::encounter_table{}.leg_length);
}

std::vector<std::pair<int, int>> held_game::leg_lengths(int number, int distance) const {
    std::vector<std::pair<int, int>> out;
    if (!data().rules.journey_meetings) {
        for (const int leg : legs(number, distance))
            if (!out.empty() && out.back().first == leg)
                ++out.back().second;
            else
                out.emplace_back(leg, 1);
        return out;
    }
    // (As `even_journey_legs` parts it: what is left over makes some of them longer by one.)
    const auto* const met = data().encounters_of(number);
    const int length = met ? met->leg_length : games::common::encounter_table{}.leg_length;
    const int count = std::max(1, (distance + length - 1) / length);
    const int longer = distance % count;
    if (count > longer)
        out.emplace_back(distance / count, count - longer);
    if (longer > 0)
        out.emplace_back(distance / count + 1, longer);
    return out;
}

namespace {

/// The pack's game with its modules and scripts loaded (but for the studio's own scripts, without
/// `studio_scripts`), before its content is read.
core::result<held_game> load_game_of(const project& pack,
                                     const std::map<std::string, std::string>& with,
                                     std::vector<vfs::file_read>& asked, bool studio_scripts) {
    held_game out;
    out.files = std::make_unique<vfs::vfs>();
    out.texts = std::make_shared<std::map<std::string, std::string>>();
    out.files->mount("pack", std::make_unique<held_source>(pack, with, out.texts));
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
    if (!studio_scripts && script->has_value()) {
        auto& own = (*script)->manifest;
        std::erase_if(own.then_required,
                      [](const std::string& name) { return name.starts_with("scripts.studio."); });
        if (own.entry.empty() && own.then_required.empty())
            script->reset();
    }
    if (script->has_value())
        out.script_id = (*script)->manifest.id;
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
    return out;
}

core::result<held_game> read_game_of(const project& pack,
                                     const std::map<std::string, std::string>& with,
                                     std::vector<vfs::file_read>& asked) {
    auto loaded = load_game_of(pack, with, asked, true);
    if (!loaded)
        return loaded;
    held_game out = std::move(*loaded);
    const auto& data = out.host->data();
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
                    return core::fail(
                        core::errc::invalid,
                        tr("held_game.clusters_json_held_species_which",
                           {std::to_string(number), system.name, std::to_string(system.species)}));
    out.files->log_reads(nullptr);
    for (const auto& one : asked)
        out.asked.insert(one.path);
    return out;
}

} // namespace

core::result<held_game> read_held_game(const project& pack,
                                       const std::map<std::string, std::string>& with) {
    std::vector<vfs::file_read> asked;
    auto out = read_game_of(pack, with, asked);
    for (const auto& link : linked_files(pack.dir())) {
        const auto path = vfs::normalise_path(link);
        // (The game itself asks for none of the pack's own data files: only a script does.)
        if ((is_data_file(path) && !is_own_data_file(path)) || path.starts_with("dialog/") ||
            std::ranges::any_of(asked, [&](const auto& one) { return one.path == path; }))
            return core::fail(core::errc::unsupported,
                              tr("held_game.studio_cannot_judge_packs_game", {link}));
    }
    return out;
}

core::result<held_game> read_game(const project& pack) {
    auto game = read_held_game(pack);
    if (!game && game.error().code != core::errc::unsupported)
        return core::fail(core::errc::invalid,
                          tr("held_game.game_cannot_read_pack", {game.error().message}));
    return game;
}

namespace {

/// The pack's game with the scripts a person wrote, all of them run.
core::result<held_game> scripts_run(const project& pack) {
    std::vector<vfs::file_read> asked;
    auto game = load_game_of(pack, {}, asked, false);
    if (!game)
        return game;
    game->files->log_reads(nullptr);
    if (const auto& skipped = game->host->skipped(); !skipped.empty())
        return core::fail(core::errc::unsupported,
                          tr("held_game.scripts_not_run", {skipped.front()}));
    return game;
}

} // namespace

core::result<std::vector<std::string>> rooms_registered(const project& pack) {
    const auto game = scripts_run(pack);
    if (!game)
        return std::unexpected(game.error());
    auto& services = game->host->services();
    if (!services.has<games::hooks::room_scripts>())
        return std::vector<std::string>{};
    return ext::service_ref<games::hooks::room_scripts>(services)->names();
}

core::result<script_offers> offers_to_room(const project& pack, const std::string& name) {
    const auto game = scripts_run(pack);
    if (!game)
        return std::unexpected(game.error());
    script_offers out;
    auto& services = game->host->services();
    if (!services.has<games::hooks::room_scripts>())
        return out;
    const auto rooms = ext::service_ref<games::hooks::room_scripts>(services);
    if (const auto options = rooms->options(name))
        for (const auto& [called, talk] : options->talks)
            out.talks.push_back({called, talk.by, talk.talk, talk.species});
    if (!game->script_id.empty())
        out.actions = rooms->actions(game->script_id);
    return out;
}

bool from_program(const held_game& game, const std::string& file) {
    return game.data().program_files.contains(file);
}

std::string copy_it_first(const held_game& game, const std::string& file) {
    return tr("held_game.pack_has_no_game_uses", {file, game.host->game_module()});
}

std::vector<std::string> what_saves_lack(const held_game& before, const held_game& after) {
    using namespace games::common;
    json was = without_subsystems(describe_game(before.data(), {}));
    json is = without_subsystems(describe_game(after.data(), {}));
    accept_earlier(was, is, after.data());
    auto out = description_differences(was, is);
    const auto &old = before.data(), &now = after.data();

    // Where a saved game goes on.
    if (old.saving.declared) {
        const auto goes_on = [&](const std::string& screen) {
            return now.saving.declared && now.saving.is_checkpoint(screen);
        };
        for (const auto& screen : old.saving.checkpoints)
            if (!goes_on(screen))
                out.push_back(tr("held_game.rules_saving_json_game_saved", {screen}));
        // (A room is entered again over the checkpoint it is inside, or over a system's page.)
        std::set<std::string> under;
        if (old.saving.allows("room")) {
            under.insert(old.saving.resume_for("room"));
            if (old.saving.is_checkpoint("system_view"))
                under.insert("system_view");
        }
        for (const auto& screen : under)
            if (goes_on(screen) &&
                (!now.saving.allows("room") ||
                 (screen != "system_view" && now.saving.resume_for("room") != screen)))
                out.push_back(tr("held_game.rules_saving_json_game_saved_room", {screen}));
    }

    // What lets a game saved before an earlier change of the pack be read.
    if (old.items && now.items)
        for (const auto& item : old.items->items()) {
            const int at = now.items->find(item.id);
            if (at < 0)
                continue; // (told above)
            const auto& is_now = now.items->at(at);
            if (item.added_later && !is_now.added_later)
                out.push_back(tr("held_game.rules_items_json_game_saved", {item.id}));
            for (const auto& former : item.formerly)
                if (std::ranges::find(is_now.formerly, former) == is_now.formerly.end())
                    out.push_back(
                        tr("held_game.rules_items_json_game_saved_when", {item.id, former}));
        }
    if (old.ship.complete() && old.ship.refit_saved && now.ship.complete() && !now.ship.refit_saved)
        out.push_back(tr("held_game.rules_ship_json_game_saved"));
    return out;
}

} // namespace starspeed::studio
