#include "games/common/pack/withheld_screens.h"

#include "games/common/campaign/screen_parts.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::pack {

namespace {

/// The screens drawn in or from the cockpit, which need what it is drawn from.
constexpr std::array<std::string_view, 10> cockpit_screens{
    "cockpit",           "practice_fight", "docking",   "main_menu",   "alien_menu",
    "practice_clusters", "view_clusters",  "ship_view", "status_page", "development_title"};

/// The scenes before the first menu, which need the title's models.
constexpr std::array<std::string_view, 3> opening_screens{"intro", "opening", "credits"};

/// The other screens with a rule of their own.
constexpr std::array<std::string_view, 8> other_screens{
    "chart", "system_page", "system_view",          "talk",
    "trade", "engine_room", "practice_engine_room", "ending"};

/// The screens a line of a menu, outside a game and with nothing to say which system or species,
/// may open: those that need neither.
constexpr std::array<std::string_view, 11> menu_screens{"intro",
                                                        "opening",
                                                        "credits",
                                                        "main_menu",
                                                        "alien_menu",
                                                        "view_clusters",
                                                        "ship_view",
                                                        "practice_fight",
                                                        "practice_clusters",
                                                        "development_title",
                                                        "practice_engine_room"};

class withholding_catalog final : public hooks::screen_catalog_forward {
public:
    withholding_catalog(std::unique_ptr<hooks::screen_catalog> next, content_finder content,
                        subsystem_filter has_subsystem)
        : screen_catalog_forward(std::move(next)), content_(std::move(content)),
          has_subsystem_(std::move(has_subsystem)) {}

    std::unique_ptr<ui::screen> make(hooks::host_view& host, std::string_view name,
                                     const hooks::screen_args& args) override {
        return held_back(name, &host) ? nullptr : base().make(host, name, args);
    }
    std::vector<std::string> names() const override {
        auto names = base().names();
        std::erase_if(names, [this](const std::string& name) { return held_back(name, nullptr); });
        return names;
    }

private:
    bool held_back(std::string_view name, hooks::host_view* host) const {
        if (has_subsystem_ && !has_subsystem_(name))
            return true;
        const auto* const content = content_ ? content_(host) : nullptr;
        return content && !content_makes(*content, name);
    }

    content_finder content_;
    subsystem_filter has_subsystem_;
};

template <std::size_t n>
bool among(const std::array<std::string_view, n>& names, std::string_view name) {
    return std::ranges::find(names, name) != names.end();
}

} // namespace

bool content_draws_cockpit(const supply::content_source& content) {
    return !content.cockpit().picture.empty() && content.has_models("ships");
}

bool content_draws_window_pages(const supply::content_source& content) {
    return content_draws_cockpit(content) || !content.window_pages().over_cockpit();
}

bool content_makes(const supply::content_source& content, std::string_view name) {
    if (name == "chart" || name == "system_page" || name == "system_view")
        return content.has_cluster(1);
    // (A fight's cockpit is laid out by its record: the game must give one.)
    if (name == "cockpit" || name == "practice_fight")
        return content_draws_cockpit(content) && content.cockpit_layout().has_value();
    if (among(cockpit_screens, name))
        return content_draws_cockpit(content);
    if (among(opening_screens, name))
        return content.has_models("title");
    if (name == "talk") {
        // (what is not there asks for no file: the layout is looked at first)
        if (!content.translator().layout)
            return false;
        const auto fonts = content.fonts("talk");
        return fonts && !fonts->empty() &&
               content.picture(content.translator().layout->buttons_picture) != nullptr;
    }
    if (name == "trade") // (its layout, and the species' prices)
        return content.trading().page.has_value() && !content.trading().prices.empty();
    // (Its record, and the pictures and the font it names, as made.)
    if (name == "engine_room" || name == "practice_engine_room")
        return common::engine_room_parts(content).has_value();
    if (name ==
        "ending") // (its record and what that names, as made; the page comes from the game's rules)
        return common::ending_parts_of(content).has_value();
    return true;
}

std::vector<std::string_view> screens_with_rules() {
    std::vector<std::string_view> names(cockpit_screens.begin(), cockpit_screens.end());
    names.insert(names.end(), opening_screens.begin(), opening_screens.end());
    names.insert(names.end(), other_screens.begin(), other_screens.end());
    return names;
}

bool opens_from_a_menu(std::string_view name) {
    return among(menu_screens, name);
}

std::unique_ptr<hooks::screen_catalog> withhold_screens(std::unique_ptr<hooks::screen_catalog> next,
                                                        content_finder content,
                                                        subsystem_filter has_subsystem) {
    return std::make_unique<withholding_catalog>(std::move(next), std::move(content),
                                                 std::move(has_subsystem));
}

} // namespace starspeed::games::pack
