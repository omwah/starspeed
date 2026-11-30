#include "games/hyperspeed/hyperspeed_front_end.h"

#include "games/common/host/game_host.h"
#include "games/common/module/front_end_requests.h"
#include "games/hyperspeed/hyperspeed_game.h"

namespace starspeed::games::hyperspeed {

namespace {

hyperspeed_game* game_of(hooks::host_view& view) {
    auto* const host = dynamic_cast<host::game_host*>(&view);
    return host ? host->kept<hyperspeed_game>() : nullptr;
}

class original_front_end final : public common::port_front_end {
public:
    bool ready(hooks::host_view& view, std::string& why) override {
        const auto* const game = game_of(view);
        // (Without a campaign the opening and the title are still shown.)
        if (game && (!game->engine() || game->engine()->has_cockpit()))
            return true;
        why = "this copy of the game lacks the files the cockpit is drawn from";
        return false;
    }
    const content::font& font(hooks::host_view& view) override { return game_of(view)->font(); }
    const content::font& cockpit_font(hooks::host_view& view) override {
        return game_of(view)->engine() ? game_of(view)->engine()->cockpit_font()
                                       : game_of(view)->font();
    }
    core::result<std::vector<std::unique_ptr<ui::screen>>>
    start(hooks::host_view& view, const hooks::launch_request& request) override {
        auto* const game = game_of(view);
        if (!game)
            return core::fail(core::errc::invalid, "this copy of the game lacks what that needs");
        const bool play = request.plays();
        std::vector<std::unique_ptr<ui::screen>> screens;
        screens.push_back(game->make_title_screen());
        if (play)
            if (auto menu =
                    game->make_options_menu()) // (the menu the credits lead to, also with no intro)
                screens.push_back(std::move(menu));
        if (play && request.intro)
            if (auto opening = game->make_opening())
                screens.push_back(std::move(opening));
        if (auto asked = common::add_requested_screens(game->engine(), request, screens); !asked)
            return std::unexpected(asked.error());
        return screens;
    }
};

class later_catalog final : public hooks::screen_catalog {
public:
    std::unique_ptr<ui::screen> make(hooks::host_view& view, std::string_view name,
                                     const hooks::screen_args& args) override {
        auto* const game = game_of(view);
        if (!game)
            return nullptr;
        if (name == "intro")
            return game->make_intro();
        if (name == "title_animation")
            return game->make_title_animation();
        if (name == "briefing")
            return game->make_briefing();
        if (name == "credits")
            return game->make_credits();
        if (name == "main_menu")
            return game->make_options_menu();
        if (name == "cluster_menu")
            return game->make_cluster_menu();
        if (name == "alien_menu")
            return game->make_alien_menu();
        if (name == "ship_view" && !args.numbers.contains("cluster"))
            return game->make_ship_view();
        // (Its opening is the parts above in turn, and the campaign's is the first game's movie.)
        if (name == "opening" || !game->engine())
            return nullptr;
        return game->engine()->make_named(name, args);
    }
    std::vector<std::string> names() const override {
        auto names = common::campaign::screen_names();
        std::erase(names, "opening");
        names.insert(names.end(), {"title_animation", "briefing", "cluster_menu"});
        return names;
    }
};

} // namespace

std::unique_ptr<hooks::screen_catalog> make_screen_catalog() {
    return std::make_unique<later_catalog>();
}

std::unique_ptr<hooks::front_end> make_front_end() {
    return std::make_unique<original_front_end>();
}

} // namespace starspeed::games::hyperspeed
