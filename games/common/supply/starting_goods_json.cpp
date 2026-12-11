#include "games/common/supply/starting_goods_json.h"

#include "core/json_fault.h"

#include <nlohmann/json.hpp>
#include <utility>

namespace starspeed::games::supply {

core::result<trade::holdings>
read_starting_goods_json(std::string_view text, const std::string& where,
                         std::shared_ptr<const trade::item_table> items) {
    const auto bad = [&](const std::string& why) {
        return std::unexpected(core::error{core::errc::invalid, where + ": " + why});
    };
    const auto in = nlohmann::json::parse(text, nullptr, false);
    if (in.is_discarded())
        return bad("is not JSON" + core::json_fault_note(text));
    if (!in.is_object())
        return bad("must be an object of item ids and counts");
    trade::holdings out(std::move(items));
    for (const auto& [id, count] : in.items()) {
        const int item = out.items().find(id);
        if (item < 0)
            return bad("'" + id + "' is not an item of the game's list");
        if (out.items().is_tank(item))
            return bad("'" + id + "' is the tank's contents, which are not goods");
        if (!count.is_number_integer() || count.get<long long>() < 0 ||
            count.get<long long>() > starting_goods_most)
            return bad("'" + id + "' must be a whole number from 0 to " +
                       std::to_string(starting_goods_most));
        out.add(item, static_cast<std::int32_t>(count.get<long long>()));
    }
    return out;
}

} // namespace starspeed::games::supply
