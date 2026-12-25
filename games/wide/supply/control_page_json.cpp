#include "games/wide/supply/control_page_json.h"

#include "core/json_fault.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/control_schemes.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <utility>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;
namespace ceilings = page_ceilings;

struct part_entry {
    page_part part;
    std::string_view name;
};
constexpr part_entry parts[] = {
    {page_part::words, "words"},       {page_part::button, "button"},
    {page_part::toggle, "toggle"},     {page_part::slider, "slider"},
    {page_part::choice, "choice"},     {page_part::text_field, "text_field"},
    {page_part::picture, "picture"},   {page_part::tabs, "tabs"},
    {page_part::list, "list"},         {page_part::column, "column"},
    {page_part::row, "row"},           {page_part::grid, "grid"},
    {page_part::panel, "panel"},
};

/// The looks a control may be given beside its kind's own.
constexpr std::string_view danger = "danger";

bool holds_others(page_part part) {
    return part == page_part::column || part == page_part::row || part == page_part::grid ||
           part == page_part::panel;
}
/// Whether the control is one a player works, which a script names it by.
bool worked(page_part part) {
    return !holds_others(part) && part != page_part::words && part != page_part::picture;
}

std::string in_marks(std::string_view name) {
    return "'" + std::string(name) + "'";
}

/// A list, or the empty table of a script, which may be either.
bool is_list(const json& in) {
    return in.is_array() || (in.is_object() && in.empty());
}

class page_reader {
public:
    page_reader(sequence::json_reader& in, const sequence::picture_source& pictures)
        : in_(in), pictures_(pictures) {}

    bool controls(const json& at, std::string_view key, std::vector<page_control>& out,
                  const std::string& where, page_part inside, int depth) {
        const auto list = at.find(key);
        if (list == at.end() || !is_list(*list))
            return in_.fail(where, in_marks(key) +
                                       " must be a list of controls, for example [{\"kind\": "
                                       "\"button\", \"id\": \"done\", \"text\": \"Done\"}].");
        if (depth > ceilings::depth)
            return in_.fail(where, "controls are inside one another more than " +
                                       std::to_string(ceilings::depth) +
                                       " deep, which is the most a page can have.");
        for (std::size_t i = 0; i < list->size(); ++i) {
            out.emplace_back();
            if (!control((*list)[i], out.back(),
                         (where.empty() ? std::string() : where + ".") + std::string(key) + "[" +
                             std::to_string(i + 1) + "]",
                         inside, depth))
                return false;
        }
        return true;
    }

    /// Reads words at `key`, in the page's letters.
    bool words(const json& at, std::string_view key, std::string& out, const std::string& where,
               bool needed = false) {
        const auto found = at.find(key);
        if (found == at.end())
            return needed ? in_.fail(where, in_marks(key) + " is needed: the words it shows, for "
                                                          "example \"" +
                                                std::string(key) + "\": \"Fuel\".")
                          : true;
        return one_text(*found, out, where, in_marks(key));
    }

    bool one_text(const json& in, std::string& out, const std::string& where,
                  const std::string& what) {
        if (in.is_number_integer()) {
            out = in.dump();
            return true;
        }
        if (!in.is_string() || in.get_ref<const std::string&>().size() > ceilings::text_bytes)
            return in_.fail(where, what + " must be words, or a whole number, of at most " +
                                       std::to_string(ceilings::text_bytes) + " bytes.");
        out = page_letters(in.get_ref<const std::string&>());
        return true;
    }

    bool names(const json& in, std::vector<std::string>& out, const std::string& where,
               const std::string& what, int most) {
        if (!in.is_array() || in.empty() || in.size() > static_cast<std::size_t>(most))
            return in_.fail(where, what + " must be a list of 1 to " + std::to_string(most) +
                                       " names, for example [\"Quay\", \"Ember\"].");
        for (std::size_t i = 0; i < in.size(); ++i) {
            out.emplace_back();
            if (!one_text(in[i], out.back(), where, what + " entry " + std::to_string(i + 1)))
                return false;
        }
        return true;
    }

    bool rows(const json& in, std::size_t columns, std::vector<page_row>& out,
              const std::string& where) {
        if (!is_list(in) || in.size() > static_cast<std::size_t>(ceilings::rows))
            return in_.fail(where, "the rows must be a list of at most " +
                                       std::to_string(ceilings::rows) +
                                       " rows, for example [\"Fuel\", \"Lamp oil\"].");
        for (std::size_t i = 0; i < in.size(); ++i) {
            out.emplace_back();
            if (!row(in[i], columns, out.back(),
                     (where.empty() ? "row " : where + " row ") + std::to_string(i + 1)))
                return false;
        }
        return true;
    }

private:
    bool row(const json& in, std::size_t columns, page_row& out, const std::string& where) {
        const json* cells = &in;
        if (in.is_object() && !in.empty()) {
            if (!in_.keys(in, {"cells", "enabled", "why", "tip"}, where) ||
                !in_.flag(in, "enabled", out.enabled, where) || !words(in, "why", out.why, where) ||
                !words(in, "tip", out.tip, where))
                return false;
            const auto found = in.find("cells");
            if (found == in.end())
                return in_.fail(where, "'cells' is needed: the words of the row, for example "
                                       "{\"cells\": [\"Fuel\", 4], \"enabled\": false}.");
            cells = &*found;
        }
        if (!cells->is_array()) {
            out.cells.emplace_back();
            if (cells->is_object())
                return in_.fail(where, "a row must be words, a whole number, or a list of them, "
                                       "for example [\"Fuel\", 4].");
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

    bool options(const json& at, page_control& out, const std::string& where) {
        auto& o = out.options;
        if (!worked(out.part))
            for (const char* const key : {"enabled", "why", "tip"})
                if (at.contains(key))
                    return in_.fail(where, "only a control the player works has " + in_marks(key) +
                                               ": a " + std::string(page_part_name(out.part)) +
                                               " cannot be greyed and shows no tip.");
        if (!in_.flag(at, "enabled", o.enabled, where) ||
            !in_.flag(at, "shown", out.shown, where) || !words(at, "why", o.why, where) ||
            !words(at, "tip", o.tip, where) || !in_.words(at, "look", o.look, where))
            return false;
        if (!o.look.empty() && (o.look != danger || out.part != page_part::button))
            return in_.fail(where, "'look' can only be \"danger\", and only a button can have it.");
        if (const auto id = at.find("id"); id != at.end()) {
            if (!id->is_string() || !control_id(id->get_ref<const std::string&>()))
                return in_.fail(where, "'id' must be 1 to 24 lower case letters, digits and '_', "
                                       "starting with a letter, for example \"fuel_wanted\".");
            o.id = id->get<std::string>();
            if (!ids_.insert(o.id).second)
                return in_.fail(where, "two controls of the page have the id " + in_marks(o.id) +
                                           ": each needs an id of its own.");
        } else if (worked(out.part)) {
            return in_.fail(where, "'id' is needed: the name the script calls the " +
                                       std::string(page_part_name(out.part)) +
                                       " by, for example \"id\": \"fuel_wanted\".");
        }
        if (const auto width = at.find("width"); width != at.end()) {
            if (width->is_string() && width->get_ref<const std::string&>() == "fit")
                o.width = ui::fit_width;
            else if (sequence::whole_between(*width, 1, 4096))
                o.width = width->get<int>();
            else
                return in_.fail(where, "'width' must be a whole number from 1 to 4096, or \"fit\" "
                                       "for as wide as its words.");
        }
        if (const auto place = at.find("at"); place != at.end()) {
            if (!place->is_array() || place->size() != 4 ||
                !std::ranges::all_of(
                    *place, [](const json& v) { return sequence::whole_between(v, 0, 4096); }) ||
                (*place)[2].get<int>() < 1 || (*place)[3].get<int>() < 1)
                return in_.fail(where, "'at' must be the x, y, width and height of a place on the "
                                       "page, for example [20, 300, 120, 20].");
            o.at = render::rect{(*place)[0].get<int>(), (*place)[1].get<int>(),
                                (*place)[2].get<int>(), (*place)[3].get<int>()};
        }
        return true;
    }

    /// Whether `at` has no key but the ones every control may have and `own`.
    bool only(const json& at, page_part part, std::initializer_list<std::string_view> own,
              const std::string& where) {
        constexpr std::string_view shared[] = {"kind", "id",    "shown", "enabled", "why",
                                               "tip",  "width", "at",    "look"};
        for (const auto& [key, value] : at.items())
            if (std::ranges::find(shared, key) == std::end(shared) &&
                std::ranges::find(own, key) == own.end())
                return in_.fail(where, "a " + std::string(page_part_name(part)) +
                                           " has nothing called " + in_marks(page_letters(key)) +
                                           ".");
        return true;
    }

    bool control(const json& at, page_control& out, const std::string& where, page_part inside,
                 int depth) {
        const auto kind = at.is_object() ? at.find("kind") : at.end();
        const auto* const found =
            at.is_object() && kind != at.end() && kind->is_string()
                ? std::ranges::find(parts, kind->get_ref<const std::string&>(), &part_entry::name)
                : std::end(parts);
        if (found == std::end(parts)) {
            std::string all;
            for (const auto& p : parts)
                all += (all.empty() ? "" : ", ") + std::string(p.name);
            return in_.fail(where, "a control needs a 'kind', which is one of " + all +
                                       ", for example {\"kind\": \"words\", \"text\": \"Hello\"}.");
        }
        if (++count_ > ceilings::controls)
            return in_.fail(where, "the page has more than " + std::to_string(ceilings::controls) +
                                       " controls, which is the most it can have.");
        out.part = found->part;
        if (inside == page_part::grid && (holds_others(out.part) || out.part == page_part::tabs ||
                                          out.part == page_part::list))
            return in_.fail(where, "a grid holds controls of one line each: a " +
                                       std::string(found->name) +
                                       " cannot be in it. Put it in a row or a column.");
        return options(at, out, where) && own_keys(at, out, where, depth);
    }

    bool own_keys(const json& at, page_control& out, const std::string& where, int depth) {
        const auto part = out.part;
        switch (part) {
        case page_part::words:
        case page_part::button:
            return only(at, part, {"text"}, where) && words(at, "text", out.text, where, true);
        case page_part::toggle: {
            bool on = false;
            if (!only(at, part, {"text", "value"}, where) ||
                !words(at, "text", out.text, where, true) || !in_.flag(at, "value", on, where))
                return false;
            out.value = on ? 1 : 0;
            return true;
        }
        case page_part::slider:
            if (!only(at, part, {"text", "value", "low", "high", "step"}, where) ||
                !words(at, "text", out.text, where, true) ||
                !in_.number(at, "low", -1'000'000, 1'000'000, out.low, where) ||
                !in_.number(at, "high", -1'000'000, 1'000'000, out.high, where) ||
                !in_.number(at, "step", 1, 1'000'000, out.step, where))
                return false;
            if (out.high <= out.low)
                return in_.fail(where, "'high' must be more than 'low', for example \"low\": 0, "
                                       "\"high\": 20.");
            out.value = out.low;
            return in_.number(at, "value", out.low, out.high, out.value, where);
        case page_part::choice: {
            if (!only(at, part, {"text", "value", "choices"}, where) ||
                !words(at, "text", out.text, where, true) ||
                !names(at.value("choices", json()), out.names, where, "'choices'",
                       ceilings::choices))
                return false;
            return place_of_value(at, out, where);
        }
        case page_part::text_field:
            out.count = 24;
            if (!only(at, part, {"text", "value", "letters"}, where) ||
                !words(at, "text", out.text, where, true) ||
                !in_.number(at, "letters", 1, ceilings::letters, out.count, where) ||
                !words(at, "value", out.typed, where))
                return false;
            if (out.typed.size() > static_cast<std::size_t>(out.count))
                return in_.fail(where, "'value' is longer than the " + std::to_string(out.count) +
                                           " letters the text field takes ('letters').");
            return true;
        case page_part::picture: {
            std::string name;
            if (!only(at, part, {"picture", "cut"}, where) ||
                !in_.words(at, "picture", name, where))
                return false;
            if (name.empty())
                return in_.fail(where, "'picture' is needed: the name of a picture of pictures/, "
                                       "for example \"frame\".");
            if (!screens::read_control_picture(in_, pictures_, at, "picture", out.image, where))
                return false;
            if (!at.contains("cut"))
                return true;
            render::rect cut{};
            if (!screens::read_control_cut(in_, at, cut, where))
                return false;
            out.image = screens::cut_out(*out.image, cut);
            return out.image ||
                   in_.fail(where, "the 'cut' does not fit: it must lie inside the picture, and be "
                                   "at least 1 wide and high.");
        }
        case page_part::tabs: {
            const auto list = at.find("tabs");
            if (!only(at, part, {"value", "tabs"}, where))
                return false;
            if (list == at.end() || !list->is_array() || list->empty() || list->size() > 12)
                return in_.fail(where, "'tabs' must be a list of 1 to 12 tabs, for example "
                                       "[{\"text\": \"Cargo\", \"controls\": []}].");
            for (std::size_t i = 0; i < list->size(); ++i) {
                const auto& tab = (*list)[i];
                const std::string tab_where = where + ".tabs[" + std::to_string(i + 1) + "]";
                out.names.emplace_back();
                out.children.emplace_back().part = page_part::column;
                if (!in_.keys(tab, {"text", "controls"}, tab_where) ||
                    !words(tab, "text", out.names.back(), tab_where, true) ||
                    !controls(tab, "controls", out.children.back().children, tab_where,
                              page_part::column, depth + 1))
                    return false;
            }
            return place_of_value(at, out, where);
        }
        case page_part::list:
            return list(at, out, where);
        case page_part::grid:
            out.count = 2;
            return only(at, part, {"columns", "controls"}, where) &&
                   in_.number(at, "columns", 1, ceilings::columns, out.count, where) &&
                   controls(at, "controls", out.children, where, part, depth + 1);
        case page_part::panel:
            return only(at, part, {"text", "controls"}, where) &&
                   words(at, "text", out.text, where) &&
                   controls(at, "controls", out.children, where, part, depth + 1);
        case page_part::column:
        case page_part::row:
            return only(at, part, {"controls"}, where) &&
                   controls(at, "controls", out.children, where, part, depth + 1);
        }
        return false;
    }

    /// `value`: which of the names is chosen, from 1.
    bool place_of_value(const json& at, page_control& out, const std::string& where) {
        int place = 1;
        if (!in_.number(at, "value", 1, static_cast<int>(out.names.size()), place, where))
            return false;
        out.value = place - 1;
        return true;
    }

    bool list(const json& at, page_control& out, const std::string& where) {
        out.count = 6;
        if (!only(at, out.part, {"lines", "columns", "rows"}, where) ||
            !in_.number(at, "lines", 1, 100, out.count, where))
            return false;
        if (const auto columns = at.find("columns"); columns != at.end()) {
            if (!columns->is_array() || columns->empty() || columns->size() > ceilings::columns)
                return in_.fail(where, "'columns' must be a list of 1 to " +
                                           std::to_string(ceilings::columns) +
                                           " columns, for example [{\"text\": \"Item\", \"share\": "
                                           "3}, {\"text\": \"Price\"}].");
            for (std::size_t i = 0; i < columns->size(); ++i) {
                const std::string column_where =
                    where + ".columns[" + std::to_string(i + 1) + "]";
                out.titles.emplace_back();
                out.shares.push_back(1);
                if (!in_.keys((*columns)[i], {"text", "share"}, column_where) ||
                    !words((*columns)[i], "text", out.titles.back(), column_where, true) ||
                    !in_.number((*columns)[i], "share", 1, 100, out.shares.back(), column_where))
                    return false;
            }
        } else {
            out.shares = {1};
        }
        const auto given = at.find("rows");
        return given == at.end() || rows(*given, out.shares.size(), out.rows, where);
    }

    sequence::json_reader& in_;
    const sequence::picture_source& pictures_;
    std::set<std::string, std::less<>> ids_;
    int count_ = 0;
};

/// Reads the page's palette and its look.
bool read_look(sequence::json_reader& in, const json& page, const screens::control_files& files,
               const sequence::picture_source& pictures, std::string& scheme,
               std::shared_ptr<const content::image>& palette, screens::controls_look& out) {
    if (!screens::read_control_picture(in, pictures, page, "palette", palette, ""))
        return false;
    if (!palette)
        return in.fail("", "'palette' is needed: the name of a picture of pictures/ whose palette "
                           "the page is drawn in, for example \"frame\".");
    if (scheme.empty() && !in.words(page, "scheme", scheme, ""))
        return false;
    screens::look_colours colours;
    colours.palette = &*palette->pal;
    colours.scheme = scheme;
    colours.find_default = true;
    colours.over = &page;
    colours.over_name = "";
    json skin = json::object();
    std::string where = "skin";
    if (const auto given = page.find("skin"); given != page.end()) {
        if (given->is_string()) {
            auto read = screens::read_control_skin_file(files, given->get<std::string>());
            if (!read)
                return in.fail("skin", read.error().message);
            skin = std::move(*read);
            where = screens::control_skin_path(given->get<std::string>());
        } else if (given->is_object()) {
            skin = *given;
        } else {
            return in.fail("skin", "it must be the name of a file of layouts/control_skins/, for "
                                   "example \"pictures\", or the skin itself.");
        }
    }
    return screens::read_controls_look(in, screens::once_each(pictures), skin, colours, out, where,
                                       false);
}

} // namespace

std::string_view page_part_name(page_part part) {
    return std::ranges::find(parts, part, &part_entry::part)->name;
}

std::string control_page_path(std::string_view name) {
    return "layouts/controls/" + std::string(name) + ".json";
}

bool control_id(std::string_view id) {
    const auto lower = [](char c) { return c >= 'a' && c <= 'z'; };
    return !id.empty() && id.size() <= 24 && lower(id.front()) &&
           std::ranges::all_of(
               id, [&](char c) { return lower(c) || (c >= '0' && c <= '9') || c == '_'; });
}

std::string page_letters(std::string_view text) {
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

core::result<json> read_control_page_file(const screens::control_files& files,
                                          std::string_view name) {
    const std::string path = control_page_path(name);
    const auto bytes = files(path);
    if (!bytes)
        return core::fail(core::errc::not_found,
                          "the page '" + std::string(name) + "' has no file " + path +
                              ". Write it, name another with layout = \"<name>\", or say layout = "
                              "false and give the controls in the script.");
    const std::string text(bytes->begin(), bytes->end());
    auto page = json::parse(text, nullptr, false);
    if (page.is_discarded())
        return core::fail(core::errc::bad_format,
                          path + ": is not JSON" + core::json_fault_note(text));
    if (!page.is_object())
        return core::fail(core::errc::bad_format,
                          path + ": the file must hold one object, for example {\"palette\": "
                                 "\"frame\", \"controls\": []}.");
    return page;
}

core::result<control_page_setup> read_control_page(const json& page, const std::string& what,
                                                   const screens::control_files& files,
                                                   const sequence::picture_source& pictures) {
    sequence::json_reader in(what);
    control_page_setup out;
    const auto read = [&] {
        if (!in.keys(page,
                     {"space", "shape", "area", "palette", "skin", "scheme", "theme", "controls"},
                     "") ||
            !in.space(page, out.space, ""))
            return false;
        const int margin = out.space.height / 20;
        out.area = {margin, margin, out.space.width - 2 * margin, out.space.height - 2 * margin};
        if (const auto area = page.find("area"); area != page.end()) {
            json as_cut = json::object();
            as_cut["cut"] = *area;
            sequence::json_reader quiet(what);
            if (!screens::read_control_cut(quiet, as_cut, out.area, "") || out.area.w < 16 ||
                out.area.h < 16 || out.area.x + out.area.w > out.space.width ||
                out.area.y + out.area.h > out.space.height)
                return in.fail("", "'area' must be the x, y, width and height of the part of the "
                                   "page the controls are laid out in, inside its 'space', for "
                                   "example [20, 20, 600, 320].");
        }
        out.root.part = page_part::column;
        page_reader reader(in, pictures);
        return read_look(in, page, files, pictures, out.scheme, out.palette, out.look) &&
               reader.controls(page, "controls", out.root.children, "", page_part::column, 1);
    };
    if (!read())
        return std::unexpected(in.error());
    return out;
}

core::result<screens::controls_look> read_control_page_look(const json& page,
                                                            const std::string& what,
                                                            const screens::control_files& files,
                                                            const sequence::picture_source& pictures,
                                                            const std::string& scheme) {
    sequence::json_reader in(what);
    std::shared_ptr<const content::image> palette;
    screens::controls_look out;
    std::string asked = scheme;
    if (!read_look(in, page, files, pictures, asked, palette, out))
        return std::unexpected(in.error());
    return out;
}

core::result<std::vector<page_row>> read_page_rows(const json& rows, std::size_t columns,
                                                   const std::string& what) {
    sequence::json_reader in(what);
    std::vector<page_row> out;
    if (!page_reader(in, {}).rows(rows, columns, out, ""))
        return std::unexpected(in.error());
    return out;
}

core::result<std::vector<std::string>> read_page_choices(const json& choices,
                                                         const std::string& what) {
    sequence::json_reader in(what);
    std::vector<std::string> out;
    if (!page_reader(in, {}).names(choices, out, "", "the choices", page_ceilings::choices))
        return std::unexpected(in.error());
    return out;
}

} // namespace starspeed::games::supply
