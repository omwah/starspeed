#pragma once
/// A conversation reads and changes what the ship carries as variables of the world. This keeps the two in step: `load`
/// writes the ship's stores into the variables, and `store` applies to the ship what has changed in them since, so
/// what an action did to the ship directly in between is kept.
#include <array>
#include <cstdint>
#include <map>
#include <string>

#include "games/common/combat/ship_systems.h"
#include "games/common/survey/survey.h"
#include "games/common/trade/trade_components.h"

namespace starspeed::games::common {

/// Where the ship keeps what the variables name.
struct ship_stores {
    trade::ship_cargo& cargo;
    survey::mining_hold& hold;
    decltype(combat::ship_systems::spares)& spares;
    /// Where each trade component is among the spares (the hold's count is the one that holds).
    const std::array<std::size_t, trade::component_count>& spare_cells;
};

class ship_mirror {
public:
    using variables = std::map<std::string, std::int64_t>;
    void load(variables& v, const ship_stores& ship);
    void store(const variables& v, const ship_stores& ship);

private:
    variables seen_;
};

} // namespace starspeed::games::common
