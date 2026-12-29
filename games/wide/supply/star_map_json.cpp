#include "games/wide/supply/star_map_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/trade/trade.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <optional>
#include <utility>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

/// Reads the values of the file, remembering the first thing that is wrong, with its place.
class look_reader {
public:
    std::string wrong;

    bool fail(const std::string& at, const std::string& why) {
        if (wrong.empty())
            wrong = (at.empty() ? std::string() : "'" + at + "': ") + why;
        return false;
    }
    bool refuse(const std::string& at, const json& value, const std::string& accepted) {
        return fail(at, core::tr("star_map_json.value_not_accepted_give",
                                 {core::json_told(value), accepted}));
    }
    /// Whether `in` is an object that has no keys but `known`.
    bool keys(const json& in, const std::string& at, std::initializer_list<std::string_view> known,
              const std::string& example) {
        if (!in.is_object())
            return refuse(at, in, core::tr("star_map_json.object", {example}));
        for (const auto& [key, value] : in.items()) {
            bool is_known = false;
            std::string all;
            for (const auto one : known) {
                is_known = is_known || one == key;
                all += (all.empty() ? "'" : ", '") + std::string(one) + "'";
            }
            if (!is_known)
                return fail(at,
                            core::tr("star_map_json.key_not_known_here_keys", {key, all, example}));
        }
        return true;
    }
    static const json* find(const json& in, const char* key) {
        const auto it = in.find(key);
        return it == in.end() ? nullptr : &*it;
    }
    static std::string under(const std::string& at, const char* key) {
        return at.empty() ? key : at + "." + key;
    }

    template <typename T>
    bool colour(const json& in, const char* key, T& out, const std::string& at) {
        const auto* value = find(in, key);
        if (!value)
            return true;
        content::rgb made;
        const std::array<std::uint8_t*, 3> parts{&made.r, &made.g, &made.b};
        bool good = value->is_array() && value->size() == 3;
        for (std::size_t k = 0; good && k < 3; ++k) {
            const auto& part = (*value)[k];
            good = part.is_number_unsigned() && part.get<unsigned long long>() <= 255;
            if (good)
                *parts[k] = part.get<std::uint8_t>();
        }
        if (!good)
            return refuse(under(at, key), *value,
                          core::tr("star_map_json.colour_red_green_blue_three"));
        out = made;
        return true;
    }
    template <typename T>
    bool number(const json& in, const char* key, double low, double high, T& out,
                const std::string& at, const std::string& what, const std::string& example) {
        const auto* value = find(in, key);
        if (!value)
            return true;
        if (!value->is_number() || value->get<double>() < low || value->get<double>() > high) {
            const auto told = [](double v) {
                return json(v == static_cast<int>(v) ? json(static_cast<int>(v)) : json(v)).dump();
            };
            return refuse(
                under(at, key), *value,
                core::tr("star_map_json.number_from", {what, told(low), told(high), example}));
        }
        out = value->get<double>();
        return true;
    }
    bool whole_number(const json& in, const char* key, int low, int high, int& out,
                      const std::string& at, const std::string& what, const std::string& example) {
        const auto* value = find(in, key);
        if (!value)
            return true;
        const double given = value->is_number() ? value->get<double>() : low - 1.0;
        if (given < low || given > high || given != std::floor(given))
            return refuse(under(at, key), *value,
                          core::tr("star_map_json.whole_number_from",
                                   {what, std::to_string(low), std::to_string(high), example}));
        out = static_cast<int>(given);
        return true;
    }
    template <typename T>
    bool flag(const json& in, const char* key, T& out, const std::string& at,
              const std::string& what) {
        const auto* value = find(in, key);
        if (!value)
            return true;
        if (!value->is_boolean())
            return refuse(under(at, key), *value, core::tr("star_map_json.true_false", {what}));
        out = value->get<bool>();
        return true;
    }
    /// One of the words of `all`; `accepted` tells what they mean.
    template <typename E, typename T, std::size_t N>
    bool one_of(const json& in, const char* key,
                const std::array<std::pair<std::string_view, E>, N>& all, T& out,
                const std::string& at, const std::string& accepted) {
        const auto* value = find(in, key);
        if (!value)
            return true;
        const auto* said = value->template get_ptr<const std::string*>();
        for (const auto& [word, meaning] : all)
            if (said && *said == word) {
                out = meaning;
                return true;
            }
        return refuse(under(at, key), *value, accepted);
    }

    /// What a dot's look has, of `dots` or of a system.
    bool dot(const json& in, star_map_look::dot_look& out, const std::string& at) {
        using shape = star_map_look::shape;
        using frame = star_map_look::frame;
        static constexpr std::array<std::pair<std::string_view, shape>, 6> shapes{
            {{"dot", shape::dot},
             {"ball", shape::ball},
             {"ring", shape::ring},
             {"square", shape::square},
             {"star", shape::star},
             {"picture", shape::picture}}};
        static constexpr std::array<std::pair<std::string_view, frame>, 2> frames{
            {{"round", frame::round}, {"square", frame::square}}};
        if (!one_of(in, "shape", shapes, out.form, at,
                    core::tr("star_map_json.dot_flat_round_ball_shaded")) ||
            !number(in, "size", 1, 128, out.size, at,
                    core::tr("star_map_json.how_wide_dot_charts_units"), "10") ||
            !one_of(in, "frame", frames, out.framed, at,
                    core::tr("star_map_json.round_picture_cut_circle_square")) ||
            !colour(in, "frame_colour", out.frame_colour, at))
            return false;
        if (const auto* value = find(in, "picture")) {
            const auto* name = value->get_ptr<const std::string*>();
            // (A path inside pictures/.)
            const bool good =
                name && !name->empty() && name->size() <= 200 && name->front() != '/' &&
                name->back() != '/' && name->find("..") == std::string::npos &&
                name->find_first_of("\\:") == std::string::npos && !name->ends_with(".png");
            if (!good)
                return refuse(under(at, "picture"), *value,
                              core::tr("star_map_json.name_picture_folder_pictures_without"));
            out.picture = *name;
        }
        return true;
    }
    /// A picture's shape and frame go with a picture (`common` is that of all dots).
    bool dot_fits(const star_map_look::dot_look& of, const std::string& at,
                  const star_map_look::dot_look* common) {
        const bool has = !of.picture.empty() || (common && !common->picture.empty());
        if (of.form == star_map_look::shape::picture && !has)
            return fail(at, core::tr("star_map_json.shape_picture_needs_key_picture"));
        if ((of.framed || of.frame_colour) && !has)
            return fail(at, core::tr("star_map_json.frame_frame_colour_picture_give"));
        return true;
    }

    bool line(const json& in, star_map_look::line& out, const std::string& at) {
        const std::string example = "{\"from\": \"harbour\", \"to\": \"margin\"}";
        if (!keys(in, at, {"from", "to", "colour", "width", "dashed"}, example))
            return false;
        for (const auto& [key, end] : {std::pair{"from", &out.from}, std::pair{"to", &out.to}}) {
            const auto* value = find(in, key);
            const auto* name = value ? value->get_ptr<const std::string*>() : nullptr;
            if (!name || name->empty())
                return fail(at, core::tr("star_map_json.line_needs_from_two_systems", {example}));
            *end = trade::system_key(*name);
        }
        if (out.from == out.to)
            return fail(
                at, core::tr("star_map_json.line_begins_ends_same_system", {out.from, example}));
        return colour(in, "colour", out.colour, at) && width(in, out.width, at) &&
               flag(in, "dashed", out.dashed, at, core::tr("star_map_json.whether_line_dashed"));
    }
    bool width(const json& in, std::optional<double>& out, const std::string& at) {
        return number(in, "width", .25, 32, out, at,
                      core::tr("star_map_json.how_wide_line_charts_units"), "1.5");
    }

    bool lines(const json& in, star_map_look::lines_look& out) {
        using which = star_map_look::which_lines;
        static constexpr std::array<std::pair<std::string_view, which>, 3> ways{
            {{"none", which::none}, {"listed", which::listed}, {"near", which::near}}};
        const std::string example = "{\"list\": [{\"from\": \"harbour\", \"to\": \"margin\"}]}";
        if (!keys(in, "lines", {"colour", "width", "dashed", "which", "list"}, example) ||
            !colour(in, "colour", out.colour, "lines") || !width(in, out.width, "lines") ||
            !flag(in, "dashed", out.dashed, "lines",
                  core::tr("star_map_json.whether_lines_dashed")))
            return false;
        if (const auto* list = find(in, "list")) {
            if (!list->is_array())
                return refuse("lines.list", *list,
                              core::tr("star_map_json.list_lines_from_harbour_margin"));
            for (std::size_t i = 0; i < list->size(); ++i)
                if (!line((*list)[i], out.list.emplace_back(),
                          "lines.list[" + std::to_string(i) + "]"))
                    return false;
            out.which = which::listed;
        }
        return one_of(in, "which", ways, out.which, "lines",
                      core::tr("star_map_json.none_no_lines_but_course"));
    }

    bool look(const json& in, star_map_look& out) {
        const std::string example = "{\"dots\": {\"shape\": \"ball\", \"size\": 10}}";
        if (!in.is_object())
            return fail("", core::tr("star_map_json.file_must_hold_object_usual", {example}));
        if (!keys(in, "", {"dots", "lines", "course", "grid", "dust", "names", "turn", "systems"},
                  example))
            return false;
        if (const auto* dots = find(in, "dots")) {
            static constexpr std::array<std::pair<std::string_view, bool>, 2> orders{
                {{"sun", false}, {"holder", true}}};
            if (!keys(*dots, "dots",
                      {"shape", "size", "colours", "picture", "frame", "frame_colour", "depth"},
                      "{\"shape\": \"ball\", \"size\": 10, \"colours\": \"sun\"}") ||
                !number(*dots, "depth", 1, 4, out.dots.depth, "dots",
                        core::tr("star_map_json.how_strongly_near_far_dots"), "2") ||
                !one_of(*dots, "colours", orders, out.dots.holder_first, "dots",
                        core::tr("star_map_json.sun_system_has_suns_colour")) ||
                !dot(*dots, out.dots, "dots") || !dot_fits(out.dots, "dots", nullptr))
                return false;
        }
        if (const auto* given = find(in, "lines"); given && !lines(*given, out.lines))
            return false;
        if (const auto* course = find(in, "course"))
            if (!keys(*course, "course", {"colour", "width"},
                      "{\"colour\": [250, 210, 90], \"width\": 2}") ||
                !colour(*course, "colour", out.course.colour, "course") ||
                !width(*course, out.course.width, "course"))
                return false;
        if (const auto* grid = find(in, "grid")) {
            using shape = star_map_look::grid_look::shape;
            static constexpr std::array<std::pair<std::string_view, shape>, 3> shapes{
                {{"squares", shape::squares}, {"disc", shape::disc}, {"ring", shape::ring}}};
            static constexpr std::array<std::pair<std::string_view, bool>, 2> levels{
                {{"lowest", false}, {"middle", true}}};
            out.grid.show = true;
            if (!keys(*grid, "grid", {"show", "shape", "level", "colour", "uprights"},
                      "{\"colour\": [40, 50, 60], \"uprights\": true}") ||
                !flag(*grid, "show", out.grid.show, "grid",
                      core::tr("star_map_json.whether_grid_drawn")) ||
                !one_of(*grid, "shape", shapes, out.grid.form, "grid",
                        core::tr("star_map_json.squares_disc_three_rings_spokes")) ||
                !one_of(*grid, "level", levels, out.grid.middle, "grid",
                        core::tr("star_map_json.lowest_grid_lies_under_systems")) ||
                !colour(*grid, "colour", out.grid.colour, "grid") ||
                !flag(*grid, "uprights", out.grid.uprights, "grid",
                      core::tr("star_map_json.whether_thin_line_goes_from")))
                return false;
        }
        if (const auto* dust = find(in, "dust")) {
            out.dust.count = 150;
            if (!keys(*dust, "dust", {"count", "colour"},
                      "{\"count\": 150, \"colour\": [120, 130, 160]}") ||
                !whole_number(*dust, "count", 0, 1000, out.dust.count, "dust",
                              core::tr("star_map_json.about_how_many_small_lights"), "150") ||
                !colour(*dust, "colour", out.dust.colour, "dust"))
                return false;
        }
        if (const auto* names = find(in, "names"))
            if (!keys(*names, "names", {"colour", "chosen_colour"},
                      "{\"colour\": [180, 190, 200], \"chosen_colour\": [250, 210, 90]}") ||
                !colour(*names, "colour", out.names.colour, "names") ||
                !colour(*names, "chosen_colour", out.names.chosen_colour, "names"))
                return false;
        if (const auto* turn = find(in, "turn")) {
            if (!keys(*turn, "turn", {"seconds", "yaw", "tilt", "height_drawn", "room"},
                      "{\"seconds\": 40, \"yaw\": 25, \"tilt\": 30}") ||
                !number(*turn, "seconds", 5, 3600, out.turn.seconds, "turn",
                        core::tr("star_map_json.how_long_map_takes_turn"), "40") ||
                !number(*turn, "yaw", -360, 360, out.turn.yaw, "turn",
                        core::tr("star_map_json.how_far_map_turned_opens"), "25") ||
                !number(*turn, "tilt", 4, 90, out.turn.tilt, "turn",
                        core::tr("star_map_json.how_steeply_map_looked_down"), "30") ||
                !number(*turn, "height_drawn", 0, 1000, out.turn.height_drawn, "turn",
                        core::tr("star_map_json.how_large_systems_heights_drawn"), "100"))
                return false;
            if (const auto* room = find(*turn, "room")) {
                const std::string what = core::tr("star_map_json.how_much_view_left_free");
                out.turn.room = star_map_look::turn_look::margins{};
                auto& made = *out.turn.room;
                if (!keys(*room, "turn.room", {"sides", "above", "below"},
                          "{\"sides\": 40, \"above\": 36, \"below\": 20}") ||
                    !number(*room, "sides", 0, 1000, made.sides, "turn.room", what, "40") ||
                    !number(*room, "above", 0, 1000, made.above, "turn.room", what, "36") ||
                    !number(*room, "below", 0, 1000, made.below, "turn.room", what, "20"))
                    return false;
            }
        }
        if (const auto* systems = find(in, "systems")) {
            if (!systems->is_object())
                return refuse("systems", *systems,
                              core::tr("star_map_json.object_key_each_system_harbour"));
            for (const auto& [name, given] : systems->items()) {
                const std::string at = "systems." + name;
                star_map_look::system_look made;
                if (!keys(given, at,
                          {"colour", "shape", "size", "picture", "frame", "frame_colour"},
                          "{\"colour\": [255, 214, 150], \"size\": 14}") ||
                    !colour(given, "colour", made.colour, at) || !dot(given, made, at) ||
                    !dot_fits(made, at, &out.dots))
                    return false;
                if (!out.systems.emplace(trade::system_key(name), std::move(made)).second)
                    return fail(at, core::tr("star_map_json.system_given_twice_large_small"));
            }
        }
        return true;
    }
};

} // namespace

core::result<star_map_look> read_star_map_json(std::string_view text, const std::string& file) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return core::fail(core::errc::invalid, core::tr("star_map_json.file_not_json",
                                                        {file, core::json_fault_note(text)}));
    look_reader reader;
    star_map_look out;
    if (!reader.look(in, out))
        return core::fail(core::errc::invalid, file + ": " + reader.wrong);
    return out;
}

} // namespace starspeed::games::supply
