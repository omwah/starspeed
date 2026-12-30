#include "games/wide/supply/boxes_layout_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

namespace {

using json = nlohmann::json;

/// The largest number a place or a size may have (a space is at most this across).
constexpr int most = 4096;

/// The room for words an answers box's `w` must leave inside its padding.
constexpr int least_words = 32;

std::string in_quotes(std::string_view word) {
    return "'" + std::string(word) + "'";
}

const char* name_of(ui::box_kind kind) {
    switch (kind) {
    case ui::box_kind::words:
        return "words";
    case ui::box_kind::answers:
        return "answers";
    case ui::box_kind::menu:
        return "menu";
    }
    return "words";
}

std::optional<ui::box_kind> kind_named(std::string_view name) {
    for (const auto kind : {ui::box_kind::words, ui::box_kind::answers, ui::box_kind::menu})
        if (name == name_of(kind))
            return kind;
    return std::nullopt;
}

/// Reads a whole number from `low` to `high` at `key` into `out`, if the key is there.
bool number(sequence::json_reader& in, const json& from, std::string_view key, int low, int high,
            std::optional<int>& out, std::string_view where) {
    if (!from.contains(key))
        return true;
    int value = 0;
    if (!in.number(from, key, low, high, value, where))
        return false;
    out = value;
    return true;
}

/// Reads a colour at `key` into `out`, if the key is there (`low` is -1 where it may be none).
bool colour(sequence::json_reader& in, const json& from, std::string_view key, int low,
            std::optional<int>& out, std::string_view where) {
    if (!from.contains(key))
        return true;
    int value = 0;
    if (!in.colour(from, key, value, where, low))
        return false;
    out = value;
    return true;
}

/// Reads one box of kind `kind` from `from` into `out`.
bool read_one(sequence::json_reader& in, const json& from, ui::box_kind kind,
              std::string_view where, ui::box_record& out) {
    out.kind = kind;
    bool keys_known = false;
    switch (kind) {
    case ui::box_kind::words:
        keys_known = in.keys(from,
                             {"kind", "x", "y", "w", "h", "font", "colour", "speaker_colour",
                              "pages_colour", "panel", "frame", "align", "padding", "speaker"},
                             where);
        break;
    case ui::box_kind::answers:
        keys_known = in.keys(from,
                             {"kind", "x", "y", "w", "rows", "button_h", "step", "font", "colour",
                              "dim", "highlight", "highlight_text", "button", "frame", "panel",
                              "arrows", "padding"},
                             where);
        break;
    case ui::box_kind::menu:
        keys_known = in.keys(from,
                             {"kind", "x", "y", "width", "step", "bar_top", "bar_height", "font",
                              "colour", "dim", "highlight", "highlight_text"},
                             where);
        break;
    }
    if (!keys_known)
        return false;
    if (const auto said = from.find("kind"); said != from.end())
        if (!said->is_string() || said->get<std::string>() != name_of(kind))
            return in.fail(where, core::tr("boxes_layout_json.kind_must_here", {name_of(kind)}));
    // (Places from the space's corner; sizes of at least one unit; colours as they are read
    // everywhere, and -1 for a part that is not drawn.)
    if (!number(in, from, "x", 0, most, out.x, where) ||
        !number(in, from, "y", 0, most, out.y, where) ||
        !number(in, from, "w", 1, most, out.w, where) ||
        !number(in, from, "h", 1, most, out.h, where) ||
        !number(in, from, "width", 1, most, out.width, where) ||
        !number(in, from, "step", 1, most, out.step, where) ||
        !number(in, from, "rows", 1, most, out.rows, where) ||
        !number(in, from, "button_h", 1, most, out.button_h, where) ||
        !number(in, from, "bar_top", -most, most, out.bar_top, where) ||
        !number(in, from, "bar_height", 0, most, out.bar_height, where) ||
        !number(in, from, "padding", 0, most, out.padding, where) ||
        !colour(in, from, "colour", 0, out.colour, where) ||
        !colour(in, from, "dim", 0, out.dim, where) ||
        !colour(in, from, "highlight", 0, out.highlight, where) ||
        !colour(in, from, "highlight_text", 0, out.highlight_text, where) ||
        !colour(in, from, "speaker_colour", 0, out.speaker_colour, where) ||
        !colour(in, from, "pages_colour", 0, out.pages_colour, where) ||
        !colour(in, from, "panel", -1, out.panel, where) ||
        !colour(in, from, "button", -1, out.button, where) ||
        !colour(in, from, "frame", -1, out.frame, where))
        return false;
    if (from.contains("font") && !in.words(from, "font", out.font, where, false, true))
        return false;
    if (from.contains("align")) {
        sequence::align place = sequence::align::left;
        if (!in.alignment(from, "align", place, where))
            return false;
        out.align = place == sequence::align::left     ? ui::box_align::left
                    : place == sequence::align::centre ? ui::box_align::centre
                                                       : ui::box_align::right;
    }
    if (from.contains("speaker")) {
        bool speaker = true;
        if (!in.flag(from, "speaker", speaker, where))
            return false;
        out.speaker = speaker;
    }
    if (const auto arrows = from.find("arrows"); arrows != from.end()) {
        if (!arrows->is_string() || (*arrows != "left" && *arrows != "right"))
            return in.fail(where, core::tr("boxes_layout_json.arrows_must_left_right"));
        out.arrows_right = *arrows == "right";
    }
    if (out.step && out.button_h && *out.step < *out.button_h)
        return in.fail(where, core::tr("boxes_layout_json.step_must_least_button_h"));
    if (kind == ui::box_kind::answers && out.w) {
        // (The words start twice the padding in, and end as far from the right.)
        const int pad = out.padding.value_or(0), least = 4 * pad + least_words;
        if (*out.w < least)
            return in.fail(where, core::tr("boxes_layout_json.w_which_leaves_answers_no",
                                           {std::to_string(*out.w), std::to_string(least_words),
                                            std::to_string(pad), std::to_string(least)}));
    }
    if (kind == ui::box_kind::words && out.w && out.padding && *out.w < 2 * *out.padding + 2)
        return in.fail(where, core::tr("boxes_layout_json.w_must_leave_room_words"));
    if (kind == ui::box_kind::menu && out.step && out.bar_height && *out.bar_height > *out.step)
        return in.fail(where, core::tr("boxes_layout_json.bar_height_must_no_more"));
    return true;
}

} // namespace

bool box_name(std::string_view name) {
    return !name.empty() && name.size() <= 24 && name.front() >= 'a' && name.front() <= 'z' &&
           std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
           });
}

core::result<ui::boxes_layout> read_boxes(const json& from, const std::string& file,
                                          std::string_view where, const ui::colour_names* names) {
    sequence::json_reader in(file, names);
    const auto bad = [&]() -> core::result<ui::boxes_layout> {
        return std::unexpected(in.error());
    };
    if (!from.is_object()) {
        in.fail(where, core::tr("boxes_layout_json.must_object_boxes_name"));
        return bad();
    }
    ui::boxes_layout out;
    for (const auto& [name, box] : from.items()) {
        const std::string at = (where.empty() ? "" : std::string(where) + ", ") + in_quotes(name);
        if (!box_name(name)) {
            in.fail(at, core::tr("boxes_layout_json.boxs_name_must_1_24"));
            return bad();
        }
        auto kind = kind_named(name);
        if (!kind) {
            const auto said = box.is_object() ? box.find("kind") : box.end();
            if (!box.is_object() || said == box.end()) {
                in.fail(at, core::tr("boxes_layout_json.kind_needed_words_answers_menu"));
                return bad();
            }
            kind = said->is_string() ? kind_named(said->get<std::string>()) : std::nullopt;
            if (!kind) {
                in.fail(at, core::tr("boxes_layout_json.kind_must_words_answers_menu"));
                return bad();
            }
        }
        ui::box_record record;
        if (!read_one(in, box, *kind, at, record))
            return bad();
        out.boxes.emplace(name, std::move(record));
    }
    return out;
}

core::result<ui::boxes_layout> read_boxes_layout(std::string_view text, const std::string& file,
                                                 const ui::colour_names* names) {
    json doc;
    try {
        doc = json::parse(text.begin(), text.end());
    } catch (const json::exception&) {
        return core::fail(core::errc::invalid, core::tr("boxes_layout_json.not_json",
                                                        {file, core::json_fault_note(text)}));
    }
    return read_boxes(doc, file, "", names);
}

core::result<ui::box_record> read_box(const json& from, ui::box_kind kind, const std::string& file,
                                      std::string_view where, const ui::colour_names* names) {
    sequence::json_reader in(file, names);
    ui::box_record out;
    if (!read_one(in, from, kind, where, out))
        return std::unexpected(in.error());
    return out;
}

} // namespace starspeed::games::supply
