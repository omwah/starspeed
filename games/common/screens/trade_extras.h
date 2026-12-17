#pragma once
// The buttons a pack adds to the trading page: what they may open, and what a page calls to do it.

#include "games/common/screens/trade_page_layout.h"
#include "games/common/trade/trade.h"
#include "games/common/ui/screen.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// The most buttons a pack's trading page layout may add, and the most the default page may.
inline constexpr std::size_t most_extra_buttons = 6;
inline constexpr std::size_t most_default_extra_buttons = 4;

/// The pages a button may open, as a pack writes them: `chart`, `engine_room`, `system` (the
/// system the ship is at), `talk` (with the species being traded with), `status`, `ship_view`.
/// The catalogue's own names are accepted too (`system_view`, `status_page`).
const std::vector<std::string>& trade_extra_page_names();

/// The catalogue's name of the page a button names (`system` is `system_view`, `status` is
/// `status_page`), or empty for a name that is no page a button may open.
std::string trade_extra_page_of(std::string_view written);

/// What a page does for its extra buttons: opens a page by the catalogue's name (null: it cannot be
/// opened here), and tells an action's name to whatever handles it.
struct trade_extra_ways {
    std::function<std::unique_ptr<ui::screen>(const std::string& page)> open;
    std::function<void(const std::string& action)> act;
    /// Told what the page has turned down: an item put on the table (by its number), or a deal
    /// (-1), with the reason's word (see `hooks::trade_refused`); none: nothing is told.
    std::function<void(int item, std::string_view why)> refused = {};
};

/// The word for why an item could not be put on the table (`ok` has none).
std::string_view trade_refusal_word(trade::status status);

} // namespace starspeed::games::screens
