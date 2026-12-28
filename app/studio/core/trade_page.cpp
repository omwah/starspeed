#include "studio/core/trade_page.h"

#include "games/common/screens/trade_page.h"
#include "render/raster.h"
#include "studio/core/json_edit.h"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// The page's lists that have an entry for each item.
constexpr const char* item_lists[] = {"/items/pictures", "/words/items", "/words/about"};

std::string at_item(const std::string& place, const std::string& id) {
    return (place.empty() ? "" : place + "/") + place_part(id);
}

/// How many letters of `words` fit where the pack's trade page says a line about an item; nothing
/// where all of them do, or the pack has no such page.
std::optional<std::size_t> letters_that_fit(const held_game& game, const std::string& words) {
    const auto room = trade_line_room(game);
    if (!room)
        return std::nullopt;
    const auto fonts = game.content->fonts(room->font);
    const int wide =
        render::raster::text_width((*fonts)[static_cast<std::size_t>(room->size)], words);
    if (wide <= room->width)
        return std::nullopt;
    return words.size() * static_cast<std::size_t>(room->width) / static_cast<std::size_t>(wide);
}

} // namespace

core::result<trade_page> trade_page_of(const project& pack, const held_game& game) {
    trade_page out;
    const auto text = game.texts->find(trade_page_file);
    if (text == game.texts->end())
        return out;
    out.there = true;
    const auto lines = json_at(text->second, "words/about");
    out.has_lines = lines && lines->is_array();
    if (const auto plain = json_at(text->second, "items/unpictured");
        plain && whole_from(*plain, 0, 255))
        out.plain = plain->get<int>();
    const auto makers = makers_of(pack);
    if (!makers)
        return std::unexpected(makers.error());
    for (const auto& one : *makers) {
        if (tool_that_writes({one}, trade_page_file, {}).empty())
            continue;
        out.tool = one.run;
        if (one.trade_page)
            out.reads = *one.trade_page;
        else
            out.why_not =
                std::string("the tool '") + one.run + "' writes " + trade_page_file +
                ", and the studio does not know where the tool reads each item's words and "
                "picture. Say it in " +
                std::string(made_files_path) +
                ", with that tool: \"trade_page\": {\"words\": \"words/screens.json#trade/about\", "
                "\"pictures\": \"tools/trade_pictures.json\"}. The first is the place of the words "
                "by "
                "each item's id. The second is a file that gives, by the id of an item without a "
                "picture of its own, the id of the item whose picture it has.";
        break;
    }
    return out;
}

bool only_items_differ(std::string_view before, std::string_view after) {
    auto was = parse_json(before), is = parse_json(after);
    if (!was || !is)
        return false;
    for (auto* const doc : {&*was, &*is})
        for (const char* const list : item_lists)
            if (const json::json_pointer at(list); doc->contains(at) && doc->at(at).is_array())
                doc->at(at) = json::array();
    return *was == *is;
}

std::optional<std::string> trade_source_fault(const std::vector<maker>& makers,
                                              const std::string& file, std::string_view before,
                                              std::string_view after) {
    for (const auto& one : makers) {
        if (!one.trade_page)
            continue;
        const auto& reads = *one.trade_page;
        if (file != reads.words_file && file != reads.pictures_file)
            continue;
        const auto was = parse_json(before), is = parse_json(after);
        if (!was || !is || !was->is_object() || !is->is_object())
            return "it cannot be read";
        const auto place = file == reads.words_file ? reads.words_at : std::string();
        if (!place.empty()) {
            // (A change to the file's other words is judged as it is in any other pack.)
            const auto old = json_at(before, place);
            const auto rest = old ? json_set(after, place, *old) : json_remove(after, place);
            const auto compared = rest ? parse_json(*rest) : core::result<json>(json());
            if (!compared || *compared != *was)
                return std::nullopt;
        }
        const auto texts = place.empty() ? is : json_at(after, place);
        if (!texts || !texts->is_object() ||
            !std::ranges::all_of(*texts, [](const json& held) { return held.is_string(); }))
            return "what the trading page is made from must be a text for each item, by its id";
        return std::string();
    }
    return std::nullopt;
}

std::optional<line_room> trade_line_room(const held_game& game) {
    const auto& page = game.content->trading().page;
    if (!page)
        return std::nullopt;
    const auto& layout = page->page.layout;
    const auto fonts = game.content->fonts(layout.label_font.name);
    if (!fonts || layout.label_font.index < 0 ||
        static_cast<std::size_t>(layout.label_font.index) >= fonts->size())
        return std::nullopt;
    const auto& font = (*fonts)[static_cast<std::size_t>(layout.label_font.index)];
    return line_room{layout.label_font.name, layout.label_font.index,
                     layout.caption.width - 2 * render::raster::text_width(font, "M")};
}

core::result<int> item_called(const held_game& game, const std::string& name) {
    const auto& items = *game.data().items;
    if (const int found = items.find(name); found >= 0)
        return found;
    std::vector<std::string> known;
    for (const auto& one : items.items()) {
        if (in_small_letters(one.name) == in_small_letters(name) && !one.name.empty())
            return items.find(one.id);
        known.push_back(one.id);
    }
    return core::fail(core::errc::not_found, "The pack has no item named " + name +
                                                 ". Its items are: " + listed(known) + ".");
}

std::optional<std::string> line_fault(const held_game& game, const std::string& words) {
    const std::string example = " For example: words=\"Deep eye: sees ships from farther off.\"";
    if (words.empty() || words.front() == ' ' || words.back() == ' ' ||
        !std::ranges::all_of(words, [](char c) { return c >= 0x20 && c < 0x7f; }))
        return "The words of the trade page must be one line of English letters, digits and "
               "signs, without spaces at its ends." +
               example;
    const auto fit = letters_that_fit(game, words);
    if (!fit)
        return std::nullopt;
    return "The words are too long for the trade page, which shows them on one line: about " +
           std::to_string(*fit) + " letters fit, and these are " + std::to_string(words.size()) +
           ". Give shorter words." + example;
}

std::optional<std::string> name_width_fault(const held_game& game, const std::string& name) {
    const auto fit = letters_that_fit(game, name);
    if (!fit)
        return std::nullopt;
    return "The name is too long for the trade page, which has one line for it: about " +
           std::to_string(*fit) +
           " letters of it fit. Give a shorter name, for example "
           "name=\"Deep eye\".";
}

core::result<void> rename_on_trade_page(data_edit& edit, const trade_page& page,
                                        const held_game& game, int item, const std::string& was,
                                        const std::string& now) {
    const auto place = std::to_string(item);
    auto ok = edit.set(trade_page_file, "words/items/" + place, now);
    if (!ok || !page.has_lines || was.empty())
        return ok;
    const auto held = edit.value(trade_page_file, "words/about/" + place);
    if (!held.is_string() || !held.get<std::string>().starts_with(was + ":"))
        return ok;
    const auto line = now + held.get<std::string>().substr(was.size());
    // (One that would not fit is left, and is among the words that still say the old name.)
    if (line_fault(game, line))
        return ok;
    if (!page.tool.empty()) {
        const auto source = at_item(page.reads.words_at, game.data().items->at(item).id);
        if (edit.value(page.reads.words_file, source) != held)
            return ok;
        ok = edit.set(page.reads.words_file, source, line);
    }
    return ok ? edit.set(trade_page_file, "words/about/" + place, line) : ok;
}

core::result<void> write_on_trade_page(data_edit& edit, const trade_page& page,
                                       const held_game& game, int item, const std::string& line) {
    const auto ok = edit.set(trade_page_file, "words/about/" + std::to_string(item), line);
    return ok && !page.tool.empty()
               ? edit.set(page.reads.words_file,
                          at_item(page.reads.words_at, game.data().items->at(item).id), line)
               : ok;
}

namespace {

/// The number of the picture that the page shows for the item `picture`, or of the plain one.
json picture_shown(const data_edit& edit, const trade_page& page, int picture) {
    return picture == plain_picture
               ? json(page.plain.value_or(0))
               : edit.value(trade_page_file, "items/pictures/" + std::to_string(picture));
}

/// Has the tool that writes the page, if one does, give the item `id` the picture of the item
/// `picture`, or the plain one.
core::result<void> tell_the_tool(data_edit& edit, const trade_page& page, const held_game& game,
                                 const std::string& id, int picture) {
    if (page.tool.empty())
        return {};
    const auto& file = page.reads.pictures_file;
    const auto lent_to = [&](int item) {
        return edit.value(file, place_part(game.data().items->at(item).id));
    };
    // (The item asked for may have another's picture itself, or the plain one.)
    if (picture == plain_picture || (page.plain && !lent_to(picture).is_string() &&
                                     picture_shown(edit, page, picture) == *page.plain))
        return edit.remove(file, place_part(id));
    const auto lent = lent_to(picture);
    return edit.set(file, place_part(id),
                    lent.is_string() ? lent.get<std::string>() : game.data().items->at(picture).id);
}

} // namespace

core::result<void> lend_on_trade_page(data_edit& edit, const trade_page& page,
                                      const held_game& game, int item, int picture) {
    const auto shown = picture_shown(edit, page, picture);
    const auto ok = edit.set(trade_page_file, "items/pictures/" + std::to_string(item), shown);
    return ok ? tell_the_tool(edit, page, game, game.data().items->at(item).id, picture) : ok;
}

core::result<void> add_to_trade_page(data_edit& edit, const trade_page& page, const held_game& game,
                                     const std::string& id, const std::string& name,
                                     const std::string& words, int picture) {
    auto ok = edit.append(trade_page_file, "items/pictures", picture_shown(edit, page, picture));
    if (ok)
        ok = edit.append(trade_page_file, "words/items", name);
    if (ok && page.has_lines)
        ok = edit.append(trade_page_file, "words/about", words);
    if (!ok || page.tool.empty())
        return ok;
    ok = tell_the_tool(edit, page, game, id, picture);
    if (ok && page.has_lines)
        ok = edit.set(page.reads.words_file, at_item(page.reads.words_at, id), words);
    return ok;
}

core::result<void> remove_from_trade_page(data_edit& edit, const trade_page& page,
                                          const held_game& game, int item) {
    core::result<void> ok;
    for (const char* const list : {"items/pictures/", "words/items/", "words/about/"})
        if (ok = edit.remove(trade_page_file, list + std::to_string(item)); !ok)
            return ok;
    if (page.tool.empty())
        return ok;
    const auto& id = game.data().items->at(item).id;
    ok = edit.remove(page.reads.pictures_file, place_part(id));
    if (ok)
        ok = edit.remove(page.reads.words_file, at_item(page.reads.words_at, id));
    return ok;
}

} // namespace starspeed::studio
