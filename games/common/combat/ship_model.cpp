#include "games/common/combat/ship_model.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::combat {

namespace {

/// Whether a place is one of the original ship's.
bool place_exists(int bay, int socket) {
    return bay >= 0 && bay < ship_systems::group_count && socket >= 0 &&
           socket < ship_systems::group_size[static_cast<std::size_t>(bay)];
}

} // namespace

std::unique_ptr<ship_model> original_ship_model::clone() const {
    return std::make_unique<original_ship_model>(ship_);
}

bool original_ship_model::assign(const ship_model& other) {
    const auto* const same = other.systems();
    if (!same)
        return false;
    ship_ = *same;
    return true;
}

std::unique_ptr<ship_model> original_ship_model::gifted() const {
    return std::make_unique<original_ship_model>(ship_systems::gifted(ship_.picks));
}

int original_ship_model::socket_count(int bay) const {
    return bay >= 0 && bay < ship_systems::group_count
               ? ship_systems::group_size[static_cast<std::size_t>(bay)]
               : 0;
}

bool original_ship_model::is_fitted(int bay, int socket) const {
    return place_exists(bay, socket) && ship_.fitted_at(bay, socket) != 0;
}

bool original_ship_model::is_working(int bay, int socket) const {
    return place_exists(bay, socket) && ship_.working_at(bay, socket) != 0;
}

bool original_ship_model::was_hit(int bay, int socket) const {
    return place_exists(bay, socket) && ship_.stamp_at(bay, socket) != 0;
}

declared_ship_model::declared_ship_model(std::shared_ptr<const ship_layout> layout,
                                         const ship_rules& rules)
    : ship_(declared_ship::fresh(std::move(layout))), rules_(&rules) {}

std::unique_ptr<ship_model> declared_ship_model::clone() const {
    return std::make_unique<declared_ship_model>(ship_, *rules_);
}

bool declared_ship_model::assign(const ship_model& other) {
    const auto* const same = other.declared();
    if (!same || same->layout != ship_.layout)
        return false;
    ship_ = *same;
    return true;
}

std::unique_ptr<ship_model> declared_ship_model::gifted() const {
    // (A ship a species gives has every socket fitted, with the first part it takes.)
    auto made = std::make_unique<declared_ship_model>(ship_.layout, *rules_);
    for (int bay = 0; bay < made->ship_.bay_count(); ++bay)
        rules_->restore(made->ship_, bay);
    // (Nothing is carried in the hold or as plating.)
    std::fill(made->ship_.spares.begin(), made->ship_.spares.end(), 0);
    made->ship_.plating = 0;
    return made;
}

int declared_ship_model::socket_count(int bay) const {
    return bay >= 0 && bay < ship_.bay_count() ? ship_.layout->socket_count(bay) : 0;
}

bool declared_ship_model::is_fitted(int bay, int socket) const {
    return socket >= 0 && socket < socket_count(bay) &&
           ship_.bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)].part >= 0;
}

bool declared_ship_model::is_working(int bay, int socket) const {
    return socket >= 0 && socket < socket_count(bay) &&
           ship_.bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)].working;
}

bool declared_ship_model::was_hit(int bay, int socket) const {
    return socket >= 0 && socket < socket_count(bay) &&
           ship_.bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)].hit;
}

void declared_ship_model::take(int bay, int socket) {
    if (socket < 0 || socket >= socket_count(bay))
        return;
    auto& at = ship_.bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)];
    at.part = -1;
    at.hit = false;
    ship_.refresh();
}

void declared_ship_model::strip_bay(int bay) {
    for (int socket = 0; socket < socket_count(bay); ++socket)
        take(bay, socket);
}

void declared_ship_model::add_spare(int item, int count) {
    const auto& parts = ship_.layout->parts;
    if (std::find(parts.begin(), parts.end(), item) == parts.end())
        return;
    auto& n = ship_.spares[static_cast<std::size_t>(item)];
    n = static_cast<int>(
        std::clamp<long long>(static_cast<long long>(n) + count, 0, ship_shape::most_count));
}

} // namespace starspeed::games::combat
