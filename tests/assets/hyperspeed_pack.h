#pragma once
// The second game as a test plays it without the host: its campaign with its rules, and its own
// screens.
#include "games/common/campaign/campaign.h"
#include "games/hyperspeed/front_screens.h"
#include "games/hyperspeed/hyperspeed_rules.h"
#include "temp_root.h"

#include <filesystem>
#include <memory>

namespace starspeed::test {

class hyperspeed_pack {
public:
    static core::result<std::unique_ptr<hyperspeed_pack>>
    load(const vfs::vfs& files,
         const std::filesystem::path& save_dir = starspeed::test_files::temp_root() /
                                                 "starspeed-hyperspeed",
         core::shared_rng chance = {}) {
        auto pack = std::make_unique<hyperspeed_pack>();
        if (auto campaign = games::common::campaign::load(files, save_dir, std::move(chance)))
            pack->campaign_ = std::move(*campaign);
        auto screens = games::hyperspeed::front_screens::load(files, pack->campaign_.get());
        if (!screens)
            return std::unexpected(screens.error());
        pack->screens_ = std::move(*screens);
        if (pack->campaign_) {
            // (As the module does: the game goes back to the first menu of its own screens.)
            std::shared_ptr<ext::registry> services = games::hyperspeed::default_rules();
            services->decorate<games::hooks::port_pages>(
                "test",
                [own = pack->screens_.get()](std::unique_ptr<games::hooks::port_pages> next) {
                    return games::hyperspeed::make_port_pages(
                        std::move(next), [own](games::hooks::campaign_view&) { return own; });
                });
            pack->campaign_->use_own_services(std::move(services));
        }
        return pack;
    }

    const content::font& font() const { return screens_->font(); }
    games::common::campaign* engine() const { return campaign_.get(); }
    games::hyperspeed::front_screens& screens() const { return *screens_; }
    std::unique_ptr<games::ui::screen> make_title_screen() { return screens_->make_title_screen(); }
    std::unique_ptr<games::ui::screen> make_opening() { return screens_->make_opening(); }
    std::unique_ptr<games::ui::screen> make_intro() { return screens_->make_intro(); }
    std::unique_ptr<games::ui::screen> make_title_animation() {
        return screens_->make_title_animation();
    }
    std::unique_ptr<games::ui::screen> make_briefing() { return screens_->make_briefing(); }
    std::unique_ptr<games::ui::screen> make_credits() { return screens_->make_credits(); }
    std::unique_ptr<games::ui::screen> make_options_menu() { return screens_->make_options_menu(); }
    std::unique_ptr<games::ui::screen> make_alien_menu() { return screens_->make_alien_menu(); }
    std::unique_ptr<games::ui::screen> make_cluster_menu() { return screens_->make_cluster_menu(); }
    std::unique_ptr<games::ui::screen> make_ship_view() { return screens_->make_ship_view(); }

private:
    std::unique_ptr<games::common::campaign> campaign_; ///< before the screens, which point at it
    std::unique_ptr<games::hyperspeed::front_screens> screens_;
};

} // namespace starspeed::test
