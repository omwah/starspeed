#include "games/wide/pack/pack_front_end.h"

#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/hooks/new_game.h"
#include "games/common/host/game_host.h"
#include "games/common/module/front_end_requests.h"
#include "games/common/sequence/menu_screen.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/world/components.h"
#include "games/wide/pack/withheld_screens.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::pack {

namespace {

using sequence::menu_choice;

/// What the parts of the front end share: the run they serve (known once the front end is first
/// asked anything) and what was read of the pack's files.
struct front_state {
    host::game_host* host = nullptr;
    std::optional<core::result<front_files>> read;

    common::campaign* campaign() const { return host ? host->campaign() : nullptr; }
    /// The files read, if they have been and are good.
    const front_files* files() const { return read && *read ? &**read : nullptr; }
    /// The menus, if the pack has them.
    const sequence::menus* menus() const {
        const auto* const f = files();
        return f && f->menus ? &*f->menus : nullptr;
    }
};

std::string text_of(const vfs::bytes& bytes) {
    return {bytes.begin(), bytes.end()};
}

sequence::picture_source pictures_of(common::campaign& game) {
    return [&game](std::string_view name) { return game.content_of_game().picture(name); };
}

/// The screen of the 3D scene `name`, played with no arguments, as a menu line or a sequence's step
/// plays it (null where it cannot be: the error stream says why).
std::unique_ptr<ui::screen> scene3d_named(common::campaign& game, std::string_view name) {
    std::string why;
    auto scene = game.make_scene3d(name, std::string(), why);
    if (!scene)
        std::fprintf(stderr, "the 3D scene '%.*s' is not played: %s\n",
                     static_cast<int>(name.size()), name.data(), why.c_str());
    return scene;
}

sequence::scene3d_maker scenes_of(common::campaign& game) {
    return [&game](std::string_view name) { return scene3d_named(game, name); };
}

/// The screen of the room `name`, entered by `entry` (empty: none) with no arguments, as a menu
/// line or a sequence's step enters it (null where it cannot be: the error stream says why).
std::unique_ptr<ui::screen> room_named(common::campaign& game, std::string_view name,
                                       std::string_view entry) {
    std::string why;
    auto room = game.make_room(name, std::string(), why, {std::string(entry), 0, nullptr});
    if (!room)
        std::fprintf(stderr, "the room '%.*s' is not entered: %s\n", static_cast<int>(name.size()),
                     name.data(), why.c_str());
    return room;
}

sequence::room_maker rooms_of(common::campaign& game) {
    return [&game](std::string_view name, std::string_view entry) {
        return room_named(game, name, entry);
    };
}

std::unique_ptr<ui::screen> make_page(const std::shared_ptr<front_state>& state,
                                      const sequence::menu_page& page);

/// The sequence `name` over the game (null where the pack's front end did not read it).
std::unique_ptr<ui::screen> sequence_named(const front_state& state, const std::string& name) {
    const auto* const files = state.files();
    if (!files || !files->sequences.contains(name))
        return nullptr;
    auto& game = *state.campaign();
    return std::make_unique<sequence::sequence_screen>(
        "sequence." + name, files->sequences.find(name)->second, pictures_of(game), scenes_of(game),
        rooms_of(game));
}

/// The places of a new game that are the front end's: a sequence, or a page of the menus.
common::campaign::front_place_maker places_of(const std::shared_ptr<front_state>& state) {
    return
        [held = std::weak_ptr<front_state>(state)](
            const hooks::new_game_place& place, std::string& why) -> std::unique_ptr<ui::screen> {
            const auto kept = held.lock();
            if (kept && place.what == hooks::new_game_place::kind::sequence)
                if (auto made = sequence_named(*kept, place.name))
                    return made;
            if (kept && place.what == hooks::new_game_place::kind::page)
                if (const auto* const menus = kept->menus())
                    if (const auto* const page = menus->page(place.name))
                        return make_page(kept, *page);
            why = "the pack has none of that name";
            return nullptr;
        };
}

/// Notes the run and reads the pack's files, once; false with `why` said if they cannot be.
bool read_once(const std::shared_ptr<front_state>& shared, hooks::host_view& view,
               std::string& why) {
    auto& state = *shared;
    if (!state.host)
        state.host = dynamic_cast<host::game_host*>(&view);
    auto* const game = state.campaign();
    if (!game) {
        why = state.host && !state.host->why_no_campaign().empty() ? state.host->why_no_campaign()
                                                                   : "the pack's game did not load";
        return false;
    }
    if (!state.read) {
        const auto screens =
            ext::service_ref<hooks::screen_catalog>(state.host->services())->names();
        state.read = read_front_files(state.host->files(), pictures_of(*game), screens,
                                      content_draws_window_pages(game->content_of_game()));
        game->set_front_places(places_of(shared));
    }
    if (!*state.read) {
        why = state.read->error().message;
        return false;
    }
    return true;
}

/// The list of saved games, laid out as `page`, of which the one chosen is loaded in its place.
std::unique_ptr<ui::screen> make_load_list(common::campaign& game, sequence::menu_page page) {
    page.name = "load_game";
    page.back = sequence::menu_page::backing::back;
    auto lines = [&game] {
        std::vector<sequence::live_line> out;
        for (const auto& name : game.saved_names()) {
            out.push_back({{name, true}, [&game, name] {
                               auto loaded = game.load_from(game.save_file_named(name));
                               return loaded && *loaded
                                          ? ui::screen_action::replace(std::move(*loaded))
                                          : ui::screen_action::none();
                           }});
        }
        return out;
    };
    return std::make_unique<sequence::menu_screen>(std::move(page), std::move(lines),
                                                   pictures_of(game), game.menu_scheme());
}

/// What choosing a line of a page does.
std::function<ui::screen_action()> choice_does(const std::shared_ptr<front_state>& state,
                                               const sequence::menu_page& page,
                                               const menu_choice& choice) {
    auto& game = *state->campaign();
    switch (choice.what) {
    case menu_choice::action::new_game:
        return [&game, cluster = choice.cluster] {
            auto first = game.new_game_from_menu(cluster); // (the pilot, or where the flow says)
            return first ? ui::screen_action::push(std::move(first)) : ui::screen_action::none();
        };
    case menu_choice::action::load_game:
        return [&game, page] {
            common::campaign_view_adapter view(game);
            // (The program's own dialog where the game's content draws it; else a list.)
            if (auto dialog = ext::service_ref<hooks::port_pages>(game.services())
                                  ->file_dialog(view, false, nullptr))
                return ui::screen_action::push(std::move(dialog));
            return ui::screen_action::push(make_load_list(game, page));
        };
    case menu_choice::action::settings:
        return [&game] {
            common::campaign_view_adapter view(game);
            auto settings = ext::service_ref<hooks::port_pages>(game.services())->settings(view);
            return settings ? ui::screen_action::push(std::move(settings))
                            : ui::screen_action::none();
        };
    case menu_choice::action::menu:
        return [state, target = choice.target] {
            const auto* const to = state->menus() ? state->menus()->page(target) : nullptr;
            return to ? ui::screen_action::push(make_page(state, *to)) : ui::screen_action::none();
        };
    case menu_choice::action::back:
        return [] { return ui::screen_action::pop(); };
    case menu_choice::action::sequence:
        return [state, target = choice.target]() -> ui::screen_action {
            auto played = sequence_named(*state, target);
            return played ? ui::screen_action::push(std::move(played)) : ui::screen_action::none();
        };
    case menu_choice::action::scene3d:
        return [&game, target = choice.target] {
            auto scene = scene3d_named(game, target);
            return scene ? ui::screen_action::push(std::move(scene)) : ui::screen_action::none();
        };
    case menu_choice::action::room:
        return [&game, target = choice.target, entry = choice.entry] {
            auto room = room_named(game, target, entry);
            return room ? ui::screen_action::push(std::move(room)) : ui::screen_action::none();
        };
    case menu_choice::action::screen:
        return [state, target = choice.target, with = choice.with] {
            hooks::screen_args args;
            args.numbers = with;
            auto screen = ext::service_ref<hooks::screen_catalog>(state->host->services())
                              ->make(*state->host, target, args);
            return screen ? ui::screen_action::push(std::move(screen)) : ui::screen_action::none();
        };
    case menu_choice::action::quit:
        return [&game] {
            return ui::ask_to_quit(false, game.content_of_game().window_pages().prompt);
        };
    }
    return {};
}

/// Whether the game in hand has set the variable `name` (a story flag): the player's, if there is
/// one; a game not begun has set nothing.
bool flag_is_set(common::campaign& game, const std::string& name) {
    for (const auto player : game.world().view<variables, player_tag>())
        return game.world().get<variables>(player).get(name) != 0;
    return false;
}

/// The lines of a page as they are now: its own, then those mods put under it.
std::vector<sequence::live_line> lines_of(const std::shared_ptr<front_state>& state,
                                          const sequence::menu_page& page) {
    auto& game = *state->campaign();
    std::vector<sequence::live_line> out;
    for (const auto& choice : page.choices) {
        bool enabled = true;
        if (choice.what == menu_choice::action::new_game)
            enabled = game.content_of_game().has_cluster(choice.cluster);
        else if (choice.what == menu_choice::action::load_game)
            enabled = !game.saved_names().empty();
        std::string label = choice.label;
        // (A line locked until a flag is set is greyed, and says what unlocks it, until then.)
        if (!choice.locked_until.empty() && !flag_is_set(game, choice.locked_until)) {
            enabled = false;
            if (!choice.locked_says.empty())
                label = choice.locked_says;
        }
        out.push_back({{label, enabled}, choice_does(state, page, choice)});
    }
    common::campaign_view_adapter view(game);
    for (auto& line : ext::service_ref<hooks::menu_lines>(game.services())->below(view, page.name))
        out.push_back({{line.item.label, line.item.enabled}, std::move(line.choose)});
    return out;
}

std::unique_ptr<ui::screen> make_page(const std::shared_ptr<front_state>& state,
                                      const sequence::menu_page& page) {
    return std::make_unique<sequence::menu_screen>(
        page, [state, page] { return lines_of(state, page); }, pictures_of(*state->campaign()),
        state->campaign()->menu_scheme());
}

class pack_front_end final : public common::port_front_end {
public:
    explicit pack_front_end(std::shared_ptr<front_state> state) : state_(std::move(state)) {}

    bool ready(hooks::host_view& view, std::string& why) override {
        return read_once(state_, view, why);
    }
    const content::font& font(hooks::host_view& view) override {
        (void)read_once(state_, view, ignored_);
        return state_->campaign() ? state_->campaign()->font() : none_;
    }
    const content::font& cockpit_font(hooks::host_view& view) override {
        (void)read_once(state_, view, ignored_);
        return state_->campaign() ? state_->campaign()->cockpit_font() : none_;
    }
    core::result<std::vector<std::unique_ptr<ui::screen>>>
    start(hooks::host_view& view, const hooks::launch_request& request) override {
        if (std::string why; !read_once(state_, view, why))
            return core::fail(core::errc::invalid, why);
        auto& game = *state_->campaign();
        const auto& files = *state_->files();
        std::vector<std::unique_ptr<ui::screen>> screens;
        if (const auto* const menus = state_->menus())
            screens.push_back(make_page(state_, *menus->page(menus->first)));
        else if (request.plays()) { // (with no menus, a new game at once)
            auto first = game.new_game_from_menu(1);
            if (!first)
                return core::fail(core::errc::invalid,
                                  "the pack has no first cluster (clusters/1.json)");
            screens.push_back(std::move(first));
        }
        if (request.plays() && request.intro && files.has_title())
            screens.push_back(sequence_named(*state_, std::string(title_sequence)));
        if (auto asked = common::add_requested_screens(&game, request, screens); !asked)
            return std::unexpected(asked.error());
        return screens;
    }

private:
    std::shared_ptr<front_state> state_;
    std::string ignored_;
    content::font none_; ///< (the fonts of a game that did not load)
};

/// The title a game goes back to: the first page of the pack's menus.
class pack_pages final : public hooks::port_pages_forward {
public:
    pack_pages(std::unique_ptr<hooks::port_pages> next, std::shared_ptr<front_state> state)
        : port_pages_forward(std::move(next)), state_(std::move(state)) {}

    std::unique_ptr<ui::screen> title(hooks::campaign_view& view) override {
        const auto* const menus = state_->campaign() ? state_->menus() : nullptr;
        return menus ? make_page(state_, *menus->page(menus->first)) : base().title(view);
    }

private:
    std::shared_ptr<front_state> state_;
};

/// The lines under the pack's own pages are only those mods add (the program's, such as its
/// settings and its way out, are lines a pack gives itself if it wants them).
class pack_lines final : public hooks::menu_lines_forward {
public:
    pack_lines(std::unique_ptr<hooks::menu_lines> next, std::shared_ptr<front_state> state)
        : menu_lines_forward(std::move(next)), state_(std::move(state)) {}

    std::vector<hooks::menu_line> below(hooks::campaign_view& view,
                                        std::string_view menu) override {
        const auto* const menus = state_->menus();
        return menus && menus->page(menu) ? std::vector<hooks::menu_line>{}
                                          : base().below(view, menu);
    }

private:
    std::shared_ptr<front_state> state_;
};

} // namespace

std::string sequence_file(std::string_view name) {
    return "sequences/" + std::string(name) + ".json";
}

core::result<front_files> read_front_files(const vfs::vfs& files,
                                           const sequence::picture_source& pictures,
                                           const std::vector<std::string>& screens,
                                           bool settings_drawn) {
    front_files out;
    std::vector<std::string> wanted;
    const std::string menus_path(menus_file);
    if (files.exists(menus_path)) {
        const auto text = files.read(menus_path);
        if (!text)
            return core::fail(text.error().code, menus_path + ": " + text.error().message);
        auto menus = sequence::read_menus(text_of(*text), menus_path);
        if (!menus)
            return std::unexpected(menus.error());
        for (const auto& name : menus->pictures())
            if (!pictures || !pictures(name))
                return core::fail(core::errc::invalid, menus_path + ": there is no picture '" +
                                                           name + "' (pictures/" + name + ".png)");
        for (const auto& [page_name, page] : menus->pages)
            for (std::size_t i = 0; i < page.choices.size(); ++i) {
                const auto& choice = page.choices[i];
                const auto where = menus_path + ": page '" + page_name + "', choice " +
                                   std::to_string(i + 1) + ": ";
                if (choice.what == menu_choice::action::settings && !settings_drawn)
                    return core::fail(core::errc::invalid,
                                      where + "this game cannot show the settings (they are drawn "
                                              "in the cockpit, which its content does not have, or "
                                              "as layouts/window_pages.json lays them out)");
                if (choice.what != menu_choice::action::screen)
                    continue;
                if (std::ranges::find(screens, choice.target) == screens.end())
                    return core::fail(core::errc::invalid, where + "the screen '" + choice.target +
                                                               "' is not one this game can show");
                if (!opens_from_a_menu(choice.target))
                    return core::fail(core::errc::invalid,
                                      where + "the screen '" + choice.target +
                                          "' cannot be opened from a menu (it needs a game being "
                                          "played, or a system or species to show)");
            }
        wanted = menus->targets(menu_choice::action::sequence);
        out.menus = std::move(*menus);
    }
    // (Where a new game starts may be a sequence or a page of the menus. A file that cannot be
    // read is refused as the game's data is.)
    std::set<std::string> started; // (the sequences only a new game's start names)
    const std::string start_path(common::new_game_file);
    hooks::new_game_start start;
    if (files.exists(start_path))
        if (const auto text = files.read(start_path)) {
            try {
                hooks::read_new_game(nlohmann::json::parse(text_of(*text)), start);
            } catch (const std::exception&) {
                start = {};
            }
        }
    for (const auto& place : start.places) {
        if (place.what == hooks::new_game_place::kind::sequence) {
            if (std::ranges::find(wanted, place.name) == wanted.end())
                started.insert(place.name);
            wanted.push_back(place.name);
        } else if (place.what == hooks::new_game_place::kind::page &&
                   (!out.menus || !out.menus->page(place.name))) {
            return core::fail(core::errc::invalid,
                              start_path + ": a new game starts at the page '" + place.name +
                                  "', and " + menus_path +
                                  " has no page of that name. Name one of its pages, for example "
                                  "{\"page\": \"" +
                                  (out.menus ? out.menus->first : std::string("main_menu")) +
                                  "\"}, or another place, for example {\"room\": \"quay\"}.");
        }
    }
    if (files.exists(sequence_file(title_sequence)))
        wanted.emplace_back(title_sequence);
    for (const auto& name : wanted) {
        if (out.sequences.contains(name))
            continue;
        const auto path = sequence_file(name);
        if (!files.exists(path) && started.contains(name))
            return core::fail(core::errc::invalid,
                              start_path + ": a new game starts with the sequence '" + name +
                                  "', and there is no " + path +
                                  ". Give that file, or name another place, for example "
                                  "{\"room\": \"quay\"}.");
        if (!files.exists(path))
            return core::fail(core::errc::invalid, menus_path + ": a line plays the sequence '" +
                                                       name + "', and there is no " + path);
        const auto text = files.read(path);
        if (!text)
            return core::fail(text.error().code, path + ": " + text.error().message);
        auto steps = sequence::read_sequence(text_of(*text), path);
        if (!steps)
            return std::unexpected(steps.error());
        for (const auto& picture : steps->pictures())
            if (!pictures || !pictures(picture))
                return core::fail(core::errc::invalid, path + ": there is no picture '" + picture +
                                                           "' (pictures/" + picture + ".png)");
        out.sequences.emplace(name, std::move(*steps));
    }
    return out;
}

front_parts make_front_parts() {
    auto state = std::make_shared<front_state>();
    front_parts parts;
    parts.front = std::make_unique<pack_front_end>(state);
    parts.pages = [state](std::unique_ptr<hooks::port_pages> next) {
        return std::unique_ptr<hooks::port_pages>(
            std::make_unique<pack_pages>(std::move(next), state));
    };
    parts.catalog = [state](std::unique_ptr<hooks::screen_catalog> next) {
        return withhold_screens(
            std::move(next),
            [state](hooks::host_view* view) -> const supply::content_source* {
                if (!state->host && view) // (the run, if the catalogue is asked before the rest)
                    state->host = dynamic_cast<host::game_host*>(view);
                auto* const game = state->campaign();
                return game ? &game->content_of_game() : nullptr;
            },
            [state](std::string_view name) {
                // (A screen of a subsystem the game leaves out is not there.)
                auto* const game = state->campaign();
                return !game || game->screen_left_out_by(name).empty();
            });
    };
    parts.lines = [state](std::unique_ptr<hooks::menu_lines> next) {
        return std::unique_ptr<hooks::menu_lines>(
            std::make_unique<pack_lines>(std::move(next), state));
    };
    return parts;
}

} // namespace starspeed::games::pack
