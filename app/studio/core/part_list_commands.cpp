// The studio's commands that add, rename and remove the parts of a ship, all named `part.`: see
// commands.h. A part is an entry of `rules/items.json`, and its number is its place there.

#include "studio/core/data_edit.h"
#include "studio/core/file_words.h"
#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"
#include "studio/core/pack_lists.h"
#include "studio/core/part_facts.h"
#include "studio/core/resources.h"
#include "studio/core/trade_page.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

constexpr const char* engine_room_file = "layouts/engine_room.json";
constexpr const char* shown_words_file = "words/screens.json";
constexpr const char* const price_files[] = {"prices.json", "talk_prices.json"};

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

core::result<held_game> read_pack_with_parts(studio_session& on) {
    auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (const auto why = no_parts_of_its_own(*game); !why.empty())
        return refuse(why);
    return game;
}

struct about {
    held_game game;
    int item = 0;
};

core::result<about> read_part(studio_session& on, const json& args) {
    auto game = read_pack_with_parts(on);
    if (!game)
        return std::unexpected(game.error());
    const auto item = part_called(*game, args["part"].get<std::string>());
    if (!item)
        return std::unexpected(item.error());
    return about{std::move(*game), *item};
}

/// Why `name` cannot be what the item `but` (-1: a new one) is shown by.
std::optional<std::string> name_fault(const held_game& game, const std::string& name, int but) {
    if (name.empty() || name.size() > 64 || name.front() == ' ' || name.back() == ' ' ||
        std::ranges::any_of(name, [](char c) { return static_cast<unsigned char>(c) < 0x20; }))
        return "The name must be one line of at most 64 bytes without spaces at its ends, for "
               "example name=\"Deep coil\". An English letter takes one byte, and a letter of "
               "another alphabet takes two or more.";
    const auto wanted = in_small_letters(name);
    const auto& items = game.data().items->items();
    for (std::size_t i = 0; i < items.size(); ++i)
        if (static_cast<int>(i) != but && in_small_letters(items[i].name) == wanted)
            return "The pack has an item called " + items[i].name +
                   " already. Capital letters do not count. Give another name.";
    return std::nullopt;
}

/// Every key and text of the JSON `doc`.
void words_in(const json& doc, std::set<std::string>& to) {
    if (doc.is_string())
        to.insert(doc.get<std::string>());
    if (!doc.is_structured())
        return;
    for (const auto& [key, held] : doc.items()) {
        if (doc.is_object())
            to.insert(key);
        words_in(held, to);
    }
}

/// The words of a script: its names, and those in its texts.
void words_in_script(std::string_view text, std::set<std::string>& to) {
    const auto of_a_word = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '_';
    };
    for (std::size_t at = 0; at < text.size();) {
        const auto from = at;
        while (at < text.size() && of_a_word(text[at]))
            ++at;
        if (at == from)
            ++at;
        else
            to.insert(std::string(text.substr(from, at - from)));
    }
}

/// `name` as an id may be: small letters, digits and `_`, and a letter first. It is none of the
/// words that the pack's files have already as a key, a whole text or a word of a script: a bay's
/// name or `trade` would be told apart from the part by its place alone, and a former id of an item
/// stays that item's.
core::result<std::string> plain_id(const project& pack, const held_game& game,
                                   const std::string& name) {
    std::string made;
    for (const char c : in_small_letters(name))
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9' && !made.empty()))
            made += c;
        else if (!made.empty() && made.back() != '_')
            made += '_';
    made.resize(std::min<std::size_t>(made.size(), 28));
    while (!made.empty() && made.back() == '_')
        made.pop_back();
    if (made.empty())
        made = "part";
    // (The keys of the ship's file, which this pack's may leave out.)
    std::set<std::string> taken{"above",        "above_count", "bay",
                                "bays",         "cooled",      "craft",
                                "drive",        "fighter",     "fitted",
                                "gauges",       "gun_rate",    "heavy",
                                "hit_table",    "hull",        "lights",
                                "low",          "mind",        "name",
                                "navigator",    "new_ship",    "numbers",
                                "part",         "percent",     "plating",
                                "practice",     "refit",       "refit_saved_ships",
                                "repeat",       "roles",       "shield_back",
                                "shield_front", "socket",      "sockets",
                                "spares",       "stores",      "takes",
                                "turn",         "turret",      "volley",
                                "weapon_jam",   "without"};
    // (Words that a pack's files and scripts may come to have.)
    taken.insert({"about",    "actions",  "and",     "break",    "buys",    "content", "count",
                  "deal",     "do",       "else",    "end",      "false",   "fight",   "fights",
                  "for",      "function", "game",    "have",     "hold",    "id",      "if",
                  "in",       "item",     "items",   "kind",     "layouts", "line",    "lines",
                  "local",    "log",      "map",     "names",    "nil",     "not",     "offer",
                  "or",       "parts",    "picture", "pictures", "player",  "price",   "prices",
                  "refusals", "request",  "return",  "rules",    "sells",   "ship",    "species",
                  "story",    "system",   "systems", "take",     "talk",    "text",    "then",
                  "title",    "trade",    "true",    "until",    "value",   "values",  "when",
                  "while",    "word",     "words"});
    for (const auto& file : pack.files()) {
        if (!is_read(file))
            continue;
        const auto text = pack.read(file);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            continue;
        if (file.ends_with(".lua"))
            words_in_script(**text, taken);
        else
            words_in(json::parse(**text, nullptr, false), taken);
    }
    for (int n = 1;; ++n) {
        const auto id = n == 1 ? made : made + "_" + std::to_string(n);
        if (game.data().items->find(id) < 0 && !taken.contains(id))
            return id;
    }
}

struct mention {
    std::string file;
    int line = 0;
    std::string text, made_by;
};

struct mentions_of_part {
    std::vector<mention> found_by; ///< what finds the part by its id
    std::vector<mention> prose;    ///< words that say its name
    std::vector<mention> own;      ///< what part.remove takes away itself
    std::vector<mention> made;     ///< what the pack's tools write
};

bool under(const value_in& one, std::initializer_list<std::string_view> keys) {
    return one.path.size() >= keys.size() && std::equal(keys.begin(), keys.end(), one.path.begin());
}

/// What becomes of a place of rules/ship.json that names a part when the part is removed.
enum class ship_place {
    none,       ///< it names no part: a bay's name, a file's key
    listed,     ///< an entry of a list, or a count by the part's id: it goes
    socket,     ///< a socket of a new game's ship: it is empty then
    alone,      ///< it goes, with the objects that hold nothing more
    whole_entry ///< the object it is in is of no use without it, and goes
};

/// What the place of a key or a text of rules/ship.json is. A part is named only at these places:
/// by a key where parts are counted, and by a text at the others.
ship_place place_in_ship(const value_in& one) {
    static const std::vector<std::pair<std::vector<std::string_view>, ship_place>> all{
        {{"bays", "*", "sockets", "*", "takes", "*"}, ship_place::listed},
        {{"new_ship", "fitted", "*", "*"}, ship_place::socket},
        {{"new_ship", "spares", "*"}, ship_place::alone},
        {{"above_count", "*", "part"}, ship_place::whole_entry},
        {{"practice", "stores", "*"}, ship_place::alone},
        {{"practice", "without", "*"}, ship_place::listed},
        {{"roles", "turret", "heavy", "*"}, ship_place::listed},
        {{"roles", "turret", "mind"}, ship_place::alone},
        {{"roles", "fighter", "mind"}, ship_place::alone},
        {{"roles", "weapon_jam", "part"}, ship_place::whole_entry},
        {{"roles", "refit", "spares", "*"}, ship_place::listed}};
    for (const auto& [keys, what] : all)
        if (one.key == (keys.back() == "*" && (keys[1] == "spares" || keys[1] == "stores")) &&
            std::ranges::equal(one.path, keys, [](const std::string& a, std::string_view b) {
                return b == "*" || a == b;
            }))
            return what;
    return ship_place::none;
}

/// Whether the place is a price by an item's id.
bool is_a_price(const std::vector<std::string>& path) {
    return path.size() >= 2 &&
           (path[path.size() - 2] == "sells" || path[path.size() - 2] == "buys");
}

/// Whether what a file has there goes with the part when it is removed.
bool goes_with_it(const std::string& file, const value_in& one, const held_game& game, int item,
                  const trade_page& page) {
    const auto place = std::to_string(item);
    if (page.there && page.why_not.empty()) {
        const auto& id = part_id(game, item);
        if (file == trade_page_file)
            return under(one, {"words", "items", place}) || under(one, {"words", "about", place});
        if (!page.tool.empty() && file == page.reads.pictures_file)
            return under(one, {id});
        if (!page.tool.empty() && file == page.reads.words_file) {
            auto keys = place_parts(page.reads.words_at);
            keys.push_back(id);
            if (one.path.size() >= keys.size() &&
                std::equal(keys.begin(), keys.end(), one.path.begin()))
                return true;
        }
    }
    if (file == items_file)
        return under(one, {"items", place});
    if (one.text != part_id(game, item))
        return false;
    if (file == ship_rules_file)
        return place_in_ship(one) != ship_place::none;
    if (file == starting_goods_file)
        return one.key && one.path.size() == 1;
    return one.key && is_a_price(one.path) &&
           std::ranges::find(price_files, file) != std::end(price_files);
}

/// Whether the text says the part by its id. An id that is a common word (`eye`) is one only as
/// a whole text, after a point or a colon (`have.eye`), or as a key among items.
bool says_id(const value_in& one, const std::string& id) {
    if (!has_word(one.text, id))
        return false;
    const bool common = id.find('_') == std::string::npos;
    if (one.key) {
        static constexpr std::string_view of_items[] = {"items", "sells",  "buys",  "stores",
                                                        "about", "spares", "price", "refusals"};
        return one.text == id &&
               (!common || std::ranges::any_of(
                               one.path.begin(), one.path.end() - 1, [&](const std::string& key) {
                                   return std::ranges::find(of_items, key) != std::end(of_items);
                               }));
    }
    if (one.text == id || !common)
        return true;
    return one.text.find(' ') == std::string::npos &&
           (has_word(one.text, "." + id) || one.text.find(':' + id) != std::string::npos ||
            one.text.find('.' + id) != std::string::npos);
}

core::result<mentions_of_part> look(const project& pack, const held_game& game, int item) {
    const auto makers = makers_of(pack);
    if (!makers)
        return std::unexpected(makers.error());
    const auto page = trade_page_of(pack, game);
    if (!page)
        return std::unexpected(page.error());
    const auto& id = part_id(game, item);
    const auto& name = game.data().items->at(item).name;
    const bool common = id.find('_') == std::string::npos;
    const auto item_list = item_list_of(pack);
    if (!item_list)
        return std::unexpected(item_list.error());
    mentions_of_part out;
    for (const auto& file : pack.files()) {
        if (!is_read(file))
            continue;
        const auto text = pack.read(file);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            continue;
        const auto lines = lines_of(**text);
        std::vector<value_in> values;
        const bool script = file.ends_with(".lua");
        if (script) {
            const auto bare = without_comments(**text, values);
            // (`have.lance_lens`, where no quotes are about it.)
            const auto code = lines_of(bare);
            for (std::size_t i = 0; i < code.size(); ++i)
                if (has_word(code[i], id) &&
                    (!common || code[i].find('.' + id) != std::string::npos))
                    values.push_back({static_cast<int>(i) + 1, id, {}});
        } else {
            values = values_of(**text);
        }
        for (const auto& one : values) {
            if (one.number)
                continue;
            const bool own = script ? file == *item_list && one.text == id
                                    : goes_with_it(file, one, game, item, *page);
            // (Another item that has this one's picture keeps it when this one goes.)
            if (!own && !page->tool.empty() && file == page->reads.pictures_file)
                continue;
            // (Nowhere else does the ship's file name a part: a bay may be called as one.)
            if (!own && file == ship_rules_file && one.text == id &&
                one.path != std::vector<std::string>{"hull", "plating"})
                continue;
            const bool found = says_id(one, id);
            const bool said = !one.key && !name.empty() && has_word(one.text, name);
            if (!found && !said)
                continue;
            const auto made_by = tool_that_writes(
                *makers, file, one.path.empty() ? std::string_view() : one.path.front());
            mention told{
                file, one.line,
                shortened(script && one.text == id ? bare_line(lines, one.line) : one.text),
                made_by};
            auto& to = own                ? out.own
                       : !made_by.empty() ? out.made
                       : found            ? out.found_by
                                          : out.prose;
            if (std::ranges::none_of(to, [&](const mention& other) {
                    return other.file == told.file && other.line == told.line &&
                           (script || other.text == told.text);
                }))
                to.push_back(std::move(told));
        }
    }
    return out;
}

json told(const std::vector<mention>& all) {
    json out = json::array();
    for (const auto& one : all) {
        json row{{"file", one.file}, {"line", one.line}, {"text", one.text}};
        if (!one.made_by.empty())
            row["written_by"] = one.made_by;
        out.push_back(std::move(row));
    }
    return out;
}

std::string places_of(const std::vector<mention>& all) {
    constexpr std::size_t most = 12;
    std::vector<std::string> out;
    for (const auto& one : all)
        if (out.size() < most)
            out.push_back(one.file + " line " + std::to_string(one.line) + " (" + one.text + ")");
    return listed(out) + (all.size() > most ? ", and " + std::to_string(all.size() - most) + " more"
                                            : std::string());
}

constexpr const char* not_all_found =
    "The studio cannot find every mention. It does not find a name that a script puts together as "
    "it runs, or an item that a script gives by its number. Comments are not looked at.";

/// Why the part cannot be removed whatever else is changed first in other files (empty: it can).
std::string holds_it_back(const held_game& game, int item) {
    const auto& data = game.data();
    const auto& id = part_id(game, item);
    if (parts_of(game).size() == 1)
        return id + " is the only part of the pack, and a ship needs one.";
    if (data.ship_layout->hull && data.ship_layout->hull->plating == item)
        return id + " mends the hull (hull in rules/ship.json), so the ship needs it.";
    for (const auto& craft : data.fight_shape.launch_types)
        if (craft.item == id)
            return id + " is a craft the ship launches (launch_types in rules/fight_shape.json).";
    if (data.fight_shape.probe_item == id)
        return id + " is the ship's probe (probe_item in rules/fight_shape.json).";
    std::vector<std::string> only;
    for (const auto& bay : data.ship.bays)
        for (std::size_t s = 0; s < bay.sockets.size(); ++s)
            if (bay.sockets[s].takes == std::vector<std::string>{id})
                only.push_back(bay.name + " " + std::to_string(s + 1));
    if (!only.empty())
        return "These sockets take only " + id + ": " + listed(only) +
               ". A socket must take at least one part, so let them take another first, with "
               "part.sockets for that part.";
    return {};
}

/// Why the pack's own layouts keep parts from being added (`item` -1) or the part `item` from being
/// removed; empty: they do not. Of the layouts the studio changes only what the trading page has
/// for each item.
core::result<std::string> layouts_hold_back(const project& pack, const held_game& game, int item) {
    const auto makers = makers_of(pack);
    if (!makers)
        return std::unexpected(makers.error());
    const auto page = trade_page_of(pack, game);
    if (!page)
        return std::unexpected(page.error());
    if (!page->why_not.empty())
        return std::string("The studio cannot ") +
               (item < 0 ? "add a part to" : "remove a part of") + " this pack, because " +
               page->why_not;
    // (A column of spares goes by the part's place: the last parts may have none.)
    if (const auto room = game.texts->find(engine_room_file);
        room != game.texts->end() && item >= 0) {
        const auto& fits = game.data().ship_layout->parts;
        const auto columns = json_at(room->second, "columns");
        const auto tool = tool_that_writes(*makers, engine_room_file, {});
        if (columns && static_cast<std::ptrdiff_t>(columns->size()) >
                           std::ranges::find(fits, item) - fits.begin())
            return std::string("The studio cannot remove this part, because ") + engine_room_file +
                   " has a column of spares for each part, and the studio does not change that "
                   "file. " +
                   (tool.empty()
                        ? "Change rules/items.json and that file by hand, both at once."
                        : "Change rules/items.json by hand, and what the tool reads that writes "
                          "the layout, and run the tool: " +
                              tool + ".");
    }
    return std::string{};
}

result mentions(studio_session& on, const std::string&, const json& args) {
    const auto what = read_part(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto found = look(on.pack, what->game, what->item);
    if (!found)
        return std::unexpected(found.error());
    const auto layouts = layouts_hold_back(on.pack, what->game, what->item);
    if (!layouts)
        return std::unexpected(layouts.error());
    auto why = *layouts;
    if (why.empty())
        why = holds_it_back(what->game, what->item);
    json out{{"part", part_id(what->game, what->item)},
             {"name", part_name(what->game, what->item)},
             {"found_by", told(found->found_by)},
             {"said_in_words", told(found->prose)},
             {"goes_with_it", told(found->own)},
             {"written_by_tools", told(found->made)},
             {"can_be_removed", why.empty() && found->found_by.empty()},
             {"needs_mentions_checked", why.empty() && !found->found_by.empty()}};
    json says = json::array();
    if (!why.empty())
        says.push_back(why);
    says.push_back(not_all_found);
    out["says"] = std::move(says);
    return out;
}

/// Tells where the game cannot draw the name as it is written.
void say_of_other_letters(data_edit& edit, const std::string& name) {
    if (std::ranges::any_of(name, [](char c) { return static_cast<unsigned char>(c) >= 0x80; }))
        edit.say("The game's fonts have English letters only, so the player does not see the other "
                 "letters of " +
                 name + ". Use English letters in the name.");
}

result rename(studio_session& on, const std::string& command, const json& args) {
    const auto what = read_part(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto& [game, item] = *what;
    const auto& was = game.data().items->at(item);
    const auto name = args["name"].get<std::string>();
    if (const auto fault = name_fault(game, name, item))
        return refuse(*fault);
    const auto page = trade_page_of(on.pack, game);
    if (!page)
        return std::unexpected(page.error());
    // (Where the studio does not know what a tool makes the page from, its words are listed.)
    const bool on_page = page->there && page->why_not.empty();
    if (on_page && name != was.name)
        if (const auto fault = name_width_fault(game, name))
            return refuse(*fault);
    const auto found = look(on.pack, game, item);
    if (!found)
        return std::unexpected(found.error());
    data_edit edit(on);
    json still = json::array();
    const auto line_at = "words/about/" + std::to_string(item);
    if (name != was.name) {
        if (const auto ok = edit.set(items_file, "items/" + std::to_string(item) + "/name", name);
            !ok)
            return std::unexpected(ok.error());
        // (A pack may keep the names its pages show among its other words too.)
        // (A list there is the word for one and the word for several.)
        auto second = "names/items/" + place_part(was.id);
        const auto held = edit.value(shown_words_file, second);
        if (held.is_array())
            second += "/0";
        const bool has_second =
            !was.name.empty() && edit.value(shown_words_file, second) == was.name;
        if (has_second && held.is_array() && held.size() > 1 && held[1].is_string())
            edit.say("The word for several of them is still " + held[1].get<std::string>() +
                     ". It is in " + shown_words_file + ", at names/items/" + was.id + "/1.");
        if (has_second)
            if (const auto ok = edit.set(shown_words_file, second, name); !ok)
                return std::unexpected(ok.error());
        const json line = on_page ? edit.value(trade_page_file, line_at) : json();
        if (on_page)
            if (const auto ok = rename_on_trade_page(edit, *page, game, item, was.name, name); !ok)
                return std::unexpected(ok.error());
        const bool new_line = on_page && edit.value(trade_page_file, line_at) != line;
        say_of_other_letters(edit, name);
        auto words = found->prose;
        words.insert(words.end(), found->made.begin(), found->made.end());
        std::ranges::copy_if(found->own, std::back_inserter(words), [](const mention& one) {
            return one.file == trade_page_file || one.file.starts_with("words/");
        });
        const auto changed_too = [&](const json& row) {
            if (row["file"] == trade_page_file)
                return on_page && (row["text"] == was.name || new_line);
            if (row["file"] == shown_words_file && has_second && row["text"] == was.name)
                return true;
            return new_line && row["file"] == page->reads.words_file &&
                   row["text"] == shortened(line.get<std::string>());
        };
        for (const auto& row : told(words))
            if (!was.name.empty() && has_word(row["text"].get<std::string>(), was.name) &&
                !changed_too(row))
                still.push_back(row);
    }
    auto out = edit.finish(command, args, game, [&](data_edit& to, const held_game&) {
        if (name == was.name)
            return;
        to.say("Games already begun show the new name too. The pack's files and scripts still find "
               "the part as " +
               was.id + ", so nothing else in them has to change.");
        // (The other places of the same words have the new name by now.)
        json left = json::array();
        std::ranges::copy_if(still, std::back_inserter(left), [&](const json& row) {
            return !to.changed_text(row["file"].get<std::string>(), row["text"].get<std::string>());
        });
        still = std::move(left);
        if (!still.empty())
            to.say("Some words still have the old name. They are listed with this answer and were "
                   "not changed.");
    });
    if (out && name != was.name)
        (*out)["still_say"] = std::move(still);
    return out;
}

/// Calls `take` with each list and object of `doc` and its place.
void each_place(const json& doc, const std::string& at,
                const std::function<void(const json&, const std::string&)>& take) {
    if (!doc.is_structured())
        return;
    take(doc, at);
    std::size_t index = 0;
    for (const auto& [key, held] : doc.items())
        each_place(held,
                   (at.empty() ? "" : at + "/") +
                       (doc.is_array() ? std::to_string(index++) : place_part(key)),
                   take);
}

/// The lists of prices in `file` that go by the items' order.
std::vector<std::string> price_lists(const data_edit& edit, const char* file, std::size_t items) {
    std::vector<std::string> out;
    if (!edit.text(file))
        return out;
    each_place(edit.value(file, ""), "", [&](const json& held, const std::string& at) {
        if (held.is_array() && held.size() == items &&
            (at.ends_with("/sells") || at.ends_with("/buys")))
            out.push_back(at);
    });
    return out;
}

/// The prices in `file` that go by the id `id`: the place of the list, and the price.
std::vector<std::pair<std::string, json>> prices_by_id(const data_edit& edit, const char* file,
                                                       const std::string& id) {
    std::vector<std::pair<std::string, json>> out;
    if (!edit.text(file))
        return out;
    each_place(edit.value(file, ""), "", [&](const json& held, const std::string& at) {
        if (held.is_object() && held.contains(id) && held[id].is_number() &&
            (at.ends_with("/sells") || at.ends_with("/buys")))
            out.emplace_back(at, held[id]);
    });
    return out;
}

/// Puts `id` in the script that lists the items' ids, or takes it out, where the pack has one.
core::result<void> change_item_list(data_edit& edit, const project& pack, const std::string& id,
                                    bool put_in) {
    const auto file = item_list_of(pack);
    if (!file)
        return std::unexpected(file.error());
    if (file->empty())
        return {};
    const auto held = edit.text(*file);
    if (!held)
        return std::unexpected(held.error());
    const auto ids = ids_listed(*held);
    if (ids.empty())
        return core::fail(core::errc::invalid,
                          "The studio did not make the change, because " +
                              std::string(made_files_path) + " says that " + *file +
                              " lists the items' ids, and that file has no line with only an id, "
                              "for example \"range_eye\",. Nothing was written.");
    if ((std::ranges::find(ids, id) != ids.end()) == put_in)
        return {};
    edit.put(*file, put_in ? with_id(*held, id) : without_id(*held, id), "",
             put_in ? json() : json(id), put_in ? json(id) : json());
    return {};
}

result add(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_pack_with_parts(on);
    if (!game)
        return std::unexpected(game.error());
    const auto name = args["name"].get<std::string>();
    if (const auto fault = name_fault(*game, name, -1))
        return refuse(*fault);
    const auto& items = *game->data().items;
    constexpr std::size_t most_items = 64;
    if (items.size() >= most_items)
        return refuse("The pack has " + std::to_string(items.size()) +
                      " items, and a pack can have no more than 64. Remove one first.");
    std::optional<int> like;
    if (args.contains("like")) {
        const auto found = part_called(*game, args["like"].get<std::string>());
        if (!found)
            return std::unexpected(found.error());
        like = *found;
    }
    data_edit edit(on);
    const auto layouts = layouts_hold_back(on.pack, *game, -1);
    if (!layouts)
        return std::unexpected(layouts.error());
    if (!layouts->empty())
        return refuse(*layouts);
    const auto page = trade_page_of(on.pack, *game);
    if (!page)
        return std::unexpected(page.error());
    const auto words = args.value("words", std::string());
    if (!page->has_lines && args.contains("words"))
        return refuse(page->there
                          ? "The pack's trade page (layouts/trade.json) has no lines of words for "
                            "its items, so there is no place for these. Leave words= out."
                          : "The pack has no trade page of its own (layouts/trade.json), and the "
                            "game's own page shows an item by its name alone. Leave words= out.");
    if (!page->there && args.contains("picture"))
        return refuse("The pack has no trade page of its own (layouts/trade.json), and the game's "
                      "own page shows no pictures of items. Leave picture= out.");
    std::optional<int> picture = like;
    if (args.contains("picture")) {
        const auto found = item_called(*game, args["picture"].get<std::string>());
        if (!found)
            return std::unexpected(found.error());
        picture = *found;
    }
    if (page->has_lines && !args.contains("words"))
        return refuse("The pack's trade page says a line about each item, so give the words for "
                      "this one too. For example: words=\"" +
                      name + ": sees ships from farther off.\"");
    if (page->has_lines)
        if (const auto fault = line_fault(*game, words))
            return refuse(*fault);
    if (page->there && !picture)
        return refuse("The pack's trade page shows a picture of each item, so say whose picture "
                      "this one has, by that item's id or name. For example: picture=" +
                      items.at(0).id + ".");
    if (page->there)
        if (const auto fault = name_width_fault(*game, name))
            return refuse(*fault);
    const auto made_id = plain_id(on.pack, *game, name);
    if (!made_id)
        return std::unexpected(made_id.error());
    const auto& id = *made_id;
    const int first = like ? *like : parts_of(*game).empty() ? 0 : parts_of(*game).front();
    const auto family = items.at(first).family;
    if (const auto ok = edit.append(items_file, "items",
                                    {{"id", id},
                                     {"family", family},
                                     {"kind", "fitted"},
                                     {"name", name},
                                     {"added_later", true}});
        !ok)
        return std::unexpected(ok.error());
    if (page->there) {
        if (const auto ok = add_to_trade_page(edit, *page, *game, id, name, words, *picture); !ok)
            return std::unexpected(ok.error());
        edit.say(
            "The trade page shows " + name + " with the picture of " +
            (items.at(*picture).name.empty() ? items.at(*picture).id : items.at(*picture).name) +
            (page->has_lines ? " and the words given." : "."));
        if (!page->tool.empty())
            edit.say("The tool that writes the trade page reads these too, so they stay when it "
                     "is run again.");
        if (page->has_lines && !words.starts_with(name))
            edit.say("The trade page shows no other name for the part than these words do, so "
                     "they had better start with it, for example \"" +
                     name + ": \".");
    }
    if (const auto ok = change_item_list(edit, on.pack, id, true); !ok)
        return std::unexpected(ok.error());
    say_of_other_letters(edit, name);
    // (What goes by the items' order gets one more.)
    for (const char* const file : price_files)
        for (const auto& at : price_lists(edit, file, items.size()))
            if (const auto ok = edit.append(
                    file, at, like ? edit.value(file, at + "/" + std::to_string(*like)) : json(0));
                !ok)
                return std::unexpected(ok.error());
    if (like) {
        const auto& like_id = part_id(*game, *like);
        for (const char* const file : price_files)
            for (const auto& [at, price] : prices_by_id(edit, file, like_id))
                if (const auto ok = edit.set(file, at + "/" + place_part(id), price); !ok)
                    return std::unexpected(ok.error());
        if (!from_program(*game, ship_rules_file)) {
            const auto bays = edit.value(ship_rules_file, "bays");
            for (std::size_t b = 0; b < bays.size(); ++b)
                for (std::size_t s = 0; s < bays[b]["sockets"].size(); ++s) {
                    const auto& takes = bays[b]["sockets"][s]["takes"];
                    if (std::ranges::find(takes, json(like_id)) == takes.end())
                        continue;
                    const auto at =
                        "bays/" + std::to_string(b) + "/sockets/" + std::to_string(s) + "/takes";
                    if (const auto ok = edit.append(ship_rules_file, at, id); !ok)
                        return std::unexpected(ok.error());
                }
        }
        edit.say(name + " goes in the sockets that take " + part_name(*game, *like) +
                 " and is traded at its prices.");
    } else {
        edit.say("No socket takes " + name +
                 " yet and nobody trades it. Say which sockets take it with part.sockets, and give "
                 "it prices with price.set.");
    }
    edit.say("The pack's files and scripts find it as " + id +
             ". What it does depends on the game's rules: rules that count a part by its id do not "
             "know a new one, so look at what it does with part.show part=" +
             id + ".");
    if (edit.text(engine_room_file))
        edit.say("The engine room has no picture and no line of words for it, so a player does not "
                 "see it there. They go in layouts/engine_room.json, which the studio does not "
                 "change.");
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        if (what_saves_lack(*game, after).empty())
            to.say("Games already begun know the new part too, and have none of it.");
        say_results(to, *game, after);
    });
}

/// Takes the part out of the ship's file: out of what its sockets take, a new game's ship, the
/// stores, and what it does there.
core::result<void> take_from_ship(data_edit& edit, const std::string& id) {
    std::vector<std::pair<std::vector<std::string>, ship_place>> places;
    for (const auto& one : values_of(edit.text(ship_rules_file).value_or(std::string())))
        if (!one.number && one.text == id)
            if (const auto what = place_in_ship(one); what != ship_place::none)
                places.emplace_back(one.path, what);
    // (From the last to the first, so that the places of a list stay as they were found.)
    for (auto& [path, what] : std::views::reverse(places)) {
        if (what == ship_place::whole_entry)
            path.pop_back();
        std::string at;
        for (const auto& key : path)
            at += (at.empty() ? "" : "/") + place_part(key);
        const auto ok = what == ship_place::socket
                            ? edit.set(ship_rules_file, at, nullptr)
                            : edit.remove(ship_rules_file, at, what != ship_place::listed);
        if (!ok)
            return ok;
    }
    return {};
}

result remove(studio_session& on, const std::string& command, const json& args) {
    const auto what = read_part(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto& [game, item] = *what;
    const auto id = part_id(game, item);
    data_edit edit(on);
    const auto layouts = layouts_hold_back(on.pack, game, item);
    if (!layouts)
        return std::unexpected(layouts.error());
    if (!layouts->empty())
        return refuse(*layouts + " Nothing was written.");
    if (const auto why = holds_it_back(game, item); !why.empty())
        return refuse("The studio did not remove " + id + ". " + why + " Nothing was written.");
    const auto found = look(on.pack, game, item);
    if (!found)
        return std::unexpected(found.error());
    if (!found->found_by.empty() && !args.value("mentions_checked", false))
        return refuse("The studio did not remove " + id + ", because the pack still mentions it: " +
                      places_of(found->found_by) + ". The command part.mentions part=" + id +
                      " lists them all. Change them first. If a person has looked at them and none "
                      "means this part, run the command again with mentions_checked=true. Nothing "
                      "was written.");
    const auto count = game.data().items->size();
    const auto place = std::to_string(item);
    core::result<void> ok;
    for (const char* const file : price_files) {
        for (const auto& at : price_lists(edit, file, count))
            if (ok = edit.remove(file, at + "/" + place); !ok)
                return std::unexpected(ok.error());
        for (const auto& [at, price] : prices_by_id(edit, file, id))
            if (ok = edit.remove(file, at + "/" + place_part(id)); !ok)
                return std::unexpected(ok.error());
    }
    if (edit.text(starting_goods_file) &&
        !edit.value(starting_goods_file, place_part(id)).is_null())
        ok = edit.remove(starting_goods_file, place_part(id));
    if (ok)
        ok = take_from_ship(edit, id);
    if (ok) {
        const auto page = trade_page_of(on.pack, game);
        if (!page)
            return std::unexpected(page.error());
        if (page->there)
            ok = remove_from_trade_page(edit, *page, game, item);
    }
    if (ok)
        ok = edit.remove(items_file, "items/" + place);
    if (ok)
        ok = change_item_list(edit, on.pack, id, false);
    if (!ok)
        return std::unexpected(ok.error());
    if (static_cast<std::size_t>(item) + 1 < count)
        edit.say("The items after it have moved up, so each one's number is now one less. Where a "
                 "script gives an item by its number, change the script.");
    if (!found->prose.empty())
        edit.say("These words still say its name: " + places_of(found->prose) + ".");
    edit.say(not_all_found);
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        say_results(to, game, after);
    });
}

} // namespace

void add_part_list_commands(std::vector<command>& all) {
    static const argument part{"part", type::text, true, "the part's id, or its name"};
    all.push_back({"part.add", true,
                   "adds a part at the end of the pack's items, so that no other item's number "
                   "changes",
                   with_data_arguments(
                       {{"name", type::text, true, "the name the player reads"},
                        {"like", type::text, false,
                         "a part whose sockets and prices it gets too; left out, no socket takes "
                         "it and nobody trades it"},
                        {"words", type::text, false,
                         "the line the pack's trade page says of it; needed where the page has "
                         "such lines"},
                        {"picture", type::text, false,
                         "the item, by its id or name, whose picture it has on the pack's trade "
                         "page; left out, that of the part like= names"}}),
                   add});
    all.push_back({"part.rename", true,
                   "changes the name the player reads. The pack's files and scripts still find the "
                   "part by its id. It lists the words that still say the old name",
                   with_data_arguments({part, {"name", type::text, true, "the new name"}}),
                   rename});
    all.push_back({"part.mentions",
                   false,
                   "where the pack's files mention a part, by file and line, and whether it can be "
                   "removed",
                   {part},
                   mentions});
    all.push_back({"part.remove", true,
                   "removes a part with its prices, its stores, its place in the sockets and what "
                   "the trade page has for it. It is "
                   "refused while a socket takes nothing else, or while anything else in the pack "
                   "mentions it",
                   with_data_arguments(
                       {part,
                        {"mentions_checked", type::flag, false,
                         "true: a person has looked at the mentions (part.mentions lists them), "
                         "and none means this part. Ask the person whose pack it is before giving "
                         "it"}}),
                   remove});
}

} // namespace starspeed::studio
