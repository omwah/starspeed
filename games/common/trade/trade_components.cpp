#include "games/common/trade/trade_components.h"

#include "core/words.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::trade {

using save::entity_index;
using save::json;

namespace {

/// Whether a list is the original games' (counts are then saved as lists, by place).
bool is_original(const item_table& table) {
    return table == *item_table::original();
}

/// A count of each fitted or carried item, by the item's id.
json counts_by_id(const item_table& table, const std::vector<std::int32_t>& counts, bool fitted) {
    json out = json::object();
    const auto size = fitted ? table.fitted_count() : table.carried_count();
    for (std::size_t slot = 0; slot < size && slot < counts.size(); ++slot)
        out[table.at(fitted ? table.fitted_item(slot) : table.carried_item(slot)).id] =
            counts[slot];
    return out;
}

/// The counts of an object of ids, one for each item of its kind: an id the list does not have
/// (or has as another kind), or one it has and the object lacks, is refused naming it.
std::vector<std::int32_t> counts_from_ids(const json& j, const item_table& table, bool fitted) {
    const auto size = fitted ? table.fitted_count() : table.carried_count();
    std::vector<std::int32_t> out(size, 0);
    std::vector<bool> seen(size, false);
    for (const auto& [id, value] : j.items()) {
        const int number = table.find(id);
        const int slot = number < 0 ? -1 : table.slot_of(number);
        if (slot < 0 || (table.category_of(number) == category::components) != fitted ||
            table.at(number).kind == item_kind::tank)
            throw std::runtime_error(
                core::tr("trade_components.game_has_no_item",
                         {std::string(fitted ? core::tr("trade_components.fitted")
                                             : core::tr("trade_components.carried")),
                          id}));
        if (!value.is_number_integer() || value.get<long long>() < 0 ||
            value.get<long long>() > 2147483647)
            throw std::runtime_error(
                core::tr("trade_components.count_not_whole_number_from", {id}));
        out[static_cast<std::size_t>(slot)] = value.get<std::int32_t>();
        seen[static_cast<std::size_t>(slot)] = true;
    }
    for (std::size_t slot = 0; slot < size; ++slot) {
        const auto& item = table.at(fitted ? table.fitted_item(slot) : table.carried_item(slot));
        // (An item added to the list since the game was saved: none of it is held.)
        if (!seen[slot] && !item.added_later)
            throw std::runtime_error(
                core::tr("trade_components.saved_game_has_no_count", {item.id}));
    }
    return out;
}

} // namespace

void add_cargo_serializer(save::component_serializers& serializers,
                          std::function<std::shared_ptr<const item_table>()> items) {
    serializers.add<ship_cargo>(
        "ship_cargo",
        [items](const ship_cargo& c, const entity_index&) {
            const auto table = items ? items() : item_table::original();
            // (A game of its own list saves what it holds by the ids of its items.)
            if (table && !is_original(*table) && c.goods.items() == *table)
                return json{{"components", counts_by_id(*table, c.goods.components, true)},
                            {"resources", counts_by_id(*table, c.goods.resources, false)},
                            {"fuel", c.fuel},
                            {"missiles", c.missiles}};
            return json{{"components", c.goods.components},
                        {"resources", c.goods.resources},
                        {"fuel", c.fuel},
                        {"missiles", c.missiles}};
        },
        [items](const json& j, const entity_index&) {
            const auto table = items ? items() : item_table::original();
            ship_cargo c;
            c.goods = holdings(table);
            const auto& comps = j.at("components");
            const auto& res = j.at("resources");
            if (comps.is_object() && res.is_object()) {
                const auto fitted = counts_from_ids(comps, *table, true);
                const auto carried = counts_from_ids(res, *table, false);
                std::copy(fitted.begin(), fitted.end(), c.goods.components.begin());
                std::copy(carried.begin(), carried.end(), c.goods.resources.begin());
            } else {
                const auto comp_list = comps.get<std::vector<std::int32_t>>();
                const auto res_list = res.get<std::vector<std::int32_t>>();
                if (comp_list.size() != table->fitted_count() ||
                    res_list.size() != table->carried_count())
                    throw std::runtime_error(
                        core::tr("trade_components.cargo_arrays_have_wrong_length"));
                std::copy(comp_list.begin(), comp_list.end(), c.goods.components.begin());
                std::copy(res_list.begin(), res_list.end(), c.goods.resources.begin());
            }
            c.fuel = j.at("fuel").get<std::int32_t>();
            c.missiles = j.value("missiles", static_cast<std::int32_t>(full_missiles));
            return c;
        });
}

} // namespace starspeed::games::trade
