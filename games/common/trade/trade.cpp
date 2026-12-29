#include "games/common/trade/trade.h"

#include "core/words.h"

#include <algorithm>
#include <string>

namespace starspeed::games::trade {

using core::errc;
using core::fail;

core::result<price_row> price_row::from_bytes(std::span<const std::uint8_t> row,
                                              const item_table& items) {
    const auto n = static_cast<std::ptrdiff_t>(items.size());
    if (static_cast<std::ptrdiff_t>(row.size()) != 2 * n)
        return fail(errc::bad_format,
                    core::tr("trade.trade_price_row_bytes", {std::to_string(2 * n)}));
    price_row r(items.size());
    std::copy_n(row.begin(), n, r.sells.begin());
    std::copy_n(row.begin() + n, n, r.buys.begin());
    return r;
}

price_row with_special_prices(price_row row, std::span<const std::uint8_t> bytes) {
    const std::size_t n = row.sells.size();
    for (std::size_t i = 0; i < bytes.size() && i < 2 * n && row.buys.size() == n; ++i)
        (i < n ? row.sells[i] : row.buys[i - n]) = bytes[i];
    return row;
}

price_row at_system(price_row row, const system_prices& system) {
    for (const auto& [from, into] :
         {std::pair{&system.sells, &row.sells}, std::pair{&system.buys, &row.buys}}) {
        for (const auto& [item, by] : from->change)
            if (auto& price = into->at(static_cast<std::size_t>(item)); price != 0)
                price = static_cast<std::uint8_t>(std::clamp(price + by, 1, largest_price));
        for (const auto& [item, price] : from->price)
            into->at(static_cast<std::size_t>(item)) = static_cast<std::uint8_t>(price);
    }
    return row;
}

std::string system_key(std::string_view name) {
    std::string out(name);
    for (auto& c : out)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return out;
}

bool allows_another_reshuffle(int row, std::span<const int> received) {
    return row == reshuffled_row && std::any_of(received.begin(), received.end(), [](int item) {
               return item >= 0 && item < component_count;
           });
}

void reshuffle_prices(price_row& row, std::span<const std::uint8_t> items,
                      std::span<const std::uint8_t> prices, core::rng& rng) {
    // (It is the original games' talks that draw them, of their 23 items.)
    if (items.size() < 10 || prices.size() < 8 || row.sells.size() != item_count ||
        row.buys.size() != item_count)
        return;
    for (std::size_t i = 0; i < 19; ++i)
        row.sells[i] = 0;
    const auto item = [&](std::size_t k) {
        return static_cast<std::size_t>(items[k] % item_count);
    };
    for (std::size_t k = 0; k < 10; ++k)
        row.buys[item(k)] = 1;
    const auto dear = item(static_cast<std::size_t>(rng.next15() % 10));
    row.buys[dear] = reshuffle_dear;
    for (std::size_t i = 0; i < reshuffle_standing_item; ++i)
        row.sells[i] = 0;
    row.sells[reshuffle_standing_item] = 1;
    std::size_t sold;
    do
        sold = item(static_cast<std::size_t>(rng.next15() % 10));
    while (sold == dear);
    row.sells[sold] = prices[static_cast<std::size_t>(rng.next15() % 8)];
}

std::vector<refusal> refusals_by(const std::vector<refusal_row>& rows,
                                 const std::vector<int>& offered) {
    const auto among = [](const std::vector<int>& list, int item) {
        return std::find(list.begin(), list.end(), item) != list.end();
    };
    std::vector<refusal> out;
    for (const auto& row : rows) {
        if (std::none_of(offered.begin(), offered.end(),
                         [&](int item) { return among(row.offered, item); }))
            continue;
        for (const int item : row.refused)
            if (std::none_of(out.begin(), out.end(),
                             [item](const refusal& r) { return r.item == item; }))
                out.push_back({item, row.message});
    }
    return out;
}

holdings::holdings(std::shared_ptr<const item_table> items)
    : components(items->fitted_count()), resources(items->carried_count()),
      items_(std::move(items)) {}

std::int32_t holdings::count(int item) const {
    const int slot = items_->slot_of(item);
    if (slot < 0)
        return 0;
    const auto at = static_cast<std::size_t>(slot);
    if (items_->at(item).kind == item_kind::fitted)
        return at < components.size() ? components[at] : 0;
    return at < resources.size() ? resources[at] : 0;
}

void holdings::add(int item, std::int32_t delta) {
    const int slot = items_->slot_of(item);
    if (slot < 0)
        return;
    const auto at = static_cast<std::size_t>(slot);
    auto& list = items_->at(item).kind == item_kind::fitted ? components : resources;
    if (at < list.size())
        list[at] += delta;
}

session::session(const price_row& prices, const holdings& player, int fuel_level,
                 const trade::rule_numbers& numbers)
    : prices_(prices), player_(player), fuel_(fuel_level), numbers_(numbers) {
    // (A row of another length than the list is read as not trading what it has no place for.)
    prices_.sells.resize(player_.items().size());
    prices_.buys.resize(player_.items().size());
}

int session::offered_units(int item) const {
    const auto& list = table(items().category_of(item)).offered;
    return static_cast<int>(std::count(list.begin(), list.end(), item));
}

void session::set_holdings(const holdings& player) {
    player_ = player;
    for (auto* t : {&components_, &resources_})
        for (std::size_t i = t->offered.size(); i-- > 0;)
            if (offered_units(t->offered[i]) > player_.count(t->offered[i]))
                t->offered.erase(t->offered.begin() + static_cast<std::ptrdiff_t>(i));
    judge_refusals();
}

void session::set_fuel(int fuel_level) {
    fuel_ = fuel_level;
    if (fuel_ >= numbers_.tank) {
        auto& list = components_.requested;
        for (std::size_t i = list.size(); i-- > 0;)
            if (items().is_tank(list[i]))
                list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
    }
    judge_refusals();
}

void session::judge_refusals() {
    refusals_.clear();
    if (!refusal_rule_)
        return;
    const auto both = [](const std::vector<int>& a, const std::vector<int>& b) {
        std::vector<int> all = a;
        all.insert(all.end(), b.begin(), b.end());
        return all;
    };
    for (auto& r : refusal_rule_(both(components_.offered, resources_.offered),
                                 both(components_.requested, resources_.requested)))
        if (items().valid(r.item) && prices_.sells[static_cast<std::size_t>(r.item)] != 0 &&
            !refusal_of(r.item))
            refusals_.push_back(std::move(r));
}

const std::string* session::refusal_of(int item) const {
    for (const auto& r : refusals_)
        if (r.item == item)
            return &r.message;
    return nullptr;
}

const std::string* session::refusal_on_table() const {
    for (const auto* t : {&components_, &resources_})
        for (const int item : t->requested)
            if (const auto* why = refusal_of(item))
                return why;
    return nullptr;
}

const std::string* session::refusal_new_since(const std::vector<refusal>& before) const {
    for (const auto& r : refusals_)
        if (std::none_of(before.begin(), before.end(),
                         [&](const refusal& was) { return was.item == r.item; }))
            return &r.message;
    return nullptr;
}

int session::available(int item) const {
    if (!items().valid(item) || items().is_tank(item))
        return 0;
    return std::max(0, player_.count(item) - offered_units(item));
}

bool session::species_buys(int item) const {
    return items().valid(item) && !items().is_tank(item) &&
           prices_.buys[static_cast<std::size_t>(item)] != 0;
}

bool session::species_sells(int item) const {
    if (!items().valid(item) || prices_.sells[static_cast<std::size_t>(item)] == 0)
        return false;
    if (items().is_tank(item)) {
        const auto& list = components_.requested;
        return fuel_ < numbers_.tank && std::find(list.begin(), list.end(), item) == list.end();
    }
    return true;
}

status session::offer(int item) {
    if (!items().valid(item) || items().is_tank(item))
        return status::invalid_item;
    if (!species_buys(item))
        return status::not_traded;
    if (available(item) <= 0)
        return status::none_left;
    const category c = items().category_of(item);
    auto& list = table(c).offered;
    if (static_cast<int>(list.size()) >= places(c))
        return status::table_full;
    list.push_back(item);
    judge_refusals();
    return status::ok;
}

status session::request(int item) {
    if (!items().valid(item))
        return status::invalid_item;
    if (refusal_of(item))
        return status::refused;
    if (items().is_tank(item)) {
        if (prices_.sells[static_cast<std::size_t>(item)] == 0)
            return status::not_traded;
        if (!species_sells(item))
            return status::fuel_unavailable;
    } else if (!species_sells(item)) {
        return status::not_traded;
    }
    const category c = items().category_of(item);
    auto& list = table(c).requested;
    if (static_cast<int>(list.size()) >= places(c))
        return status::table_full;
    list.push_back(item);
    judge_refusals();
    return status::ok;
}

bool session::take_back(category c, bool requested, std::size_t at) {
    auto& list = requested ? table(c).requested : table(c).offered;
    if (at >= list.size())
        return false;
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(at));
    judge_refusals();
    return true;
}

int session::offered_value(category c) const {
    int total = 0;
    for (const side* t : {&table(c), &table(other(c))}) {
        if (t != &table(c) && !one_table_)
            break;
        for (int item : t->offered)
            total += static_cast<std::int8_t>(prices_.buys[static_cast<std::size_t>(
                item)]); // (the original adds a price as the signed byte it is)
    }
    return total;
}

int session::requested_value(category c) const {
    int total = 0;
    for (const side* t : {&table(c), &table(other(c))}) {
        if (t != &table(c) && !one_table_)
            break;
        for (int item : t->requested)
            total += static_cast<std::int8_t>(prices_.sells[static_cast<std::size_t>(item)]);
    }
    return total;
}

bool deal_is_fair(int offered, int requested) {
    return offered != 0 && requested != 0 && offered >= requested;
}

bool session::acceptable(category c) const {
    if (refusal_on_table())
        return false;
    const int offered = offered_value(c), requested = requested_value(c);
    return rule_ ? rule_(offered, requested) : deal_is_fair(offered, requested);
}

deal session::accept(category c) {
    deal d;
    d.kind = c;
    if (!acceptable(c))
        return d;
    d.accepted = true;
    for (const category kind : {c, other(c)}) {
        if (kind != c && !one_table_)
            break;
        auto& t = table(kind);
        d.given.insert(d.given.end(), t.offered.begin(), t.offered.end());
        d.received.insert(d.received.end(), t.requested.begin(), t.requested.end());
        for (int item : t.offered)
            player_.add(item, -1);
        for (int item : t.requested) {
            if (items().is_tank(item)) {
                fuel_ = numbers_.tank;
                d.refilled_fuel = true;
            } else {
                player_.add(item, +1);
            }
        }
        t.offered.clear();
        t.requested.clear();
    }
    judge_refusals();
    return d;
}

void session::cancel(category c) {
    for (const category kind : {c, other(c)}) {
        if (kind != c && !one_table_)
            break;
        auto& t = table(kind);
        t.offered.clear();
        t.requested.clear();
    }
    judge_refusals();
}

} // namespace starspeed::games::trade
