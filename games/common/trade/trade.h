#pragma once

#include "core/error.h"
#include "core/rng.h"
#include "games/common/trade/item_table.h"
#include "games/common/trade/rule_numbers.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::trade {

/// The original games' list of items (`item_table::original()`), as constants: 0..17 ship
/// components, 18 fuel, 19..22 resources. Item 17 is bought by every species and is in effect the
/// currency. A game with a list of its own (`rules/items.json`) is sized by that list instead; the
/// code that serves any game asks the table, and only what is the originals' own (their saved
/// games, their talks' price tables) uses these.
constexpr int component_count = 18;
constexpr int fuel_item = 18;
constexpr int first_resource = 19;
constexpr int resource_count = 4;
constexpr int item_count = 23;
constexpr int currency_item = 17;

/// The most items that may be on the table at once, per side and category, as the original has
/// them. A game's rule numbers may give fewer (the arrays and the trade page are laid out for
/// these).
constexpr int max_component_slots = trade::rule_numbers::original_component_places;
constexpr int max_resource_slots = trade::rule_numbers::original_resource_places;

/// A full fuel tank, as the original has it. A species offers fuel only while the tank is below the
/// game's own (see `trade::rule_numbers`).
constexpr int full_fuel = trade::rule_numbers::original_tank;
/// The missiles a new ship carries, as the original has it; one store serves every kind.
constexpr int full_missiles = trade::rule_numbers::original_craft_store;

/// Which table of a deal an item of the original games' list is on.
constexpr category category_of(int item) {
    return item >= first_resource ? category::resources : category::components;
}

/// What one species sells and buys. Both are per-item prices, one for each item of the game's list
/// (the original games' 23 unless a game has a list of its own); zero means "not traded".
struct price_row {
    std::vector<std::uint8_t> sells; ///< what the species charges for its own item
    std::vector<std::uint8_t> buys;  ///< what the species pays for the player's item

    /// A row of the original games' 23 items, all not traded.
    price_row() : sells(item_count), buys(item_count) {}
    /// A row of `items` items, all not traded.
    explicit price_row(std::size_t items) : sells(items), buys(items) {}
    price_row(std::vector<std::uint8_t> sold, std::vector<std::uint8_t> bought)
        : sells(std::move(sold)), buys(std::move(bought)) {}

    /// Reads the original's 46-byte row: 23 sell prices, then 23 buy prices; or, for a game's own
    /// list, a row of twice its length.
    static core::result<price_row> from_bytes(std::span<const std::uint8_t> row,
                                              const item_table& items = *item_table::original());
};

/// What one star system changes in the prices of whoever trades there: by item, for each side a
/// change of the price, or the price itself (which wins; 0 is not traded there).
struct system_prices {
    struct side {
        std::map<int, int> change, price;
        friend bool operator==(const side&, const side&) = default;
    };
    side sells, buys;
    friend bool operator==(const system_prices&, const system_prices&) = default;
};
/// The most a price may be: a deal adds prices as signed bytes, as the original does.
inline constexpr int largest_price = 127;
/// `row` as the system has it. A change leaves a price from 1 to `largest_price`, and does nothing
/// to an item that is not traded.
price_row at_system(price_row row, const system_prices& system);
/// A system's name as its prices are looked up: in lower case.
std::string system_key(std::string_view name);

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

/// What the player owns: a count for each fitted item of the game's list (the original games' 18
/// components) and each carried one (their 4 resources), in the order of the list.
struct holdings {
    std::vector<std::int32_t> components;
    std::vector<std::int32_t> resources;

    /// Nothing, of the original games' list.
    holdings() : holdings(item_table::original()) {}
    /// Nothing, of this list.
    explicit holdings(std::shared_ptr<const item_table> items);

    /// The list the counts are of.
    const item_table& items() const { return *items_; }
    const std::shared_ptr<const item_table>& shared_items() const { return items_; }

    /// How many of an item (0 for the tank's contents or no item), and a change in the count.
    std::int32_t count(int item) const;
    void add(int item, std::int32_t delta);

private:
    std::shared_ptr<const item_table> items_;
};

enum class status {
    ok,
    invalid_item,     ///< no such item, or it cannot be traded this way (fuel cannot be offered)
    not_traded,       ///< the species does not buy it (offer) or does not sell it (request)
    none_left,        ///< the player has no more of it to offer
    table_full,       ///< all slots of that side and category are in use
    fuel_unavailable, ///< the tank is full, or fuel is already on the table
    refused           ///< the species will not trade it while the table holds what it does
};

/// An item the species will not trade as the table stands, and what it says of it.
struct refusal {
    int item = -1;
    std::string message;
    friend bool operator==(const refusal&, const refusal&) = default;
};
/// What the species will not trade, given everything on the table: what is offered and what is
/// asked for, one entry for each unit, of every family.
using refusal_rule = std::function<std::vector<refusal>(const std::vector<int>& offered,
                                                        const std::vector<int>& requested)>;

/// A game's rule of refusals (`rules/trade_refusals.json`): while any of `offered` is among what
/// the player offers, the species will not give any of `refused`, and says `message`.
struct refusal_row {
    std::vector<int> offered;
    std::vector<int> refused;
    std::string message;
};
/// What `rows` refuse while `offered` is on the table: each item once, with the words of the first
/// row that refuses it.
std::vector<refusal> refusals_by(const std::vector<refusal_row>& rows,
                                 const std::vector<int>& offered);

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
    /// `numbers` are the game's: the tank a deal for fuel fills, and the places a side has on the
    /// table.
    session(const price_row& prices, const holdings& player, int fuel_level,
            const trade::rule_numbers& numbers = {});

    const price_row& prices() const { return prices_; }
    /// The player's holdings as committed (before what is on the table).
    const holdings& committed() const { return player_; }
    int fuel_level() const { return fuel_; }
    /// The holdings changed away from the table (parts fitted or taken off): the table stays, less any offered
    /// item the ship no longer has.
    void set_holdings(const holdings& player);
    /// The tank changed away from the table (a page or action the trade page opened): the level is taken as
    /// it is, and a tank on the table is dropped when the tank is now full.
    void set_fuel(int fuel_level);

    /// Units of `item` the player could still put on the table.
    int available(int item) const;
    bool species_sells(int item) const;
    bool species_buys(int item) const;

    status offer(int item);
    status request(int item);
    /// Takes one entry back off the table of `c`: the one at `at` of what is requested
    /// (`requested`) or of what is offered; false if there is none there.
    bool take_back(category c, bool requested, std::size_t at);

    const std::vector<int>& offered(category c) const { return table(c).offered; }
    const std::vector<int>& requested(category c) const { return table(c).requested; }
    /// What decides whether a deal is acceptable, in place of `deal_is_fair`.
    void set_rule(deal_rule rule) { rule_ = std::move(rule); }
    /// What the species will not trade, asked of the whole table now and after every change of the
    /// table or of what the ship holds. An item it refuses cannot be asked for (`request` answers
    /// `refused`), and while one is among what is asked for no deal is acceptable. (Meant for a
    /// session of one table.)
    void set_refusals(refusal_rule rule) {
        refusal_rule_ = std::move(rule);
        judge_refusals();
    }
    /// What is refused as the table stands, of the items the species sells.
    const std::vector<refusal>& refusals() const { return refusals_; }
    /// The words for why `item` is refused now; null when it is not.
    const std::string* refusal_of(int item) const;
    /// The words for the first item asked for that is refused: no deal is made while there is one.
    /// Null when there is none.
    const std::string* refusal_on_table() const;
    /// The words of the first item refused now that was not among `before`; null when there is
    /// none.
    const std::string* refusal_new_since(const std::vector<refusal>& before) const;
    int offered_value(category c) const;
    int requested_value(category c) const;
    bool acceptable(category c) const;

    /// Makes the two tables one deal: what is on both is offered, requested, judged, settled or
    /// taken back together, whichever category is asked for (so a request of one category may be
    /// paid with the other's items). The tables keep their own places, and each still lists its own
    /// items. A talk's offer may ask for it; an ordinary row never does.
    void set_one_table(bool one) { one_table_ = one; }
    bool one_table() const { return one_table_; }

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
    static category other(category c) {
        return c == category::components ? category::resources : category::components;
    }
    int offered_units(int item) const;
    /// Asks the rule of refusals about the table as it is.
    void judge_refusals();
    const item_table& items() const { return player_.items(); }
    /// The places a side has on the table for the items of `c`.
    int places(category c) const {
        return c == category::components ? numbers_.component_places : numbers_.resource_places;
    }

    price_row prices_;
    holdings player_;
    int fuel_;
    trade::rule_numbers numbers_;
    side components_, resources_;
    bool one_table_ = false;
    deal_rule rule_;
    refusal_rule refusal_rule_;
    std::vector<refusal> refusals_;
};

} // namespace starspeed::games::trade
