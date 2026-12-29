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
#include "studio/core/strings.h"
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
        return refuse(tr("item.value_must_text_values", {name, example}));
    return values[name].get<std::string>();
}

core::result<void> change_picture(data_edit& edit, const project& pack, const held_game& game,
                                  int item, const json& of) {
    const auto page = trade_page_of(pack, game);
    if (!page)
        return std::unexpected(page.error());
    if (!page->there)
        return refuse(tr("item.pack_has_no_trade_page"));
    if (!page->why_not.empty())
        return refuse(tr("item.studio_cannot_change_picture_item", {page->why_not}));
    if (of.is_null()) {
        const auto lent = picture_lent_by(pack, game, item);
        if (!lent)
            return std::unexpected(lent.error());
        if (!page->plain)
            return refuse(tr("item.packs_trade_page_has_no"));
        if (!*lent || !game.data().items->at(item).added_later)
            return refuse(tr("item.has_picture_own_studio_does", {part_name(game, item)}));
        return lend_on_trade_page(edit, *page, game, item, plain_picture);
    }
    if (!of.is_string())
        return refuse(tr("item.value_picture_must_id_name", {game.data().items->at(0).id}));
    const auto picture = item_called(game, of.get<std::string>());
    if (!picture)
        return std::unexpected(picture.error());
    if (*picture == item)
        return refuse(tr("item.say_whose_picture_item_have"));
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
        return refuse(tr("item.value_outline_must_name_outline"));
    const auto name = now.is_null() && !outlines.all.empty()
                          ? core::result<std::string>(outlines.usual)
                          : outline_called(outlines, now.is_null() ? "" : now.get<std::string>());
    if (!name)
        return std::unexpected(name.error());
    const auto plain = shown_plain(pack, game, item);
    if (!plain)
        return std::unexpected(plain.error());
    if (!*plain && !given_plain)
        return refuse(tr("item.has_pictures_own_no_outline", {part_name(game, item)}));
    return write_outline(edit, outlines, item, *name);
}

core::result<void> change_currency(data_edit& edit, const held_game& game, int item,
                                   const json& now) {
    if (!now.is_boolean())
        return refuse(tr("item.value_currency_must_true_false"));
    const auto& items = *game.data().items;
    const auto at = "items/" + std::to_string(item) + "/currency";
    if (now == items.at(item).currency)
        return {};
    if (now == false)
        return edit.remove(items_file, at);
    if (const int other = items.currency_item(); other >= 0)
        return refuse(tr("item.packs_money_pack_can_have", {items.at(other).id}));
    if (items.is_tank(item))
        return refuse(tr("item.what_fuel_tank_holds_cannot"));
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
        return refuse(tr("item.give_least_one_value_values", {listed(known)}));
    for (const auto& [name, now] : values.items()) {
        if (name == "kind")
            return refuse(tr("item.kind_item_cannot_changed_because", {kind_name(game, item)}));
        if (std::ranges::find(known, name) == known.end())
            return refuse(tr("item.item_has_no_value_named", {name, listed(known)}));
    }
    data_edit edit(on);
    json still = json::array();
    std::string name = was.name;
    // (The name first: the line the trade page says of the item may begin with it.)
    if (values.contains("name")) {
        const auto given = text_of_value(values, "name", tr("item.lamp_oil"));
        if (!given)
            return std::unexpected(given.error());
        auto left = change_name(edit, on.pack, game, item, *given);
        if (!left)
            return left;
        still = std::move(*left);
        name = *given;
    }
    if (values.contains("words")) {
        const auto line = text_of_value(values, "words", tr("item.lamp_oil_burned_every_lamp"));
        if (!line)
            return std::unexpected(line.error());
        if (const auto ok = change_line(edit, on.pack, game, item, name, *line); !ok)
            return std::unexpected(ok.error());
        if (!line->starts_with(name))
            edit.say(tr("item.trade_page_shows_no_other", {name}));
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
            return refuse(tr("item.new_game_begins_full_tank", {was.id}));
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
    static const argument item{"item", type::text, true, tr("item.items_id_name")};
    static const argument prices{"prices", type::object, false,
                                 tr("item.what_peoples_charge_sells_pay")};
    all.push_back({"item.list", false, tr("item.everything_game_trades_each_items"), {}, list});
    all.push_back({"item.show", false, tr("item.item_every_place_pack_has"), {item}, show});
    all.push_back({"item.add", true, tr("item.adds_item_end_packs_items"),
                   with_data_arguments(
                       {{"name", type::text, true, tr("item.name_player_reads")},
                        {"kind", type::text, false, tr("item.carried_goods_hold_fitted_part")},
                        {"like", type::text, false, tr("item.item_whose_prices_family_gets")},
                        {"sockets", type::object, false, tr(sockets_help)},
                        {"family", type::text, false, tr("item.family_shown_on_trade_page")},
                        {"words", type::text, false, tr("item.line_packs_trade_page_says")},
                        {"picture", type::text, false, tr("item.item_id_name_whose_picture")},
                        {"outline", type::text, false, tr(outline_help)},
                        prices,
                        {"in_new_game", type::whole, false, tr("item.how_many_new_games_hold")}}),
                   add_an_item});
    all.push_back(
        {"item.set", true, tr("item.changes_item_every_place_once"),
         with_data_arguments(
             {item, {"values", type::object, true, tr("item.values_name_name_words_picture")}}),
         set});
    all.push_back(
        {"item.mentions", false, tr("item.where_packs_files_mention_item"), {item}, item_mentions});
    all.push_back({"item.remove", true, tr("item.removes_item_prices_how_many"),
                   with_data_arguments({item,
                                        {"mentions_checked", type::flag, false,
                                         tr("item.true_person_has_looked_mentions")}}),
                   remove_an_item});
}

} // namespace starspeed::studio
