// The studio's commands for everything a game trades in, all named `item.`: see commands.h. An
// item is an entry of `rules/items.json`: a part of the ship, goods in the hold or what the fuel
// tank holds. What a part does in the ship is changed with the commands named `part.`.

#include "studio/core/data_edit.h"
#include "studio/core/item_edit.h"
#include "studio/core/item_facts.h"
#include "studio/core/json_edit.h"
#include "studio/core/part_facts.h"
#include "studio/core/plain_outlines.h"
#include "studio/core/price_edit.h"
#include "studio/core/trade_page.h"

#include <algorithm>
#include <iterator>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

constexpr const char* const value_names[] = {"name",   "words",    "picture",     "outline",
                                             "family", "currency", "in_new_game", "prices"};

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

result list(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    return game ? items_listed(on.pack, *game) : result(std::unexpected(game.error()));
}

struct about {
    held_game game;
    int item = 0;
};

core::result<about> read_item(studio_session& on, const json& args) {
    auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (const auto why = no_items_of_its_own(*game); !why.empty())
        return refuse(why);
    const auto item = item_called(*game, args["item"].get<std::string>());
    if (!item)
        return std::unexpected(item.error());
    return about{std::move(*game), *item};
}

result show(studio_session& on, const std::string&, const json& args) {
    const auto what = read_item(on, args);
    return what ? item_shown(on.pack, what->game, what->item)
                : result(std::unexpected(what.error()));
}

/// The text that the value `name` must be.
core::result<std::string> text_of_value(const json& values, const char* name,
                                        const std::string& example) {
    if (!values[name].is_string())
        return refuse(std::string("The value ") + name + " must be a text, for example values={\"" +
                      name + "\": \"" + example + "\"}.");
    return values[name].get<std::string>();
}

core::result<void> change_picture(data_edit& edit, const project& pack, const held_game& game,
                                  int item, const json& of) {
    const auto page = trade_page_of(pack, game);
    if (!page)
        return std::unexpected(page.error());
    if (!page->there)
        return refuse("The pack has no trade page of its own (layouts/trade.json), and the game's "
                      "own page shows no pictures of items. Leave picture out.");
    if (!page->why_not.empty())
        return refuse("The studio cannot change the picture of an item, because " + page->why_not);
    if (of.is_null()) {
        const auto lent = picture_lent_by(pack, game, item);
        if (!lent)
            return std::unexpected(lent.error());
        if (!page->plain)
            return refuse("The pack's trade page has no plain picture (items.unpictured in "
                          "layouts/trade.json). Say whose picture the item is to have, by the id "
                          "or name of another item.");
        if (!*lent || !game.data().items->at(item).added_later)
            return refuse(part_name(game, item) +
                          " has a picture of its own, so the studio does not give it the plain "
                          "one. Only an item added without a picture has that. A picture it had "
                          "before a change comes back with undo.");
        return lend_on_trade_page(edit, *page, game, item, plain_picture);
    }
    if (!of.is_string())
        return refuse("The value picture must be the id or name of the item whose picture this "
                      "one is to have, for example values={\"picture\": \"" +
                      game.data().items->at(0).id + "\"}, or null for the plain picture.");
    const auto picture = item_called(game, of.get<std::string>());
    if (!picture)
        return std::unexpected(picture.error());
    if (*picture == item)
        return refuse("Say whose picture the item is to have by the id or name of another item. "
                      "The picture it had before a change comes back with undo.");
    const auto lent = picture_lent_by(pack, game, *picture);
    if (!lent)
        return std::unexpected(lent.error());
    // (The plain one comes in the outline that the other has it in.)
    if (*lent == plain_picture) {
        const auto outlines = plain_outlines_of(game);
        if (const auto ok =
                write_outline(edit, outlines, item, outline_of(outlines, game, *picture));
            !ok)
            return ok;
    }
    return lend_on_trade_page(edit, *page, game, item, *picture);
}

core::result<void> change_outline(data_edit& edit, const project& pack, const held_game& game,
                                  int item, const json& now, bool given_plain) {
    const auto outlines = plain_outlines_of(game);
    if (!now.is_string() && !now.is_null())
        return refuse("The value outline must be the name of an outline of the plain picture, for "
                      "example values={\"outline\": \"round\"}, or null for the usual one.");
    const auto name = now.is_null() && !outlines.all.empty()
                          ? core::result<std::string>(outlines.usual)
                          : outline_called(outlines, now.is_null() ? "" : now.get<std::string>());
    if (!name)
        return std::unexpected(name.error());
    const auto plain = shown_plain(pack, game, item);
    if (!plain)
        return std::unexpected(plain.error());
    if (!*plain && !given_plain)
        return refuse(part_name(game, item) +
                      " has pictures of its own, so no outline of the plain picture is seen. Leave "
                      "outline out.");
    return write_outline(edit, outlines, item, *name);
}

core::result<void> change_currency(data_edit& edit, const held_game& game, int item,
                                   const json& now) {
    if (!now.is_boolean())
        return refuse("The value currency must be true or false. It is true for the item that "
                      "every people buys, which is the game's money.");
    const auto& items = *game.data().items;
    const auto at = "items/" + std::to_string(item) + "/currency";
    if (now == items.at(item).currency)
        return {};
    if (now == false)
        return edit.remove(items_file, at);
    if (const int other = items.currency_item(); other >= 0)
        return refuse("The pack's money is " + items.at(other).id +
                      ", and a pack can have one. Take it away there first, with item.set item=" +
                      items.at(other).id + " values={\"currency\": false}.");
    if (items.is_tank(item))
        return refuse("What the fuel tank holds cannot be the money, because it is never offered. "
                      "Choose goods in the hold or a part.");
    return edit.set(items_file, at, true);
}

result set(studio_session& on, const std::string& command, const json& args) {
    const auto what = read_item(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto& [game, item] = *what;
    const auto& was = game.data().items->at(item);
    const auto& values = args["values"];
    const std::vector<std::string> known(std::begin(value_names), std::end(value_names));
    if (values.empty())
        return refuse("Give at least one value, for example values={\"name\": \"Lamp oil\"}. The "
                      "values of an item are: " +
                      listed(known) + ".");
    for (const auto& [name, now] : values.items()) {
        if (name == "kind")
            return refuse(std::string("The kind of an item cannot be changed, because saved games "
                                      "count it by its kind. This one is ") +
                          kind_name(game, item) +
                          ". Add an item of the other kind with item.add, and remove this one with "
                          "item.remove.");
        if (std::ranges::find(known, name) == known.end())
            return refuse("An item has no value named " + name +
                          ". Its values are: " + listed(known) +
                          ". What a part does in the ship is changed with part.set, and which "
                          "sockets take it with part.sockets.");
    }
    data_edit edit(on);
    json still = json::array();
    std::string name = was.name;
    // (The name first: the line the trade page says of the item may begin with it.)
    if (values.contains("name")) {
        const auto given = text_of_value(values, "name", "Lamp oil");
        if (!given)
            return std::unexpected(given.error());
        auto left = change_name(edit, on.pack, game, item, *given);
        if (!left)
            return left;
        still = std::move(*left);
        name = *given;
    }
    if (values.contains("words")) {
        const auto line = text_of_value(values, "words", "Lamp oil: burned in every lamp.");
        if (!line)
            return std::unexpected(line.error());
        if (const auto ok = change_line(edit, on.pack, game, item, name, *line); !ok)
            return std::unexpected(ok.error());
        if (!line->starts_with(name))
            edit.say("The trade page shows no other name for the item than these words do, so they "
                     "had better start with it, for example \"" +
                     name + ": \".");
        // (The line that had the old name is another now.)
        const auto old_line = trade_line(game, item);
        json others = json::array();
        for (const auto& row : still)
            if (row["file"] != trade_page_file || row["text"] != old_line)
                others.push_back(row);
        still = std::move(others);
    }
    if (values.contains("picture"))
        if (const auto ok = change_picture(edit, on.pack, game, item, values["picture"]); !ok)
            return std::unexpected(ok.error());
    if (values.contains("outline"))
        if (const auto ok =
                change_outline(edit, on.pack, game, item, values["outline"],
                               values.contains("picture") && values["picture"].is_null());
            !ok)
            return std::unexpected(ok.error());
    if (values.contains("family")) {
        const auto family = text_of_value(values, "family", "cargo");
        if (!family)
            return std::unexpected(family.error());
        if (const auto fault = family_fault(*family); !fault.empty())
            return refuse(fault);
        if (const auto ok =
                edit.set(items_file, "items/" + std::to_string(item) + "/family", *family);
            !ok)
            return std::unexpected(ok.error());
    }
    if (values.contains("currency"))
        if (const auto ok = change_currency(edit, game, item, values["currency"]); !ok)
            return std::unexpected(ok.error());
    if (values.contains("in_new_game")) {
        if (game.data().items->is_tank(item))
            return refuse("A new game begins with a full tank, so in_new_game is not for " +
                          was.id +
                          ". How much the tank holds is the value tank of "
                          "rules/numbers.json.");
        if (const auto ok = put_in_new_game(edit, game, was.id, values["in_new_game"]); !ok)
            return std::unexpected(ok.error());
    }
    if (values.contains("prices"))
        if (const auto ok = set_peoples_prices(edit, game, item, was.id, values["prices"]); !ok)
            return std::unexpected(ok.error());
    auto out = edit.finish(command, args, game, [&](data_edit& to, const held_game&) {
        tell_what_still_says(to, still);
    });
    if (!out)
        return out;
    (*out)["still_say"] = std::move(still);
    if (args.value("preview", false))
        return out;
    const auto after = read_game(on.pack);
    if (!after)
        return std::unexpected(after.error());
    const auto left = left_to_do(on.pack, *after, item);
    if (!left)
        return std::unexpected(left.error());
    (*out)["left"] = *left;
    return out;
}

} // namespace

void add_item_commands(std::vector<command>& all) {
    static const argument item{"item", type::text, true, "the item's id, or its name"};
    static const argument prices{
        "prices", type::object, false,
        "what peoples charge (sells) and pay (buys) for it, for example "
        "{\"traders\": {\"sells\": 3, \"buys\": 2}}; a people left out is as it was"};
    all.push_back({"item.list",
                   false,
                   "everything the game trades in: each item's id, name, kind and family, and how "
                   "many things are still to be done for it",
                   {},
                   list});
    all.push_back({"item.show",
                   false,
                   "an item in every place the pack has it: its words and picture on the trade "
                   "page, its prices, how many a new game has, and what is still to be done",
                   {item},
                   show});
    all.push_back(
        {"item.add", true,
         "adds an item at the end of the pack's items in every place at once, and says what is "
         "left to do, as a picture of its own",
         with_data_arguments(
             {{"name", type::text, true, "the name the player reads"},
              {"kind", type::text, false,
               "carried (goods in the hold), fitted (a part of the ship) or tank (what the fuel "
               "tank holds); left out, that of the item like= names"},
              {"like", type::text, false,
               "an item whose prices and family it gets too, and a part's sockets"},
              {"sockets", type::object, false, sockets_help},
              {"family", type::text, false,
               "the family it is shown in on the trade page; left out, that of the item like= "
               "names, or of the first item of its kind"},
              {"words", type::text, false,
               "the line the pack's trade page says of it; needed where the page has such lines"},
              {"picture", type::text, false,
               "the item, by its id or name, whose picture it has on the pack's trade page; left "
               "out, the plain picture where the page has one, or that of the item like= names"},
              {"outline", type::text, false, outline_help},
              prices,
              {"in_new_game", type::whole, false, "how many a new game's hold has"}}),
         add_an_item});
    all.push_back(
        {"item.set", true,
         "changes an item in every place at once: its name, its words and picture on the trade "
         "page, its family, whether it is the money, how many a new game has, and its prices",
         with_data_arguments(
             {item,
              {"values", type::object, true,
               "the values by name: name, words, picture (another item's id, or null for the plain "
               "picture), outline (of the plain picture; null for the usual one), family, "
               "currency, in_new_game and prices, for example {\"words\": \"Lamp oil: burned in "
               "every "
               "lamp.\", \"prices\": {\"traders\": {\"sells\": 3}}}"}}),
         set});
    all.push_back({"item.mentions",
                   false,
                   "where the pack's files mention an item, by file and line, and whether it can "
                   "be removed",
                   {item},
                   item_mentions});
    all.push_back(
        {"item.remove", true,
         "removes an item with its prices, how many a new game has, and what the trade page and "
         "the engine room have for it. It is refused while anything else in the pack mentions it. "
         "Games saved before no longer load",
         with_data_arguments(
             {item,
              {"mentions_checked", type::flag, false,
               "true: a person has looked at the mentions (item.mentions lists them), and none "
               "means this item. Ask the person whose pack it is before giving it"}}),
         remove_an_item});
}

} // namespace starspeed::studio
