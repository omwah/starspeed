#include "games/wide/supply/system_view_layout_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"

#include <algorithm>
#include <array>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

namespace {

using json = nlohmann::json;
using layout = screens::system_view_layout;

/// The largest number a place or a size may have (a space is at most this across).
constexpr int most = 4096;

/// Reads one part of the record, then checks it lies inside the space.
class record_reader {
public:
    record_reader(const std::string& file, const ui::colour_names* names) : in_(file, names) {}

    sequence::json_reader& in() { return in_; }

    /// Reads `{"x", "y"}` at `key` into `out`.
    bool place(const json& from, std::string_view key, layout::place& out) {
        const auto at = from.find(key);
        if (at == from.end())
            return true;
        const std::string where = quoted(key);
        return in_.keys(*at, {"x", "y"}, where) && in_.number(*at, "x", 0, most, out.x, where) &&
               in_.number(*at, "y", 0, most, out.y, where);
    }

    /// Reads `{"x", "y"}` at `key` into `out` if it is there (it is then set).
    bool optional_place(const json& from, std::string_view key, std::optional<layout::place>& out) {
        if (!from.contains(key))
            return true;
        out = layout::place{};
        return place(from, key, *out);
    }

    /// Reads `{"x", "width", "y"}` at `title`.
    bool title(const json& from, layout::centred_line& out) {
        const auto at = from.find("title");
        if (at == from.end())
            return true;
        return in_.keys(*at, {"x", "width", "y"}, "'title'") &&
               in_.number(*at, "x", 0, most, out.x, "'title'") &&
               in_.number(*at, "width", 1, most, out.width, "'title'") &&
               in_.number(*at, "y", 0, most, out.y, "'title'");
    }

    /// Reads `{"x", "y", "width", "height"}` at `frame`.
    bool frame(const json& from, render::rect& out) {
        const auto at = from.find("frame");
        if (at == from.end())
            return true;
        return in_.keys(*at, {"x", "y", "width", "height"}, "'frame'") &&
               in_.number(*at, "x", 0, most, out.x, "'frame'") &&
               in_.number(*at, "y", 0, most, out.y, "'frame'") &&
               in_.number(*at, "width", 1, most, out.w, "'frame'") &&
               in_.number(*at, "height", 1, most, out.h, "'frame'");
    }

    /// Reads `{"x", "y", "columns", "across", "down"}` at `deposits`.
    bool deposits(const json& from, layout::deposit_grid& out) {
        const auto at = from.find("deposits");
        if (at == from.end())
            return true;
        const std::string_view w = "'deposits'";
        return in_.keys(*at, {"x", "y", "columns", "across", "down"}, w) &&
               in_.number(*at, "x", 0, most, out.first.x, w) &&
               in_.number(*at, "y", 0, most, out.first.y, w) &&
               in_.number(*at, "columns", 1, 11, out.columns, w) &&
               in_.number(*at, "across", 0, most, out.across, w) &&
               in_.number(*at, "down", 0, most, out.down, w);
    }

    /// Reads `{"x", "y", "width", "step"}` at `menu`.
    bool menu(const json& from, layout::menu_lines& out) {
        const auto at = from.find("menu");
        if (at == from.end())
            return true;
        const std::string_view w = "'menu'";
        return in_.keys(*at, {"x", "y", "width", "step"}, w) &&
               in_.number(*at, "x", 0, most, out.at.x, w) &&
               in_.number(*at, "y", 0, most, out.at.y, w) &&
               in_.number(*at, "width", 1, most, out.width, w) &&
               in_.number(*at, "step", 0, most, out.step, w);
    }

    /// Reads `pointer`: `true` (the places follow the menu's lines), `false` (none), or
    /// `{"x", "y", "width", "step"}` (the top left of the first line's area, its width, and the
    /// lines' height: 0 is the font's line height).
    bool pointer(const json& from, layout& l) {
        const auto at = from.find("pointer");
        if (at == from.end())
            return true;
        const std::string_view w = "'pointer'";
        if (at->is_boolean()) {
            if (at->get<bool>())
                l.pointer = screens::pointer_places_of(l.menu);
            return true;
        }
        layout::pointer_lines out =
            screens::pointer_places_of(l.menu); // (what is left out follows the menu)
        if (!in_.keys(*at, {"x", "y", "width", "step"}, w) ||
            !in_.number(*at, "x", 0, most, out.at.x, w) ||
            !in_.number(*at, "y", 0, most, out.at.y, w) ||
            !in_.number(*at, "width", 1, most, out.width, w) ||
            !in_.number(*at, "step", 0, most, out.step, w))
            return false;
        l.pointer = out;
        return true;
    }

    /// Reads what is at `colours`.
    bool colours(const json& from, layout::colour_roles& out) {
        const auto at = from.find("colours");
        if (at == from.end())
            return true;
        const std::string_view w = "'colours'";
        if (!in_.keys(*at, {"background", "text", "dim", "highlight", "highlight_text", "frame"},
                      w))
            return false;
        const auto entry = [&](std::string_view key, std::optional<int>& role) {
            if (!at->contains(key))
                return true;
            int value = 0;
            if (!in_.colour(*at, key, value, w))
                return false;
            role = value;
            return true;
        };
        return entry("background", out.background) && entry("text", out.text) &&
               entry("dim", out.dim) && entry("highlight", out.highlight) &&
               entry("highlight_text", out.highlight_text) && entry("frame", out.frame);
    }

    /// Reads `{"x", "y", "width", "height", "folder"}` at `picture`.
    bool picture(const json& from, layout& l) {
        const auto at = from.find("picture");
        if (at == from.end())
            return true;
        const std::string_view w = "'picture'";
        layout::picture_area out;
        if (!in_.keys(*at, {"x", "y", "width", "height", "folder"}, w) ||
            !in_.number(*at, "x", 0, most, out.area.x, w, true) ||
            !in_.number(*at, "y", 0, most, out.area.y, w, true) ||
            !in_.number(*at, "width", 1, most, out.area.w, w, true) ||
            !in_.number(*at, "height", 1, most, out.area.h, w, true) ||
            !in_.words(*at, "folder", out.folder, w, true, true))
            return false;
        l.picture = std::move(out);
        return true;
    }

    /// Reads `{"x", "y", "width", "lines", "step"}` at `description`.
    bool description(const json& from, layout& l) {
        const auto at = from.find("description");
        if (at == from.end())
            return true;
        const std::string_view w = "'description'";
        layout::description_lines out;
        if (!in_.keys(*at, {"x", "y", "width", "lines", "step"}, w) ||
            !in_.number(*at, "x", 0, most, out.at.x, w, true) ||
            !in_.number(*at, "y", 0, most, out.at.y, w, true) ||
            !in_.number(*at, "width", 1, most, out.width, w, true) ||
            !in_.number(*at, "lines", 1, 16, out.lines, w) ||
            !in_.number(*at, "step", 0, most, out.step, w))
            return false;
        l.description = out;
        return true;
    }

    /// Reads `{"size": "large" | "small"}` at `font`.
    bool font(const json& from, layout& l) {
        const auto at = from.find("font");
        if (at == from.end())
            return true;
        const std::string_view w = "'font'";
        std::string size;
        if (!in_.keys(*at, {"size"}, w) || !in_.words(*at, "size", size, w, true))
            return false;
        if (size != "large" && size != "small")
            return in_.fail(w, core::tr("system_view_layout_json.size_must_large_small"));
        l.font = size == "small" ? layout::body_font::small : layout::body_font::large;
        return true;
    }

    /// Reads `menu_without`: a list of the menu lines to leave out, by name ("talk", "trade",
    /// "mine", "fly", "ship"; the leaving line cannot be left out).
    bool menu_without(const json& from, layout& l) {
        const auto at = from.find("menu_without");
        if (at == from.end())
            return true;
        const std::string_view w = "'menu_without'";
        if (!at->is_array() || at->size() > 5)
            return in_.fail(w, core::tr("system_view_layout_json.must_list_most_five_line"));
        for (const auto& name : *at) {
            static constexpr std::array<std::string_view, 5> names{"talk", "trade", "mine", "fly",
                                                                   "ship"};
            const auto found =
                name.is_string() ? std::ranges::find(names, name.get<std::string>()) : names.end();
            if (found == names.end())
                return in_.fail(w, core::tr("system_view_layout_json.has_name_not_talk_trade"));
            const int line = static_cast<int>(found - names.begin());
            if (std::ranges::find(l.left_out, line) != l.left_out.end())
                return in_.fail(w, core::tr("system_view_layout_json.names_line_twice"));
            l.left_out.push_back(line);
        }
        return true;
    }

    /// Whether everything placed lies inside the space.
    bool fits(const layout& l) {
        const int w = l.space.width, h = l.space.height;
        const auto inside = [&](const layout::place& p, std::string_view key) {
            return (p.x < w && p.y < h) ||
                   in_.fail(quoted(key), core::tr("system_view_layout_json.lies_outside_space",
                                                  {std::to_string(w), std::to_string(h)}));
        };
        const auto within = [&](bool ok, std::string_view key) {
            return ok || in_.fail(quoted(key), core::tr("system_view_layout_json.goes_beyond_space",
                                                        {std::to_string(w), std::to_string(h)}));
        };
        if (l.picture) {
            const auto& a = l.picture->area;
            if (!within(a.x + a.w <= w && a.y + a.h <= h, "picture"))
                return false;
        }
        if (l.description) {
            if (!inside(l.description->at, "description") ||
                !within(l.description->at.x + l.description->width <= w && l.description->step < h,
                        "description"))
                return false;
        }
        return within(l.title.x + l.title.width <= w && l.title.y < h, "title") &&
               within(l.frame.x + l.frame.w <= w && l.frame.y + l.frame.h <= h, "frame") &&
               inside(l.owner, "owner") && inside(l.status, "status") &&
               inside(l.position, "position") && inside(l.deposits_heading, "deposits_heading") &&
               inside(l.deposits.first, "deposits") &&
               within(l.deposits.across < w && l.deposits.down < h, "deposits") &&
               inside(l.nothing, "nothing") && inside(l.message, "message") &&
               (!l.fuel || inside(*l.fuel, "fuel")) && inside(l.menu.at, "menu") &&
               within(l.menu.at.x + l.menu.width <= w && l.menu.step < h, "menu") &&
               (!l.pointer ||
                (inside(l.pointer->at, "pointer") &&
                 within(l.pointer->at.x + l.pointer->width <= w && l.pointer->step < h,
                        "pointer")));
    }

private:
    static std::string quoted(std::string_view key) { return "'" + std::string(key) + "'"; }

    sequence::json_reader in_;
};

} // namespace

core::result<screens::system_view_layout> read_system_view_layout(std::string_view text,
                                                                  const std::string& file,
                                                                  const ui::colour_names* names) {
    const auto doc = json::parse(text, nullptr, false);
    record_reader r(file, names);
    auto& in = r.in();
    if (doc.is_discarded())
        return core::fail(core::errc::invalid, core::tr("system_view_layout_json.not_json",
                                                        {file, core::json_fault_note(text)}));
    layout l = screens::original_system_view_layout();
    const bool ok = in.keys(doc, {"space",          "shape",          "title",
                                  "frame",          "owner",          "status",
                                  "position",       "fuel",           "deposits_heading",
                                  "deposits",       "nothing",        "message",
                                  "menu",           "pointer",        "colours",
                                  "picture",        "description",    "font",
                                  "hide_unvisited", "hide_unscanned", "scan_probes",
                                  "leave_by_flow",  "menu_without",   "show_closed_lines"},
                            "") &&
                    in.space(doc, l.space, "") && r.title(doc, l.title) && r.frame(doc, l.frame) &&
                    r.place(doc, "owner", l.owner) && r.place(doc, "status", l.status) &&
                    r.place(doc, "position", l.position) && r.optional_place(doc, "fuel", l.fuel) &&
                    r.place(doc, "deposits_heading", l.deposits_heading) &&
                    r.deposits(doc, l.deposits) && r.place(doc, "nothing", l.nothing) &&
                    r.place(doc, "message", l.message) && r.menu(doc, l.menu) &&
                    r.pointer(doc, l) && r.colours(doc, l.colours) && r.picture(doc, l) &&
                    r.description(doc, l) && r.font(doc, l) &&
                    in.flag(doc, "hide_unvisited", l.hide_unvisited, "") &&
                    in.flag(doc, "hide_unscanned", l.hide_unscanned, "") &&
                    in.number(doc, "scan_probes", 1, 2, l.scan_probes, "") &&
                    in.flag(doc, "leave_by_flow", l.leave_by_flow, "") && r.menu_without(doc, l) &&
                    in.flag(doc, "show_closed_lines", l.show_closed_lines, "") && r.fits(l);
    if (!ok)
        return std::unexpected(in.error());
    return l;
}

} // namespace starspeed::games::supply
