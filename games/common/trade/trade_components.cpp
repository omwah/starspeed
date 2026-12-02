#include "games/common/trade/trade_components.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace starspeed::games::trade {

using save::entity_index;
using save::json;

void add_cargo_serializer(save::component_serializers& serializers,
                          std::function<std::shared_ptr<const item_table>()> items) {
    serializers.add<ship_cargo>(
        "ship_cargo",
        [](const ship_cargo& c, const entity_index&) {
            return json{{"components", c.goods.components},
                        {"resources", c.goods.resources},
                        {"fuel", c.fuel},
                        {"missiles", c.missiles}};
        },
        [items = std::move(items)](const json& j, const entity_index&) {
            const auto table = items ? items() : item_table::original();
            ship_cargo c;
            c.goods = holdings(table);
            const auto comps = j.at("components").get<std::vector<std::int32_t>>();
            const auto res = j.at("resources").get<std::vector<std::int32_t>>();
            if (comps.size() != table->fitted_count() || res.size() != table->carried_count())
                throw std::runtime_error("cargo arrays have the wrong length");
            std::copy(comps.begin(), comps.end(), c.goods.components.begin());
            std::copy(res.begin(), res.end(), c.goods.resources.begin());
            c.fuel = j.at("fuel").get<std::int32_t>();
            c.missiles = j.value("missiles", static_cast<std::int32_t>(full_missiles));
            return c;
        });
}

} // namespace starspeed::games::trade
