#include "games/common/trade/item_table.h"

#include "core/words.h"

#include <algorithm>
#include <string_view>

namespace starspeed::games::trade {

namespace {

/// Whether `text` is a plain name: 1 to `longest` of `a-z`, `0-9` and `_`.
bool plain(std::string_view text, std::size_t longest) {
    return !text.empty() && text.size() <= longest &&
           std::all_of(text.begin(), text.end(), [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
           });
}

} // namespace

const std::shared_ptr<const item_table>& item_table::original() {
    static const std::shared_ptr<const item_table> table = [] {
        std::vector<item> items;
        for (int i = 0; i < 18; ++i)
            items.push_back(
                {"component_" + std::to_string(i), "components", "", item_kind::fitted, i == 17});
        items.push_back({"fuel", "components", "", item_kind::tank, false});
        for (int i = 0; i < 4; ++i)
            items.push_back(
                {"resource_" + std::to_string(i), "resources", "", item_kind::carried, false});
        return std::make_shared<const item_table>(std::move(*make(std::move(items))));
    }();
    return table;
}

core::result<item_table> item_table::make(std::vector<item> items) {
    if (items.empty() || items.size() > largest)
        return core::fail(core::errc::invalid,
                          core::tr("item_table.list_items_has_1_items", {std::to_string(largest)}));
    item_table t;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const item& it = items[i];
        const std::string where = "item " + std::to_string(i) + " (\"" + it.id + "\"): ";
        if (!plain(it.id, longest_id))
            return core::fail(core::errc::invalid, core::tr("item_table.id_1_32_z_0", {where}));
        if (!plain(it.family, longest_id))
            return core::fail(core::errc::invalid, core::tr("item_table.family_1_32_z_0", {where}));
        if (it.name.size() > longest_name)
            return core::fail(core::errc::invalid,
                              core::tr("item_table.name_most_64_characters", {where}));
        for (std::size_t k = 0; k < i; ++k)
            if (items[k].id == it.id)
                return core::fail(core::errc::invalid,
                                  core::tr("item_table.id_item_s_too", {where, std::to_string(k)}));
        if (it.kind == item_kind::tank) {
            if (t.tank_ >= 0)
                return core::fail(core::errc::invalid,
                                  core::tr("item_table.only_one_item_may_tanks", {where}));
            if (it.currency)
                return core::fail(core::errc::invalid,
                                  core::tr("item_table.tanks_contents_cannot_currency", {where}));
            t.tank_ = static_cast<int>(i);
            t.slot_.push_back(-1);
        } else if (it.kind == item_kind::fitted) {
            t.slot_.push_back(static_cast<int>(t.fitted_.size()));
            t.fitted_.push_back(static_cast<int>(i));
        } else {
            t.slot_.push_back(static_cast<int>(t.carried_.size()));
            t.carried_.push_back(static_cast<int>(i));
        }
        if (it.currency) {
            if (t.currency_ >= 0)
                return core::fail(core::errc::invalid,
                                  core::tr("item_table.only_one_item_may_currency", {where}));
            t.currency_ = static_cast<int>(i);
        }
    }
    t.items_ = std::move(items);
    return t;
}

int item_table::find(const std::string& id) const {
    for (std::size_t i = 0; i < items_.size(); ++i)
        if (items_[i].id == id)
            return static_cast<int>(i);
    return -1;
}

std::vector<int> item_table::on_table(category c) const {
    std::vector<int> out;
    for (std::size_t i = 0; i < items_.size(); ++i)
        if (category_of(static_cast<int>(i)) == c)
            out.push_back(static_cast<int>(i));
    return out;
}

std::vector<std::string> item_table::families() const {
    std::vector<std::string> out;
    for (const auto& it : items_)
        if (std::find(out.begin(), out.end(), it.family) == out.end())
            out.push_back(it.family);
    return out;
}

std::vector<int> item_table::in_family(const std::string& family) const {
    std::vector<int> out;
    for (std::size_t i = 0; i < items_.size(); ++i)
        if (items_[i].family == family)
            out.push_back(static_cast<int>(i));
    return out;
}

} // namespace starspeed::games::trade
