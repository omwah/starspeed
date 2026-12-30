#include "games/common/sequence/front_json.h"

#include "core/words.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>

namespace starspeed::games::sequence {

namespace {

std::string in_quotes(std::string_view key) {
    return "'" + std::string(key) + "'";
}

} // namespace

bool whole_between(const nlohmann::json& value, long long low, long long high) {
    if (value.is_number_unsigned() && high < 0)
        return false;               // (a number read as unsigned is not below nothing)
    if (value.is_number_unsigned()) // (read as unsigned, so that one past a long long stays large)
        return low <= 0
                   ? value.get<unsigned long long>() <= static_cast<unsigned long long>(high)
                   : value.get<unsigned long long>() >= static_cast<unsigned long long>(low) &&
                         value.get<unsigned long long>() <= static_cast<unsigned long long>(high);
    return value.is_number_integer() && value.get<long long>() >= low &&
           value.get<long long>() <= high;
}

std::optional<int> colour_of(const nlohmann::json& value, std::string_view key, int low,
                             const ui::colour_names* names, std::string& why) {
    if (whole_between(value, low, 255))
        return value.get<int>();
    if (value.is_array() && value.size() == 3 &&
        std::ranges::all_of(value, [](const auto& part) { return whole_between(part, 0, 255); }))
        return ui::own_colour({value[0].get<std::uint8_t>(), value[1].get<std::uint8_t>(),
                               value[2].get<std::uint8_t>()});
    if (value.is_string()) {
        const auto name = value.get<std::string>();
        if (!names)
            return ui::own_colour({});
        if (const auto at = names->find(name); at != names->end())
            return ui::own_colour(at->second);
        why = core::tr("front_json.no_colour_named", {in_quotes(key), name});
        return std::nullopt;
    }
    why = core::tr(low < 0 ? "front_json.must_colour_or_none" : "front_json.must_colour",
                   {in_quotes(key)});
    return std::nullopt;
}

bool plain_name(std::string_view name) {
    return !name.empty() && name.size() <= 64 && name.front() != '.' &&
           std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

bool json_reader::fail(std::string_view where, std::string_view why, core::errc code) {
    if (!error_) {
        std::string message = file_ + ": ";
        if (!where.empty())
            message += std::string(where) + ": ";
        error_ = core::error{code, message + std::string(why)};
    }
    return false;
}

bool json_reader::keys(const nlohmann::json& in, std::initializer_list<std::string_view> known,
                       std::string_view where) {
    std::string all;
    for (const auto key : known)
        all += (all.empty() ? "" : ", ") + in_quotes(key);
    if (!in.is_object())
        return fail(where, core::tr("front_json.must_object_which_may_have", {all}));
    for (const auto& [key, value] : in.items())
        if (std::ranges::find(known, std::string_view(key)) == known.end())
            return fail(where, core::tr("front_json.there_nothing_called_here_what",
                                        {in_quotes(key), all}));
    return true;
}

bool json_reader::number(const nlohmann::json& in, std::string_view key, int low, int high,
                         int& out, std::string_view where, bool needed) {
    const auto at = in.find(key);
    if (at == in.end())
        return needed ? fail(where,
                             core::tr("front_json.needed_give_whole_number_from",
                                      {in_quotes(key), std::to_string(low), std::to_string(high)}))
                      : true;
    if (!whole_between(*at, low, high))
        return fail(where, core::tr("front_json.must_whole_number_from",
                                    {in_quotes(key), std::to_string(low), std::to_string(high)}));
    out = at->get<int>();
    return true;
}

bool json_reader::colour(const nlohmann::json& in, std::string_view key, int& out,
                         std::string_view where, int low, bool needed) {
    const auto at = in.find(key);
    if (at == in.end())
        return needed ? fail(where, core::tr("front_json.needed_give_colour", {in_quotes(key)}))
                      : true;
    std::string why;
    const auto read = colour_of(*at, key, low, names_, why);
    if (!read)
        return fail(where, why);
    out = *read;
    return true;
}

bool json_reader::words(const nlohmann::json& in, std::string_view key, std::string& out,
                        std::string_view where, bool needed, bool plain) {
    const auto at = in.find(key);
    if (at == in.end())
        return needed ? fail(where,
                             core::tr("front_json.needed_give_words_quotes_fuel", {in_quotes(key)}))
                      : true;
    if (!at->is_string() || at->get<std::string>().size() > 1000)
        return fail(where, core::tr("front_json.must_words_most_1000_bytes", {in_quotes(key)}));
    const auto value = at->get<std::string>();
    if (plain && !plain_name(value))
        return fail(where, core::tr("front_json.must_plain_name_letters_digits", {in_quotes(key)}));
    out = value;
    return true;
}

bool json_reader::flag(const nlohmann::json& in, std::string_view key, bool& out,
                       std::string_view where) {
    const auto at = in.find(key);
    if (at == in.end())
        return true;
    if (!at->is_boolean())
        return fail(where, core::tr("front_json.must_true_false_true", {in_quotes(key)}));
    out = at->get<bool>();
    return true;
}

bool json_reader::alignment(const nlohmann::json& in, std::string_view key, align& out,
                            std::string_view where) {
    std::string value;
    if (!words(in, key, value, where))
        return false;
    if (value.empty() && !in.contains(key))
        return true;
    if (value == "left")
        out = align::left;
    else if (value == "centre")
        out = align::centre;
    else if (value == "right")
        out = align::right;
    else
        return fail(where, core::tr("front_json.must_left_centre_right_centre", {in_quotes(key)}));
    return true;
}

bool json_reader::space(const nlohmann::json& in, core::layout_space& out, std::string_view where) {
    if (const auto at = in.find("space"); at != in.end()) {
        const auto fits = [](const nlohmann::json& v) { return whole_between(v, 16, 4096); };
        if (!at->is_array() || at->size() != 2 || !fits((*at)[0]) || !fits((*at)[1]))
            return fail(where, core::tr("front_json.space_must_two_whole_numbers"));
        out.width = (*at)[0].get<int>();
        out.height = (*at)[1].get<int>();
    }
    std::string shape;
    if (!words(in, "shape", shape, where))
        return false;
    if (shape == "square")
        out.shape = core::layout_space::pixel_shape::square;
    else if (shape == "tall")
        out.shape = core::layout_space::pixel_shape::tall;
    else if (in.contains("shape"))
        return fail(where, core::tr("front_json.shape_must_tall_square_square"));
    return true;
}

} // namespace starspeed::games::sequence
