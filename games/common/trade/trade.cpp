#include "games/common/trade/trade.h"

#include <algorithm>

namespace starspeed::games::trade {

using core::errc;
using core::fail;

core::result<price_row> price_row::from_bytes(std::span<const std::uint8_t> row) {
    if (row.size() != 2 * item_count)
        return fail(errc::bad_format, "trade: a price row is 46 bytes");
    price_row r;
    std::copy_n(row.begin(), item_count, r.sells.begin());
    std::copy_n(row.begin() + item_count, item_count, r.buys.begin());
    return r;
}

std::int32_t holdings::count(int item) const {
    if (item >= 0 && item < component_count)
        return components[static_cast<std::size_t>(item)];
    if (item >= first_resource && item < item_count)
        return resources[static_cast<std::size_t>(item - first_resource)];
    return 0;
}

void holdings::add(int item, std::int32_t delta) {
    if (item >= 0 && item < component_count)
        components[static_cast<std::size_t>(item)] += delta;
    else if (item >= first_resource && item < item_count)
        resources[static_cast<std::size_t>(item - first_resource)] += delta;
}

session::session(const price_row& prices, const holdings& player, int fuel_level)
    : prices_(prices), player_(player), fuel_(fuel_level) {}

int session::offered_units(int item) const {
    const auto& list = table(category_of(item)).offered;
    return static_cast<int>(std::count(list.begin(), list.end(), item));
}

void session::set_holdings(const holdings& player) {
    player_ = player;
    for (auto* t : {&components_, &resources_})
        for (std::size_t i = t->offered.size(); i-- > 0;)
            if (offered_units(t->offered[i]) > player_.count(t->offered[i]))
                t->offered.erase(t->offered.begin() + static_cast<std::ptrdiff_t>(i));
}

int session::available(int item) const {
    if (item < 0 || item >= item_count || item == fuel_item)
        return 0;
    return std::max(0, player_.count(item) - offered_units(item));
}

bool session::race_buys(int item) const {
    return item >= 0 && item < item_count && item != fuel_item &&
           prices_.buys[static_cast<std::size_t>(item)] != 0;
}

bool session::race_sells(int item) const {
    if (item < 0 || item >= item_count || prices_.sells[static_cast<std::size_t>(item)] == 0)
        return false;
    if (item == fuel_item) {
        const auto& list = components_.requested;
        return fuel_ < full_fuel && std::find(list.begin(), list.end(), fuel_item) == list.end();
    }
    return true;
}

status session::offer(int item) {
    if (item < 0 || item >= item_count || item == fuel_item)
        return status::invalid_item;
    if (!race_buys(item))
        return status::not_traded;
    if (available(item) <= 0)
        return status::none_left;
    const category c = category_of(item);
    auto& list = table(c).offered;
    if (static_cast<int>(list.size()) >=
        (c == category::components ? max_component_slots : max_resource_slots))
        return status::table_full;
    list.push_back(item);
    return status::ok;
}

status session::request(int item) {
    if (item < 0 || item >= item_count)
        return status::invalid_item;
    if (item == fuel_item) {
        if (prices_.sells[static_cast<std::size_t>(item)] == 0)
            return status::not_traded;
        if (!race_sells(item))
            return status::fuel_unavailable;
    } else if (!race_sells(item)) {
        return status::not_traded;
    }
    const category c = category_of(item);
    auto& list = table(c).requested;
    if (static_cast<int>(list.size()) >=
        (c == category::components ? max_component_slots : max_resource_slots))
        return status::table_full;
    list.push_back(item);
    return status::ok;
}

int session::offered_value(category c) const {
    int total = 0;
    for (int item : table(c).offered)
        total += static_cast<std::int8_t>(prices_.buys[static_cast<std::size_t>(item)]);   // (the original adds a price as the signed byte it is)
    return total;
}

int session::requested_value(category c) const {
    int total = 0;
    for (int item : table(c).requested)
        total += static_cast<std::int8_t>(prices_.sells[static_cast<std::size_t>(item)]);
    return total;
}

bool session::acceptable(category c) const {
    const int offered = offered_value(c), requested = requested_value(c);
    return offered != 0 && requested != 0 && offered >= requested;
}

deal session::accept(category c) {
    deal d;
    d.kind = c;
    if (!acceptable(c))
        return d;
    auto& t = table(c);
    d.accepted = true;
    d.given = t.offered;
    d.received = t.requested;
    for (int item : t.offered)
        player_.add(item, -1);
    for (int item : t.requested) {
        if (item == fuel_item) {
            fuel_ = full_fuel;
            d.refilled_fuel = true;
        } else {
            player_.add(item, +1);
        }
    }
    t.offered.clear();
    t.requested.clear();
    return d;
}

void session::cancel(category c) {
    auto& t = table(c);
    t.offered.clear();
    t.requested.clear();
}

} // namespace starspeed::games::trade
