#include "games/common/survey/survey.h"

#include <algorithm>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace starspeed::games::survey {

using save::entity_index;
using save::json;

mine_result mine(mining_hold& hold, mining_site& site) {
    if (!site.in_view)
        return mine_result::not_in_view;
    if (!site.is_current)
        return mine_result::not_here;
    if (hold.pods < 1)
        return mine_result::no_pods;
    if (!site.minable)
        return mine_result::not_minable;
    if (site.deposit == no_deposit)
        return mine_result::no_deposit;
    if (is_mined(site.deposit))
        return mine_result::already_mined;
    if (const int type = deposit_type(site.deposit);
        static_cast<std::size_t>(type) < hold.stock.size())
        ++hold.stock[static_cast<std::size_t>(type)];
    site.deposit = static_cast<std::uint8_t>(site.deposit + mined_marker);
    --hold.pods;
    return mine_result::mined;
}

mine_result mine_into(mining_hold& hold, mining_site& site, trade::holdings* cargo) {
    const auto result = mine(hold, site);
    if (result == mine_result::mined && cargo && site.yields_to_hold) {
        if (const int type = deposit_type(site.deposit);
            type >= 0 && static_cast<std::size_t>(type) < cargo->resources.size())
            ++cargo->resources[static_cast<std::size_t>(type)];
    } else if (result == mine_result::mined && cargo && site.yields_item >= 0) {
        cargo->add(site.yields_item, 1);
    }
    return result;
}

void add_mining_serializer(save::component_serializers& serializers,
                           std::function<std::size_t()> kinds) {
    serializers.add<mining_hold>(
        "mining_hold",
        [](const mining_hold& h, const entity_index&) {
            return json{{"pods", h.pods}, {"stock", h.stock}};
        },
        [kinds = std::move(kinds)](const json& j, const entity_index&) {
            mining_hold h;
            h.pods = j.at("pods").get<int>();
            const auto stock = j.at("stock").get<std::vector<int>>();
            constexpr std::size_t most = 16; // (the most kinds of deposit a game may declare)
            // (A stock has a count for each kind the game has.)
            if (stock.size() > most || (kinds && stock.size() != kinds()))
                throw std::runtime_error("mining stock has the wrong length");
            h.stock = stock;
            return h;
        });
}

} // namespace starspeed::games::survey
