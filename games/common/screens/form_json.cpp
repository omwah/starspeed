#include "games/common/screens/form_json.h"

#include "core/json_fault.h"
#include "core/words.h"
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
        return core::tr("form_json.item_words");
    case form_part::text_field:
        return core::tr("form_json.text_field");
    case form_part::tabs:
        return core::tr("form_json.strip_tabs");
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
std::string list_fault(const json& in,
                       const std::string& hole = core::tr("form_json.give_every_entry")) {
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
        return core::tr("form_json.list_has_hole_one_entries", {hole});
    return core::tr("form_json.list_has_entry_called_among", {form_letters(name)});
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
                    list_fault(*list, core::tr("form_json.item_only_there_times_write").c_str());
                !fault.empty())
                return in_.fail(where, in_marks(key) + ": " + fault);
        if (list == at.end() || !is_list(*list))
            return in_.fail(where, core::tr("form_json.must_list_items_button_done",
                                            {in_marks(key), std::string(key)}));
        if (depth > ceilings::depth)
            return in_.fail(where, core::tr("form_json.items_inside_one_another_more",
                                            {std::to_string(ceilings::depth)}));
        int number = 0;
        for (const auto& given : *list) {
            ++number;
            if (given.is_boolean() && !given.get<bool>())
                continue; // (one that is not there now)
            out.emplace_back();
            if (!item(given, out.back(),
                      (where.empty() ? "item " : core::tr("form_json.item", {where})) +
                          std::to_string(number),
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
            return needed ? in_.fail(where, core::tr("form_json.needed_words_shows_fuel",
                                                     {in_marks(key), std::string(key)}))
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
            return in_.fail(where, core::tr("form_json.must_words_whole_number_most",
                                            {what, std::to_string(ceilings::text_bytes)}));
        const auto& text = in.get_ref<const std::string&>();
        out = lines ? form_letters(text) : one_line(text);
        return true;
    }

    bool names(const json& in, std::vector<std::string>& out, const std::string& where,
               const std::string& what, int most) {
        if (const auto fault = list_fault(in); !fault.empty())
            return in_.fail(where, what + ": " + fault);
        if (!in.is_array() || in.empty() || in.size() > static_cast<std::size_t>(most))
            return in_.fail(
                where, core::tr("form_json.must_list_1_names_quay", {what, std::to_string(most)}));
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
            return in_.fail(where, core::tr("form_json.rows", {fault}));
        if (!is_list(in) || in.size() > static_cast<std::size_t>(ceilings::rows))
            return in_.fail(where, core::tr("form_json.rows_must_list_most_rows",
                                            {std::to_string(ceilings::rows)}));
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
                return in_.fail(where, core::tr("form_json.row_either_list_words_table"));
            if (numbered)
                return in_.fail(where, list_fault(in));
            if (!known_keys(in_, in, {"cells", "enabled", "why", "tip", "colour"}, where) ||
                !in_.colour(in, "colour", out.colour, where) ||
                !in_.flag(in, "enabled", out.enabled, where) ||
                !words(in, "why", out.why, where, false, true) ||
                !words(in, "tip", out.tip, where, false, true))
                return false;
            const auto found = in.find("cells");
            if (found == in.end())
                return in_.fail(where, core::tr("form_json.cells_needed_words_row_cells"));
            cells = &*found;
            if (const auto fault = list_fault(*cells); !fault.empty())
                return in_.fail(where, core::tr("form_json.cells", {fault}));
        }
        if (!cells->is_array()) {
            out.cells.emplace_back();
            if (cells->is_object())
                return in_.fail(where, core::tr("form_json.row_must_words_whole_number"));
            if (!one_text(*cells, out.cells.back(), where, core::tr("form_json.row")))
                return false;
        } else {
            for (std::size_t c = 0; c < cells->size() && c <= columns; ++c) {
                out.cells.emplace_back();
                out.cell_colours.push_back(-1);
                const std::string what = "cell " + std::to_string(c + 1);
                const auto& cell = (*cells)[c];
                // (Words with a colour of their own: {text = "4", colour = "gold"}.)
                const bool coloured = cell.is_object() && !cell.empty();
                if (coloured &&
                    (!known_keys(in_, cell, {"text", "colour"}, where + " " + what) ||
                     !in_.colour(cell, "colour", out.cell_colours.back(), where + " " + what)))
                    return false;
                if (coloured ? !words(cell, "text", out.cells.back(), where + " " + what, true)
                             : !one_text(cell, out.cells.back(), where, what))
                    return false;
            }
        }
        if (out.cells.size() > columns)
            return in_.fail(
                where, core::tr("form_json.row_has_more_cells_than", {std::to_string(columns)}));
        out.cells.resize(columns);
        return true;
    }

    /// Every key an item of any kind may have.
    static constexpr std::string_view shared[] = {"id", "enabled", "why",    "tip",         "width",
                                                  "at", "look",    "colour", "value_colour"};

    bool options(const json& at, form_item& out, const std::string& where, form_part inside) {
        auto& o = out.options;
        const std::string kind = a_part(out.part);
        if (!worked(out.part) && at.contains("tip"))
            return in_.fail(where, core::tr("form_json.only_item_player_works_has", {kind}));
        if (!worked(out.part) && !holds_others(out.part))
            for (const char* const key : {"enabled", "why"})
                if (at.contains(key))
                    return in_.fail(where, core::tr("form_json.cannot_greyed_has_no_what",
                                                    {kind, in_marks(key)}));
        if (!in_.flag(at, "enabled", o.enabled, where) ||
            !words(at, "why", o.why, where, false, true) ||
            !words(at, "tip", o.tip, where, false, true) || !in_.words(at, "look", o.look, where))
            return false;
        if (!o.look.empty() && (o.look != danger || out.part != form_part::button))
            return in_.fail(where, core::tr("form_json.look_can_only_danger_only"));
        if (at.contains("colour") && (out.part == form_part::picture ||
                                      (holds_others(out.part) && out.part != form_part::panel)))
            return in_.fail(where, core::tr("form_json.colour_only_of_words", {kind}));
        if (at.contains("value_colour") && out.part != form_part::toggle &&
            out.part != form_part::slider && out.part != form_part::choice &&
            out.part != form_part::text_field)
            return in_.fail(where, core::tr("form_json.value_colour_only_of_value", {kind}));
        return in_.colour(at, "colour", o.colour, where) &&
               in_.colour(at, "value_colour", o.value_colour, where) && named(at, out, where) &&
               placed(at, out, where, inside);
    }

    /// What the item is kept by from one description of the page to the next: its `id`, or else its
    /// kind and its words.
    bool named(const json& at, form_item& out, const std::string& where) {
        auto& id = out.options.id;
        if (const auto given = at.find("id"); given != at.end()) {
            if (!given->is_string() || !form_id(given->get_ref<const std::string&>()))
                return in_.fail(where, core::tr("form_json.id_must_1_24_lower"));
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
            return in_.fail(
                where, core::tr("form_json.has_same_id_give_each", {first->second, in_marks(id)}));
        if (out.part == form_part::list || out.part == form_part::tabs)
            return in_.fail(where, core::tr("form_json.second_no_id_page_could",
                                            {std::string(out.part == form_part::list
                                                             ? core::tr("form_json.list")
                                                             : core::tr("form_json.strip_tabs_2")),
                                             first->second}));
        return in_.fail(where, core::tr("form_json.same_same_words_page_could",
                                        {first->second, a_part(out.part)}));
    }

    bool placed(const json& at, form_item& out, const std::string& where, form_part inside) {
        auto& o = out.options;
        const std::string kind = a_part(out.part);
        if (const auto width = at.find("width"); width != at.end()) {
            if (inside != form_part::row)
                return in_.fail(where, core::tr("form_json.width_only_item_directly_row"));
            if (width->is_string() && width->get_ref<const std::string&>() == "fit") {
                if (out.part != form_part::words && out.part != form_part::button &&
                    out.part != form_part::picture)
                    return in_.fail(where,
                                    core::tr("form_json.width_fit_only_words_button", {kind}));
                o.width = ui::fit_width;
            } else if (sequence::whole_between(*width, 1, 4096)) {
                o.width = width->get<int>();
            } else {
                return in_.fail(where, core::tr("form_json.width_must_whole_number_from"));
            }
        }
        if (const auto place = at.find("at"); place != at.end()) {
            if (!place->is_array() || place->size() != 4 ||
                !std::ranges::all_of(
                    *place, [](const json& v) { return sequence::whole_between(v, 0, 4096); }) ||
                (*place)[2].get<int>() < 1 || (*place)[3].get<int>() < 1)
                return in_.fail(where, core::tr("form_json.must_x_y_width_height"));
            o.at = render::rect{(*place)[0].get<int>(), (*place)[1].get<int>(),
                                (*place)[2].get<int>(), (*place)[3].get<int>()};
            if (o.at->x + o.at->w > space_.width || o.at->y + o.at->h > space_.height)
                return in_.fail(
                    where, core::tr("form_json.reaches_outside_page_which_wide",
                                    {std::to_string(space_.width), std::to_string(space_.height)}));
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
                where, core::tr("form_json.takes_id_enabled_why_tip",
                                {a_part(part),
                                 (number.empty() ? core::tr("form_json.has_nothing_called",
                                                            {in_marks(form_letters(key))})
                                                 : core::tr("form_json.takes_no_value_without_name",
                                                            {std::string(number)})),
                                 all}));
        }
        return true;
    }

    /// Reads the function `key` names, if it is there.
    bool function(const json& at, const char* key, form_item& out, const std::string& where) {
        const auto given = at.find(key);
        if (given == at.end())
            return true;
        if (!given->is_object() || !given->contains(form_function))
            return in_.fail(where, core::tr("form_json.must_function_function_return_close",
                                            {in_marks(key), key}));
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
                return in_.fail(number, core::tr("form_json.both_item_one_thing_make",
                                                 {a_part(found->part), a_part(p.part)}));
            found = &p;
        }
        if (!found)
            return in_.fail(number, core::tr("form_json.item_table_one_these_keys", {all}));
        if (++count_ > ceilings::items)
            return in_.fail(number, core::tr("form_json.page_has_more_than_items",
                                             {std::to_string(ceilings::items)}));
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
            return in_.fail(where, core::tr("form_json.grid_holds_items_one_line", {kind}));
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
                    return in_.fail(where,
                                    core::tr("form_json.style", {ui::no_such_toggle_style(name)}));
            }
            return function(at, "change", out, where);
        }
        case form_part::slider:
            if (!only(at, part, {"value", "min", "max", "step", "change"}, where))
                return false;
            for (const char* const key : {"min", "max"})
                if (!at.contains(key))
                    return in_.fail(where, core::tr("form_json.slider_needs_range_min_max"));
            if (!in_.number(at, "min", -1'000'000, 1'000'000, out.low, where) ||
                !in_.number(at, "max", -1'000'000, 1'000'000, out.high, where) ||
                !in_.number(at, "step", 1, 1'000'000, out.step, where))
                return false;
            if (out.high <= out.low)
                return in_.fail(where, core::tr("form_json.max_must_more_than_min"));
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
                return in_.fail(where, core::tr("form_json.value_longer_than_letters_text",
                                                {std::to_string(out.count)}));
            return function(at, "change", out, where);
        case form_part::picture: {
            if (!only(at, part, {"cut"}, where) ||
                !read_control_picture(in_, pictures_, at, "picture", out.image, where,
                                      picture_wanted::any))
                return false;
            if (!out.image)
                return in_.fail(where, core::tr("form_json.picture_must_name_picture_pictures"));
            out.cut = {0, 0, out.image->width, out.image->height};
            if (!at.contains("cut"))
                return true;
            render::rect cut{};
            if (!read_control_cut(in_, at, cut, where))
                return false;
            if (!inside(*out.image, cut))
                return in_.fail(where, core::tr("form_json.cut_does_not_fit_must"));
            // (One in full colour is not cut out: the page keeps the part at the size it draws.)
            out.cut = cut;
            if (out.image->format == content::pixel_format::indexed8)
                out.image = cut_out(*out.image, cut);
            return true;
        }
        case form_part::tabs: {
            const auto& list = at.at("tabs");
            if (!only(at, part, {"value", "change"}, where))
                return false;
            if (const auto fault = list_fault(list); !fault.empty())
                return in_.fail(where, core::tr("form_json.tabs", {fault}));
            if (!list.is_array() || list.empty() || list.size() > ceilings::tabs)
                return in_.fail(where, core::tr("form_json.tabs_must_list_1_tabs",
                                                {std::to_string(ceilings::tabs)}));
            for (std::size_t i = 0; i < list.size(); ++i) {
                const std::string tab_where =
                    core::tr("form_json.tab", {where, std::to_string(i + 1)});
                out.names.emplace_back();
                out.children.emplace_back().part = form_part::column;
                out.part_colours.push_back(-1);
                if (!known_keys(in_, list[i], {"text", "items", "colour"}, tab_where) ||
                    !in_.colour(list[i], "colour", out.part_colours.back(), tab_where) ||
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
                return in_.fail(where, core::tr("form_json.columns", {fault}));
            if (!columns->is_array() || columns->empty() || columns->size() > ceilings::columns)
                return in_.fail(where, core::tr("form_json.columns_must_list_1_columns",
                                                {std::to_string(ceilings::columns)}));
            for (std::size_t i = 0; i < columns->size(); ++i) {
                const std::string column_where =
                    core::tr("form_json.column", {where, std::to_string(i + 1)});
                out.titles.emplace_back();
                out.shares.push_back(1);
                out.part_colours.push_back(-1);
                if (!known_keys(in_, (*columns)[i], {"text", "share", "colour"}, column_where) ||
                    !in_.colour((*columns)[i], "colour", out.part_colours.back(), column_where) ||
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
                  const std::bitset<256>& kept, form_look& out) {
    if (!read_control_picture(in, from.pictures, keys, "palette", out.palette, ""))
        return false;
    // (A picture in full colour has no palette: the page is in the game's then.)
    if (!out.palette || out.palette->format == content::pixel_format::rgba8)
        out.palette = from.palette;
    if (!out.palette || !out.palette->pal)
        return in.fail("", core::tr("form_json.palette_needed_name_picture_pictures"));
    std::string scheme;
    if (!in.words(keys, "scheme", scheme, ""))
        return false;
    if (!scheme.empty() && ui::scheme_index(scheme) < 0)
        return in.fail("", core::tr("form_json.scheme", {ui::no_such_scheme(scheme)}));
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
            return in.fail("skin", core::tr("form_json.must_name_file_layouts_control"));
        }
    }
    look_places places;
    colours.places = &places;
    if (from.in_full_colour)
        places.draw_as_they_are(*out.palette);
    const auto pictures = once_each(from.pictures);
    if (!read_controls_look(in, pictures, skin, colours, out.look, where, false))
        return false;
    out.own_colours = places.any();
    if (!places.any() || places.seen)
        return true;
    // (Again, with its colours in entries of a palette of its own.)
    places.used |= kept;
    places.put(*out.palette);
    out.look = {};
    if (!read_controls_look(in, pictures, skin, colours, out.look, where, false))
        return false;
    auto palette = std::make_shared<content::image>(*out.palette);
    palette->pal = places.found->palette();
    out.palette = std::move(palette);
    for (const auto& [entry, colour] : places.found->placed())
        out.placed.set(static_cast<std::size_t>(entry));
    out.left_out = places.found->left_out();
    return true;
}

/// The file of a form's look.
core::result<json> read_look_file(const control_files& files, const std::string& path) {
    const auto bytes = files ? files(path) : std::nullopt;
    if (!bytes)
        return core::fail(core::errc::not_found,
                          core::tr("form_json.layout_names_file_there_none", {path}));
    const std::string text(bytes->begin(), bytes->end());
    auto page = json::parse(text, nullptr, false);
    if (page.is_discarded())
        return core::fail(core::errc::bad_format,
                          core::tr("form_json.file_not_json", {path, core::json_fault_note(text)}));
    if (!page.is_object())
        return core::fail(core::errc::bad_format,
                          core::tr("form_json.file_must_hold_one_object", {path}));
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
                              core::tr("form_json.layout_must_name_file_layouts"));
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
        out.what += core::tr("form_json.what_pages_function_gives_over");
    return out;
}

core::result<form_look> read_form_look(const form_look_asked& asked, const form_sources& from,
                                       const std::bitset<256>& kept) {
    sequence::json_reader in(asked.what, from.names.get());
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
                return in.fail("", core::tr("form_json.area_must_x_y_width"));
        }
        return read_colours(in, asked.keys, from, kept, out);
    };
    if (!read())
        return std::unexpected(in.error());
    return out;
}

core::result<form_item> read_form_items(const json& form, const core::layout_space& space,
                                        const sequence::picture_source& pictures,
                                        const ui::colour_names* names) {
    sequence::json_reader in("form", names);
    form_item out;
    out.part = form_part::column;
    const auto read = [&] {
        if (!form.is_object())
            return in.fail("", core::tr("form_json.page_table"));
        for (auto at = form.begin(); at != form.end(); ++at)
            if (at.key() != "kind" && at.key() != "title" && at.key() != "layout" &&
                at.key() != "items" && at.key() != "hold" &&
                std::ranges::find(look_keys, at.key()) == std::end(look_keys))
                return in.fail("",
                               core::tr("form_json.takes_title_items_layout_palette",
                                        {(entry_number(at.key()).empty()
                                              ? core::tr("form_json.form_has_nothing_called",
                                                         {in_marks(form_letters(at.key()))})
                                              : core::tr("form_json.form_takes_no_value_without",
                                                         {std::string(entry_number(at.key()))}))}));
        item_reader reader(in, pictures, space);
        std::string title;
        if (!reader.words(form, "title", title, "") || !in.flag(form, "hold", out.hold, ""))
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
