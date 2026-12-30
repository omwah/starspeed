#include "games/common/campaign/ending_layout.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/sequence/front_json.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace starspeed::games::common {

namespace {

using nlohmann::json;
using sequence::json_reader;
using sequence::whole_between;

/// How far a place may lie from the space's corner, either way.
constexpr int reach = 4096;

/// Reads the layout's JSON, keeping the first mistake.
class layout_reader {
public:
    layout_reader(const std::string& file, const ui::colour_names* names) : in_(file, names) {}

    /// The record, or the first mistake in `top`.
    core::result<ending_layout> read(const json& top) {
        ending_layout out;
        if (!in_.keys(top,
                      {"space", "shape", "text_colour", "text_shade", "fonts", "text_font",
                       "title_font", "stars", "scene", "page", "narration", "closing_title",
                       "closing_line", "page_heading", "page_panel", "planet", "glow", "fades",
                       "outcomes"},
                      "") ||
            !needs(top, {"space"}, "") || !in_.space(top, out.space, "") ||
            !in_.colour(top, "text_colour", out.text_colour, "", 0, true) ||
            // (Only an entry of the palette has a shade to be told.)
            (!(ui::is_own_colour(out.text_colour) && !top.contains("text_shade")) &&
             !numbers(top, "text_shade", out.text_shade, 0, 63, "")) ||
            !in_.words(top, "fonts", out.fonts, "", true, true) ||
            !in_.number(top, "text_font", 0, 63, out.text_font, "", true) ||
            !in_.number(top, "title_font", 0, 63, out.title_font, "", true) ||
            !stars(top, out.stars) || !at(top, "scene", out.scene, "") ||
            !text(top, "page", out.page) || !text(top, "narration", out.narration) ||
            !at(top, "closing_title", out.closing_title, "") ||
            !at(top, "closing_line", out.closing_line, "") || !heading(top, out) ||
            !panel(top, out) || !planet(top, out.planet) || !glow(top, out) ||
            !fades(top, out.fades) || !outcomes(top, out))
            return std::unexpected(in_.error());
        return out;
    }

private:
    /// Whether every one of `keys` is in `in`.
    bool needs(const json& in, std::initializer_list<const char*> keys, const std::string& where) {
        for (const char* key : keys)
            if (!in.contains(key))
                return in_.fail(where, core::tr("ending_layout.needed", {key}));
        return true;
    }

    /// `n` whole numbers from `low` to `high` at `key`.
    template <std::size_t n>
    bool numbers(const json& in, const char* key, std::array<int, n>& out, int low, int high,
                 const std::string& where) {
        if (!needs(in, {key}, where))
            return false;
        const auto& list = in.at(key);
        bool fits = list.is_array() && list.size() == n;
        for (std::size_t i = 0; fits && i < n; ++i)
            fits = whole_between(list[i], low, high);
        if (!fits)
            return in_.fail(where, core::tr("ending_layout.must_whole_numbers_from",
                                            {key, std::to_string(n), std::to_string(low),
                                             std::to_string(high)}));
        for (std::size_t i = 0; i < n; ++i)
            out[i] = list[i].get<int>();
        return true;
    }

    /// A place, `[x, y]`, at `key`.
    bool at(const json& in, const char* key, ending_layout::place& out, const std::string& where) {
        std::array<int, 2> xy{};
        if (!numbers(in, key, xy, -reach, reach, where))
            return false;
        out = {xy[0], xy[1]};
        return true;
    }

    /// `{"at": [x, y], "width": w}` at `key`.
    bool text(const json& top, const char* key, ending_layout::text_block& out) {
        if (!needs(top, {key}, ""))
            return false;
        const auto& in = top.at(key);
        return in_.keys(in, {"at", "width"}, key) && at(in, "at", out.at, key) &&
               in_.number(in, "width", 1, reach, out.width, key, true);
    }

    /// The page's heading, `[x, y]`, if the record has one.
    bool heading(const json& top, ending_layout& out) {
        if (!top.contains("page_heading"))
            return true;
        out.page_heading = std::decay_t<decltype(*out.page_heading)>{};
        return at(top, "page_heading", *out.page_heading, "");
    }

    /// The ground under the page, `{"rect": [x, y, width, height], "colour": c, "edge": e,
    /// "foot": f}`, if the record has one.
    bool panel(const json& top, ending_layout& out) {
        if (!top.contains("page_panel"))
            return true;
        const auto& in = top.at("page_panel");
        std::array<int, 4> rect{};
        ending_layout::ground made;
        if (!in_.keys(in, {"rect", "colour", "edge", "foot"}, "page_panel") ||
            !numbers(in, "rect", rect, -reach, reach, "page_panel") ||
            !in_.colour(in, "colour", made.colour, "page_panel", 0, true) ||
            !in_.number(in, "edge", 0, 16, made.edge, "page_panel") ||
            !in_.number(in, "foot", 0, reach, made.foot, "page_panel"))
            return false;
        if (rect[2] < 1 || rect[3] < 1)
            return in_.fail("page_panel", core::tr("ending_layout.rect_must_least_unit_across"));
        made.x = rect[0], made.y = rect[1], made.width = rect[2], made.height = rect[3];
        out.page_panel = made;
        return true;
    }

    /// An outcome's own part of the picture, `[x, y, width, height]`, if it has one.
    bool own_cut(const json& in, const std::string& where, ending_outcome_record& out) {
        if (!in.contains("cut"))
            return true;
        std::array<int, 4> cut{};
        if (!numbers(in, "cut", cut, 0, reach, where))
            return false;
        if (cut[2] < 1 || cut[3] < 1)
            return in_.fail(where, core::tr("ending_layout.cut_must_least_unit_across"));
        out.cut = cut;
        return true;
    }

    bool stars(const json& top, ending_layout::star_field& out) {
        if (!needs(top, {"stars"}, ""))
            return false;
        const auto& in = top.at("stars");
        std::array<int, 2> field{};
        if (!in_.keys(in, {"centre", "field", "spread"}, "stars") ||
            !at(in, "centre", out.centre, "stars") ||
            // (The stars are kept in 64ths of a unit in 16 bits.)
            !numbers(in, "field", field, 16, 512, "stars") ||
            !in_.number(in, "spread", 1, 8, out.spread, "stars"))
            return false;
        out.width = field[0], out.height = field[1];
        return true;
    }

    bool planet(const json& top, ending_layout::planet_path& out) {
        if (!needs(top, {"planet"}, ""))
            return false;
        const auto& in = top.at("planet");
        std::array<int, 4> cut{};
        if (!in_.keys(in, {"cut", "x", "start", "stop", "gone"}, "planet") ||
            !numbers(in, "cut", cut, 0, reach, "planet") ||
            !in_.number(in, "x", -reach, reach, out.x, "planet", true) ||
            !in_.number(in, "start", -reach, reach, out.start_y, "planet", true) ||
            !in_.number(in, "stop", -reach, reach, out.stop_y, "planet", true) ||
            !in_.number(in, "gone", -reach, reach, out.gone_y, "planet", true))
            return false;
        if (cut[2] < 1 || cut[3] < 1)
            return in_.fail("planet", core::tr("ending_layout.cut_must_least_unit_across"));
        // (It rises to where it stops, and is carried off above that.)
        if (out.stop_y >= out.start_y || out.gone_y >= out.stop_y)
            return in_.fail("planet", core::tr("ending_layout.gone_must_above_stop_stop"));
        out.cut_x = cut[0], out.cut_y = cut[1], out.width = cut[2], out.height = cut[3];
        return true;
    }

    bool glow(const json& top, ending_layout& out) {
        std::array<int, 2> range{};
        if (!numbers(top, "glow", range, 0, 255, ""))
            return false;
        if (range[0] > range[1])
            return in_.fail("", core::tr("ending_layout.glow_must_first_colour_then"));
        out.glow_first = range[0], out.glow_last = range[1];
        return true;
    }

    bool fades(const json& top, std::vector<ending_fade>& out) {
        if (!needs(top, {"fades"}, ""))
            return false;
        const auto& list = top.at("fades");
        if (!list.is_array() || list.empty() || list.size() > 64)
            return in_.fail("", core::tr("ending_layout.fades_must_list_1_64"));
        for (std::size_t i = 0; i < list.size(); ++i) {
            const std::string where = "fade " + std::to_string(i);
            ending_fade fade;
            std::array<int, 2> colours{};
            if (!in_.keys(list[i], {"from", "to", "colours"}, where) ||
                !numbers(list[i], "from", fade.from, 0, 63, where) ||
                !numbers(list[i], "to", fade.to, 0, 63, where) ||
                !numbers(list[i], "colours", colours, 0, 255, where))
                return false;
            if (colours[0] > colours[1])
                return in_.fail(where, core::tr("ending_layout.colours_must_first_colour_then"));
            fade.first = colours[0], fade.last = colours[1];
            out.push_back(fade);
        }
        return true;
    }

    /// The two passes of an outcome, `list` being the two lists of fades.
    bool passes(const json& list, const std::string& where, int count, ending_outcome_record& out) {
        if (!list.is_array() || list.size() != 2)
            return in_.fail(where, core::tr("ending_layout.must_two_lists_fades_first"));
        for (std::size_t p = 0; p < 2; ++p) {
            const auto& pass = list[p];
            if (!pass.is_array() || pass.size() > 16)
                return in_.fail(where, core::tr("ending_layout.pass_must_list_most_16"));
            for (const auto& fade : pass) {
                if (!whole_between(fade, 0, count - 1))
                    return in_.fail(where, core::tr("ending_layout.pass_names_fade_place_fades",
                                                    {std::to_string(count - 1)}));
                out.passes[p].push_back(fade.get<int>());
            }
        }
        return true;
    }

    /// The words of an outcome's page: at most 32 paragraphs of at most 1000 bytes.
    bool paragraphs(const json& in, const std::string& where, ending_outcome_record& out) {
        const auto at = in.find("paragraphs");
        if (at == in.end())
            return true;
        if (!at->is_array() || at->empty() || at->size() > 32)
            return in_.fail(where, core::tr("ending_layout.paragraphs_must_list_1_32"));
        for (const auto& p : *at) {
            if (!p.is_string() || p.get_ref<const std::string&>().size() > 1000)
                return in_.fail(where, core::tr("ending_layout.paragraph_must_words_most_1000"));
            out.paragraphs.push_back(p.get<std::string>());
        }
        return true;
    }

    bool outcomes(const json& top, ending_layout& out) {
        if (!needs(top, {"outcomes"}, ""))
            return false;
        const auto& list = top.at("outcomes");
        const auto count = static_cast<int>(out.fades.size());
        if (!list.is_array() || list.empty() || list.size() > ending_layout::most_outcomes)
            return in_.fail("", core::tr("ending_layout.outcomes_must_list_1_outcomes",
                                         {std::to_string(ending_layout::most_outcomes)}));
        out.outcomes.resize(list.size());
        for (std::size_t o = 0; o < list.size(); ++o) {
            const std::string where = "outcome " + std::to_string(o);
            auto& made = out.outcomes[o];
            if (list[o].is_array()) {
                if (!passes(list[o], where, count, made))
                    return false;
                continue;
            }
            if (!in_.keys(list[o], {"name", "passes", "paragraphs", "prompt", "scene", "cut"},
                          where) ||
                !needs(list[o], {"passes"}, where) ||
                !passes(list[o].at("passes"), where, count, made) ||
                !in_.words(list[o], "name", made.name, where, false, true) ||
                !in_.words(list[o], "prompt", made.prompt, where) ||
                !in_.words(list[o], "scene", made.scene, where, false, true) ||
                !paragraphs(list[o], where, made) || !own_cut(list[o], where, made))
                return false;
            if (!made.name.empty())
                for (std::size_t other = 0; other < o; ++other)
                    if (out.outcomes[other].name == made.name)
                        return in_.fail(where,
                                        core::tr("ending_layout.name_given_twice", {made.name}));
            if (made.paragraphs.empty() && !made.prompt.empty())
                return in_.fail(where, core::tr("ending_layout.prompt_goes_paragraphs"));
        }
        return true;
    }

    json_reader in_;
};

} // namespace

int ending_layout::outcome_index(std::string_view name, int variant) const {
    if (outcomes.empty())
        return -1;
    if (name.empty())
        return std::clamp(variant, 0, static_cast<int>(outcomes.size()) - 1);
    for (std::size_t i = 0; i < outcomes.size(); ++i)
        if (outcomes[i].name == name)
            return static_cast<int>(i);
    return -1;
}

core::result<ending_layout> read_ending_layout(std::string_view text, const std::string& file,
                                               const ui::colour_names* names) {
    const auto top = json::parse(text, nullptr, false);
    if (top.is_discarded())
        return core::fail(core::errc::invalid,
                          core::tr("ending_layout.not_json", {file, core::json_fault_note(text)}));
    return layout_reader(file, names).read(top);
}

} // namespace starspeed::games::common
