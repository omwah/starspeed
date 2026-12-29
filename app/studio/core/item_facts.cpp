#include "studio/core/item_facts.h"

#include "studio/core/data_edit.h"
#include "studio/core/hold_slots.h"
#include "studio/core/item_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/part_facts.h"
#include "studio/core/plain_outlines.h"
#include "studio/core/strings.h"
#include "studio/core/trade_page.h"

#include <algorithm>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using games::trade::item_kind;

namespace {

constexpr const char* prices_file = "prices.json";
constexpr const char* systems_rules_file = "rules/systems.json";

int price_of(const std::vector<std::uint8_t>& side, int item) {
    const auto at = static_cast<std::size_t>(item);
    return at < side.size() ? side[at] : 0;
}

json shown_price(int price) {
    return price == 0 ? json(nullptr) : json(price);
}

/// The kinds of deposit whose mining gives the item.
std::vector<std::string> mined_from(const held_game& game, const std::string& id) {
    std::vector<std::string> out;
    const auto text = game.texts->find(systems_rules_file);
    const auto kinds = text == game.texts->end() ? core::result<json>(json::array())
                                                 : json_at(text->second, "kinds");
    if (kinds && kinds->is_array())
        for (const auto& one : *kinds)
            if (one.is_object() && one.value("yields", std::string()) == id)
                out.push_back(one.value("name", std::string()));
    return out;
}

/// Whether a people, a system or a conversation's table charges a price for the item.
bool is_sold(const held_game& game, int item) {
    const auto& data = game.data();
    for (const auto& [people, row] : data.prices)
        if (price_of(row.sells, item) != 0)
            return true;
    for (const auto& [system, own] : data.system_prices)
        if (const auto price = own.sells.price.find(item);
            price != own.sells.price.end() && price->second != 0)
            return true;
    for (const auto& [table, row] : data.talk_prices)
        if (price_of(row.sells, item) != 0)
            return true;
    return false;
}

/// How many of the item a new game's ship has beside those in the hold.
int in_new_ship(const held_game& game, int item) {
    const auto& data = game.data();
    if (!data.ship_layout || data.items->at(item).kind != item_kind::fitted)
        return 0;
    int count = fitted_in_new_ship(game, item);
    if (const auto spare = data.ship.spares.find(part_id(game, item));
        spare != data.ship.spares.end())
        count += spare->second;
    if (data.ship_layout->hull && data.ship_layout->hull->plating == item)
        count += data.ship.plating;
    return count;
}

/// What the engine room shows for something in the hold without a picture.
std::string plain_mark(const held_game& game) {
    const auto room = game.texts->find(engine_room_file);
    return room != game.texts->end() && json_at(room->second, "unpictured") &&
                   json_at(room->second, "rack")
               ? tr("item_facts.plain_picture")
               : tr("item_facts.plain_mark");
}

} // namespace

std::string no_plain_part(const held_game& game, const socket_choice& sockets) {
    // (A place that has one picture shows it whatever is fitted there.)
    const auto text = game.texts->find(engine_room_file);
    const auto board =
        text == game.texts->end() ? core::result<json>(json()) : json_at(text->second, "board");
    bool as_another = false;
    if (board && board->is_array())
        for (const auto& place : *board) {
            const auto bay = place.value("group", std::size_t{0});
            as_another = as_another ||
                         (place.value("style", std::string()) != "kinds" && bay < sockets.size() &&
                          sockets[bay].contains(place.value("slot", std::size_t{0})));
        }
    return tr(
        "item_facts.engine_room_has_no_picture",
        {(as_another ? tr("item_facts.socket_looks_like_part_socket") : tr("item_facts.socket"))});
}

std::string no_items_of_its_own(const held_game& game) {
    if (from_program(game, items_file))
        return copy_it_first(game, items_file);
    if (!game.data().gave_items)
        return tr("item_facts.pack_has_no_rules_items");
    return {};
}

const char* kind_name(const held_game& game, int item) {
    switch (game.data().items->at(item).kind) {
    case item_kind::carried:
        return "carried";
    case item_kind::tank:
        return "tank";
    case item_kind::fitted:
        break;
    }
    return "fitted";
}

std::string trade_line(const held_game& game, int item) {
    const auto text = game.texts->find(trade_page_file);
    if (text == game.texts->end())
        return {};
    const auto line = json_at(text->second, "words/about/" + std::to_string(item));
    return line && line->is_string() ? line->get<std::string>() : std::string();
}

core::result<std::optional<int>> picture_lent_by(const project& pack, const held_game& game,
                                                 int item) {
    const auto text = game.texts->find(trade_page_file);
    if (text == game.texts->end())
        return std::optional<int>();
    const auto page = trade_page_of(pack, game);
    if (!page)
        return std::unexpected(page.error());
    if (page->plain &&
        json_at(text->second, "items/pictures/" + std::to_string(item)) == json(*page->plain))
        return std::optional(plain_picture);
    if (!page->tool.empty() && !page->reads.pictures_file.empty()) {
        const auto lent = pack.read(page->reads.pictures_file);
        if (!lent)
            return std::unexpected(lent.error());
        const auto by = *lent ? json_at(**lent, place_part(part_id(game, item)))
                              : core::result<json>(json(nullptr));
        const int found =
            by && by->is_string() ? game.data().items->find(by->get<std::string>()) : -1;
        return found < 0 ? std::optional<int>() : std::optional(found);
    }
    // (Of several items with one picture it is the first one's.)
    const auto pictures = json_at(text->second, "items/pictures");
    if (pictures && pictures->is_array())
        for (int i = 0; i < item && static_cast<std::size_t>(item) < pictures->size(); ++i)
            if ((*pictures)[static_cast<std::size_t>(i)] ==
                (*pictures)[static_cast<std::size_t>(item)])
                return std::optional(i);
    return std::optional<int>();
}

int in_new_game(const held_game& game, int item) {
    const auto text = game.texts->find(starting_goods_file);
    if (text == game.texts->end())
        return 0;
    const auto count = json_at(text->second, place_part(part_id(game, item)));
    return count && count->is_number_integer() ? count->get<int>() : 0;
}

core::result<std::vector<std::string>> left_to_do(const project& pack, const held_game& game,
                                                  int item) {
    std::vector<std::string> out;
    const auto& data = game.data();
    const auto& one = data.items->at(item);
    const auto name = part_name(game, item);
    if (one.name.empty())
        out.push_back(tr("item_facts.has_no_name_own_give"));
    const auto lent = picture_lent_by(pack, game, item);
    if (!lent)
        return std::unexpected(lent.error());
    if (*lent) {
        const auto page = trade_page_of(pack, game);
        if (!page)
            return std::unexpected(page.error());
        const auto text = json_at(game.texts->at(trade_page_file), "pictures/sheet");
        const auto sheet = "pictures/" +
                           (text && text->is_string() ? text->get<std::string>() : "trade_sheet") +
                           ".png";
        const bool plain = **lent == plain_picture;
        out.push_back(tr(
            "item_facts.has_no_picture_own_trade",
            {(plain ? tr("item_facts.plain_picture_2")
                    : tr("item_facts.picture", {part_name(game, **lent)})),
             sheet,
             (page->tool.empty()
                  ? tr("item_facts.add_place_there_items_cuts")
                  : tr("item_facts.run_tool",
                       {(plain ? "" : tr("item_facts.take_item_out", {page->reads.pictures_file})),
                        page->tool}))}));
    }
    const bool fitted = one.kind == item_kind::fitted;
    const auto slots = hold_slots_of(pack, game, one.id);
    if (!slots)
        return std::unexpected(slots.error());
    // (The room may show a part among what is in the hold.)
    if (fitted && data.ship_layout && !slots->entry) {
        const auto column = part_column_of(pack, game, item);
        if (!column)
            return std::unexpected(column.error());
        if (column->room && column->plain() && column->shows_plain)
            out.push_back(tr("item_facts.engine_room_shows_plain_picture"));
        else if (column->room && !column->pictured)
            out.push_back(no_plain_part(game, sockets_that_take(game, item)));
    }
    if (!fitted) {
        if (slots->there && !slots->entry)
            out.push_back(tr("item_facts.engine_room_does_not_show",
                             {(slots->full ? tr("item_facts.room_has_entries_16_items")
                                           : tr("item_facts.entry_goes_layouts_engine_room"))}));
        else if (slots->entry && !slots->pictured)
            out.push_back(tr("item_facts.engine_room_shows_because_has", {plain_mark(game)}));
    }
    // (That a part has a use without a socket is for the game to say: a craft is one.)
    if (fitted && data.ship_layout && one.added_later && sockets_taking(game, item) == 0)
        out.push_back(tr("item_facts.no_socket_ship_takes_if"));
    if (one.kind != item_kind::tank && !is_sold(game, item) && in_new_game(game, item) == 0 &&
        in_new_ship(game, item) == 0 && mined_from(game, one.id).empty()) {
        // (What another file asks for by its id may be given there, or by the program.)
        const auto known = found_by_id(pack, game, item);
        if (!known)
            return std::unexpected(known.error());
        if (!*known)
            out.push_back(tr("item_facts.nobody_sells_no_deposit_gives", {name}));
    }
    return out;
}

core::result<json> items_listed(const project& pack, const held_game& game) {
    if (const auto why = no_items_of_its_own(game); !why.empty())
        return core::fail(core::errc::invalid, why);
    json items = json::array();
    for (int item = 0; item < static_cast<int>(game.data().items->size()); ++item) {
        const auto left = left_to_do(pack, game, item);
        if (!left)
            return std::unexpected(left.error());
        json row{{"item", part_id(game, item)},
                 {"name", part_name(game, item)},
                 {"number", item},
                 {"kind", kind_name(game, item)},
                 {"family", game.data().items->at(item).family}};
        if (game.data().items->at(item).currency)
            row["currency"] = true;
        row["things_left"] = left->size();
        items.push_back(std::move(row));
    }
    return json{{"file", items_file}, {"items", std::move(items)}};
}

core::result<json> item_shown(const project& pack, const held_game& game, int item) {
    if (const auto why = no_items_of_its_own(game); !why.empty())
        return core::fail(core::errc::invalid, why);
    const auto& data = game.data();
    const auto& one = data.items->at(item);
    json out{
        {"item", one.id},           {"name", part_name(game, item)},         {"number", item},
        {"file", items_file},       {"kind", kind_name(game, item)},         {"family", one.family},
        {"currency", one.currency}, {"in_new_game", in_new_game(game, item)}};
    const auto page = trade_page_of(pack, game);
    if (!page)
        return std::unexpected(page.error());
    if (page->there) {
        json shown{{"file", trade_page_file}};
        if (page->has_lines)
            shown["words"] = trade_line(game, item);
        const auto lent = picture_lent_by(pack, game, item);
        if (!lent)
            return std::unexpected(lent.error());
        if (*lent == plain_picture)
            shown["picture_of"] = nullptr;
        else
            shown["picture_of"] = part_id(game, lent->value_or(item));
        shown["has_plain_picture"] = page->plain.has_value();
        out["trade_page"] = std::move(shown);
    }
    if (const auto outlines = plain_outlines_of(game); !outlines.all.empty()) {
        const auto plain = shown_plain(pack, game, item);
        if (!plain)
            return std::unexpected(plain.error());
        if (*plain) {
            out["outline"] = outline_of(outlines, game, item);
            for (const auto& outline : outlines.all)
                out["outlines"].push_back(outline.name);
        }
    }
    json prices = json::array();
    for (const auto& people : data.species_list) {
        const auto row = data.prices.find(people.name);
        const bool traded = row != data.prices.end();
        prices.push_back({{"people", people.name},
                          {"called", people_words(game, people.number)},
                          {"sells", shown_price(traded ? price_of(row->second.sells, item) : 0)},
                          {"buys", shown_price(traded ? price_of(row->second.buys, item) : 0)}});
    }
    out["prices"] = std::move(prices);
    if (from_program(game, prices_file))
        out["prices_note"] = copy_it_first(game, prices_file);
    json systems = json::array();
    for (const auto& [system, own] : data.system_prices)
        for (const auto* const side : {&own.sells, &own.buys})
            if ((side->change.contains(item) || side->price.contains(item)) &&
                std::ranges::find(systems, json(system)) == systems.end())
                systems.push_back(system);
    out["own_prices_at"] = std::move(systems);
    json tables = json::array();
    for (const auto& [table, row] : data.talk_prices)
        if (price_of(row.sells, item) != 0 || price_of(row.buys, item) != 0)
            tables.push_back({{"table", table},
                              {"sells", shown_price(price_of(row.sells, item))},
                              {"buys", shown_price(price_of(row.buys, item))}});
    out["conversation_tables"] = std::move(tables);
    out["mined_from"] = mined_from(game, one.id);
    if (one.kind == item_kind::fitted && data.ship_layout)
        out["part"] = {{"fits_sockets", sockets_taking(game, item)},
                       {"in_new_ship", fitted_in_new_ship(game, item)},
                       {"see", "part.show part=" + one.id}};
    const auto left = left_to_do(pack, game, item);
    if (!left)
        return std::unexpected(left.error());
    out["left"] = *left;
    return out;
}

} // namespace starspeed::studio
