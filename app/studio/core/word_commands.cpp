// The studio's commands for the words the player reads, all named `words.`: see commands.h.

#include "studio/core/data_edit.h"
#include "studio/core/game_words.h"
#include "studio/core/hold_slots.h"
#include "studio/core/json_edit.h"
#include "studio/core/ownership.h"
#include "studio/core/part_facts.h"
#include "studio/core/talk.h"
#include "studio/core/trade_page.h"

#include <algorithm>
#include <optional>
#include <set>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

constexpr long long usual_most = 100, highest_most = 5000;

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

bool is_talk(const word_at& place) {
    return place.file.starts_with("words/") &&
           (place.at.starts_with("labels/") ||
            (place.at.starts_with("nodes/") && place.at.ends_with("/prose")));
}

bool is_system_name(const word_at& place) {
    return place.file.starts_with("clusters/") && place.at.ends_with("/name");
}

bool is_item_name(const word_at& place) {
    return place.file == "rules/items.json" && place.at.ends_with("/name");
}

/// The trade page's line about an item.
bool is_trade_line(const word_at& place) {
    return place.file == trade_page_file && place.at.starts_with("words/about/");
}

/// The member of the row that says what kind of words they are, where there is one.
const word_member* member_that(const game_word& one, bool (*is)(const word_at&)) {
    const auto found =
        std::ranges::find_if(one.at, [&](const word_member& each) { return is(each.place); });
    return found == one.at.end() ? nullptr : &*found;
}

json row_of(const game_word& one) {
    const auto& main = one.at.front();
    json out{{"place", told_place(main.place)}, {"words", one.words}, {"shows", one.shows}};
    out["fits"] = one.captions ? json(true) : one.fit ? json(one.fit->fits) : json(nullptr);
    out["room"] = room_words(one);
    json copies = json::array();
    for (std::size_t i = 1; i < one.at.size(); ++i) {
        json copy{{"place", told_place(one.at[i].place)}};
        if (one.at[i].words != one.words)
            copy["words"] = one.at[i].words;
        if (!one.at[i].made_by.empty())
            copy["made_by"] = one.at[i].made_by;
        copies.push_back(std::move(copy));
    }
    if (!copies.empty())
        out["copies"] = std::move(copies);
    if (!one.alike())
        out["copies_differ"] = true;
    if (!one.days.empty()) {
        json days = json::array();
        for (const auto& day : one.days) {
            json made{{"day", day.day}};
            if (!day.system.empty())
                made["system"] = day.system;
            if (day.agrees) {
                made["value"] = day.field;
                made["is_now"] = day.now;
                made["agrees"] = *day.agrees;
            }
            days.push_back(std::move(made));
        }
        out["days"] = std::move(days);
    }
    out["can_change"] = one.why_not.empty();
    if (!one.why_not.empty())
        out["why"] = one.why_not;
    if (!one.also.empty()) {
        json also = json::array();
        for (const auto& place : one.also)
            also.push_back(told_place(place));
        out["also_at"] = std::move(also);
    }
    return out;
}

result find(studio_session& on, const std::string&, const json& args) {
    const auto most = args.value("most", json(usual_most));
    if (!whole_from(most, 1, highest_most))
        return refuse("The value of most must be a whole number from 1 to " +
                      std::to_string(highest_most) + ", for example most=200.");
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto all = words_of(on.pack, *game);
    if (!all)
        return std::unexpected(all.error());
    const auto wanted = in_small_letters(args.value("text", std::string()));
    const auto place = args.value("place", std::string());
    json rows = json::array();
    std::size_t found = 0;
    for (const auto& one : *all) {
        if (!one.matches(wanted) || std::ranges::none_of(one.at, [&](const word_member& each) {
                return told_place(each.place).starts_with(place);
            }))
            continue;
        if ((args.value("too_long", false) && (!one.fit || one.fit->fits)) ||
            (args.value("days", false) && one.days.empty()) ||
            (args.value("wrong_days", false) &&
             std::ranges::none_of(
                 one.days, [](const said_day& day) { return !day.agrees.value_or(true); })) ||
            (args.value("copies_differ", false) && one.alike()))
            continue;
        if (++found <= static_cast<std::size_t>(most.get<long long>()))
            rows.push_back(row_of(one));
    }
    json out{{"found", found}, {"of", all->size()}};
    json says = json::array();
    if (rows.size() < found)
        says.push_back(
            "Only the first " + std::to_string(rows.size()) + " of " + std::to_string(found) +
            " are listed. Give text=... to look for fewer, or most=" +
            std::to_string(std::min<std::size_t>(found, highest_most)) + " to list more.");
    if (found == 0)
        says.push_back("Nothing was found among the " + std::to_string(all->size()) +
                       " words of the pack. Capital letters do not count, and text=... is looked "
                       "for in the words, in where they are shown and in their places.");
    if (!args.value("days", false) || found > 0)
        for (auto& line : days_wrong(*all, {}))
            says.push_back(std::move(line));
    out["words"] = std::move(rows);
    out["says"] = std::move(says);
    return out;
}

/// Runs the command that renames a system or an item in place of `words.set`.
result renamed_by(studio_session& on, const std::string& name, json given, const json& args) {
    for (const char* const key : {"preview", "breaks_saves"})
        if (args.contains(key))
            given[key] = args[key];
    auto out = run_command(on, name, given);
    if (out)
        out->emplace("done_by", name);
    return out;
}

result set(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto all = words_of(on.pack, *game);
    if (!all)
        return std::unexpected(all.error());
    const auto place = args["place"].get<std::string>(), text = args["text"].get<std::string>();
    const auto* const one = word_called(*all, on.pack, place);
    if (!one)
        return core::fail(core::errc::not_found,
                          "The pack has no words at " + place +
                              ". A place is a file, # and where the words are in it, for example "
                              "place=" +
                              (all->empty()
                                   ? std::string("menus.json#pages/main_menu/choices/0/label")
                                   : told_place(all->front().at.front().place)) +
                              ". The command words.find text=... lists places.");
    if (!one->why_not.empty())
        return refuse(one->why_not + " Nothing was written.");
    const auto* const talk = member_that(*one, is_talk);
    if (const auto fault = words_fault(one->words, text, talk != nullptr))
        return refuse(*fault +
                      (fault->ends_with('"') ? ". Nothing was written." : " Nothing was written."));
    if (const auto* const system = member_that(*one, is_system_name)) {
        const auto parts = place_parts(system->place.at);
        const auto cluster = std::stoi(system->place.file.substr(9));
        return renamed_by(on, "system.rename",
                          {{"system", system->words}, {"cluster", cluster}, {"name", text}}, args);
    }
    if (const auto* const item = member_that(*one, is_item_name)) {
        const auto number = std::stoi(place_parts(item->place.at)[1]);
        const auto& id = game->data().items->at(number).id;
        if (const auto part = part_called(*game, id); part && *part == number)
            return renamed_by(on, "part.rename", {{"part", id}, {"name", text}}, args);
        return renamed_by(on, "item.set", {{"item", id}, {"values", {{"name", text}}}}, args);
    }

    data_edit edit(on);
    for (const auto& member : one->at) {
        // (What a tool writes is brought up to date with the rest of the change.)
        if (!member.made_by.empty())
            continue;
        const auto& [file, at] = member.place;
        if (const auto held = on.pack.read(file);
            held && *held && file.starts_with("encounters/") &&
            owner_of_encounter(**held) == script_owner::studio) {
            auto doc = parse_json(**held);
            if (!doc)
                return refuse("The studio cannot read " + file + ".");
            doc->erase(std::string(encounter_owner_key));
            const json was = (*doc)["notice"];
            (*doc)["notice"] = text;
            if (const auto ok = edit.text(file); !ok)
                return std::unexpected(ok.error());
            if (was != text)
                edit.put(file, owned_encounter(*doc), at, was, text);
            continue;
        }
        if (is_talk(member.place)) {
            const auto held = edit.text(file);
            if (!held)
                return std::unexpected(held.error());
            if (member.words == text)
                continue;
            const auto index = static_cast<std::size_t>(std::stoul(place_parts(at)[1]));
            auto made = at.starts_with("labels/") ? talk::with_reply(*held, index, text)
                                                  : talk::with_said(*held, index, text);
            if (!made)
                return std::unexpected(made.error());
            edit.put(file, std::move(*made), at, member.words, text);
            continue;
        }
        if (member.words != one->words)
            edit.say(told_place(member.place) + " said \"" + member.words +
                     "\" until now, though it is a copy of the same words. It says the new words "
                     "too.");
        if (const auto ok = edit.set(file, at, text); !ok)
            return std::unexpected(ok.error());
    }
    // (The engine room says of what is in the hold what the trade page says of it, in its own way.)
    if (const auto* const line = member_that(*one, is_trade_line)) {
        const auto number = std::stoi(place_parts(line->place.at)[2]);
        if (static_cast<std::size_t>(number) < game->data().items->size()) {
            const auto& about = game->data().items->at(number);
            const auto slots = hold_slots_of(on.pack, *game, about.id);
            if (!slots)
                return std::unexpected(slots.error());
            if (slots->entry && slots->tool.empty())
                if (const auto ok = change_hold_slot(edit, *slots->entry, about.name, line->words,
                                                     about.name, text);
                    !ok)
                    return std::unexpected(ok.error());
            if (about.kind == games::trade::item_kind::fitted) {
                const auto column = part_column_of(on.pack, *game, number);
                if (!column)
                    return std::unexpected(column.error());
                if (column->plain() && column->tool.empty())
                    if (const auto ok = change_part_column(edit, *column, about.name, line->words,
                                                           about.name, text);
                        !ok)
                        return std::unexpected(ok.error());
            }
        }
    }
    std::optional<game_word> now;
    auto out = edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        const auto changed = words_of(on.pack, after);
        const auto* const found = changed ? word_called(*changed, on.pack, place) : nullptr;
        if (!found)
            return;
        now = *found;
        if (now->fit && !now->fit->fits)
            to.say(room_words(*now) + " Give shorter words, or look at them in the game.");
        for (const auto& line : days_wrong({*now}, {}))
            to.say(line);
        if (!one->also.empty()) {
            std::vector<std::string> places;
            for (const auto& other : one->also)
                places.push_back(told_place(other));
            to.say("The old words are also at " + listed(places) +
                   ". They were not changed, because the pack does not say that they are the same "
                   "words.");
        }
    });
    if (out && now)
        out->emplace("now", row_of(*now));
    return out;
}

} // namespace

void add_word_commands(std::vector<command>& all) {
    all.push_back(
        {"words.find",
         false,
         "Lists the words the player reads, from every file of the pack: where the game shows "
         "them, whether they fit there, the places that have the same words a second time, and "
         "the days they say. Without arguments, the first 100 of all.",
         {{"text", type::text, false,
           "what to look for in the words, in where they are shown and in their places (capital "
           "letters do not count)"},
          {"place", type::text, false,
           "only words whose place begins so, for example content/fight_words.json"},
          {"too_long", type::flag, false, "true: only words that do not fit where they are shown"},
          {"days", type::flag, false, "true: only words that say a day or a number of days"},
          {"wrong_days", type::flag, false,
           "true: only words that say a day of a star system which the system does not have"},
          {"copies_differ", type::flag, false,
           "true: only words whose two copies do not say the same"},
          {"most", type::whole, false, "the most to list, from 1 to 5000 (100 where not given)"}},
         find});
    all.push_back({"words.set", true,
                   "Changes words the player reads, at every place that has them as a copy. The "
                   "name of a star system, a part or another item is changed by system.rename, "
                   "part.rename or item.set, which this command runs.",
                   with_data_arguments({{"place", type::text, true,
                                         "where the words are, as words.find tells it, for example "
                                         "content/fight_words.json#fleet_gone"},
                                        {"text", type::text, true, "the new words, on one line"}}),
                   set});
}

} // namespace starspeed::studio
