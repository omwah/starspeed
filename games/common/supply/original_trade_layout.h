#pragma once
// The trading page's layout in the original games.

#include "games/common/screens/trade_page_layout.h"

namespace starspeed::games::supply {

/// The original games' trading page as their program draws it: the places, sizes, pieces of the
/// sheet and colours fixed in its code. What the program keeps in its tables (the items' cuts and
/// pictures, the buttons and their moves, the rows, the slots, the marker's places, the values
/// view's slots and the resources page's click areas) and the pictures' names are left empty for
/// the provider to fill.
screens::trade_page_layout original_trade_layout();

} // namespace starspeed::games::supply
