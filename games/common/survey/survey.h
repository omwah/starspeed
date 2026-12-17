#pragma once
#include "games/common/trade/trade.h"
#include "save/save.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::survey {

/// A system's deposit byte: 0xFF is an empty slot, otherwise the low nibble is the deposit type and
/// 0x10 is added once the deposit has been mined.
inline constexpr std::uint8_t no_deposit = 0xFF;
inline constexpr std::uint8_t mined_marker = 0x10;
/// The kinds of deposit the original games have; a game of its own says how many it has (`stock` is
/// as long as that).
inline constexpr int deposit_type_count = 5;
inline constexpr int starting_pods = 3;

constexpr bool is_mined(std::uint8_t deposit) {
    return deposit != no_deposit && deposit >= mined_marker;
}
constexpr int deposit_type(std::uint8_t deposit) {
    return deposit & 0xF;
}

/// What the ship carries for mining. Attached to the player entity.
struct mining_hold {
    int pods = starting_pods;
    std::vector<int> stock =
        std::vector<int>(deposit_type_count); ///< ore taken so far, by kind of deposit
};

/// What stands between the player and a mined deposit, checked in this order.
struct mining_site {
    bool in_view = true;    ///< the system is on the screen
    bool is_current = true; ///< the ship is at that system
    bool minable = true;    ///< the system's own flag (trailer byte 2) is set
    std::uint8_t deposit =
        no_deposit; ///< the selected slot's byte, or no_deposit if no slot is selected
    /// What is mined goes into the hold's resource counts, the kind's number being the resource's
    /// (as in the original games). A game of its own, whose kinds yield items by id, turns this
    /// off.
    bool yields_to_hold = true;
    /// With `yields_to_hold` off: the number of the item one pod of this deposit gives the hold
    /// (-1: nothing). A game of its own names it by the kind's `yields`.
    int yields_item = -1;
};

enum class mine_result {
    mined,
    not_in_view,
    not_here,
    no_pods,
    not_minable,
    no_deposit,
    already_mined
};

/// The word for what mining came to, as the scripts read it (the order of `mine_result`).
constexpr std::string_view mine_result_word(mine_result result) {
    constexpr std::string_view words[] = {"mined",       "not_in_view", "not_here",     "no_pods",
                                          "not_minable", "no_deposit",  "already_mined"};
    const auto at = static_cast<std::size_t>(result);
    return at < std::size(words) ? words[at] : std::string_view("not_here");
}

/// Tries to mine the selected deposit. On success one pod is used, the stock of that type grows
/// and `site.deposit` gains the mined marker. Deposit kinds beyond the stocks the hold has (five in
/// the original games) are still consumed (they add to no stock), as in the original.
mine_result mine(mining_hold& hold, mining_site& site);

/// `mine`, and what is mined goes into the resource counts of `cargo` (null: the ship has none). The fifth kind, a
/// colony site, has no count of its own: it is the mined deposit.
mine_result mine_into(mining_hold& hold, mining_site& site, trade::holdings* cargo);

/// Saves and loads `mining_hold`. `kinds` says how many kinds of deposit the game has when a saved
/// game is read: the stock must have a count for each (without it, any length up to the most a
/// game may declare). `kind_names` gives the names of the kinds of a game that described its own
/// (empty for the original games'): the stock is then saved as an object by those names.
void add_mining_serializer(save::component_serializers& serializers,
                           std::function<std::size_t()> kinds = {},
                           std::function<std::vector<std::string>()> kind_names = {});

} // namespace starspeed::games::survey
