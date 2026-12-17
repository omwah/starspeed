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
constexpr std::array<std::string_view, 7> other_screens{
    "chart", "system_page", "system_view", "talk", "trade", "engine_room", "ending"};

/// The screens a line of a menu, outside a game and with nothing to say which system or species,
/// may open: those that need neither.
constexpr std::array<std::string_view, 10> menu_screens{
    "intro",         "opening",   "credits",        "main_menu",         "alien_menu",
    "view_clusters", "ship_view", "practice_fight", "practice_clusters", "development_title"};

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

std::string content_lacks(const supply::content_source& content, std::string_view name) {
    if (name == "chart" || name == "system_page" || name == "system_view")
        return content.has_cluster(1) ? std::string()
                                      : "there is no clusters/1.json, the first cluster";
    // (The cockpit is drawn from its picture and the ship models; a fight's is laid out by its
    // record, which the game must give.)
    if (among(cockpit_screens, name)) {
        if (content.cockpit().picture.empty())
            return "the cockpit has no picture (content/cockpit.json names it)";
        if (!content.has_models("ships"))
            return "there is no models/ships.json, the ship models";
        if ((name == "cockpit" || name == "practice_fight") && !content.cockpit_layout())
            return "there is no layouts/cockpit.json, the cockpit's layout";
        return {};
    }
    if (among(opening_screens, name))
        return content.has_models("title") ? std::string()
                                           : "there is no models/title.json, the title's models";
    if (name == "talk") {
        // (what is not there asks for no file: the layout is looked at first)
        if (!content.translator().layout)
            return "there is no layouts/talk.json, the talk's layout";
        const auto fonts = content.fonts("talk");
        if (!fonts || fonts->empty())
            return "there is no usable fonts/talk.json, the talk's font";
        const auto& buttons = content.translator().layout->buttons_picture;
        if (!content.picture(buttons))
            return "there is no picture '" + buttons + "' (pictures/" + buttons +
                   ".png), the talk's buttons";
        return {};
    }
    if (name == "trade") { // (its layout, and the species' prices)
        if (!content.trading().page)
            return "there is no layouts/trade.json, the trading page's layout";
        if (content.trading().prices.empty())
            return "no species has prices (prices.json)";
        return {};
    }
    if (name == "engine_room") { // (its record, and the pictures and the font it names, as made)
        if (!content.engine_room())
            return "there is no layouts/engine_room.json, the engine room's layout";
        const auto parts = common::engine_room_parts(content);
        return parts ? std::string() : parts.error().message;
    }
    if (name == "ending") { // (its record and what that names, as made; the words come from the rules)
        const auto& ending = content.ending();
        if (!ending.layout)
            return "there is no layouts/ending.json, the ending's layout";
        if (ending.picture.empty())
            return "the ending names no picture (pictures/ending.png)";
        if (!content.animation("ending")) {
            // (A scene the reader refuses is told in the reader's words, not as a missing file.)
            const auto fault = content.animation_fault("ending");
            return fault.empty() ? "there is no scenes/2d/ending.json, the ending's scene" : fault;
        }
        const auto parts = common::ending_parts_of(content);
        return parts ? std::string() : parts.error().message;
    }
    return {};
}

bool content_makes(const supply::content_source& content, std::string_view name) {
    return content_lacks(content, name).empty();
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
