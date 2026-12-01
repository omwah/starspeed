#pragma once
// What trade works from: the species' prices, what a ship starts with, and the trading page.

#include "games/common/screens/trade_page.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// The trading page: its two pictures' files, and what is placed and said on it (the pictures,
/// colours and fonts of `page` are for whoever loads the files to fill).
struct trade_page_content {
    std::string sheet, backdrop;
    screens::trade_page::assets page;
};

/// Content a game does not have is empty.
struct trade_content {
    std::vector<trade::price_row> prices; ///< one for each alien species, in the order of numbers
    trade::holdings starting_goods;       ///< what a new game's ship carries
    /// Where each component is among the ship's three rows of eleven spares.
    std::array<std::size_t, trade::component_count> spare_cells{};
    /// Prices and items that some talks set, by what asks for them.
    std::map<std::string, std::vector<std::uint8_t>> talk_tables;
    std::optional<trade_page_content> page;
};

} // namespace starspeed::games::supply
