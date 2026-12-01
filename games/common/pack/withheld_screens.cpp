#include "games/common/pack/withheld_screens.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::pack {

namespace {

/// Whether the content has the cockpit: its picture and the ship models it shows.
bool has_cockpit(const supply::content_source& content) {
    return !content.cockpit().picture.empty() && content.has_models("ships");
}

/// The screens drawn in or from the cockpit, which need what it is drawn from.
constexpr std::array<std::string_view, 11> cockpit_screens{
    "cockpit",     "practice_fight",    "docking",       "main_menu",
    "alien_menu",  "practice_clusters", "view_clusters", "ship_view",
    "status_page", "development_title", "cluster_menu"};

/// The scenes before the first menu, which need the title's models.
constexpr std::array<std::string_view, 5> opening_screens{"intro", "opening", "credits",
                                                          "title_animation", "briefing"};

class withholding_catalog final : public hooks::screen_catalog_forward {
public:
    withholding_catalog(std::unique_ptr<hooks::screen_catalog> next, content_finder content)
        : screen_catalog_forward(std::move(next)), content_(std::move(content)) {}

    std::unique_ptr<ui::screen> make(hooks::host_view& host, std::string_view name,
                                     const hooks::screen_args& args) override {
        return held_back(name) ? nullptr : base().make(host, name, args);
    }
    std::vector<std::string> names() const override {
        auto names = base().names();
        std::erase_if(names, [this](const std::string& name) { return held_back(name); });
        return names;
    }

private:
    bool held_back(std::string_view name) const {
        const auto* const content = content_ ? content_() : nullptr;
        return content && !content_makes(*content, name);
    }

    content_finder content_;
};

} // namespace

bool content_makes(const supply::content_source& content, std::string_view name) {
    if (name == "chart" || name == "system_page")
        return content.has_cluster(1);
    if (std::ranges::find(cockpit_screens, name) != cockpit_screens.end())
        return has_cockpit(content);
    if (std::ranges::find(opening_screens, name) != opening_screens.end())
        return content.has_models("title");
    if (name == "talk")
        return !content.translator().regions.empty();
    if (name == "trade")
        return content.trading().page.has_value();
    if (name == "engine_room")
        return content.engine_room().has_value();
    if (name == "ending")
        return !content.ending().picture.empty();
    return true;
}

std::unique_ptr<hooks::screen_catalog> withhold_screens(std::unique_ptr<hooks::screen_catalog> next,
                                                        content_finder content) {
    return std::make_unique<withholding_catalog>(std::move(next), std::move(content));
}

} // namespace starspeed::games::pack
