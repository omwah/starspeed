#include "games/common/survey/survey.h"

#include "core/words.h"

#include <algorithm>
#include <functional>
#include <stdexcept>
#include <string>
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
                           std::function<std::size_t()> kinds,
                           std::function<std::vector<std::string>()> kind_names) {
    serializers.add<mining_hold>(
        "mining_hold",
        [kind_names](const mining_hold& h, const entity_index&) {
            const auto names = kind_names ? kind_names() : std::vector<std::string>{};
            if (names.empty() || names.size() != h.stock.size())
                return json{{"pods", h.pods}, {"stock", h.stock}};
            json stock = json::object();
            for (std::size_t i = 0; i < names.size(); ++i)
                stock[names[i]] = h.stock[i];
            return json{{"pods", h.pods}, {"stock", std::move(stock)}};
        },
        [kinds = std::move(kinds), kind_names](const json& j, const entity_index&) {
            mining_hold h;
            h.pods = j.at("pods").get<int>();
            if (j.at("stock").is_object()) {
                // (A stock by the names of the game's kinds of deposit: each kind has its count.)
                const auto names = kind_names ? kind_names() : std::vector<std::string>{};
                std::vector<int> by_name(names.size(), 0);
                std::vector<bool> seen(names.size(), false);
                for (const auto& [name, count] : j.at("stock").items()) {
                    const auto at = std::find(names.begin(), names.end(), name);
                    if (at == names.end())
                        throw std::runtime_error(
                            core::tr("survey.game_has_no_kind_deposit", {name}));
                    if (!count.is_number_integer() || count.get<long long>() < 0 ||
                        count.get<long long>() > 2147483647)
                        throw std::runtime_error(
                            core::tr("survey.stock_not_whole_number_from", {name}));
                    by_name[static_cast<std::size_t>(at - names.begin())] = count.get<int>();
                    seen[static_cast<std::size_t>(at - names.begin())] = true;
                }
                for (std::size_t i = 0; i < names.size(); ++i)
                    if (!seen[i])
                        throw std::runtime_error(
                            core::tr("survey.saved_game_has_no_stock", {names[i]}));
                h.stock = std::move(by_name);
                return h;
            }
            const auto stock = j.at("stock").get<std::vector<int>>();
            constexpr std::size_t most = 16; // (the most kinds of deposit a game may declare)
            // (A stock has a count for each kind the game has.)
            if (stock.size() > most || (kinds && stock.size() != kinds()))
                throw std::runtime_error(core::tr("survey.mining_stock_has_wrong_length"));
            h.stock = stock;
            return h;
        });
}

} // namespace starspeed::games::survey
