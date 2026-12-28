#include "studio/core/plain_outlines.h"

#include "studio/core/hold_slots.h"
#include "studio/core/item_facts.h"
#include "studio/core/json_edit.h"
#include "studio/core/part_facts.h"
#include "studio/core/trade_page.h"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

plain_outlines plain_outlines_of(const held_game& game) {
    plain_outlines out;
    const auto held = [&](const char* file, const char* at) {
        const auto text = game.texts->find(file);
        const auto value =
            text == game.texts->end() ? core::result<json>(json()) : json_at(text->second, at);
        return value && value->is_object() ? *value : json::object();
    };
    const auto room = held(engine_room_file, "unpictured"), page = held(trade_page_file, "items");
    const auto in_room = room.value("outlines", json::object()),
               on_page = page.value("outlines", json::object());
    // (Where both have outlines, an item can have one that both have.)
    for (const auto& [name, one] : (in_room.empty() ? on_page : in_room).items()) {
        if (!on_page.empty() && !on_page.contains(name))
            continue;
        plain_outline made{name, std::nullopt, {}};
        if (on_page.contains(name) && on_page[name].is_number_integer())
            made.cut = on_page[name].get<int>();
        if (one.is_object() && one.contains("bays"))
            made.bays = one["bays"].get<std::vector<int>>();
        if (in_room.contains(name) ? in_room[name]["fitted"] == room["fitted"]
                                   : on_page[name] == page["unpictured"])
            out.usual = name;
        out.all.push_back(std::move(made));
    }
    return out;
}

std::string outline_for(const plain_outlines& outlines, const socket_choice& sockets) {
    std::string best = outlines.usual;
    std::size_t most = 0;
    for (const auto& one : outlines.all) {
        std::size_t count = 0;
        for (const int bay : one.bays)
            if (bay >= 0 && static_cast<std::size_t>(bay) < sockets.size())
                count += sockets[static_cast<std::size_t>(bay)].size();
        if (count > most) {
            most = count;
            best = one.name;
        }
    }
    return best;
}

std::string outline_of(const plain_outlines& outlines, const held_game& game, int item) {
    const auto& own = game.data().items->at(item).outline;
    return own.empty() ? outlines.usual : own;
}

core::result<std::string> outline_called(const plain_outlines& outlines, const std::string& name) {
    if (outlines.all.empty())
        return core::fail(core::errc::invalid,
                          "The pack's plain picture has no outlines to choose from, so leave "
                          "outline out. A pack names them in layouts/engine_room.json, under "
                          "unpictured, and in layouts/trade.json, under items.");
    std::vector<std::string> known;
    for (const auto& one : outlines.all) {
        if (one.name == in_small_letters(name))
            return one.name;
        known.push_back(one.name);
    }
    return core::fail(core::errc::invalid, "The plain picture has no outline called " + name +
                                               ". Its outlines are: " + listed(known) +
                                               ". For example: outline=" + known.front() + ".");
}

core::result<void> write_outline(data_edit& edit, const plain_outlines& outlines, int item,
                                 const std::string& name) {
    const auto at = "items/" + std::to_string(item) + "/outline";
    if (name != outlines.usual)
        return edit.set(items_file, at, name);
    return edit.value(items_file, at).is_null() ? core::result<void>{}
                                                : edit.remove(items_file, at);
}

core::result<bool> shown_plain(const project& pack, const held_game& game, int item) {
    const auto lent = picture_lent_by(pack, game, item);
    if (!lent)
        return std::unexpected(lent.error());
    if (*lent == plain_picture)
        return true;
    const auto slots = hold_slots_of(pack, game, game.data().items->at(item).id);
    if (!slots)
        return std::unexpected(slots.error());
    if (slots->entry)
        return !slots->pictured;
    const auto column = part_column_of(pack, game, item);
    if (!column)
        return std::unexpected(column.error());
    return column->within && column->plain() && column->shows_plain;
}

} // namespace starspeed::studio
