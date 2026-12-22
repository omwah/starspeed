#include "games/hyperspeed/hyperspeed_module.h"

#include "games/common/audio/cue_names.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/hooks/sound_setup.h"
#include "games/hyperspeed/front_screens.h"
#include "games/hyperspeed/hyperspeed_front_end.h"
#include "games/hyperspeed/hyperspeed_rules.h"
#include "games/hyperspeed/hyperspeed_sound.h"
#include "games/originals/originals.h"

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::hyperspeed {

namespace {

class original_sound final : public hooks::sound_setup {
public:
    std::unique_ptr<audio::sound_driver> adlib(hooks::host_view& view, audio::opl_synth& synth,
                                               std::chrono::nanoseconds tick_period,
                                               std::string& error) override {
        return make_sound_driver(view.files(), synth, tick_period, error);
    }
    bool has_mt32_driver(hooks::host_view& view) override {
        return view.files().exists("rsound.lt");
    }
    std::unique_ptr<audio::sound_driver> mt32(hooks::host_view& view, audio::midi_sink& synth,
                                              std::chrono::nanoseconds tick_period,
                                              std::string& error) override {
        return make_mt32_driver(view.files(), synth, tick_period, error);
    }
    std::optional<std::string_view> startup_cue(hooks::host_view&) override { return cues::title; }
};

} // namespace

void load_module(hooks::mod_host& host) {
    originals::register_species(host);
    originals::register_talk(host);
    // (A file that cannot be read stops the loading, which says which.)
    for (const std::string_view file : common::shipped_game_data_files)
        (void)host.add_data(file, common::shipped_game_data_file(host.id(), file));
    const auto handlers = shipped_species_handlers();
    for (const auto& name : handlers.story_event_names())
        host.register_story_event(name, *handlers.find_story_event(name));
    for (const auto& name : handlers.stock_rule_names())
        host.register_stock_rule(name, *handlers.find_stock_rule(name));
    for (const auto& name : handlers.aftermath_names())
        host.register_aftermath(name, *handlers.find_aftermath(name));
    for (const auto& name : handlers.spared_base_names())
        host.register_spared_base(name, *handlers.find_spared_base(name));
    decorate_rules(host.context(), host.species_handler_catalog());
    // (This game's start replaces the common one, and calls nothing of it.)
    const auto screens = std::make_shared<shared_screens>();
    host.context().decorate<hooks::front_end>(
        [screens](std::unique_ptr<hooks::front_end>) -> std::unique_ptr<hooks::front_end> {
            return make_front_end(screens);
        });
    host.context().decorate<hooks::port_pages>(
        [screens](std::unique_ptr<hooks::port_pages> next) -> std::unique_ptr<hooks::port_pages> {
            return make_port_pages(
                std::move(next), [screens](hooks::campaign_view& view) -> front_screens* {
                    auto* const adapter = dynamic_cast<common::campaign_view_adapter*>(&view);
                    return adapter ? screens->of(adapter->game().files(), &adapter->game())
                                   : nullptr;
                });
        });
    host.context().decorate<hooks::screen_catalog>(
        [screens](std::unique_ptr<hooks::screen_catalog>)
            -> std::unique_ptr<hooks::screen_catalog> { return make_screen_catalog(screens); });
    host.context().decorate<hooks::sound_setup>(
        [](std::unique_ptr<hooks::sound_setup>) -> std::unique_ptr<hooks::sound_setup> {
            return std::make_unique<original_sound>();
        });
}

} // namespace starspeed::games::hyperspeed
