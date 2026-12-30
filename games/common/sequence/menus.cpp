#include "games/common/sequence/menus.h"

#include "core/json_fault.h"
#include "core/words.h"

#include <algorithm>
#include <array>
#include <nlohmann/json.hpp>
#include <string>
#include <tuple>
#include <utility>

namespace starspeed::games::sequence {

namespace {

using nlohmann::json;

/// The most pages, lines on a page and words on a page.
constexpr std::size_t most_pages = 64, most_choices = 32, most_words = 32, most_with = 8;

constexpr std::array<std::pair<std::string_view, menu_choice::action>, 10> actions{{
    {"new_game", menu_choice::action::new_game},
    {"load_game", menu_choice::action::load_game},
    {"settings", menu_choice::action::settings},
    {"menu", menu_choice::action::menu},
    {"back", menu_choice::action::back},
    {"sequence", menu_choice::action::sequence},
    {"screen", menu_choice::action::screen},
    {"quit", menu_choice::action::quit},
    {"scene3d", menu_choice::action::scene3d},
    {"room", menu_choice::action::room},
}};

bool read_words(json_reader& in, const json& from, const std::string& where, page_words& out) {
    return in.keys(from, {"text", "x", "y", "colour", "align"}, where) &&
           in.words(from, "text", out.words, where, true) &&
           in.number(from, "x", -4096, 4096, out.x, where) &&
           in.number(from, "y", -4096, 4096, out.y, where) &&
           in.colour(from, "colour", out.colour, where) &&
           in.alignment(from, "align", out.place, where);
}

bool read_choice(json_reader& in, const json& from, const std::string& where, menu_choice& out) {
    std::string action;
    if (!in.keys(from,
                 {"label", "action", "cluster", "page", "sequence", "screen", "scene3d", "room",
                  "entry", "with", "locked_until", "locked_says"},
                 where) ||
        !in.words(from, "label", out.label, where, true) ||
        !in.words(from, "action", action, where, true) ||
        !in.words(from, "locked_until", out.locked_until, where, false, true) ||
        !in.words(from, "locked_says", out.locked_says, where))
        return false;
    if (from.contains("locked_says") && out.locked_until.empty())
        return in.fail(where, core::tr("menus.locked_says_needs_locked_until"));
    const auto known = std::ranges::find(actions, std::string_view(action),
                                         &std::pair<std::string_view, menu_choice::action>::first);
    if (known == actions.end())
        return in.fail(where, core::tr("menus.action_must_one_new_game"));
    out.what = known->second;
    // (Each action takes only its own key.)
    const char* takes = out.what == menu_choice::action::new_game   ? "cluster"
                        : out.what == menu_choice::action::menu     ? "page"
                        : out.what == menu_choice::action::sequence ? "sequence"
                        : out.what == menu_choice::action::screen   ? "screen"
                        : out.what == menu_choice::action::scene3d  ? "scene3d"
                        : out.what == menu_choice::action::room     ? "room"
                                                                    : "";
    for (const char* key : {"cluster", "page", "sequence", "screen", "scene3d", "room"})
        if (from.contains(key) && std::string_view(key) != takes)
            return in.fail(where, core::tr("menus.action_takes_no", {action, key}));
    if (from.contains("entry") && out.what != menu_choice::action::room)
        return in.fail(where, core::tr("menus.action_takes_no_entry", {action}));
    if (!in.words(from, "entry", out.entry, where, false, true))
        return false;
    if (from.contains("with") && out.what != menu_choice::action::screen)
        return in.fail(where, core::tr("menus.action_takes_no_2", {action}));
    if (out.what == menu_choice::action::new_game)
        return in.number(from, "cluster", 1, 255, out.cluster, where);
    if (!*takes)
        return true;
    if (!in.words(from, takes, out.target, where, true, true))
        return false;
    if (const auto with = from.find("with"); with != from.end()) {
        const auto at = where + ", with";
        if (!with->is_object() || with->empty() || with->size() > most_with)
            return in.fail(
                at, core::tr("menus.must_object_1_numbers_name", {std::to_string(most_with)}));
        for (const auto& [name, value] : with->items()) {
            if (!plain_name(name))
                return in.fail(at, core::tr("menus.not_plain_name", {name}));
            if (!whole_between(value, -32768, 32767))
                return in.fail(at, core::tr("menus.must_whole_number_from_32768", {name}));
            out.with[name] = value.get<int>();
        }
    }
    return true;
}

bool read_colours(json_reader& in, const json& from, const std::string& where,
                  menu_page::line_colours& out) {
    return in.keys(from, {"text", "dim", "highlight", "highlight_text"}, where) &&
           in.colour(from, "text", out.text, where) && in.colour(from, "dim", out.dim, where) &&
           in.colour(from, "highlight", out.highlight, where) &&
           in.colour(from, "highlight_text", out.highlight_text, where);
}

bool read_page(json_reader& in, const json& from, const std::string& where, bool first,
               menu_page& out) {
    if (!in.keys(from,
                 {"space", "shape", "clear", "background", "full_colour", "words", "lines",
                  "colours", "buttons", "choices", "back"},
                 where) ||
        !in.space(from, out.space, where) || !in.colour(from, "clear", out.clear, where) ||
        !in.words(from, "background", out.background, where, false, true) ||
        !in.words(from, "full_colour", out.full_colour, where, false, true))
        return false;
    // (One in full colour with nothing under it is the background itself.)
    if (out.background.empty())
        out.background = std::exchange(out.full_colour, {});
    if (const auto words = from.find("words"); words != from.end()) {
        if (!words->is_array() || words->size() > most_words)
            return in.fail(
                where, core::tr("menus.words_must_list_most_pieces", {std::to_string(most_words)}));
        for (std::size_t i = 0; i < words->size(); ++i) {
            page_words made;
            if (!read_words(in, (*words)[i], where + ", words " + std::to_string(i + 1), made))
                return false;
            out.words.push_back(std::move(made));
        }
    }
    if (const auto lines = from.find("lines"); lines != from.end()) {
        const auto at = where + ", lines";
        if (!in.keys(*lines, {"x", "y", "width", "step", "bar_top", "bar_height", "align"}, at) ||
            !in.number(*lines, "x", -4096, 4096, out.x, at) ||
            !in.number(*lines, "y", -4096, 4096, out.y, at) ||
            !in.number(*lines, "width", 1, 4096, out.width, at) ||
            !in.number(*lines, "step", 1, 4096, out.step, at) ||
            !in.number(*lines, "bar_top", -4096, 4096, out.bar_top, at) ||
            !in.number(*lines, "bar_height", 0, 4096, out.bar_height, at) ||
            !in.alignment(*lines, "align", out.lines_place, at))
            return false;
        if (out.lines_place == align::right)
            return in.fail(at, core::tr("menus.align_says_where_words_line"));
        if (out.bar_height > out.step)
            return in.fail(at, core::tr("menus.bar_height_must_not_more"));
    }
    if (const auto colours = from.find("colours"); colours != from.end())
        if (!read_colours(in, *colours, where + ", colours", out.colours))
            return false;
    out.buttons = !from.contains("lines") && !from.contains("colours");
    if (const auto buttons = from.find("buttons"); buttons != from.end()) {
        const auto at = where + ", buttons";
        if (!out.buttons)
            return in.fail(at, core::tr("menus.buttons_places_lines_buttons_on"));
        if (!in.keys(*buttons, {"x", "y", "width"}, at))
            return false;
        for (const auto& [key, least, into] :
             {std::tuple{"x", 0, &out.buttons_at.x}, std::tuple{"y", 0, &out.buttons_at.y},
              std::tuple{"width", 16, &out.buttons_at.width}})
            if (buttons->contains(key)) {
                int value = 0;
                if (!in.number(*buttons, key, least, 4096, value, at))
                    return false;
                *into = value;
            }
    }
    const auto choices = from.find("choices");
    if (choices == from.end() || !choices->is_array() || choices->empty() ||
        choices->size() > most_choices)
        return in.fail(where,
                       core::tr("menus.choices_must_list_1_lines", {std::to_string(most_choices)}));
    for (std::size_t i = 0; i < choices->size(); ++i) {
        menu_choice made;
        if (!read_choice(in, (*choices)[i], where + ", choice " + std::to_string(i + 1), made))
            return false;
        out.choices.push_back(std::move(made));
    }
    out.back = first ? menu_page::backing::quit : menu_page::backing::back;
    std::string back;
    if (!in.words(from, "back", back, where))
        return false;
    if (back == "quit")
        out.back = menu_page::backing::quit;
    else if (back == "back")
        out.back = menu_page::backing::back;
    else if (back == "none")
        out.back = menu_page::backing::none;
    else if (from.contains("back"))
        return in.fail(where, core::tr("menus.back_must_quit_back_none"));
    return true;
}

} // namespace

std::vector<int*> menu_page::drawn_colours() {
    std::vector<int*> out{&clear};
    if (!buttons)
        out.insert(out.end(),
                   {&colours.text, &colours.dim, &colours.highlight, &colours.highlight_text});
    for (auto& one : words)
        out.push_back(&one.colour);
    return out;
}

std::vector<std::string> menus::targets(menu_choice::action what) const {
    std::vector<std::string> names;
    for (const auto& [name, page] : pages)
        for (const auto& choice : page.choices)
            if (choice.what == what && std::ranges::find(names, choice.target) == names.end())
                names.push_back(choice.target);
    return names;
}

std::vector<std::string> menus::pictures() const {
    std::vector<std::string> names;
    for (const auto& [name, page] : pages)
        if (!page.background.empty() && std::ranges::find(names, page.background) == names.end())
            names.push_back(page.background);
    return names;
}

core::result<menus> read_menus(std::string_view text, const std::string& file,
                               const ui::colour_names* names) {
    json_reader in(file, names);
    const auto parsed = json::parse(text.begin(), text.end(), nullptr, false);
    if (parsed.is_discarded())
        return core::fail(core::errc::invalid,
                          core::tr("menus.not_json", {file, core::json_fault_note(text)}));
    menus made;
    if (!in.keys(parsed, {"first", "pages"}, "") ||
        !in.words(parsed, "first", made.first, "", false, true))
        return std::unexpected(in.error());
    const auto pages = parsed.find("pages");
    if (pages == parsed.end() || !pages->is_object() || pages->empty() ||
        pages->size() > most_pages)
        return core::fail(core::errc::invalid, core::tr("menus.pages_must_object_1_pages",
                                                        {file, std::to_string(most_pages)}));
    for (const auto& [name, page] : pages->items()) {
        const auto where = "page '" + name + "'";
        if (!plain_name(name))
            return core::fail(core::errc::invalid,
                              core::tr("menus.pages_name_must_plain_name", {file, where}));
        menu_page made_page;
        made_page.name = name;
        if (!read_page(in, page, where, name == made.first, made_page))
            return std::unexpected(in.error());
        made.pages.emplace(name, std::move(made_page));
    }
    if (!made.page(made.first))
        return core::fail(core::errc::invalid,
                          core::tr("menus.there_no_page_start", {file, made.first}));
    for (const auto& [name, page] : made.pages)
        for (std::size_t i = 0; i < page.choices.size(); ++i)
            if (page.choices[i].what == menu_choice::action::menu &&
                !made.page(page.choices[i].target))
                return core::fail(core::errc::invalid, core::tr("menus.page_choice_there_no_page",
                                                                {file, name, std::to_string(i + 1),
                                                                 page.choices[i].target}));
    return made;
}

} // namespace starspeed::games::sequence
