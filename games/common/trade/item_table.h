#pragma once
/// The items a game trades in: what each is called, which family it belongs to, and whether the
/// ship fits it, carries it or is a tank's contents. The price rows, the holdings, a deal's table
/// and the trade page are sized by it. A game gives its own in `rules/items.json`; a game that
/// gives none has the original games' list, whose layout is the one the program always had: 18
/// fitted components, the fuel, and four carried resources, with item 17 the currency.
#include "core/error.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::trade {

/// How the ship holds an item.
enum class item_kind {
    fitted,  ///< a part of the ship (counted among the components)
    carried, ///< goods in the hold (counted among the resources)
    tank     ///< the contents of the fuel tank: bought to fill it, never held or offered
};

/// One item of a game's list.
struct item {
    std::string id;     ///< a plain name, unique in the list (`[a-z0-9_]`, up to 32 characters)
    std::string family; ///< the family the item is shown in (a plain name); a table of the trade
                        ///< page is one family
    std::string
        name; ///< the words the item is shown with (may be empty: the page's own words are used)
    item_kind kind = item_kind::fitted;
    bool currency = false; ///< whether every species buys it, so it is in effect the money
    /// The ids the item had before: a saved game that names one of them is read as naming this
    /// item.
    std::vector<std::string> formerly = {};
    /// The item was added to the list after games had been saved: a saved game with no count or
    /// price of it is read with none held and the list's own price.
    bool added_later = false;
    /// Which outline the plain picture has that stands for the item while it has none of its own,
    /// by the name the screens' records give it (empty: the usual one).
    std::string outline = {};

    friend bool operator==(const item&, const item&) = default;
};

/// The category of a deal's table: the parts and the tank's contents, or the carried goods.
enum class category { components, resources };

/// A game's list of items. The number of an item in a deal, a price row or the page is its place in
/// the list.
class item_table {
public:
    /// The most items a list may have: where a list is read, this bounds it.
    static constexpr std::size_t largest = 64;
    static constexpr std::size_t longest_id = 32;
    static constexpr std::size_t longest_name = 64;

    /// The original games' list: 18 fitted items (0 to 17, item 17 the currency), the fuel (18) and
    /// four carried ones (19 to 22). Families "components" (0 to 18) and "resources" (19 to 22).
    static const std::shared_ptr<const item_table>& original();

    /// A list of these items, or why it is not one: it must have one to `largest` items, plain
    /// unique ids and families, at most one tank item and at most one currency item (a fitted or
    /// carried one).
    static core::result<item_table> make(std::vector<item> items);

    std::size_t size() const { return items_.size(); }
    const item& at(int number) const { return items_[static_cast<std::size_t>(number)]; }
    bool valid(int number) const {
        return number >= 0 && static_cast<std::size_t>(number) < items_.size();
    }
    const std::vector<item>& items() const { return items_; }

    /// The number of the item of this id, or -1.
    int find(const std::string& id) const;
    /// How many items are fitted, and how many are carried.
    std::size_t fitted_count() const { return fitted_.size(); }
    std::size_t carried_count() const { return carried_.size(); }
    /// The number of the tank item, or -1 if there is none.
    int tank_item() const { return tank_; }
    /// The number of the currency item, or -1 if there is none.
    int currency_item() const { return currency_; }
    bool is_tank(int number) const { return number >= 0 && number == tank_; }

    /// The place of a fitted or carried item among those of its kind (-1 for the tank's, or no
    /// item).
    int slot_of(int number) const {
        return valid(number) ? slot_[static_cast<std::size_t>(number)] : -1;
    }
    /// The number of the item at a place among the fitted ones, or among the carried ones.
    int fitted_item(std::size_t slot) const { return fitted_[slot]; }
    int carried_item(std::size_t slot) const { return carried_[slot]; }

    /// Which table of a deal an item is on.
    category category_of(int number) const {
        return valid(number) && at(number).kind == item_kind::carried ? category::resources
                                                                      : category::components;
    }
    /// The numbers of the items on a table of a deal, ascending.
    std::vector<int> on_table(category c) const;
    /// The distinct families, in the order they first occur.
    std::vector<std::string> families() const;
    /// The numbers of the items of a family, ascending.
    std::vector<int> in_family(const std::string& family) const;

    friend bool operator==(const item_table& a, const item_table& b) {
        return a.items_ == b.items_;
    }

private:
    std::vector<item> items_;
    std::vector<int> fitted_, carried_, slot_;
    int tank_ = -1, currency_ = -1;
};

} // namespace starspeed::games::trade
