#include "core/words.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/quit_prompt.h"

/// The pause over a cockpit: the port's own, in the look of the original's menus.
namespace starspeed::games::common {

std::unique_ptr<ui::screen>
campaign::make_pause_menu(std::shared_ptr<screens::combat_screen::assets::pause_request> asked,
                          bool practice, bool no_save) {
    screens::cockpit_menu_screen::assets a;
    if (!menu_assets(a))
        return nullptr;
    a.instruments = instruments();
    using choice = screens::combat_screen::assets::pause_request::choice;
    std::vector<screens::cockpit_menu_screen::item> items;
    std::vector<std::function<ui::screen_action(screens::cockpit_menu_screen&)>> does;
    const auto add = [&](const std::string& label, auto what, bool dim = false) {
        items.push_back({label, true, dim});
        does.emplace_back(std::move(what));
    };
    // A choice the cockpit carries out once the menu is gone.
    const auto close_with = [asked](choice what) {
        return [asked, what](screens::cockpit_menu_screen&) {
            asked->what = what;
            return ui::screen_action::pop();
        };
    };
    const auto self = std::make_shared<screens::cockpit_menu_screen*>(nullptr);
    const auto load_from_here = [this, self](screens::cockpit_menu_screen&) {
        auto sink = std::make_shared<std::unique_ptr<ui::screen>>();
        auto dialog = file_dialog_page(false, sink);
        if (!dialog)
            return ui::screen_action::none();
        (*self)->leave_for_what_comes(std::move(sink), [](std::unique_ptr<ui::screen> loaded) {
            return ui::screen_action::restart(std::move(loaded));
        });
        return ui::screen_action::push(std::move(dialog));
    };
    add("Resume", close_with(choice::none));
    if (practice)
        add(core::tr("pause_menu.leave_practice"), close_with(choice::leave));
    else
        for (const auto& [label, what] :
             {std::pair{core::tr("pause_menu.save_game"), choice::save},
              std::pair{core::tr("pause_menu.load_game"), choice::load}}) {
            // (Loading is refused only in a battle; saving also where the game declares that it
            // may not be saved.)
            if (!no_save && asked->over_room && what == choice::load) {
                add(label, load_from_here);
                continue;
            }
            if (!no_save && (what == choice::load ||
                             (asked->over_room ? asked->may_save : may_save_on("cockpit")))) {
                add(label, close_with(what));
                continue;
            }
            // (Not while there is a battle: the original's line says so. Nor where the game
            // declares that it may not be saved: its own words, else the same line.)
            // (In a room, what its save key says there; but where only the page over it, or what
            // goes on in the room, is in the way, that is said.)
            const std::string refused_room = asked->over_room ? room_save_refusal() : std::string();
            const std::string refusal =
                asked->over_room && !no_save && may_save_under_page()
                    ? (asked->over_page ? core::tr("pause_menu.not_saved_from_page")
                                        : core::tr("pause_menu.not_saved_just_now"))
                : !refused_room.empty() ? refused_room
                : !no_save && !data().saving.refusal.empty()
                    ? data().saving.refusal
                    : (dialog_words_.size() > 3 ? dialog_words_[3] : std::string());
            add(
                label,
                [refusal](screens::cockpit_menu_screen& menu) {
                    menu.set_note(refusal);
                    return ui::screen_action::none();
                },
                true);
        }
    if (asked->may_photo)
        add(core::tr("pause_menu.photo_mode"), close_with(choice::photo));
    if (preferences_)
        add("Settings", [this](screens::cockpit_menu_screen&) {
            auto page = settings_page();
            return page ? ui::screen_action::push(std::move(page)) : ui::screen_action::none();
        });
    if (!practice)
        add(core::tr("pause_menu.main_menu"), [this](screens::cockpit_menu_screen&) {
            return ui::screen_action::push(ask_for_title());
        });
    add(core::tr("pause_menu.quit_game"), [this](screens::cockpit_menu_screen&) {
        return ui::ask_to_quit(false, content_of_game().window_pages().prompt);
    });
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        "pause_menu", std::move(a), "Pause", std::move(items),
        [does = std::move(does), self](std::size_t i) { return does[i](**self); });
    *self = menu.get();
    menu->set_back(ui::screen_action::pop());
    menu->set_pause();
    if (new_menus())
        menu->use_controls({});
    add_menu_lines(*menu);
    return menu;
}

bool campaign::may_save_under_page() const {
    if (*rooms_open_ != 0)
        return room_save_refusal().empty();
    const auto* const cockpit = cockpit_in_hand();
    // (A game that says where it may be saved saves its cockpit at rest only.)
    if (cockpit && data().saving.declared && cockpit->away())
        return false;
    return (cockpit && may_save_on("cockpit")) || may_save_on("chart") ||
           may_save_on("system_view") || may_save_on("system_page");
}

ui::screen_action campaign::leave_for_title() {
    forget_game();
    return ui::screen_action::restart(title_page());
}

std::unique_ptr<ui::screen> campaign::ask_for_title() {
    return std::make_unique<ui::confirm_prompt>(
        core::tr("pause_menu.return_main_menu_y_n"), core::tr("pause_menu.anything_not_saved_lost"),
        [this] { return leave_for_title(); }, false, content_of_game().window_pages().prompt);
}

} // namespace starspeed::games::common
