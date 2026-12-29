// The studio's commands for prices, all named `price.`: see commands.h. A people keeps one list of
// prices (`species` of prices.json), a conversation may open a table of its own
// (talk_prices.json), and a single system may change the prices of whoever trades there (`systems`
// of prices.json).

#include "games/common/trade/trade.h"
#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/price_edit.h"
#include "studio/core/strings.h"
#include "studio/core/system_file.h"
#include "studio/core/trade_page.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

namespace trade = games::trade;

constexpr const char* prices_file = "prices.json";
constexpr const char* tables_file = "talk_prices.json";
constexpr std::array<const char*, 2> side_names{"sells", "buys"};

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

int price_at(const trade::price_row& row, bool sells, int item) {
    return (sells ? row.sells : row.buys).at(static_cast<std::size_t>(item));
}

/// The prices the people `species` has at `system`: its own, with what the system changes.
std::optional<trade::price_row> row_at(const held_game& game, const std::string& people,
                                       const std::string& system) {
    const auto found = game.data().prices.find(people);
    if (found == game.data().prices.end())
        return std::nullopt;
    const auto change = game.data().system_prices.find(trade::system_key(system));
    return change == game.data().system_prices.end()
               ? found->second
               : trade::at_system(found->second, change->second);
}

/// The systems a people holds in a new game.
std::vector<content::star_system> held_by(const held_game& game, int people) {
    std::vector<content::star_system> out;
    for (const auto& one : systems_of(game))
        if (one.in(game).species == people && !one.in(game).retired)
            out.push_back(one.in(game));
    return out;
}

std::vector<std::string> names_of(const std::vector<content::star_system>& systems) {
    std::vector<std::string> out;
    for (const auto& one : systems)
        out.push_back(one.name);
    return out;
}

json shown(int price) {
    return price == 0 ? json(nullptr) : json(price);
}

/// The items of a row that are traded, each with what is charged and paid.
json lines_of(const held_game& game, const trade::price_row& row) {
    json out = json::array();
    for (int i = 0; i < static_cast<int>(game.data().items->size()); ++i) {
        const int sells = price_at(row, true, i), buys = price_at(row, false, i);
        if (sells == 0 && buys == 0)
            continue;
        out.push_back({{"item", game.data().items->at(i).id},
                       {"sells", shown(sells)},
                       {"buys", shown(buys)}});
    }
    return out;
}

json show_people(const held_game& game, int number) {
    const auto name = game.species_name(number);
    json out{{"people", name},
             {"called", people_words(game, number)},
             {"file", prices_file},
             {"hold_at", names_of(held_by(game, number))}};
    tell_source(out, game, prices_file);
    const auto row = game.data().prices.find(name);
    out["prices"] = row == game.data().prices.end() ? json::array() : lines_of(game, row->second);
    json changed = json::array();
    for (const auto& system : held_by(game, number))
        if (game.data().system_prices.contains(trade::system_key(system.key())))
            changed.push_back(system.name);
    out["changed_at"] = changed;
    return out;
}

json show_system(const held_game& game, const system_place& place, int people) {
    const auto& system = place.in(game);
    const auto name = game.species_name(people);
    json out{{"system", system.name},
             {"people", name},
             {"called", people_words(game, people)},
             {"file", prices_file}};
    tell_source(out, game, prices_file);
    json lines = json::array();
    const auto here = row_at(game, name, system.key());
    const auto change = game.data().system_prices.find(trade::system_key(system.key()));
    if (here) {
        const auto& own = game.data().prices.at(name);
        for (int i = 0; i < static_cast<int>(game.data().items->size()); ++i) {
            json line{{"item", game.data().items->at(i).id}};
            bool any = false;
            for (const bool sells : {true, false}) {
                const int was = price_at(own, sells, i), is = price_at(*here, sells, i);
                json side{{"people", shown(was)}, {"here", shown(is)}};
                if (change != game.data().system_prices.end()) {
                    const auto& given = sells ? change->second.sells : change->second.buys;
                    if (const auto by = given.change.find(i); by != given.change.end())
                        side["change"] = by->second, any = true;
                    if (const auto to = given.price.find(i); to != given.price.end())
                        side["price"] = to->second, any = true;
                }
                any = any || was != 0 || is != 0;
                line[sells ? "sells" : "buys"] = std::move(side);
            }
            if (any)
                lines.push_back(std::move(line));
        }
    }
    out["prices"] = std::move(lines);
    return out;
}

result show(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    std::optional<int> people;
    if (args.contains("people")) {
        const auto found = people_called(*game, args["people"]);
        if (!found)
            return std::unexpected(found.error());
        people = *found;
    }
    if (args.contains("table")) {
        const auto name = args["table"].get<std::string>();
        const auto found = game->data().talk_prices.find(name);
        if (found == game->data().talk_prices.end()) {
            std::vector<std::string> known;
            for (const auto& [table, row] : game->data().talk_prices)
                known.push_back(table);
            return core::fail(core::errc::not_found,
                              known.empty()
                                  ? tr("price.pack_has_no_tables_prices")
                                  : tr("price.pack_has_no_table_named", {name, listed(known)}));
        }
        json out{{"table", name},
                 {"file", tables_file},
                 {"one_table", game->data().one_table_offers.contains(name)},
                 {"prices", lines_of(*game, found->second)}};
        tell_source(out, *game, tables_file);
        return out;
    }
    if (args.contains("system")) {
        const auto place = system_asked(*game, args);
        if (!place)
            return std::unexpected(place.error());
        return show_system(*game, *place, people.value_or(place->in(*game).species));
    }
    if (people)
        return show_people(*game, *people);
    json all = json::array();
    for (const auto& one : game->data().species_list)
        if (game->data().prices.contains(one.name))
            all.push_back(show_people(*game, one.number));
    json tables = json::array();
    for (const auto& [table, row] : game->data().talk_prices)
        tables.push_back(table);
    return json{{"peoples", all}, {"tables", tables}};
}

/// The most that is gained by buying one of an item at one system and selling it at another.
struct resale {
    int gain = 0;
    std::string from, to;
    int paid = 0, got = 0;
};

resale best_resale(const held_game& game, int item) {
    resale best;
    const auto places = systems_of(game);
    for (const auto& a : places)
        for (const auto& b : places) {
            const auto &from = a.in(game), &to = b.in(game);
            if (from.retired || to.retired)
                continue;
            const auto bought = row_at(game, game.species_name(from.species), from.key());
            const auto sold = row_at(game, game.species_name(to.species), to.key());
            if (!bought || !sold)
                continue;
            const int paid = price_at(*bought, true, item), got = price_at(*sold, false, item);
            if (paid != 0 && got - paid > best.gain)
                best = {got - paid, from.name, to.name, paid, got};
        }
    return best;
}

/// Says where an item can now be bought for less than it is sold for, where that is more so than
/// before.
void say_resale(data_edit& edit, const held_game& before, const held_game& after, int item) {
    const auto was = best_resale(before, item), now = best_resale(after, item);
    if (now.gain <= was.gain)
        return;
    edit.say(tr("price.one_bought_now_sells_gain",
                {after.data().items->at(item).id, now.from, std::to_string(now.paid), now.to,
                 std::to_string(now.got), std::to_string(now.gain)}));
}

/// A whole number from `least` to `most`, or null; a text such as "+2" is taken as the number.
core::result<std::optional<int>> number_of(const json& given, const std::string& name, int least,
                                           int most, const std::string& null_words) {
    json value = given;
    if (value.is_string() && value.get<std::string>().starts_with('+'))
        value = json::parse(value.get<std::string>().substr(1), nullptr, false);
    if (value.is_null())
        return std::optional<int>();
    if (!whole_from(value, least, most))
        return refuse(tr("price.value_must_whole_number_from",
                         {name, std::to_string(least), std::to_string(most), null_words}));
    return std::optional(value.get<int>());
}

result set(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (args.contains("people") == args.contains("table"))
        return refuse(
            tr("price.give_people_whose_prices_change",
               {(game->data().species_list.empty() ? tr("price.traders")
                                                   : game->data().species_list.front().name),
                game->data().items->at(0).id}));
    if (!args.contains("sells") && !args.contains("buys"))
        return refuse(tr("price.give_sells_what_player_charged"));
    const auto item = item_called(*game, args["item"].get<std::string>());
    if (!item)
        return std::unexpected(item.error());
    const auto& id = game->data().items->at(*item).id;
    data_edit edit(on);
    std::string file = prices_file, row;
    int people = 0;
    if (args.contains("table")) {
        const auto name = args["table"].get<std::string>();
        file = tables_file;
        row = "tables/" + place_part(name);
        if (from_program(*game, file))
            return refuse(copy_it_first(*game, file));
        if (!edit.value(file, row).is_object())
            return core::fail(core::errc::not_found,
                              tr("price.packs_talk_prices_json_has", {name}));
    } else {
        const auto found = people_called(*game, args["people"]);
        if (!found)
            return std::unexpected(found.error());
        if (*found < 2)
            return refuse(tr("price.prices_belong_people_game_not"));
        people = *found;
        row = "species/" + game->species_name(people);
    }
    if (from_program(*game, file))
        return refuse(copy_it_first(*game, file));
    if (!edit.text(file))
        return refuse(tr("price.pack_has_no_there_no", {file}));
    std::map<std::string, int> prices;
    for (const char* const side : side_names)
        if (args.contains(side)) {
            const auto price =
                number_of(args[side], side, 0, trade::largest_price, tr("price.stops_trade"));
            if (!price)
                return std::unexpected(price.error());
            prices[side] = price->value_or(0);
        }
    if (const auto ok = put_prices(edit, file, row, *item, id, prices, people != 0); !ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        if (people == 0)
            return;
        const auto held = held_by(after, people);
        if (held.empty())
            to.say(tr("price.hold_no_system_these_prices", {people_words(after, people)}));
        else
            to.say(tr("price.these_prices_hold_every_system",
                      {people_words(after, people), listed(names_of(held))}));
        for (const auto& system : held) {
            const auto found = after.data().system_prices.find(trade::system_key(system.key()));
            if (found == after.data().system_prices.end())
                continue;
            for (const auto* const side : {&found->second.sells, &found->second.buys})
                if (side->change.contains(*item) || side->price.contains(*item))
                    to.say(tr("price.has_price_own_which_may", {system.name, id}));
        }
        say_resale(to, *game, after, *item);
    });
}

result adjust(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto place = system_asked(*game, args);
    if (!place)
        return std::unexpected(place.error());
    const auto item = item_called(*game, args["item"].get<std::string>());
    if (!item)
        return std::unexpected(item.error());
    if (!args.contains("sells") && !args.contains("buys"))
        return refuse(tr("price.give_sells_what_player_charged_buys"));
    const auto& name = place->in(*game).name;
    const auto& in_files = place->in(*game).key();
    const auto& id = game->data().items->at(*item).id;
    const bool outright = args.value("outright", false);
    data_edit edit(on);
    if (from_program(*game, prices_file))
        return refuse(copy_it_first(*game, prices_file));
    if (!edit.text(prices_file))
        return refuse(tr("price.pack_has_no_prices_json"));
    // (The system as the file spells it, where it is there already.)
    std::string row = "systems/" + place_part(in_files);
    if (const auto systems = edit.value(prices_file, "systems"); systems.is_object())
        for (const auto& [key, given] : systems.items())
            if (trade::system_key(key) == trade::system_key(in_files))
                row = "systems/" + place_part(key);
    for (const char* const side : side_names) {
        if (!args.contains(side))
            continue;
        const auto by = number_of(args[side], side, outright ? 0 : -trade::largest_price,
                                  trade::largest_price, tr("price.leaves_item_peoples_price"));
        if (!by)
            return std::unexpected(by.error());
        const auto tail = std::string("/") + side + "/" + id;
        const std::string kind = outright ? "/price" : "/change";
        // (One item has a change or a price, not both; a change by nothing is none.)
        const bool none = !by->has_value() || (!outright && **by == 0);
        auto ok = none ? core::result<void>{} : edit.set(prices_file, row + kind + tail, **by);
        if (ok)
            ok = edit.remove(prices_file, row + (outright ? "/change" : "/price") + tail, true);
        if (ok && none)
            ok = edit.remove(prices_file, row + kind + tail, true);
        if (!ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        const int holder = place->in(after).species;
        const auto people = after.species_name(holder);
        const auto called = people_words(after, holder);
        const auto here = row_at(after, people, in_files);
        // (The file gives a system's prices by what files call it, whichever cluster has it.)
        for (const int other : clusters_with_another(after, *place))
            to.say(tr("price.cluster_has_system_called_too", {std::to_string(other), in_files}));
        if (!here) {
            to.say(tr("price.nobody_trades_change_does_nothing", {name}));
            return;
        }
        for (const bool sells : {true, false}) {
            const char* const side = sells ? "sells" : "buys";
            if (!args.contains(side))
                continue;
            const int own = price_at(after.data().prices.at(people), sells, *item);
            const int is = price_at(*here, sells, *item);
            const std::string verb = sells ? "charge " : "pay ";
            to.say(tr(
                "price.at_the",
                {name, called,
                 (is == 0
                      ? std::string(sells ? tr("price.do_not_sell") : tr("price.do_not_buy")) + id
                      : tr("price.now", {verb, std::to_string(is), id})),
                 (own == 0 ? tr("price.elsewhere_they_do_not_trade")
                           : tr("price.elsewhere_they", {verb, std::to_string(own)}))}));
            const auto found = after.data().system_prices.find(trade::system_key(in_files));
            if (found == after.data().system_prices.end())
                continue;
            const auto& given = sells ? found->second.sells : found->second.buys;
            const auto by = given.change.find(*item);
            if (by == given.change.end())
                continue;
            if (own == 0)
                to.say(tr("price.change_does_nothing_because_have",
                          {called, (sells ? tr("price.do_not_sell") : tr("price.do_not_buy")), id,
                           name}));
            else if (is != own + by->second)
                to.say(tr("price.price_held_because_price_from",
                          {std::to_string(is), std::to_string(trade::largest_price)}));
        }
        say_resale(to, *game, after, *item);
    });
}

} // namespace

core::result<void> put_prices(data_edit& edit, const std::string& file, const std::string& row,
                              int item, const std::string& id,
                              const std::map<std::string, int>& prices, bool make_row) {
    // (A people that traded nothing gets a list with both sides, as the game asks for: but only
    // for a price, not to stop a trade there is none of.)
    const bool none = std::ranges::all_of(prices, [](const auto& one) { return one.second == 0; });
    if (make_row && !none && edit.value(file, row).is_null())
        if (auto ok = edit.set(file, row, {{"sells", json::object()}, {"buys", json::object()}});
            !ok)
            return ok;
    for (const auto& [side, price] : prices) {
        const auto list = edit.value(file, row + "/" + side);
        core::result<void> ok;
        if (list.is_array())
            ok = edit.set(file, row + "/" + side + "/" + std::to_string(item), price);
        else if (price == 0)
            ok = edit.remove(file, row + "/" + side + "/" + id);
        else
            ok = edit.set(file, row + "/" + side + "/" + id, price);
        if (!ok)
            return ok;
    }
    return {};
}

core::result<void> set_peoples_prices(data_edit& edit, const held_game& game, int item,
                                      const std::string& id, const json& peoples) {
    const std::string example =
        tr("price.prices_sells_3_buys_2",
           {(game.data().species_list.empty() ? tr("price.traders")
                                              : game.data().species_list.front().name)});
    if (!peoples.is_object())
        return refuse(tr("price.prices_must_given_people", {example}));
    if (peoples.empty())
        return {};
    if (from_program(game, prices_file))
        return refuse(copy_it_first(game, prices_file));
    if (!edit.text(prices_file))
        return refuse(tr("price.pack_has_no_prices_json_there"));
    for (const auto& [name, sides] : peoples.items()) {
        const auto people = people_called(game, name);
        if (!people)
            return std::unexpected(people.error());
        if (*people < 2)
            return refuse(tr("price.prices_belong_people_game_not"));
        if (!sides.is_object() || sides.empty())
            return refuse(tr("price.prices_must_have_sells_buys", {name, example}));
        std::map<std::string, int> prices;
        for (const auto& [side, given] : sides.items()) {
            if (std::ranges::find(side_names, std::string_view(side)) == side_names.end())
                return refuse(tr("price.price_sells_buys_not", {side, example}));
            const auto price =
                number_of(given, side, 0, trade::largest_price, tr("price.stops_trade"));
            if (!price)
                return std::unexpected(price.error());
            prices[side] = price->value_or(0);
        }
        if (const auto ok = put_prices(edit, prices_file, "species/" + game.species_name(*people),
                                       item, id, prices, true);
            !ok)
            return ok;
    }
    return {};
}

void add_price_commands(std::vector<command>& all) {
    static const argument item{"item", type::text, true, tr("price.items_id_fuel")};
    static const argument cluster{"cluster", type::whole, false,
                                  tr("price.cluster_system_needed_only_where")};
    all.push_back({"price.show",
                   false,
                   tr("price.prices_peoples_those_system_peoples"),
                   {{"people", type::text, false, tr("price.whose_prices")},
                    {"system", type::text, false, tr("price.prices_system")},
                    cluster,
                    {"table", type::text, false, tr("price.table_talk_prices_json")}},
                   show});
    all.push_back(
        {"price.set", true, tr("price.sets_what_people_charges_pays"),
         with_data_arguments({{"people", type::text, false, tr("price.whose_price")},
                              {"table", type::text, false, tr("price.conversations_table_prices")},
                              item,
                              {"sells", type::any, false, tr("price.what_player_charged_from_1")},
                              {"buys", type::any, false, tr("price.what_player_paid_from_1")}}),
         set});
    all.push_back(
        {"price.adjust", true, tr("price.sets_how_prices_item_one"),
         with_data_arguments(
             {{"system", type::text, true, tr("price.systems_name")},
              cluster,
              item,
              {"sells", type::any, false, tr("price.what_added_what_player_charged")},
              {"buys", type::any, false, tr("price.same_what_player_paid_there")},
              {"outright", type::flag, false, tr("price.true_sells_buys_prices_themselves")}}),
         adjust});
}

} // namespace starspeed::studio
