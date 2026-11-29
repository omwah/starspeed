#include "games/common/campaign/game_internal.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/screens.h"

/// The first menu's practice combat and ship viewer for every cluster: the port's own menus, in the look of the
/// original's.
namespace starspeed::games::common {

namespace {

constexpr std::size_t aliens_a_page = 6; ///< and below them the line that turns to the next page

/// The ships of the species the viewer's data has no list for: which of each species' models are its ships.
struct more_ships {
    int species;
    std::array<int, 4> models; ///< -1 ends them
};
constexpr more_ships unlisted[] = {
    {19, {0, 1, -1}},    {20, {0, 1, -1}},    {21, {0, 1, -1}}, {22, {0, 1, 2, -1}}, {23, {0, 1, 2, 3}},
    {24, {0, 1, 2, -1}}, {25, {0, 1, -1}},    {26, {0, 1, -1}}, {27, {0, 1, -1}},    {28, {0, 1, -1}},
    {29, {0, 1, 2, 3}},  {30, {3, -1}},
};

} // namespace

std::vector<int> campaign::cluster_species(int cluster) const {
    std::vector<int> species_list;
    // (A row for each species from the second on: a byte for no cluster, then one for each cluster.)
    const std::size_t row = profile_.later_clusters ? 5 : 3;
    const auto at = static_cast<std::size_t>(cluster);
    for (std::size_t r = 0; cluster > 0 && at < row && r * row + at < ending_presence_.size(); ++r)
        if (ending_presence_[r * row + at] != 0)
            species_list.push_back(static_cast<int>(r) + 2);
    return species_list;
}

std::unique_ptr<ui::screen> campaign::make_cluster_menu(
    std::string name, std::function<std::unique_ptr<ui::screen>(int cluster)> then) {
    screens::cockpit_menu_screen::assets a;
    if (!menu_assets(a))
        return nullptr;
    std::vector<screens::cockpit_menu_screen::item> items;
    for (const auto& choice : cluster_choices_)
        items.push_back({choice.name, !cluster_species(choice.number).empty()});
    auto menu = std::make_unique<screens::cockpit_menu_screen>(std::move(name), std::move(a), "Select Cluster", std::move(items),
        [this, then = std::move(then)](std::size_t i) -> ui::screen_action {
            auto next = then(cluster_choices_[i].number);
            return next ? ui::screen_action::push(std::move(next)) : ui::screen_action::none();
        }, rng_);
    menu->set_back(ui::screen_action::pop());
    return menu;
}

std::unique_ptr<ui::screen> campaign::make_practice_clusters() {
    return make_cluster_menu("practice_clusters", [this](int cluster) { return make_cluster_aliens(cluster, 0); });
}

std::unique_ptr<ui::screen> campaign::make_cluster_aliens(int cluster, std::size_t page) {
    screens::cockpit_menu_screen::assets a;
    const auto species_list = cluster_species(cluster);
    if (!menu_assets(a) || species_list.empty())
        return nullptr;
    // Seven fit; more than that are shown six at a time.
    const bool paged = species_list.size() > aliens_a_page + 1;
    const std::size_t pages = paged ? (species_list.size() + aliens_a_page - 1) / aliens_a_page : 1;
    const std::size_t first = paged ? page * aliens_a_page : 0;
    const std::size_t shown = paged ? std::min(aliens_a_page, species_list.size() - first) : species_list.size();
    std::vector<screens::cockpit_menu_screen::item> items;
    for (std::size_t i = first; i < first + shown; ++i)
        items.push_back({screens::species_name(strings_, species_list[i]), true});
    if (paged)
        items.push_back({"More aliens", true});
    std::string title = "Select Alien";
    if (paged)
        title += "  " + std::to_string(page + 1) + "/" + std::to_string(pages);
    const auto self = std::make_shared<screens::cockpit_menu_screen*>(nullptr);
    auto menu = std::make_unique<screens::cockpit_menu_screen>("alien_menu", std::move(a), std::move(title), std::move(items),
        [this, self, species_list, cluster, page, pages, first, shown](std::size_t i) -> ui::screen_action {
            if (i == shown) {
                auto next = make_cluster_aliens(cluster, (page + 1) % pages);
                return next ? ui::screen_action::replace(std::move(next)) : ui::screen_action::none();
            }
            // (Left, the fight comes back to this list.)
            auto fight = make_practice(species_list[first + i]);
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
    return make_cluster_menu("view_clusters", [this](int cluster) { return make_cluster_ship_view(cluster); });
}

std::unique_ptr<ui::screen> campaign::make_cluster_ship_view(int cluster) {
    screens::ship_view_screen::parade p;
    if (!ship_parade(p))
        return nullptr;
    // The ships of the species the original's lists leave out are shown in the colours a fight draws them in: below
    // the fleet's own, the cockpit's.
    if (!cockpit_)
        cockpit_ = load_cockpit();
    if (cockpit_ && cockpit_->pal)
        p.load = [listed = viewer_species_.size(), load = p.load, cockpit = cockpit_,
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
    for (const int species : cluster_species(cluster)) {
        const auto place = static_cast<std::size_t>(species - 1);
        if (p.species_list.size() <= place)
            p.species_list.resize(place + 1);
        if (p.species_list[place].empty())
            if (const auto* list = std::ranges::find(unlisted, species, &more_ships::species); list != std::end(unlisted))
                if (const auto fleet = load_fleet(species, 0))
                    for (const int model : list->models) {
                        const auto& objects = fleet->models->objects;
                        if (model < 0)
                            break;
                        // (As far off as the original's lists have theirs: the model's own size.)
                        if (static_cast<std::size_t>(model) < objects.size() &&
                            !objects[static_cast<std::size_t>(model)].detail.empty())
                            if (const int size = objects[static_cast<std::size_t>(model)].detail[0].body.radius; size > 0)
                                p.species_list[place].push_back({model, size});
                    }
        p.only.push_back(place);
    }
    return std::make_unique<screens::ship_view_screen>(std::move(p), rng_);
}

} // namespace starspeed::games::common
