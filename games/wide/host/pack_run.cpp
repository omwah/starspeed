#include "games/wide/host/pack_run.h"

#include "core/words.h"
#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/session.h"
#include "games/wide/pack/pack_game.h"

#include <cstdio>
#include <string>
#include <utility>

namespace starspeed::games::host {

namespace {

class pack_run final : public run_policy {
public:
    explicit pack_run(pack::pack_manifest manifest) : manifest_(std::move(manifest)) {}

    // (A pack keeps its saved games in a folder of its own, apart from the originals' and other
    // packs'.)
    std::filesystem::path save_dir_of(std::filesystem::path usual) const override {
        return usual / "packs" / manifest_.id;
    }
    std::vector<std::string> running_modules(const vfs::vfs& files,
                                             const std::vector<std::string>& known) const override {
        (void)files, (void)known;
        return {std::string(common_module_id), pack::module_of(manifest_)};
    }
    // A pack's own script and the mods it bundles are the game's, and are always on.
    core::result<std::vector<std::filesystem::path>>
    bundled_mods(const std::filesystem::path& game_dir) override {
        auto dirs = pack::bundled_mod_dirs(game_dir, manifest_);
        auto script = pack::own_script_mod(game_dir, manifest_);
        if (!dirs || !script)
            return std::unexpected(!dirs ? dirs.error() : script.error());
        own_script_ = std::move(*script);
        return std::move(*dirs);
    }
    core::result<void> mods_found(ext::player_mods& mods) override {
        if (auto added = pack::add_own_script(mods, std::move(own_script_)); !added)
            return added;
        // (A player's mod whose 2D scenes are still directly in scenes/ is left out, and told of.)
        pack::leave_out_old_scene_mods(mods);
        return {};
    }
    // (A pack, or a mod over it, whose 2D scenes are still directly in scenes/ is refused, each
    // file told where it goes.)
    core::result<void> mods_mounted(const vfs::vfs& files) const override {
        return pack::refuse_old_scenes(files);
    }
    core::result<std::unique_ptr<game_host>> open_host(const vfs::vfs& files) const override {
        return game_host::open_pack(files, pack::module_of(manifest_));
    }
    core::result<void> before_modules(game_host& host, const vfs::vfs& files,
                                      const tell_line& tell) const override {
        if (auto applied = pack::apply_pack_options(host.data_to_set(), manifest_); !applied)
            return applied;
        // (A pack names its own sounds; mods' cues.json go over them as the modules load.)
        std::vector<std::string> warnings;
        if (auto cues = pack::read_pack_cues(files, host.data_to_set(), warnings); !cues)
            return cues;
        for (const auto& line : warnings)
            tell("warning: " + line);
        // (The numbers of the game's rules, which a game with its own rules must give whole.)
        if (auto numbers = pack::read_pack_numbers(files, host.data_to_set()); !numbers)
            return numbers;
        // (How the species keep their fields and what a system holds: the data the modules give
        // is read by these, so they come before the modules load.)
        if (auto fields = pack::read_pack_species_fields(files, host.data_to_set()); !fields)
            return fields;
        if (auto systems = pack::read_pack_systems(files, host.data_to_set()); !systems)
            return systems;
        // (A pack brings its species, clusters, encounters, prices and rules itself, whichever
        // module it runs on; they are read after the items and fields above, before any mod's.)
        return pack::read_pack_game_data(files, host.data_to_set());
    }
    // (What the game says of how it is drawn: its own presentation, if it names one. And its keys,
    // over those its module gives.)
    void after_modules(game_host& host, const vfs::vfs& files) const override {
        for (const auto& fault : pack::apply_pack_bindings(host.actions_to_set(), manifest_))
            std::fputs(core::tr("pack_run.warning_bindings", {fault}).c_str(), stderr);
        pack::leave_out_weapon_actions(host.actions_to_set(), host.data().fight_shape.without);
        pack::apply_display(host.services(), manifest_, &files);
    }
    void load_campaign(game_host& host, const vfs::vfs& files,
                       const std::filesystem::path& save_dir) const override {
        if (auto loaded = pack::load_pack(files, manifest_, save_dir, host.random()); loaded)
            host.keep(std::move(loaded->campaign));
        else
            host.no_campaign(loaded.error().message);
    }

    std::string window_title() const override { return manifest_.name; }
    std::optional<own_picture> picture() const override {
        if (!manifest_.display || !manifest_.display->own_size)
            return std::nullopt;
        return own_picture{manifest_.display->width, manifest_.display->height,
                           manifest_.display->smooth};
    }

    std::string pack_id() const override { return manifest_.id; }
    // (Only a game drawn in true colour has screens that fill a picture of a size it is given.)
    bool set_picture_size(int width, int height) override {
        if (!manifest_.display || !manifest_.display->truecolour)
            return false;
        manifest_.display->width = width;
        manifest_.display->height = height;
        manifest_.display->own_size = true;
        return true;
    }

    // (The original games' models are not a pack's: asked for by name, the run is told so.
    // Nothing is said of the setting, which the games share.)
    bool offers_gpu_models(const gpu_models_run& run, const tell_line& tell) const override {
        if (run.asked.per_unit > 0)
            tell("graphics: STARSPEED_GPU_MODELS is for the original games; it changes nothing in "
                 "this one");
        return false;
    }

    // A pack game's fights are not held: they are drawn at the display's rate.
    std::optional<std::uint64_t> cadence_frames(const session& on) const override {
        (void)on;
        return std::nullopt;
    }

private:
    pack::pack_manifest manifest_;
    std::optional<ext::found_mod> own_script_; ///< the game's own script, until it is added
};

} // namespace

std::unique_ptr<run_policy> make_pack_run_policy(pack::pack_manifest manifest) {
    return std::make_unique<pack_run>(std::move(manifest));
}

} // namespace starspeed::games::host
