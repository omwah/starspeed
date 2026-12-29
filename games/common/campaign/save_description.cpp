#include "games/common/campaign/save_description.h"

#include "core/words.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

namespace starspeed::games::common {

using nlohmann::json;

namespace {

/// The number of subsystems the program has.
constexpr std::size_t all_subsystems = 8;

/// The name of what an item is: how the ship holds it.
const char* kind_word(trade::item_kind kind) {
    switch (kind) {
    case trade::item_kind::fitted:
        return "fitted";
    case trade::item_kind::carried:
        return "carried";
    case trade::item_kind::tank:
        return "tank";
    }
    return "fitted";
}

/// Words of a saved game made fit to be shown: at most 80 letters, control characters shown as
/// '?' (a saved game is not to be trusted to be tidy).
std::string shown(std::string text) {
    for (auto& c : text)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F)
            c = '?';
    if (text.size() > 80)
        text = text.substr(0, 77) + "...";
    return text;
}

/// Adds to `out` the lines that tell how two values differ at `path` (objects are walked by their
/// keys; anything else is compared whole).
void diff(const std::string& path, const json& saved, const json& game,
          std::vector<std::string>& out) {
    if (out.size() >= most_difference_lines)
        return;
    if (saved.is_object() && game.is_object()) {
        for (const auto& [key, value] : game.items()) {
            const auto here = path.empty() ? key : path + "." + key;
            if (!saved.contains(key)) {
                if (out.size() < most_difference_lines)
                    out.push_back(core::tr(
                        "save_description.saved_game_does_not",
                        {(path.empty() ? core::tr("save_description.game_has")
                                       : core::tr("save_description.game_has_2", {shown(path)})),
                         shown(key)}));
            } else {
                diff(here, saved.at(key), value, out);
            }
        }
        for (const auto& [key, value] : saved.items())
            if (!game.contains(key) && out.size() < most_difference_lines)
                out.push_back(core::tr(
                    "save_description.game_does_not",
                    {(path.empty() ? core::tr("save_description.saved_game_has")
                                   : core::tr("save_description.saved_game_has_2", {shown(path)})),
                     shown(key)}));
        return;
    }
    if (saved != game)
        out.push_back(core::tr("save_description.saved_game_has_game_has",
                               {shown(path), shown(saved.dump()), shown(game.dump())}));
}

} // namespace

/// The subsystems a description lists.
std::vector<std::string> subsystems_in(const json& description) {
    static const std::vector<std::string> every = {"chart", "travel", "ship",  "fights",
                                                   "trade", "mining", "talks", "ending"};
    if (!description.is_object() || !description.contains("subsystems") ||
        !description.at("subsystems").is_object())
        return every;
    std::vector<std::string> listed;
    for (const auto& name : every)
        if (description.at("subsystems").contains(name))
            listed.push_back(name);
    return listed;
}

/// The description less its subsystems.
json without_subsystems(json description) {
    if (description.is_object())
        description.erase("subsystems");
    return description;
}

/// Whether anything of the game's description is its own.
bool has_own_description(const hooks::game_data& data, std::size_t subsystem_count) {
    return data.gave_items || data.systems.declared || data.ship.complete() ||
           !data.layout.positional || subsystem_count != all_subsystems;
}

/// The description of the parts the game gave, by names.
json describe_game(const hooks::game_data& data, std::span<const std::string_view> subsystems) {
    json out = json::object();
    if (data.gave_items && data.items) {
        json items = json::object();
        for (const auto& item : data.items->items()) {
            json entry{{"kind", kind_word(item.kind)}, {"family", item.family}};
            if (item.currency)
                entry["currency"] = true;
            items[item.id] = std::move(entry);
        }
        out["items"] = std::move(items);
    }
    if (data.systems.declared) {
        json kinds = json::object(), fields = json::object();
        for (const auto& kind : data.systems.kinds)
            kinds[kind.name] = {{"yields", kind.yields}};
        for (const auto& field : data.systems.fields)
            fields[field.name] = {{"min", field.least}, {"max", field.most}};
        out["systems"] = {{"places", data.systems.places}, {"kinds", kinds}, {"fields", fields}};
    }
    if (!data.layout.positional) {
        json fields = json::object();
        for (const auto& field : data.layout.fields)
            fields[field.name] = {{"min", field.least}, {"max", field.most}};
        out["species"] = {
            {"first", data.layout.first_alien}, {"count", data.layout.aliens}, {"fields", fields}};
    }
    if (data.ship.complete()) {
        json bays = json::object();
        for (const auto& bay : data.ship.bays) {
            json sockets = json::array();
            for (const auto& socket : bay.sockets)
                sockets.push_back(socket.takes);
            bays[bay.name] = std::move(sockets);
        }
        out["ship"] = {{"bays", std::move(bays)}};
    }
    // (The subsystems are listed only for a game that left one out: with all eight the list says
    // nothing the program does not already.)
    if (subsystems.size() != all_subsystems) {
        json present = json::object();
        for (const auto name : subsystems)
            present[std::string(name)] = true;
        out["subsystems"] = std::move(present);
    }
    return out;
}

/// An earlier description, brought up to the game's where the game allows it.
void accept_earlier(json& saved, const json& game, const hooks::game_data& data) {
    if (!saved.is_object() || !game.is_object())
        return;
    if (data.items && saved.contains("items") && saved.at("items").is_object() &&
        game.contains("items"))
        for (const auto& item : data.items->items())
            if (item.added_later && !saved.at("items").contains(item.id) &&
                game.at("items").contains(item.id))
                saved["items"][item.id] = game.at("items").at(item.id);
    if (!data.ship.refit_saved || !saved.contains("ship") || !game.contains("ship"))
        return;
    const auto sockets_of = [](const json& ship) {
        std::vector<std::pair<std::string, std::size_t>> out;
        if (ship.is_object() && ship.contains("bays") && ship.at("bays").is_object())
            for (const auto& [name, sockets] : ship.at("bays").items())
                out.emplace_back(name, sockets.is_array() ? sockets.size() : 0);
        return out;
    };
    if (const auto here = sockets_of(game.at("ship"));
        !here.empty() && sockets_of(saved.at("ship")) == here)
        saved["ship"] = game.at("ship");
}

/// The differences of two descriptions, named.
std::vector<std::string> description_differences(const json& saved, const json& game) {
    std::vector<std::string> out;
    const bool saved_has = saved.is_object() && !saved.empty();
    const bool game_has = game.is_object() && !game.empty();
    if (!saved_has && !game_has)
        return out;
    if (!saved_has) {
        out.push_back(core::tr("save_description.saved_game_has_no_description"));
        return out;
    }
    if (!game_has) {
        out.push_back(core::tr("save_description.saved_game_game_description_own"));
        return out;
    }
    diff("", saved, game, out);
    return out;
}

/// A row by ids.
json price_row_by_id(const trade::price_row& row, const trade::item_table& items) {
    json sells = json::object(), buys = json::object();
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& id = items.at(static_cast<int>(i)).id;
        sells[id] = i < row.sells.size() ? row.sells[i] : 0;
        buys[id] = i < row.buys.size() ? row.buys[i] : 0;
    }
    return {{"sells", std::move(sells)}, {"buys", std::move(buys)}};
}

namespace {

/// One side of a row, by ids.
core::result<std::vector<std::uint8_t>> side_from_ids(const json& saved, const char* side,
                                                      const trade::item_table& items,
                                                      const std::vector<std::uint8_t>* own) {
    if (!saved.contains(side) || !saved.at(side).is_object())
        return core::fail(core::errc::invalid,
                          core::tr("save_description.saved_price_row_has_no", {side}));
    std::vector<std::uint8_t> out(items.size(), 0);
    std::vector<bool> seen(items.size(), false);
    for (const auto& [id, value] : saved.at(side).items()) {
        const int number = items.find(id);
        if (number < 0)
            return core::fail(core::errc::invalid,
                              core::tr("save_description.game_has_no_item_saved", {id}));
        if (!value.is_number_integer() || value.get<long long>() < 0 ||
            value.get<long long>() > 255)
            return core::fail(core::errc::invalid,
                              core::tr("save_description.saved_price_not_whole_number", {id}));
        out[static_cast<std::size_t>(number)] = static_cast<std::uint8_t>(value.get<int>());
        seen[static_cast<std::size_t>(number)] = true;
    }
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (seen[i])
            continue;
        const auto& item = items.at(static_cast<int>(i));
        if (!item.added_later)
            return core::fail(core::errc::invalid,
                              core::tr("save_description.saved_prices_have_none", {item.id}));
        out[i] = own && i < own->size() ? (*own)[i] : 0;
    }
    return out;
}

} // namespace

/// A row from ids.
core::result<trade::price_row> price_row_from_ids(const json& saved, const trade::item_table& items,
                                                  const trade::price_row* own) {
    if (!saved.is_object())
        return core::fail(core::errc::invalid,
                          core::tr("save_description.saved_price_row_not_object"));
    auto sells = side_from_ids(saved, "sells", items, own ? &own->sells : nullptr);
    if (!sells)
        return std::unexpected(sells.error());
    auto buys = side_from_ids(saved, "buys", items, own ? &own->buys : nullptr);
    if (!buys)
        return std::unexpected(buys.error());
    return trade::price_row(std::move(*sells), std::move(*buys));
}

} // namespace starspeed::games::common
