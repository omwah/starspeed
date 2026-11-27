#include "games/common/campaign/game_internal.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/screens.h"

/// The first menu's practice combat and ship viewer for every cluster: the port's own menus, in the look of the
/// original's.
namespace starspeed::games::common {

namespace {

constexpr std::size_t aliens_a_page = 6; ///< and below them the line that turns to the next page

/// The ships of the races the viewer's data has no list for: which of each race's models are its ships.
struct more_ships {
    int race;
    std::array<int, 4> models; ///< -1 ends them
};
constexpr more_ships unlisted[] = {
    {19, {0, 1, -1}},    {20, {0, 1, -1}},    {21, {0, 1, -1}}, {22, {0, 1, 2, -1}}, {23, {0, 1, 2, 3}},
    {24, {0, 1, 2, -1}}, {25, {0, 1, -1}},    {26, {0, 1, -1}}, {27, {0, 1, -1}},    {28, {0, 1, -1}},
    {29, {0, 1, 2, 3}},  {30, {3, -1}},
};

} // namespace

std::vector<int> campaign::cluster_races(int cluster) const {
    std::vector<int> races;
    // (A row for each race from the second on: a byte for no cluster, then one for each cluster.)
    const std::size_t row = profile_.later_clusters ? 5 : 3;
    const auto at = static_cast<std::size_t>(cluster);
    for (std::size_t r = 0; cluster > 0 && at < row && r * row + at < ending_presence_.size(); ++r)
        if (ending_presence_[r * row + at] != 0)
            races.push_back(static_cast<int>(r) + 2);
    return races;
}

std::unique_ptr<ui::screen> campaign::make_cluster_menu(
    std::function<std::unique_ptr<ui::screen>(int cluster)> then) {
    screens::cockpit_menu_screen::assets a;
    if (!menu_assets(a))
        return nullptr;
    std::vector<screens::cockpit_menu_screen::item> items;
    for (const auto& choice : cluster_choices_)
        items.push_back({choice.name, !cluster_races(choice.number).empty()});
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        std::move(a), "Select Cluster", std::move(items),
        [this, then = std::move(then)](std::size_t i) -> ui::screen_action {
            auto next = then(cluster_choices_[i].number);
            return next ? ui::screen_action::push(std::move(next)) : ui::screen_action::none();
        }, rng_);
    menu->set_back(ui::screen_action::pop());
    return menu;
}

std::unique_ptr<ui::screen> campaign::make_practice_clusters() {
    return make_cluster_menu([this](int cluster) { return make_cluster_aliens(cluster, 0); });
}

std::unique_ptr<ui::screen> campaign::make_cluster_aliens(int cluster, std::size_t page) {
    screens::cockpit_menu_screen::assets a;
    const auto races = cluster_races(cluster);
    if (!menu_assets(a) || races.empty())
        return nullptr;
    // Seven fit; more than that are shown six at a time.
    const bool paged = races.size() > aliens_a_page + 1;
    const std::size_t pages = paged ? (races.size() + aliens_a_page - 1) / aliens_a_page : 1;
    const std::size_t first = paged ? page * aliens_a_page : 0;
    const std::size_t shown = paged ? std::min(aliens_a_page, races.size() - first) : races.size();
    std::vector<screens::cockpit_menu_screen::item> items;
    for (std::size_t i = first; i < first + shown; ++i)
        items.push_back({screens::race_name(strings_, races[i]), true});
    if (paged)
        items.push_back({"More aliens", true});
    std::string title = "Select Alien";
    if (paged)
        title += "  " + std::to_string(page + 1) + "/" + std::to_string(pages);
    const auto self = std::make_shared<screens::cockpit_menu_screen*>(nullptr);
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        std::move(a), std::move(title), std::move(items),
        [this, self, races, cluster, page, pages, first, shown](std::size_t i) -> ui::screen_action {
            if (i == shown) {
                auto next = make_cluster_aliens(cluster, (page + 1) % pages);
                return next ? ui::screen_action::replace(std::move(next)) : ui::screen_action::none();
            }
            // (Left, the fight comes back to this list.)
            auto fight = make_practice(races[first + i]);
            return fight ? (*self)->leave_for(ui::screen_action::push(std::move(fight)))
                         : ui::screen_action::none();
        }, rng_);
    *self = menu.get();
    menu->set_back(ui::screen_action::pop());
    menu->set_seven_lines();
    if (profile_.menu_star_rush)
        set_menu_departure(*menu);
    return menu;
}

std::unique_ptr<ui::screen> campaign::make_view_clusters() {
    return make_cluster_menu([this](int cluster) { return make_cluster_ship_view(cluster); });
}

std::unique_ptr<ui::screen> campaign::make_cluster_ship_view(int cluster) {
    screens::ship_view_screen::parade p;
    if (!ship_parade(p))
        return nullptr;
    // The ships of the races the original's lists leave out are shown in the colours a fight draws them in: below
    // the fleet's own, the cockpit's.
    if (!cockpit_)
        cockpit_ = load_cockpit();
    if (cockpit_ && cockpit_->pal)
        p.load = [listed = viewer_races_.size(), load = p.load, cockpit = cockpit_,
                  blink = blink_tables_](std::size_t at) {
            auto fleet = load(at);
            if (fleet && at >= listed) {
                for (std::size_t i = 0; i < 192; ++i)
                    fleet->palette.colors[i] = cockpit->pal->colors[i];
                fleet->blink.emplace(blink);
            }
            return fleet;
        };
    p.only.push_back(0); // (the player's own ships come first, as in the original's viewer)
    for (const int race : cluster_races(cluster)) {
        const auto place = static_cast<std::size_t>(race - 1);
        if (p.races.size() <= place)
            p.races.resize(place + 1);
        if (p.races[place].empty())
            if (const auto* list = std::ranges::find(unlisted, race, &more_ships::race); list != std::end(unlisted))
                if (const auto fleet = load_fleet(race, 0))
                    for (const int model : list->models) {
                        const auto& objects = fleet->models->objects;
                        if (model < 0)
                            break;
                        // (As far off as the original's lists have theirs: the model's own size.)
                        if (static_cast<std::size_t>(model) < objects.size() &&
                            !objects[static_cast<std::size_t>(model)].detail.empty())
                            if (const int size = objects[static_cast<std::size_t>(model)].detail[0].body.radius; size > 0)
                                p.races[place].push_back({model, size});
                    }
        p.only.push_back(place);
    }
    return std::make_unique<screens::ship_view_screen>(std::move(p), rng_);
}

} // namespace starspeed::games::common
