#include "games/common/screens/trade_page_record.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/screens/trade_extras.h"
#include "games/common/sequence/front_json.h"
#include "games/common/trade/trade.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

namespace {

using nlohmann::json;

/// The farthest a place may be from the space's corner, either way, and the largest size.
constexpr int coordinate_limit = 4096;
/// The most entries a list of places may have.
constexpr std::size_t max_places = 64;
/// The most bytes a word may have.
constexpr std::size_t max_word = 256;
/// The scroll arrows the lists have after the page's buttons.
constexpr std::size_t scroll_arrows = 4;
/// The most places of the value marker (the original games' 13) and the fewest: an odd number, the
/// middle one for what is even.
constexpr std::size_t most_marker_places = 13;
constexpr std::size_t fewest_marker_places = 3;
/// The most families a page's tables are named by: the components page's and the resources page's.
constexpr std::size_t most_tables = 2;
/// The entries of the table of the mark's moves between the buttons: for pages of 2 to 6
/// buttons, six buttons of four ways each.
constexpr std::size_t button_move_entries = 5 * 6 * 4;

/// Reads the parts of a record, keeping the first fault it finds and the place it was found at.
class record_reader {
public:
    explicit record_reader(std::string file, std::size_t items,
                           const ui::colour_names* names = nullptr)
        : items(items), file_(std::move(file)), names_(names) {}

    /// How many items the game has: the pictures and the names are one for each.
    const std::size_t items;
    /// Whether the page has the values view (so six buttons and its words, or five without them).
    bool values_view = true;
    /// Whether the page is one page (`"one_page"`): no second page, other table or values view, so
    /// four buttons.
    bool one_page = false;
    /// The buttons the page has apart from the lists' scroll arrows.
    std::size_t buttons() const { return one_page ? 4 : values_view ? 6 : 5; }

    bool failed() const { return fault_.has_value(); }
    core::error fault() const { return {core::errc::invalid, file_ + ": " + *fault_}; }

    /// Notes a fault at `at` (only the first is kept); returns false.
    bool refuse(const std::string& at, const std::string& why) {
        if (!fault_)
            fault_ = (at.empty() ? "" : at + ": ") + why;
        return false;
    }

    /// Whether `in` is an object with all the keys of `required`, and no others than those and
    /// `optional`.
    bool object(const json& in, const std::string& at, std::initializer_list<const char*> required,
                std::initializer_list<const char*> optional = {}) {
        if (failed())
            return false;
        if (!in.is_object())
            return refuse(at, core::tr("trade_page_record.must_object"));
        for (const auto& [key, value] : in.items()) {
            const auto named = [&](const char* k) { return key == k; };
            if (std::ranges::none_of(required, named) && std::ranges::none_of(optional, named))
                return refuse(at, core::tr("trade_page_record.there_nothing_called", {key}));
        }
        for (const char* key : required)
            if (!in.contains(key))
                return refuse(at, core::tr("trade_page_record.missing", {key}));
        return true;
    }

    /// A whole number from `low` to `high`.
    int number(const json& in, const std::string& at, int low, int high) {
        if (failed())
            return 0;
        // (A number past what a signed 64-bit field holds is read unsigned: it would wrap round.)
        const bool whole = in.is_number_unsigned()
                               ? in.get<unsigned long long>() <=
                                         static_cast<unsigned long long>(std::max(high, 0)) &&
                                     (low <= 0 || in.get<unsigned long long>() >=
                                                      static_cast<unsigned long long>(low))
                               : in.is_number_integer() && in.get<long long>() >= low &&
                                     in.get<long long>() <= high;
        if (!whole) {
            refuse(at, core::tr("trade_page_record.must_whole_number_from",
                                {std::to_string(low), std::to_string(high)}));
            return 0;
        }
        return in.get<int>();
    }
    int coordinate(const json& in, const std::string& at) {
        return number(in, at, -coordinate_limit, coordinate_limit);
    }
    int size(const json& in, const std::string& at) { return number(in, at, 0, coordinate_limit); }
    int colour(const json& in, const std::string& at) {
        std::string why;
        const auto key = at.substr(at.rfind('.') + 1); // (`at` is said before it)
        const auto read = sequence::colour_of(in, key, 0, names_, why);
        if (!read)
            refuse(at, why);
        return read.value_or(0);
    }

    /// Words with numbers in them, each padded to at most `most_format_width` places.
    std::string format(const json& in, const std::string& at) {
        auto out = words(in, at);
        if (failed())
            return {};
        if (const auto problem = trade_format_problem(out); !problem.empty())
            return refuse(at, problem), std::string{};
        return out;
    }

    /// Words of at most `max_word` bytes; a picture's or font's name must be plain.
    std::string words(const json& in, const std::string& at, bool name = false) {
        if (failed())
            return {};
        if (!in.is_string() || in.get<std::string>().size() > max_word)
            return refuse(at, core::tr("trade_page_record.must_words_most_bytes",
                                       {std::to_string(max_word)})),
                   std::string{};
        auto out = in.get<std::string>();
        const bool plain = !out.empty() && out.size() <= 64 && out.front() != '.' &&
                           std::ranges::all_of(out, [](char c) {
                               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' ||
                                      c == '-' || c == '_';
                           });
        if (name && !plain)
            return refuse(at, core::tr("trade_page_record.must_plain_name_letters_digits")),
                   std::string{};
        return out;
    }

    /// A list of `low` to `high` entries, each read by `each`.
    template <class T>
    std::vector<T> list(const json& in, const std::string& at, std::size_t low, std::size_t high,
                        const std::function<T(const json&, const std::string&)>& each) {
        std::vector<T> out;
        if (failed())
            return out;
        if (!in.is_array() || in.size() < low || in.size() > high) {
            const std::string wanted = low == high
                                           ? std::to_string(low)
                                           : std::to_string(low) + " to " + std::to_string(high);
            return refuse(at, core::tr("trade_page_record.must_list",
                                       {wanted,
                                        (in.is_array() ? core::tr("trade_page_record.has",
                                                                  {std::to_string(in.size())})
                                                       : core::tr("trade_page_record.not_list"))})),
                   out;
        }
        for (std::size_t i = 0; i < in.size() && !failed(); ++i)
            out.push_back(each(in[i], at + "[" + std::to_string(i) + "]"));
        return out;
    }
    /// `n` whole numbers read by `one`.
    std::vector<int> numbers(const json& in, const std::string& at, std::size_t n,
                             int (record_reader::*one)(const json&, const std::string&)) {
        return list<int>(in, at, n, n, [&](const json& v, const std::string& where) {
            return (this->*one)(v, where);
        });
    }

    /// `[x, y]`.
    trade_page_place place(const json& in, const std::string& at) {
        const auto v = numbers(in, at, 2, &record_reader::coordinate);
        return failed() ? trade_page_place{} : trade_page_place{v[0], v[1]};
    }
    /// `[width, height]`.
    trade_page_place extent(const json& in, const std::string& at) {
        const auto v = numbers(in, at, 2, &record_reader::size);
        return failed() ? trade_page_place{} : trade_page_place{v[0], v[1]};
    }
    /// `[x, y, width, height]`.
    render::rect rect(const json& in, const std::string& at) {
        if (failed())
            return {};
        if (!in.is_array() || in.size() != 4)
            return refuse(at, core::tr("trade_page_record.must_x_y_width_height")), render::rect{};
        return {coordinate(in[0], at + "[0]"), coordinate(in[1], at + "[1]"),
                size(in[2], at + "[2]"), size(in[3], at + "[3]")};
    }
    /// `[x0, y0, x1, y1]`: two corners, or a line's two ends.
    trade_page_cut corners(const json& in, const std::string& at) {
        const auto v = numbers(in, at, 4, &record_reader::coordinate);
        return failed() ? trade_page_cut{} : trade_page_cut{v[0], v[1], v[2], v[3]};
    }
    trade_page_layout::segment segment(const json& in, const std::string& at) {
        const auto c = corners(in, at);
        return {c.x0, c.y0, c.x1, c.y1};
    }
    /// `{x, y, width}`: words centred across a width.
    trade_page_layout::centred centred(const json& in, const std::string& at) {
        if (!object(in, at, {"x", "y", "width"}))
            return {};
        return {coordinate(in.at("x"), at + ".x"), coordinate(in.at("y"), at + ".y"),
                size(in.at("width"), at + ".width")};
    }
    /// `{area: [x0, y0, x1, y1], number}`: a click area.
    trade_page_button button(const json& in, const std::string& at) {
        if (!object(in, at, {"area"}, {"number"}))
            return {};
        trade_page_button out{corners(in.at("area"), at + ".area"), 0};
        if (in.contains("number"))
            out.number = number(in.at("number"), at + ".number", 0, 255);
        return out;
    }

    /// `{label, target}` with `place` (and `size`) where the page places its own: a button a pack
    /// adds. The target is the name of a page, or `{"action": name}`.
    trade_extra_button extra_button(const json& in, const std::string& at, bool placed) {
        if (failed())
            return {};
        if (!placed && in.is_object() && (in.contains("place") || in.contains("size")))
            return refuse(at, core::tr("trade_page_record.default_page_puts_these_buttons")),
                   trade_extra_button{};
        if (!(placed ? object(in, at, {"label", "place", "target"}, {"size"})
                     : object(in, at, {"label", "target"})))
            return {};
        trade_extra_button out;
        out.label = words(in.at("label"), at + ".label");
        if (!failed() && out.label.empty())
            refuse(at + ".label", core::tr("trade_page_record.must_not_empty_words_on"));
        const auto& target = in.at("target");
        if (target.is_string()) {
            const auto written = target.get<std::string>();
            out.page = trade_extra_page_of(written);
            if (out.page.empty()) {
                std::string known;
                for (const auto& name : trade_extra_page_names())
                    known += (known.empty() ? "" : ", ") + name;
                refuse(at + ".target",
                       core::tr("trade_page_record.not_page_button_can_open",
                                {(written.size() > 40 ? written.substr(0, 40) + "..." : written),
                                 known}));
            }
        } else if (target.is_object()) {
            if (object(target, at + ".target", {"action"}))
                out.action = words(target.at("action"), at + ".target.action", true);
        } else {
            refuse(at + ".target", core::tr("trade_page_record.must_name_page_action_name"));
        }
        if (placed && !failed()) {
            out.at = place(in.at("place"), at + ".place");
            if (in.contains("size")) {
                const auto size_in = extent(in.at("size"), at + ".size");
                if (!failed() && (size_in.x < 1 || size_in.y < 1))
                    refuse(at + ".size", core::tr("trade_page_record.must_least_1_1"));
                out.size = size_in;
            }
        }
        return out;
    }
    std::vector<trade_extra_button> extra_buttons(const json& in, const std::string& at,
                                                  bool placed, std::size_t most) {
        return list<trade_extra_button>(in, at, 0, most,
                                        [this, placed](const json& v, const std::string& w) {
                                            return extra_button(v, w, placed);
                                        });
    }

    std::vector<trade_page_place> places(const json& in, const std::string& at,
                                         std::size_t low = 0) {
        return list<trade_page_place>(
            in, at, low, max_places,
            [this](const json& v, const std::string& w) { return place(v, w); });
    }
    std::vector<trade_page_layout::segment> segments(const json& in, const std::string& at) {
        return list<trade_page_layout::segment>(
            in, at, 0, max_places,
            [this](const json& v, const std::string& w) { return segment(v, w); });
    }
    std::vector<trade_page_cut> rows(const json& in, const std::string& at, std::size_t low) {
        return list<trade_page_cut>(
            in, at, low, max_places,
            [this](const json& v, const std::string& w) { return corners(v, w); });
    }
    std::vector<std::string> word_list(const json& in, const std::string& at, std::size_t n) {
        return list<std::string>(
            in, at, n, n, [this](const json& v, const std::string& w) { return words(v, w); });
    }

private:
    std::string file_;
    const ui::colour_names* names_ = nullptr; ///< the colours the pack names
    std::optional<std::string> fault_;
};

/// The page's space: `[width, height]` and its shape.
void read_space(record_reader& r, const json& in, trade_page_layout& l) {
    const auto across =
        r.list<int>(in.at("space"), "space", 2, 2, [&](const json& v, const std::string& at) {
            return r.number(v, at, 16, coordinate_limit);
        });
    if (r.failed())
        return;
    l.space.width = across[0], l.space.height = across[1];
    if (in.contains("shape")) {
        const auto shape = r.words(in.at("shape"), "shape");
        if (shape == "square")
            l.space.shape = core::layout_space::pixel_shape::square;
        else if (shape != "tall")
            r.refuse("shape", core::tr("trade_page_record.must_tall_square"));
    }
}

void read_fonts_and_colours(record_reader& r, const json& in, trade_page_layout& l) {
    const auto& p = in.at("pictures");
    if (r.object(p, "pictures", {"sheet", "backdrop"})) {
        l.sheet = r.words(p.at("sheet"), "pictures.sheet", true);
        l.backdrop = r.words(p.at("backdrop"), "pictures.backdrop", true);
    }
    const auto& f = in.at("fonts");
    if (r.object(f, "fonts", {"labels", "buttons"}))
        for (const auto& [key, into] :
             {std::pair{"labels", &l.label_font}, std::pair{"buttons", &l.button_font}}) {
            const std::string at = std::string("fonts.") + key;
            if (r.object(f.at(key), at, {"name"}, {"index"})) {
                into->name = r.words(f.at(key).at("name"), at + ".name", true);
                into->index = f.at(key).contains("index")
                                  ? r.number(f.at(key).at("index"), at + ".index", 0, 15)
                                  : 0;
            }
        }
    const auto& c = in.at("colours");
    auto& k = l.colours;
    const std::initializer_list<std::pair<const char*, int*>> colours{
        {"background", &k.background},         {"text", &k.text},
        {"scroll_bar", &k.scroll_bar},         {"shadow", &k.shadow},
        {"button_text", &k.button_text},       {"mark", &k.mark},
        {"mark_alternate", &k.mark_alternate}, {"panel", &k.panel},
        {"value_even", &k.value_even},         {"value_short", &k.value_short},
        {"value_over", &k.value_over}};
    const bool good =
        r.one_page
            ? r.object(c, "colours",
                       {"background", "text", "scroll_bar", "shadow", "button_text", "mark",
                        "mark_alternate", "panel", "value_even", "value_short", "value_over",
                        "heading"})
            : r.object(c, "colours",
                       {"background", "text", "scroll_bar", "shadow", "button_text", "mark",
                        "mark_alternate", "panel", "value_even", "value_short", "value_over"});
    if (good) {
        for (const auto& [key, into] : colours)
            *into = r.colour(c.at(key), std::string("colours.") + key);
        if (r.one_page && l.one_page)
            l.one_page->heading = r.colour(c.at("heading"), "colours.heading");
    }
}

void read_pieces(record_reader& r, const json& in, trade_page_layout& l) {
    const auto& p = in.at("pieces");
    if (!r.object(p, "pieces", {"button", "marked_button", "blink_area", "marker", "bar"},
                  {"blinked_button"}))
        return;
    l.pieces.button = r.rect(p.at("button"), "pieces.button");
    l.pieces.marked_button = r.rect(p.at("marked_button"), "pieces.marked_button");
    l.pieces.blink_area = r.rect(p.at("blink_area"), "pieces.blink_area");
    l.pieces.marker = r.rect(p.at("marker"), "pieces.marker");
    l.pieces.bar = r.rect(p.at("bar"), "pieces.bar");
    if (p.contains("blinked_button"))
        l.pieces.blinked_button = r.rect(p.at("blinked_button"), "pieces.blinked_button");
    const auto& items = in.at("items");
    if (!r.object(items, "items", {"cuts", "pictures"}, {"unpictured", "outlines"}))
        return;
    l.item_cuts =
        r.list<render::rect>(items.at("cuts"), "items.cuts", 1, 256,
                             [&](const json& v, const std::string& at) { return r.rect(v, at); });
    const int last = static_cast<int>(l.item_cuts.size()) - 1;
    l.item_picture = r.list<int>(items.at("pictures"), "items.pictures", r.items, r.items,
                                 [&](const json& v, const std::string& at) {
                                     return r.number(v, at, 0, std::max(last, 0));
                                 });
    // (The page draws by `pictures` alone: this says which cut a new item is given.)
    if (items.contains("unpictured"))
        l.plain_picture =
            r.number(items.at("unpictured"), "items.unpictured", 0, std::max(last, 0));
    if (!items.contains("outlines"))
        return;
    const auto& outlines = items.at("outlines");
    if (!items.contains("unpictured") || !outlines.is_object() || outlines.empty() ||
        outlines.size() > 16) {
        r.refuse("items.outlines", core::tr("trade_page_record.must_cuts_1_16_outlines"));
        return;
    }
    for (const auto& [name, cut] : outlines.items())
        l.plain_outlines.emplace_back(
            name, r.number(cut, "items.outlines." + name, 0, std::max(last, 0)));
}

trade_page_layout::list_column read_column(record_reader& r, const json& in,
                                           const std::string& at) {
    trade_page_layout::list_column out;
    if (!r.object(in, at, {"clear", "bar", "scroll"}))
        return out;
    out.clear = r.rect(in.at("clear"), at + ".clear");
    out.bar_at = r.place(in.at("bar"), at + ".bar");
    out.scroll = r.rect(in.at("scroll"), at + ".scroll");
    return out;
}

void read_page(record_reader& r, const json& in, trade_page_layout& l) {
    const auto& p = in.at("page");
    if (!r.object(p, "page",
                  {"backdrop", "title", "species", "heading_lines", "rows", "left_list",
                   "right_list", "left_rows", "right_rows", "list_text", "offer", "request",
                   "table_line", "buttons", "button_moves", "button_face", "mark", "caption"}))
        return;
    l.backdrop_at = r.place(p.at("backdrop"), "page.backdrop");
    l.title = r.place(p.at("title"), "page.title");
    l.species = r.place(p.at("species"), "page.species");
    l.heading_lines = r.segments(p.at("heading_lines"), "page.heading_lines");
    l.list_rows = r.number(p.at("rows"), "page.rows", 1, 32);
    l.left_list = read_column(r, p.at("left_list"), "page.left_list");
    l.right_list = read_column(r, p.at("right_list"), "page.right_list");
    const auto rows = static_cast<std::size_t>(std::max(l.list_rows, 1));
    l.left_slots = r.rows(p.at("left_rows"), "page.left_rows", rows);
    l.right_slots = r.rows(p.at("right_rows"), "page.right_rows", rows);
    l.list_text = r.place(p.at("list_text"), "page.list_text");
    l.offer_slots = r.places(p.at("offer"), "page.offer");
    l.request_slots = r.places(p.at("request"), "page.request");
    l.table_line = r.segment(p.at("table_line"), "page.table_line");
    const std::size_t buttons = r.buttons() + scroll_arrows;
    l.buttons = r.list<trade_page_button>(
        p.at("buttons"), "page.buttons", buttons, buttons,
        [&](const json& v, const std::string& at) { return r.button(v, at); });
    l.button_moves =
        r.list<std::uint8_t>(p.at("button_moves"), "page.button_moves", 0, button_move_entries,
                             [&](const json& v, const std::string& at) {
                                 return static_cast<std::uint8_t>(r.number(v, at, 0, 6));
                             });
    const auto& face = p.at("button_face");
    if (r.object(face, "page.button_face", {"picture", "words", "shadow"}, {"centre"})) {
        if (face.contains("centre")) {
            if (face.at("centre").is_boolean())
                l.face.centre = face.at("centre").get<bool>();
            else
                r.refuse("page.button_face.centre", core::tr("trade_page_record.must_true_false"));
        }
        l.face.picture = r.place(face.at("picture"), "page.button_face.picture");
        l.face.words = r.place(face.at("words"), "page.button_face.words");
        l.face.shadow = r.place(face.at("shadow"), "page.button_face.shadow");
    }
    l.mark = r.corners(p.at("mark"), "page.mark");
    l.caption = r.centred(p.at("caption"), "page.caption");
}

void read_value_bar(record_reader& r, const json& in, trade_page_layout& l) {
    const auto& b = in.at("value_bar");
    if (!r.object(b, "value_bar", {"clear", "frame", "marker_y", "marker_places", "light"}))
        return;
    l.value_bar.clear = r.rect(b.at("clear"), "value_bar.clear");
    l.value_bar.frame = r.corners(b.at("frame"), "value_bar.frame");
    l.value_bar.marker_y = r.coordinate(b.at("marker_y"), "value_bar.marker_y");
    l.value_bar.marker_places = r.list<int>(
        b.at("marker_places"), "value_bar.marker_places", fewest_marker_places, most_marker_places,
        [&](const json& v, const std::string& at) { return r.coordinate(v, at); });
    if (!r.failed() && l.value_bar.marker_places.size() % 2 == 0)
        r.refuse("value_bar.marker_places",
                 core::tr("trade_page_record.must_have_odd_number_places"));
    l.value_bar.light = r.rect(b.at("light"), "value_bar.light");
}

void read_resources(record_reader& r, const json& in, trade_page_layout& l) {
    const auto& p = in.at("resources");
    auto& out = l.resources;
    if (!r.object(p, "resources",
                  {"clear", "panel", "title", "species", "lines", "left_clear", "right_clear",
                   "text", "rows", "hit", "left", "right", "offer", "request", "hits"},
                  {"clear_also"}))
        return;
    out.clear = r.rect(p.at("clear"), "resources.clear");
    if (p.contains("clear_also"))
        out.clear_also = r.list<render::rect>(
            p.at("clear_also"), "resources.clear_also", 0, 16,
            [&](const json& v, const std::string& at) { return r.rect(v, at); });
    out.panel = r.rect(p.at("panel"), "resources.panel");
    out.title = r.place(p.at("title"), "resources.title");
    out.species = r.place(p.at("species"), "resources.species");
    out.lines = r.segments(p.at("lines"), "resources.lines");
    out.left_clear = r.rect(p.at("left_clear"), "resources.left_clear");
    out.right_clear = r.rect(p.at("right_clear"), "resources.right_clear");
    out.text = r.place(p.at("text"), "resources.text");
    out.rows = r.number(p.at("rows"), "resources.rows", 1, 16);
    out.hit = r.extent(p.at("hit"), "resources.hit");
    out.left_slots = r.places(p.at("left"), "resources.left");
    out.right_slots = r.places(p.at("right"), "resources.right");
    out.offer_slots = r.places(p.at("offer"), "resources.offer");
    out.request_slots = r.places(p.at("request"), "resources.request");
    const auto areas = r.buttons() + 2 * static_cast<std::size_t>(std::max(out.rows, 1));
    out.hits = r.list<trade_page_button>(
        p.at("hits"), "resources.hits", areas, areas,
        [&](const json& v, const std::string& at) { return r.button(v, at); });
}

void read_values(record_reader& r, const json& in, trade_page_layout& l) {
    if (!r.values_view)
        return;
    const auto& p = in.at("values");
    auto& out = l.values;
    if (!r.object(p, "values",
                  {"name_clear", "clear", "panel", "inner_clear", "lines", "inner_lines", "heading",
                   "other", "valued", "offered", "picture", "number", "component_valued",
                   "component_offered", "resource_valued", "resource_offered"}))
        return;
    out.name_clear = r.rect(p.at("name_clear"), "values.name_clear");
    out.clear = r.rect(p.at("clear"), "values.clear");
    out.panel = r.rect(p.at("panel"), "values.panel");
    out.inner_clear = r.rect(p.at("inner_clear"), "values.inner_clear");
    out.lines = r.segments(p.at("lines"), "values.lines");
    out.inner_lines = r.segments(p.at("inner_lines"), "values.inner_lines");
    out.heading = r.centred(p.at("heading"), "values.heading");
    out.other = r.centred(p.at("other"), "values.other");
    out.valued = r.centred(p.at("valued"), "values.valued");
    out.offered = r.centred(p.at("offered"), "values.offered");
    out.picture = r.place(p.at("picture"), "values.picture");
    out.number = r.place(p.at("number"), "values.number");
    out.component_valued = r.places(p.at("component_valued"), "values.component_valued");
    out.component_offered = r.places(p.at("component_offered"), "values.component_offered");
    out.resource_valued = r.places(p.at("resource_valued"), "values.resource_valued");
    out.resource_offered = r.places(p.at("resource_offered"), "values.resource_offered");
}

void read_words(record_reader& r, const json& in, trade_page::assets& a) {
    const auto& w = in.at("words");
    // (The words of a greyed row are only for a page that greys.)
    const bool greys = in.contains("unwanted");
    auto rest = w;
    if (greys && rest.is_object())
        for (const char* key : {"unwanted_count", "not_bought"})
            rest.erase(key);
    // (A page of one page has no second page: the words of one are refused, not left unread.)
    const bool good =
        r.one_page ? r.object(rest, "words", {"title", "buttons", "count", "price", "items"},
                              {"refusals", "about", "resource_title", "resource_buttons",
                               "resource_count"})
        : r.values_view
            ? r.object(rest, "words",
                       {"title", "resource_title", "buttons", "resource_buttons", "value_buttons",
                        "value_trade", "value_resources", "value_other", "value_valued",
                        "value_offered", "count", "price", "resource_count", "items"},
                       {"refusals", "about"})
            : r.object(rest, "words",
                       {"title", "resource_title", "buttons", "resource_buttons", "count", "price",
                        "resource_count", "items"},
                       {"refusals", "about"});
    if (!good)
        return;
    if (r.one_page)
        for (const char* key : {"resource_title", "resource_buttons", "resource_count"})
            if (w.contains(key)) {
                r.refuse(std::string("words.") + key,
                         core::tr("trade_page_record.page_one_page_one_page"));
                return;
            }
    if (w.contains("unwanted_count"))
        a.unwanted_count_format = r.format(w.at("unwanted_count"), "words.unwanted_count");
    if (w.contains("not_bought"))
        a.not_bought = r.words(w.at("not_bought"), "words.not_bought");
    a.title = r.words(w.at("title"), "words.title");
    // (Two sets of words for the buttons, with and without the other table's; a page of one page
    // has the one.)
    a.labels = r.word_list(w.at("buttons"), "words.buttons", (r.one_page ? 1 : 2) * r.buttons());
    if (!r.one_page) {
        a.resource_title = r.words(w.at("resource_title"), "words.resource_title");
        a.resource_labels =
            r.word_list(w.at("resource_buttons"), "words.resource_buttons", r.values_view ? 4 : 3);
    }
    if (r.values_view) {
        a.value_labels = r.word_list(w.at("value_buttons"), "words.value_buttons", 4);
        a.value_trade_words = r.words(w.at("value_trade"), "words.value_trade");
        a.value_resource_words = r.words(w.at("value_resources"), "words.value_resources");
        a.value_other = r.words(w.at("value_other"), "words.value_other");
        a.value_valued = r.words(w.at("value_valued"), "words.value_valued");
        a.value_offered = r.words(w.at("value_offered"), "words.value_offered");
    }
    a.count_format = r.format(w.at("count"), "words.count");
    a.price_format = r.format(w.at("price"), "words.price");
    if (!r.one_page)
        a.resource_count_format = r.format(w.at("resource_count"), "words.resource_count");
    a.item_names = r.word_list(w.at("items"), "words.items", r.items);
    if (w.contains("about"))
        a.item_about = r.word_list(w.at("about"), "words.about", r.items);
    if (w.contains("refusals")) {
        const auto& in_refusals = w.at("refusals");
        if (!r.object(in_refusals, "words.refusals",
                      {"nothing", "nothing_asked", "nothing_offered", "not_enough", "too_much",
                       "no_use"}))
            return;
        trade_page::assets::refusal_words says;
        says.nothing = r.words(in_refusals.at("nothing"), "words.refusals.nothing");
        says.nothing_asked =
            r.words(in_refusals.at("nothing_asked"), "words.refusals.nothing_asked");
        says.nothing_offered =
            r.words(in_refusals.at("nothing_offered"), "words.refusals.nothing_offered");
        says.not_enough = r.words(in_refusals.at("not_enough"), "words.refusals.not_enough");
        says.too_much = r.words(in_refusals.at("too_much"), "words.refusals.too_much");
        says.no_use = r.words(in_refusals.at("no_use"), "words.refusals.no_use");
        a.refusals = std::move(says);
    }
}

} // namespace

trade_page_list_problems trade_page_list_lengths(const json& record, std::size_t items) {
    trade_page_list_problems out;
    const auto length_of = [&](const json* list, const std::string& name) {
        if (!list)
            return;
        if (!list->is_array())
            out.counts.push_back(core::tr("trade_page_record.not_list_2", {name}));
        else if (list->size() != items)
            out.counts.push_back(name + " has " + std::to_string(list->size()));
    };
    const auto child = [](const json& parent, const char* key) -> const json* {
        if (!parent.is_object())
            return nullptr;
        const auto at = parent.find(key);
        return at == parent.end() ? nullptr : &*at;
    };
    const json* const kept = child(record, "items");
    const json* const pictures = kept ? child(*kept, "pictures") : nullptr;
    const json* const words = child(record, "words");
    length_of(pictures, "items.pictures");
    length_of(words ? child(*words, "items") : nullptr, "words.items");
    length_of(words ? child(*words, "about") : nullptr, "words.about");
    // (Each picture is one of the cuts: from 0 to one less than their number.)
    const json* const cuts = kept ? child(*kept, "cuts") : nullptr;
    if (pictures && pictures->is_array() && cuts && cuts->is_array() && !cuts->empty() &&
        cuts->size() <= 256)
        for (std::size_t k = 0; k < pictures->size(); ++k) {
            const auto& picture = (*pictures)[k];
            if (picture.is_number_integer() && picture.is_number_unsigned() &&
                picture.get<unsigned long long>() >= cuts->size())
                out.indexes.push_back(
                    core::tr("trade_page_record.items_pictures_items_cuts_has",
                             {std::to_string(k), std::to_string(picture.get<unsigned long long>()),
                              std::to_string(cuts->size()), std::to_string(cuts->size() - 1)}));
        }
    return out;
}

std::string trade_page_items_problem(const trade_page_layout& layout,
                                     const trade::item_table& items) {
    // (A page of one page lists every family, and puts the carried goods on the table with the
    // parts: nothing is on no table.)
    if (layout.one_page)
        return {};
    // (Every item that does not fit is told, in the order of the list.)
    std::string told;
    const auto tell = [&](std::string what) {
        told += (told.empty() ? "" : "; ") + std::move(what);
    };
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& item = items.at(static_cast<int>(i));
        const auto table = std::ranges::find(layout.tables, item.family);
        const std::string who = core::tr("trade_page_record.item_family", {item.id, item.family});
        if (table == layout.tables.end()) {
            tell(core::tr("trade_page_record.on_no_table_page_tables",
                          {who, (layout.tables.size() == 1
                                     ? "'" + layout.tables[0] + "'"
                                     : core::tr("trade_page_record.and",
                                                {layout.tables[0], layout.tables[1]}))}));
            continue;
        }
        const bool carried = item.kind == trade::item_kind::carried;
        if (table == layout.tables.begin() && carried)
            tell(core::tr("trade_page_record.carried_goods_which_belong_on", {who}));
        else if (table != layout.tables.begin() && !carried)
            tell(core::tr("trade_page_record.part_tanks_contents_which_belong", {who}));
    }
    return told;
}

core::result<trade_page::assets> read_trade_page_record(std::string_view text,
                                                        const std::string& file, std::size_t items,
                                                        const ui::colour_names* names) {
    const auto in = json::parse(text, nullptr, false);
    record_reader r(file, items, names);
    trade_page::assets out;
    if (in.is_discarded())
        return core::fail(core::errc::invalid, core::tr("trade_page_record.not_json",
                                                        {file, core::json_fault_note(text)}));
    // (Whether the page is one page, and whether it has the values view, decide which other keys
    // it needs.)
    if (in.is_object() && in.contains("one_page")) {
        const auto& flag = in.at("one_page");
        if (!flag.is_boolean())
            r.refuse("one_page", core::tr("trade_page_record.must_true_false"));
        else
            r.one_page = flag.get<bool>();
    }
    if (r.one_page)
        r.values_view = false;
    if (in.is_object() && in.contains("values_view")) {
        const auto& flag = in.at("values_view");
        if (!flag.is_boolean())
            r.refuse("values_view", core::tr("trade_page_record.must_true_false"));
        else if (r.one_page && flag.get<bool>())
            r.refuse("values_view", core::tr("trade_page_record.page_one_page_one_page_has"));
        else if (!r.one_page)
            r.values_view = flag.get<bool>();
    }
    const bool good =
        r.one_page
            ? r.object(in, "",
                       {"space", "pictures", "fonts", "colours", "pieces", "items", "page",
                        "value_bar", "words", "one_page"},
                       {"shape", "values_view", "tables", "unwanted", "take_back", "scroll_arrows",
                        "extra_buttons", "heading_align", "table_tile", "resources", "values"})
        : r.values_view ? r.object(in, "",
                                   {"space", "pictures", "fonts", "colours", "pieces", "items",
                                    "page", "value_bar", "resources", "values", "words"},
                                   {"shape", "values_view", "tables", "unwanted", "take_back",
                                    "scroll_arrows", "extra_buttons", "one_page"})
                        : r.object(in, "",
                                   {"space", "pictures", "fonts", "colours", "pieces", "items",
                                    "page", "value_bar", "resources", "words"},
                                   {"shape", "values_view", "tables", "unwanted", "take_back",
                                    "scroll_arrows", "extra_buttons", "one_page"});
    if (!good || r.failed())
        return std::unexpected(r.fault());
    // (The lists that need one entry for each item are judged together, before any is read.)
    if (const auto lists = trade_page_list_lengths(in, items);
        !lists.counts.empty() || !lists.indexes.empty()) {
        std::string said;
        const auto join = [](const std::vector<std::string>& parts, const char* between) {
            std::string joined;
            for (const auto& part : parts)
                joined += (joined.empty() ? "" : between) + part;
            return joined;
        };
        if (lists.counts.empty())
            said = file + ": " + join(lists.indexes, "; ");
        else
            said = core::tr("trade_page_record.game_has_items_rules_items",
                            {file, std::to_string(items), join(lists.counts, ", "),
                             (lists.indexes.empty() ? "" : "; " + join(lists.indexes, "; "))});
        return core::fail(core::errc::invalid, said);
    }
    auto& l = out.layout;
    l.values_view = r.values_view;
    if (r.one_page) {
        // (A page of one page is read without the second page's keys: they are refused, not
        // ignored.)
        for (const char* key : {"tables", "resources", "values"})
            if (in.contains(key))
                r.refuse(key, core::tr("trade_page_record.page_one_page_one_page_has_no"));
        trade_page_layout::one_page_look look;
        if (in.contains("heading_align")) {
            const auto align = r.words(in.at("heading_align"), "heading_align");
            if (align == "centre")
                look.centred = true;
            else if (align != "left")
                r.refuse("heading_align", core::tr("trade_page_record.must_left_centre"));
        }
        if (in.contains("table_tile"))
            look.table_tile = r.number(in.at("table_tile"), "table_tile", 16, 512);
        l.one_page = look;
    }
    if (in.contains("tables")) {
        l.tables = r.list<std::string>(
            in.at("tables"), "tables", 1, most_tables,
            [&](const json& v, const std::string& at) { return r.words(v, at, true); });
        for (std::size_t i = 0; i < l.tables.size() && !r.failed(); ++i)
            for (std::size_t k = 0; k < i; ++k)
                if (l.tables[k] == l.tables[i])
                    r.refuse("tables[" + std::to_string(i) + "]",
                             core::tr("trade_page_record.names_family_table_before"));
    }
    if (in.contains("take_back")) {
        const auto& flag = in.at("take_back");
        if (!flag.is_boolean())
            r.refuse("take_back", core::tr("trade_page_record.must_true_false"));
        else
            l.table_takes_back = flag.get<bool>();
    }
    if (in.contains("extra_buttons"))
        l.extra_buttons =
            r.extra_buttons(in.at("extra_buttons"), "extra_buttons", true, most_extra_buttons);
    if (in.contains("scroll_arrows")) {
        const auto& s = in.at("scroll_arrows");
        if (r.object(s, "scroll_arrows", {"arrow", "dim"}, {"fill", "outline"})) {
            trade_page_layout::arrow_look look;
            look.arrow = r.colour(s.at("arrow"), "scroll_arrows.arrow");
            look.dim = r.colour(s.at("dim"), "scroll_arrows.dim");
            if (s.contains("fill"))
                look.fill = r.colour(s.at("fill"), "scroll_arrows.fill");
            if (s.contains("outline"))
                look.outline = r.colour(s.at("outline"), "scroll_arrows.outline");
            l.arrows = look;
        }
    }
    if (in.contains("unwanted")) {
        const auto& u = in.at("unwanted");
        if (r.object(u, "unwanted", {"ramp", "text"})) {
            trade_page_layout::unwanted_look look;
            look.ramp =
                r.list<int>(u.at("ramp"), "unwanted.ramp", 1, 16,
                            [&](const json& v, const std::string& at) { return r.colour(v, at); });
            look.text = r.colour(u.at("text"), "unwanted.text");
            l.unwanted = std::move(look);
        }
    }
    read_space(r, in, l);
    read_fonts_and_colours(r, in, l);
    read_pieces(r, in, l);
    read_page(r, in, l);
    read_value_bar(r, in, l);
    if (!r.one_page)
        read_resources(r, in, l);
    read_values(r, in, l);
    read_words(r, in, out);
    if (r.failed())
        return std::unexpected(r.fault());
    return out;
}

core::result<std::vector<trade_extra_button>> read_trade_buttons_record(std::string_view text,
                                                                        const std::string& file) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return core::fail(core::errc::invalid, core::tr("trade_page_record.not_json",
                                                        {file, core::json_fault_note(text)}));
    record_reader r(file, trade::item_table::original()->size());
    if (!r.object(in, "", {"extra_buttons"}))
        return std::unexpected(r.fault());
    auto out =
        r.extra_buttons(in.at("extra_buttons"), "extra_buttons", false, most_default_extra_buttons);
    if (r.failed())
        return std::unexpected(r.fault());
    return out;
}

std::string take_trade_outlines(trade_page_layout& layout, const trade::item_table& items) {
    const auto& known = layout.plain_outlines;
    if (known.empty())
        return {};
    for (std::size_t i = 0; i < items.size() && i < layout.item_picture.size(); ++i) {
        const auto& item = items.items()[i];
        if (item.outline.empty())
            continue;
        const auto at = std::ranges::find(known, item.outline, &std::pair<std::string, int>::first);
        if (at == known.end()) {
            std::string names;
            for (const auto& [name, cut] : known)
                names += (names.empty() ? "" : ", ") + name;
            return core::tr("trade_page_record.item_has_outline_rules_items",
                            {item.id, item.outline, names});
        }
        if (layout.item_picture[i] == layout.plain_picture)
            layout.item_picture[i] = at->second;
    }
    return {};
}

} // namespace starspeed::games::screens
