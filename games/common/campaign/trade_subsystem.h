#pragma once
// The campaign's trade subsystem. The items and holdings, the prices and the trade page.
#include "games/common/campaign/subsystem.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/screens/trade_page.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::common {

/// The items and holdings, the prices and the trade page.
class trade_subsystem final : public campaign_subsystem, public trade_access {
public:
    static constexpr std::string_view subsystem_name = subsystem_names::trade;
    std::string_view name() const override { return subsystem_name; }

    // The service the others use (see `trade_access`).
    std::vector<trade::price_row>& prices() override { return prices_; }
    trade::holdings& starting_goods() override { return starting_goods_; }
    std::map<std::string, std::vector<std::uint8_t>>& special_tables() override {
        return trade_tables_;
    }
    bool& prices_reshuffled() override { return prices_reshuffled_; }

    // What it keeps.
    std::shared_ptr<const screens::trade_page> trade_page; ///< (made when first needed)
    std::optional<screens::trade_page::assets>
        trade_ui; ///< the trading page, when the game lays one out
    std::optional<std::vector<trade::price_row>>
        first_prices; ///< the prices as the program has them

private:
    std::vector<trade::price_row>
        prices_; ///< one per species, from the program file (species number - 2)
    trade::holdings starting_goods_; ///< what a new game's ship carries
    std::map<std::string, std::vector<std::uint8_t>>
        trade_tables_;               ///< the talks' special offers and reshuffles
    bool prices_reshuffled_ = false; ///< a talk that reshuffles prices only once has done so
};

} // namespace starspeed::games::common
