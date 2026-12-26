#include "games/common/screens/form_json.h"

#include "core/json_fault.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/control_skin.h"

#include <algorithm>
#include <initializer_list>
#include <iterator>
#include <map>
#include <utility>

namespace starspeed::games::screens {

namespace {

using nlohmann::json;
namespace ceilings = form_ceilings;

struct part_entry {
    form_part part;
    std::string_view name;
};
constexpr part_entry parts[] = {
    {form_part::words, "words"},     {form_part::button, "button"},
    {form_part::toggle, "toggle"},   {form_part::slider, "slider"},
    {form_part::choice, "choice"},   {form_part::text_field, "text_field"},
    {form_part::picture, "picture"}, {form_part::tabs, "tabs"},
    {form_part::list, "list"},       {form_part::column, "column"},
    {form_part::row, "row"},         {form_part::grid, "grid"},
    {form_part::panel, "panel"},
};

/// The keys of a form's look, which its file has too.
constexpr const char* look_keys[] = {"space", "shape",  "area",  "palette",
                                     "skin",  "scheme", "theme", "toggles"};

/// The looks an item may be given beside its kind's own.
constexpr std::string_view danger = "danger";

bool holds_others(form_part part) {
    return part == form_part::column || part == form_part::row || part == form_part::grid ||
           part == form_part::panel;
}
/// Whether the item is one a player works.
bool worked(form_part part) {
    return !holds_others(part) && part != form_part::words && part != form_part::picture;
}

/// The kind as a sentence has it.
std::string a_part(form_part part) {
    switch (part) {
    case form_part::words:
        return "an item of words";
    case form_part::text_field:
        return "a text field";
    case form_part::tabs:
        return "a strip of tabs";
    default:
        return "a " + std::string(std::ranges::find(parts, part, &part_entry::part)->name);
    }
}

std::string in_marks(std::string_view name) {
    return "'" + std::string(name) + "'";
}

/// What keeps a script's table that holds entries in order from being a list, as a sentence, or
/// nothing. Such a table comes by its numbers: it has a hole (`{"Fuel", nil, "Tea"}`), which
/// `hole` says what to do about, or an entry with a name among them.
std::string list_fault(const json& in, const char* hole = "Give every entry a value, for example "
                                                          "\"\" for an empty cell.") {
    if (!in.is_object())
        return {};
    bool numbered = false;
    std::string name;
    for (auto at = in.begin(); at != in.end(); ++at)
        if (entry_number(at.key()).empty())
            name = at.key();
        else
            numbered = true;
    if (!numbered)
        return {};
    if (name.empty())
        return std::string("the list has a hole: one of its entries is nil. ") + hole;
    return "the list has an entry called '" + form_letters(name) +
           "' among its entries. A list takes only values in order, without names, for example "
           "{\"Quay\", \"Ember\"}: take the name away, or move it out of the list.";
}

/// A list, or the empty table of a script, which may be either.
bool is_list(const json& in) {
    return in.is_array() || (in.is_object() && in.empty());
}

class item_reader {
public:
    item_reader(sequence::json_reader& in, const sequence::picture_source& pictures,
                const core::layout_space& space)
        : in_(in), pictures_(pictures), space_(space) {}

    /// Reads a list of items. `where` is the item (or the tab) they are in, empty for the form's
    /// own.
    bool items(const json& at, std::string_view key, std::vector<form_item>& out,
               const std::string& where, form_part inside, int depth) {
        const auto list = at.find(key);
        if (list != at.end())
            if (const auto fault =
                    list_fault(*list, "For an item that is only there at times, write "
                                      "false, for example docked and {button = "
                                      "\"Undock\"} or false.");
                !fault.empty())
                return in_.fail(where, in_marks(key) + ": " + fault);
        if (list == at.end() || !is_list(*list))
            return in_.fail(where, in_marks(key) + " must be a list of items, for example " +
                                       std::string(key) + " = {{button = \"Done\"}}.");
        if (depth > ceilings::depth)
            return in_.fail(where, "items are inside one another more than " +
                                       std::to_string(ceilings::depth) +
                                       " deep, which is the most a page can have.");
        int number = 0;
        for (const auto& given : *list) {
            ++number;
            if (given.is_boolean() && !given.get<bool>())
                continue; // (one that is not there now)
            out.emplace_back();
            if (!item(given, out.back(),
                      (where.empty() ? "item " : where + ", its item ") + std::to_string(number),
                      inside, depth))
                return false;
        }
        return true;
    }

    /// Reads words at `key`, in the page's letters.
    /// (`lines`: they are wrapped, and may have ends of lines in them.)
    bool words(const json& at, std::string_view key, std::string& out, const std::string& where,
               bool needed = false, bool lines = false) {
        const auto found = at.find(key);
        if (found == at.end())
            return needed ? in_.fail(where, in_marks(key) +
                                                " is needed: the words it shows, for "
                                                "example " +
                                                std::string(key) + " = \"Fuel\".")
                          : true;
        return one_text(*found, out, where, in_marks(key), lines);
    }

    bool one_text(const json& in, std::string& out, const std::string& where,
                  const std::string& what, bool lines = false) {
        if (in.is_number_integer()) {
            out = in.dump();
            return true;
        }
        if (!in.is_string() || in.get_ref<const std::string&>().size() > ceilings::text_bytes)
            return in_.fail(where, what + " must be words, or a whole number, of at most " +
                                       std::to_string(ceilings::text_bytes) + " bytes.");
        const auto& text = in.get_ref<const std::string&>();
        out = lines ? form_letters(text) : one_line(text);
        return true;
    }

    bool names(const json& in, std::vector<std::string>& out, const std::string& where,
               const std::string& what, int most) {
        if (const auto fault = list_fault(in); !fault.empty())
            return in_.fail(where, what + ": " + fault);
        if (!in.is_array() || in.empty() || in.size() > static_cast<std::size_t>(most))
            return in_.fail(where, what + " must be a list of 1 to " + std::to_string(most) +
                                       " names, for example {\"Quay\", \"Ember\"}.");
        for (std::size_t i = 0; i < in.size(); ++i) {
            out.emplace_back();
            if (!one_text(in[i], out.back(), where, what + " entry " + std::to_string(i + 1)))
                return false;
        }
        return true;
    }

    bool rows(const json& in, std::size_t columns, std::vector<form_row>& out,
              const std::string& where) {
        if (const auto fault = list_fault(in); !fault.empty())
            return in_.fail(where, "the rows: " + fault);
        if (!is_list(in) || in.size() > static_cast<std::size_t>(ceilings::rows))
            return in_.fail(where, "the rows must be a list of at most " +
                                       std::to_string(ceilings::rows) +
                                       " rows, for example {\"Fuel\", \"Lamp oil\"}.");
        for (std::size_t i = 0; i < in.size(); ++i) {
            out.emplace_back();
            if (!row(in[i], columns, out.back(),
                     (where.empty() ? "row " : where + " row ") + std::to_string(i + 1)))
                return false;
        }
        return true;
    }

private:
    bool row(const json& in, std::size_t columns, form_row& out, const std::string& where) {
        const json* cells = &in;
        if (in.is_object() && !in.empty()) {
            bool numbered = false, named = false;
            for (auto at = in.begin(); at != in.end(); ++at)
                (entry_number(at.key()).empty() ? named : numbered) = true;
            if (numbered && named)
                return in_.fail(where,
                                "a row is either a list of words or a table with 'cells', not "
                                "both at once, and no word of it may be nil: write, for "
                                "example, {cells = {\"Fuel\", 4}, enabled = false}.");
            if (numbered)
                return in_.fail(where, list_fault(in));
            if (!known_keys(in_, in, {"cells", "enabled", "why", "tip"}, where) ||
                !in_.flag(in, "enabled", out.enabled, where) ||
                !words(in, "why", out.why, where, false, true) ||
                !words(in, "tip", out.tip, where, false, true))
                return false;
            const auto found = in.find("cells");
            if (found == in.end())
                return in_.fail(where, "'cells' is needed: the words of the row, for example "
                                       "{cells = {\"Fuel\", 4}, enabled = false}.");
            cells = &*found;
            if (const auto fault = list_fault(*cells); !fault.empty())
                return in_.fail(where, "'cells': " + fault);
        }
        if (!cells->is_array()) {
            out.cells.emplace_back();
            if (cells->is_object())
                return in_.fail(where, "a row must be words, a whole number, or a list of them, "
                                       "for example {\"Fuel\", 4}.");
            if (!one_text(*cells, out.cells.back(), where, "the row"))
                return false;
        } else {
            for (std::size_t c = 0; c < cells->size() && c <= columns; ++c) {
                out.cells.emplace_back();
                if (!one_text((*cells)[c], out.cells.back(), where,
                              "cell " + std::to_string(c + 1)))
                    return false;
            }
        }
        if (out.cells.size() > columns)
            return in_.fail(where, "the row has more cells than the list has columns, which is " +
                                       std::to_string(columns) + ".");
        out.cells.resize(columns);
        return true;
    }

    /// Every key an item of any kind may have.
    static constexpr std::string_view shared[] = {"id",    "enabled", "why", "tip",
                                                  "width", "at",      "look"};

    bool options(const json& at, form_item& out, const std::string& where, form_part inside) {
        auto& o = out.options;
        const std::string kind = a_part(out.part);
        if (!worked(out.part) && at.contains("tip"))
            return in_.fail(where,
                            "only an item the player works has a 'tip': " + kind + " shows none.");
        if (!worked(out.part) && !holds_others(out.part))
            for (const char* const key : {"enabled", "why"})
                if (at.contains(key))
                    return in_.fail(where,
                                    kind + " cannot be greyed, and has no " + in_marks(key) +
                                        ". What the player works can be, and a panel, a row, a "
                                        "column or a grid with all in it.");
        if (!in_.flag(at, "enabled", o.enabled, where) ||
            !words(at, "why", o.why, where, false, true) ||
            !words(at, "tip", o.tip, where, false, true) || !in_.words(at, "look", o.look, where))
            return false;
        if (!o.look.empty() && (o.look != danger || out.part != form_part::button))
            return in_.fail(where, "'look' can only be \"danger\", and only a button can have it.");
        return named(at, out, where) && placed(at, out, where, inside);
    }

    /// What the item is kept by from one description of the page to the next: its `id`, or else its
    /// kind and its words.
    bool named(const json& at, form_item& out, const std::string& where) {
        auto& id = out.options.id;
        if (const auto given = at.find("id"); given != at.end()) {
            if (!given->is_string() || !form_id(given->get_ref<const std::string&>()))
                return in_.fail(where, "'id' must be 1 to 24 lower case letters, digits and '_', "
                                       "starting with a letter, for example id = \"fuel_wanted\".");
            id = given->get<std::string>();
        } else if (out.part == form_part::panel) {
            id = "panel:" + std::to_string(++panels_); // (its title may change)
            return true;
        } else if (!worked(out.part)) {
            return true;
        } else {
            // (An id is a path's part: no '/' in it.)
            id = std::string(form_part_name(out.part)) + ":";
            for (const char c : out.text)
                id += c == '/'   ? std::string("%2f")
                      : c == '%' ? std::string("%25")
                                 : std::string(1, c);
        }
        const auto [first, added] = ids_.emplace(id, where);
        if (added)
            return true;
        if (at.contains("id"))
            return in_.fail(where, "it has the same id as " + first->second + ": " + in_marks(id) +
                                       ". Give each an id of its own.");
        if (out.part == form_part::list || out.part == form_part::tabs)
            return in_.fail(
                where, "it is the second " +
                           std::string(out.part == form_part::list ? "list" : "strip of tabs") +
                           " with no 'id', as " + first->second +
                           " is, and the page could not tell them apart. Give one of "
                           "them an id, for example id = \"second\".");
        return in_.fail(where,
                        "it is the same as " + first->second + ", " + a_part(out.part) +
                            " with the same words, and the page could not tell them apart. Give "
                            "one of them an id, for example id = \"second\".");
    }

    bool placed(const json& at, form_item& out, const std::string& where, form_part inside) {
        auto& o = out.options;
        const std::string kind = a_part(out.part);
        if (const auto width = at.find("width"); width != at.end()) {
            if (inside != form_part::row)
                return in_.fail(where,
                                "'width' is only for an item directly in a row, which it "
                                "shares with the others there. Put the item in one, for "
                                "example {row = {{button = \"Go\", width = 100}}}, or give it a "
                                "place with 'at'.");
            if (width->is_string() && width->get_ref<const std::string&>() == "fit") {
                if (out.part != form_part::words && out.part != form_part::button &&
                    out.part != form_part::picture)
                    return in_.fail(where,
                                    "width = \"fit\" is only for words, a button and a "
                                    "picture, which have a width of their own: " +
                                        kind +
                                        " needs a whole number from 1 to 4096, for example "
                                        "width = 200, or no 'width', for a share of the row.");
                o.width = ui::fit_width;
            } else if (sequence::whole_between(*width, 1, 4096)) {
                o.width = width->get<int>();
            } else {
                return in_.fail(where, "'width' must be a whole number from 1 to 4096, or \"fit\" "
                                       "for as wide as its words.");
            }
        }
        if (const auto place = at.find("at"); place != at.end()) {
            if (!place->is_array() || place->size() != 4 ||
                !std::ranges::all_of(
                    *place, [](const json& v) { return sequence::whole_between(v, 0, 4096); }) ||
                (*place)[2].get<int>() < 1 || (*place)[3].get<int>() < 1)
                return in_.fail(where, "'at' must be the x, y, width and height of a place on the "
                                       "page, for example at = {20, 300, 120, 20}.");
            o.at = render::rect{(*place)[0].get<int>(), (*place)[1].get<int>(),
                                (*place)[2].get<int>(), (*place)[3].get<int>()};
            if (o.at->x + o.at->w > space_.width || o.at->y + o.at->h > space_.height)
                return in_.fail(where,
                                "'at' reaches outside the page, which is " +
                                    std::to_string(space_.width) + " wide and " +
                                    std::to_string(space_.height) +
                                    " high: x and width together, and y and height together, "
                                    "can be no more than that.");
        }
        return true;
    }

    /// Whether `at` has no key but its kind's, the ones every item may have and `own`.
    bool only(const json& at, form_part part, std::initializer_list<std::string_view> own,
              const std::string& where) {
        for (auto entry = at.begin(); entry != at.end(); ++entry) {
            const std::string& key = entry.key();
            if (key == form_part_name(part) || std::ranges::find(shared, key) != std::end(shared) ||
                std::ranges::find(own, key) != own.end())
                continue;
            std::string all;
            for (const auto k : own)
                all += std::string(k) + ", ";
            const auto number = entry_number(key);
            return in_.fail(
                where, a_part(part) +
                           (number.empty() ? " has nothing called " + in_marks(form_letters(key))
                                           : " takes no value without a name, as its entry " +
                                                 std::string(number) + " is") +
                           ". It takes " + all + "id, enabled, why, tip, width, at and look.");
        }
        return true;
    }

    /// Reads the function `key` names, if it is there.
    bool function(const json& at, const char* key, form_item& out, const std::string& where) {
        const auto given = at.find(key);
        if (given == at.end())
            return true;
        if (!given->is_object() || !given->contains(form_function))
            return in_.fail(where, in_marks(key) + " must be a function, for example " + key +
                                       " = function() return \"close\" end.");
        out.function = given->at(form_function).get<int>();
        return true;
    }

    bool item(const json& at, form_item& out, const std::string& number, form_part inside,
              int depth) {
        std::string all;
        const part_entry* found = nullptr;
        for (const auto& p : parts) {
            all += (all.empty() ? "" : ", ") + std::string(p.name);
            if (!at.is_object() || !at.contains(p.name))
                continue;
            if (found)
                return in_.fail(number, "it is both " + a_part(found->part) + " and " +
                                            a_part(p.part) +
                                            ". An item is one thing: make two of it.");
            found = &p;
        }
        if (!found)
            return in_.fail(number, "an item is a table with one of these keys, which says what it "
                                    "is: " +
                                        all + ". For example {button = \"Done\"}.");
        if (++count_ > ceilings::items)
            return in_.fail(number, "the page has more than " + std::to_string(ceilings::items) +
                                        " items, which is the most it can have.");
        out.part = found->part;
        const std::string kind = a_part(out.part);
        // (What an item says is wrong names it by its words, where it has any.)
        std::string where = number + " (" + kind + ")";
        const bool labelled = !holds_others(out.part) || out.part == form_part::panel;
        if (labelled && out.part != form_part::picture && out.part != form_part::tabs &&
            out.part != form_part::list) {
            if (!words(at, found->name, out.text, where, true, out.part == form_part::words))
                return false;
            if (!out.text.empty())
                where = number + " (" + kind + " \"" + one_line(out.text.substr(0, 40)) + "\")";
        }
        if (inside == form_part::grid &&
            (holds_others(out.part) || out.part == form_part::tabs || out.part == form_part::list))
            return in_.fail(where, "a grid holds items of one line each: " + kind +
                                       " cannot be in it. Put it in a row or a column.");
        return options(at, out, where, inside) && own_keys(at, out, where, depth);
    }

    bool own_keys(const json& at, form_item& out, const std::string& where, int depth) {
        const auto part = out.part;
        out.value_given = at.contains("value");
        switch (part) {
        case form_part::words:
            return only(at, part, {}, where);
        case form_part::button:
            return only(at, part, {"choose"}, where) && function(at, "choose", out, where);
        case form_part::toggle: {
            bool on = false;
            if (!only(at, part, {"value", "change", "style"}, where) ||
                !in_.flag(at, "value", on, where))
                return false;
            out.value = on ? 1 : 0;
            if (at.contains("style")) {
                std::string name;
                if (!in_.words(at, "style", name, where))
                    return false;
                out.options.style = ui::toggle_style_of(name);
                if (!out.options.style)
                    return in_.fail(where, "'style': " + ui::no_such_toggle_style(name));
            }
            return function(at, "change", out, where);
        }
        case form_part::slider:
            if (!only(at, part, {"value", "min", "max", "step", "change"}, where))
                return false;
            for (const char* const key : {"min", "max"})
                if (!at.contains(key))
                    return in_.fail(where, "a slider needs its range, 'min' and 'max', for example "
                                           "min = 0, max = 20.");
            if (!in_.number(at, "min", -1'000'000, 1'000'000, out.low, where) ||
                !in_.number(at, "max", -1'000'000, 1'000'000, out.high, where) ||
                !in_.number(at, "step", 1, 1'000'000, out.step, where))
                return false;
            if (out.high <= out.low)
                return in_.fail(where, "'max' must be more than 'min', for example min = 0, "
                                       "max = 20.");
            out.value = out.low;
            return in_.number(at, "value", out.low, out.high, out.value, where) &&
                   function(at, "change", out, where);
        case form_part::choice:
            return only(at, part, {"value", "choices", "change"}, where) &&
                   names(at.value("choices", json()), out.names, where, "'choices'",
                         ceilings::choices) &&
                   place_of_value(at, out, where) && function(at, "change", out, where);
        case form_part::text_field:
            out.count = 24;
            if (!only(at, part, {"value", "letters", "change"}, where) ||
                !in_.number(at, "letters", 1, ceilings::letters, out.count, where) ||
                !words(at, "value", out.typed, where))
                return false;
            if (out.typed.size() > static_cast<std::size_t>(out.count))
                return in_.fail(where, "'value' is longer than the " + std::to_string(out.count) +
                                           " letters the text field takes ('letters').");
            return function(at, "change", out, where);
        case form_part::picture: {
            if (!only(at, part, {"cut"}, where) ||
                !read_control_picture(in_, pictures_, at, "picture", out.image, where))
                return false;
            if (!out.image)
                return in_.fail(where, "'picture' must be the name of a picture of pictures/, for "
                                       "example picture = \"frame\".");
            if (!at.contains("cut"))
                return true;
            render::rect cut{};
            if (!read_control_cut(in_, at, cut, where))
                return false;
            out.image = cut_out(*out.image, cut);
            return out.image ||
                   in_.fail(where, "the 'cut' does not fit: it must lie inside the picture, and be "
                                   "at least 1 wide and high.");
        }
        case form_part::tabs: {
            const auto& list = at.at("tabs");
            if (!only(at, part, {"value", "change"}, where))
                return false;
            if (const auto fault = list_fault(list); !fault.empty())
                return in_.fail(where, "'tabs': " + fault);
            if (!list.is_array() || list.empty() || list.size() > ceilings::tabs)
                return in_.fail(where, "'tabs' must be a list of 1 to " +
                                           std::to_string(ceilings::tabs) +
                                           " tabs, for example {{text = \"Cargo\", items = {}}}.");
            for (std::size_t i = 0; i < list.size(); ++i) {
                const std::string tab_where = where + ", its tab " + std::to_string(i + 1);
                out.names.emplace_back();
                out.children.emplace_back().part = form_part::column;
                if (!known_keys(in_, list[i], {"text", "items"}, tab_where) ||
                    !words(list[i], "text", out.names.back(), tab_where, true) ||
                    !items(list[i], "items", out.children.back().children, tab_where,
                           form_part::column, depth + 1))
                    return false;
            }
            return place_of_value(at, out, where) && function(at, "change", out, where);
        }
        case form_part::list:
            return list(at, out, where) && function(at, "choose", out, where);
        case form_part::grid:
            out.count = 2;
            return only(at, part, {"columns"}, where) &&
                   in_.number(at, "columns", 1, ceilings::columns, out.count, where) &&
                   items(at, "grid", out.children, where, part, depth + 1);
        case form_part::panel:
            return only(at, part, {"items"}, where) &&
                   items(at, "items", out.children, where, part, depth + 1);
        case form_part::column:
        case form_part::row:
            return only(at, part, {}, where) &&
                   items(at, form_part_name(part), out.children, where, part, depth + 1);
        }
        return false;
    }

    /// `value`: which of the names is chosen, from 1.
    bool place_of_value(const json& at, form_item& out, const std::string& where) {
        int place = 1;
        if (!in_.number(at, "value", 1, static_cast<int>(out.names.size()), place, where))
            return false;
        out.value = place - 1;
        return true;
    }

    bool list(const json& at, form_item& out, const std::string& where) {
        out.count = 6;
        if (!only(at, out.part, {"lines", "columns", "value", "choose"}, where) ||
            !in_.number(at, "lines", 1, 100, out.count, where))
            return false;
        if (const auto columns = at.find("columns"); columns != at.end()) {
            if (const auto fault = list_fault(*columns); !fault.empty())
                return in_.fail(where, "'columns': " + fault);
            if (!columns->is_array() || columns->empty() || columns->size() > ceilings::columns)
                return in_.fail(where, "'columns' must be a list of 1 to " +
                                           std::to_string(ceilings::columns) +
                                           " columns, for example {{text = \"Item\", share = 3}, "
                                           "{text = \"Price\"}}.");
            for (std::size_t i = 0; i < columns->size(); ++i) {
                const std::string column_where = where + ", its column " + std::to_string(i + 1);
                out.titles.emplace_back();
                out.shares.push_back(1);
                if (!known_keys(in_, (*columns)[i], {"text", "share"}, column_where) ||
                    !words((*columns)[i], "text", out.titles.back(), column_where, true) ||
                    !in_.number((*columns)[i], "share", 1, 100, out.shares.back(), column_where))
                    return false;
            }
        } else {
            out.shares = {1};
        }
        return rows(at.at("list"), out.shares.size(), out.rows, where) &&
               in_.number(at, "value", 0, static_cast<int>(out.rows.size()), out.value, where);
    }

    sequence::json_reader& in_;
    const sequence::picture_source& pictures_;
    core::layout_space space_;
    std::map<std::string, std::string, std::less<>> ids_; ///< and the item each is of
    int count_ = 0, panels_ = 0;
};

/// Reads the palette and the look.
bool read_colours(sequence::json_reader& in, const json& keys, const form_sources& from,
                  form_look& out) {
    if (!read_control_picture(in, from.pictures, keys, "palette", out.palette, ""))
        return false;
    if (!out.palette)
        out.palette = from.palette;
    if (!out.palette || !out.palette->pal)
        return in.fail("", "'palette' is needed: the name of a picture of pictures/ whose palette "
                           "the page is drawn in, for example \"frame\".");
    std::string scheme;
    if (!in.words(keys, "scheme", scheme, ""))
        return false;
    if (!scheme.empty() && ui::scheme_index(scheme) < 0)
        return in.fail("", "'scheme': " + ui::no_such_scheme(scheme));
    look_colours colours;
    colours.palette = &*out.palette->pal;
    colours.scheme = scheme;
    colours.find_default = true;
    colours.over = &keys;
    colours.over_name = "";
    json skin = json::object();
    std::string where = "skin";
    if (const auto given = keys.find("skin"); given != keys.end()) {
        if (given->is_string()) {
            auto read = read_control_skin_file(from.files, given->get<std::string>());
            if (!read)
                return in.fail("skin", read.error().message);
            skin = std::move(*read);
            where = control_skin_path(given->get<std::string>());
        } else if (given->is_object()) {
            skin = *given;
        } else {
            return in.fail("skin", "it must be the name of a file of layouts/control_skins/, for "
                                   "example \"pictures\", or the skin itself.");
        }
    }
    return read_controls_look(in, once_each(from.pictures), skin, colours, out.look, where, false);
}

/// The file of a form's look.
core::result<json> read_look_file(const control_files& files, const std::string& path) {
    const auto bytes = files ? files(path) : std::nullopt;
    if (!bytes)
        return core::fail(core::errc::not_found,
                          "'layout' names the file " + path +
                              ", and there is none. Write it, or leave 'layout' out and give the "
                              "look in the page's own table (palette, skin, scheme and so on).");
    const std::string text(bytes->begin(), bytes->end());
    auto page = json::parse(text, nullptr, false);
    if (page.is_discarded())
        return core::fail(core::errc::bad_format,
                          path + ": the file is not JSON" + core::json_fault_note(text));
    if (!page.is_object())
        return core::fail(core::errc::bad_format,
                          path + ": the file must hold one object, for example {\"palette\": "
                                 "\"frame\"}.");
    return page;
}

} // namespace

std::string_view form_part_name(form_part part) {
    return std::ranges::find(parts, part, &part_entry::part)->name;
}

std::string form_look_path(std::string_view name) {
    return "layouts/controls/" + std::string(name) + ".json";
}

bool form_id(std::string_view id) {
    const auto lower = [](char c) { return c >= 'a' && c <= 'z'; };
    return !id.empty() && id.size() <= 24 && lower(id.front()) &&
           std::ranges::all_of(
               id, [&](char c) { return lower(c) || (c >= '0' && c <= '9') || c == '_'; });
}

std::string form_letters(std::string_view text) {
    std::string out;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '\n' || (byte >= 0x20 && byte < 0x7F))
            out += c;
        else if (byte < 0x20 || byte == 0x7F)
            out += ' ';
        else if ((byte & 0xC0) != 0x80) // (one mark for a whole character of several bytes)
            out += '?';
    }
    return out;
}

std::string one_line(std::string_view text) {
    auto out = form_letters(text);
    std::ranges::replace(out, '\n', ' ');
    return out;
}

core::result<form_look_asked> form_look_of(const json& form, const form_sources& from) {
    form_look_asked out;
    if (const auto layout = form.find("layout"); layout != form.end()) {
        if (!layout->is_string() || !form_id(layout->get_ref<const std::string&>()))
            return core::fail(core::errc::invalid,
                              "'layout' must be the name of a file of layouts/controls/: 1 to 24 "
                              "lower case letters, digits and '_', for example layout = "
                              "\"order_book\" for layouts/controls/order_book.json.");
        const std::string path = form_look_path(layout->get<std::string>());
        auto file = read_look_file(from.files, path);
        if (!file)
            return std::unexpected(file.error());
        out.keys = std::move(*file);
        out.what = path;
    }
    bool over = false;
    for (const char* const key : look_keys)
        if (const auto given = form.find(key); given != form.end()) {
            over = over || !out.keys.empty();
            out.keys[key] = *given;
        }
    if (over && form.contains("layout"))
        out.what += " with what the page's function gives over it";
    return out;
}

core::result<form_look> read_form_look(const form_look_asked& asked, const form_sources& from) {
    sequence::json_reader in(asked.what);
    form_look out;
    out.space = from.space;
    const auto read = [&] {
        if (!known_keys(in, asked.keys,
                        {"space", "shape", "area", "palette", "skin", "scheme", "theme", "toggles"},
                        "") ||
            !in.space(asked.keys, out.space, ""))
            return false;
        const int margin = out.space.height / 20;
        out.area = {margin, margin, out.space.width - 2 * margin, out.space.height - 2 * margin};
        if (const auto area = asked.keys.find("area"); area != asked.keys.end()) {
            json as_cut = json::object();
            as_cut["cut"] = *area;
            sequence::json_reader quiet(asked.what);
            if (!read_control_cut(quiet, as_cut, out.area, "") || out.area.w < 16 ||
                out.area.h < 16 || out.area.x + out.area.w > out.space.width ||
                out.area.y + out.area.h > out.space.height)
                return in.fail("", "'area' must be the x, y, width and height of the part of the "
                                   "page the controls are laid out in, inside its 'space', for "
                                   "example [20, 20, 600, 320].");
        }
        return read_colours(in, asked.keys, from, out);
    };
    if (!read())
        return std::unexpected(in.error());
    return out;
}

core::result<form_item> read_form_items(const json& form, const core::layout_space& space,
                                        const sequence::picture_source& pictures) {
    sequence::json_reader in("form");
    form_item out;
    out.part = form_part::column;
    const auto read = [&] {
        if (!form.is_object())
            return in.fail("", "a page is a table.");
        for (auto at = form.begin(); at != form.end(); ++at)
            if (at.key() != "kind" && at.key() != "title" && at.key() != "layout" &&
                at.key() != "items" &&
                std::ranges::find(look_keys, at.key()) == std::end(look_keys))
                return in.fail(
                    "", (entry_number(at.key()).empty()
                             ? "a form has nothing called " + in_marks(form_letters(at.key()))
                             : "a form takes no value without a name, as its entry " +
                                   std::string(entry_number(at.key())) + " is") +
                            ". It takes title, items, layout, palette, skin, scheme, "
                            "theme, toggles, space, shape and area.");
        item_reader reader(in, pictures, space);
        std::string title;
        if (!reader.words(form, "title", title, ""))
            return false;
        if (!title.empty()) {
            auto& heading = out.children.emplace_back();
            heading.text = title;
        }
        return reader.items(form, "items", out.children, "", form_part::column, 1);
    };
    if (!read())
        return std::unexpected(in.error());
    return out;
}

} // namespace starspeed::games::screens
