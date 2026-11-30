#include "games/common/campaign/default_rules.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/module/builtin_module.h"
#include "games/common/module/front_end_requests.h"

#include <string>

namespace starspeed::games::common {

namespace {
/// A game whose module brings no front end of its own.
class no_screens final : public hooks::screen_catalog {
public:
    std::unique_ptr<ui::screen> make(hooks::host_view&, std::string_view,
                                     const hooks::screen_args&) override {
        return nullptr;
    }
    std::vector<std::string> names() const override { return {}; }
};

class no_front_end final : public port_front_end {
public:
    bool ready(hooks::host_view&, std::string& why) override {
        why = "this game has no front end";
        return false;
    }
    const content::font& font(hooks::host_view&) override { return none_; }
    const content::font& cockpit_font(hooks::host_view&) override { return none_; }
    core::result<std::vector<std::unique_ptr<ui::screen>>>
    start(hooks::host_view&, const hooks::launch_request&) override {
        return core::fail(core::errc::invalid, "this game has no front end");
    }

private:
    content::font none_;
};
} // namespace

void load_module(hooks::mod_host& host) {
    const auto& makers = combat::species_makers::shipped();
    for (const auto& name : makers.names())
        host.register_species_maker(name, makers.find(name));
    hooks::species_handlers named;
    add_story_events(named);
    for (const auto& name : named.story_event_names())
        host.register_story_event(name, *named.find_story_event(name));
    host.provide<hooks::front_end>(std::make_unique<no_front_end>());
    host.provide<hooks::screen_catalog>(std::make_unique<no_screens>());
    provide_default_rules(host.context(), host.species_maker_catalog(),
                          host.species_handler_catalog());
    for (const auto& layer : controls::flight_layers())
        host.register_flight_layer({std::string(layer.name), std::string(layer.summary), layer.make});
}

} // namespace starspeed::games::common
