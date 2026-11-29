#pragma once

#include "core/error.h"
#include "core/rng.h"

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

namespace starspeed::games::trade {

/// Items are numbered as the original does: 0..17 ship components, 18 fuel, 19..22 resources.
/// Item 17 is bought by every species and is in effect the currency.
constexpr int component_count = 18;
constexpr int fuel_item = 18;
constexpr int first_resource = 19;
constexpr int resource_count = 4;
constexpr int item_count = 23;
constexpr int currency_item = 17;

/// The most items that may be on the table at once, per side and category.
constexpr int max_component_slots = 12;
constexpr int max_resource_slots = 8;

/// A full fuel tank. A species offers fuel only while the tank is below this.
constexpr int full_fuel = 500;
/// The missiles a new ship carries; one store serves every kind.
constexpr int full_missiles = 10;

enum class category { components, resources };

constexpr category category_of(int item) {
    return item >= first_resource ? category::resources : category::components;
}

/// What one species sells and buys. Both are per-item prices; zero means "not traded".
struct price_row {
    std::array<std::uint8_t, item_count> sells{}; ///< what the species charges for its own item
    std::array<std::uint8_t, item_count> buys{};  ///< what the species pays for the player's item

    /// Reads the original's 46-byte row: 23 sell prices, then 23 buy prices.
    static core::result<price_row> from_bytes(std::span<const std::uint8_t> row);
};

/// A talk's special offer: the species' row with its first bytes (the sell prices, or the whole row) replaced.
price_row with_special_prices(price_row row, std::span<const std::uint8_t> bytes);

/// A species' prices drawn afresh, as one of its talks does: of the ten items of `items` one is bought dearly and the
/// others plainly; the species sells fuel's neighbour (`reshuffle_standing_item`) and one other of the ten at a
/// price drawn from `prices` (eight of them).
inline constexpr int reshuffle_standing_item = 18, reshuffle_dear = 4;
void reshuffle_prices(price_row& row, std::span<const std::uint8_t> items, std::span<const std::uint8_t> prices,
                      core::rng& rng);

/// Whether a deal at the species of price row `row` lets a talk reshuffle that species' prices once more: one that
/// brings the ship a component from the species whose prices are reshuffled.
inline constexpr int reshuffled_row = 13;
bool allows_another_reshuffle(int row, std::span<const int> received);

/// What the player owns.
struct holdings {
    std::array<std::int32_t, component_count> components{};
    std::array<std::int32_t, resource_count> resources{};

    std::int32_t count(int item) const;
    void add(int item, std::int32_t delta);
};

enum class status {
    ok,
    invalid_item,    ///< no such item, or it cannot be traded this way (fuel cannot be offered)
    not_traded,      ///< the species does not buy it (offer) or does not sell it (request)
    none_left,       ///< the player has no more of it to offer
    table_full,      ///< all slots of that side and category are in use
    fuel_unavailable ///< the tank is full, or fuel is already on the table
};

/// The result of asking for a deal.
struct deal {
    bool accepted = false;
    category kind = category::components;
    std::vector<int> given;     ///< items the player handed over (one entry per unit)
    std::vector<int> received;  ///< items the player took (one entry per unit)
    bool refilled_fuel = false; ///< fuel was among the items received
};

/// The original's test of a deal: neither side empty, and the offer worth at least what is asked for.
bool deal_is_fair(int offered, int requested);
/// A test of a deal by the totals of its two sides.
using deal_rule = std::function<bool(int offered, int requested)>;

/// One visit to a species' trading table.
///
/// The player puts items on the table one unit at a time: `offer` for their own, `request` for the
/// species'. Each offered unit adds what the species pays for it, each requested unit what the species
/// charges. A deal is acceptable by `deal_is_fair` (or the rule the table is given). Components and resources are separate deals with separate tables. Nothing
/// changes in the player's holdings until a deal is accepted.
class session {
public:
    session(const price_row& prices, const holdings& player, int fuel_level);

    const price_row& prices() const { return prices_; }
    /// The player's holdings as committed (before what is on the table).
    const holdings& committed() const { return player_; }
    int fuel_level() const { return fuel_; }
    /// The holdings changed away from the table (parts fitted or taken off): the table stays, less any offered
    /// item the ship no longer has.
    void set_holdings(const holdings& player);

    /// Units of `item` the player could still put on the table.
    int available(int item) const;
    bool species_sells(int item) const;
    bool species_buys(int item) const;

    status offer(int item);
    status request(int item);

    const std::vector<int>& offered(category c) const { return table(c).offered; }
    const std::vector<int>& requested(category c) const { return table(c).requested; }
    /// What decides whether a deal is acceptable, in place of `deal_is_fair`.
    void set_rule(deal_rule rule) { rule_ = std::move(rule); }
    int offered_value(category c) const;
    int requested_value(category c) const;
    bool acceptable(category c) const;

    /// Settles the deal for `c` if it is acceptable; otherwise nothing changes.
    deal accept(category c);
    /// Takes everything for `c` back off the table.
    void cancel(category c);

private:
    struct side {
        std::vector<int> offered;
        std::vector<int> requested;
    };
    side& table(category c) { return c == category::components ? components_ : resources_; }
    const side& table(category c) const {
        return c == category::components ? components_ : resources_;
    }
    int offered_units(int item) const;

    price_row prices_;
    holdings player_;
    int fuel_;
    side components_, resources_;
    deal_rule rule_;
};

} // namespace starspeed::games::trade
