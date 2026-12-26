#include "games/common/sequence/front_json.h"

#include <algorithm>
#include <cctype>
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

bool plain_name(std::string_view name) {
    return !name.empty() && name.size() <= 64 && name.front() != '.' &&
           std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

bool json_reader::fail(std::string_view where, std::string_view why) {
    if (!error_) {
        std::string message = file_ + ": ";
        if (!where.empty())
            message += std::string(where) + ": ";
        error_ = core::error{core::errc::invalid, message + std::string(why)};
    }
    return false;
}

bool json_reader::keys(const nlohmann::json& in, std::initializer_list<std::string_view> known,
                       std::string_view where) {
    std::string all;
    for (const auto key : known)
        all += (all.empty() ? "" : ", ") + in_quotes(key);
    if (!in.is_object())
        return fail(where, "must be an object, which may have " + all + ", for example {}.");
    for (const auto& [key, value] : in.items())
        if (std::ranges::find(known, std::string_view(key)) == known.end())
            return fail(where, "there is nothing called " + in_quotes(key) +
                                   " here. What there may be is " + all + ".");
    return true;
}

bool json_reader::number(const nlohmann::json& in, std::string_view key, int low, int high,
                         int& out, std::string_view where, bool needed) {
    const auto at = in.find(key);
    if (at == in.end())
        return needed ? fail(where, in_quotes(key) + " is needed: give a whole number from " +
                                        std::to_string(low) + " to " + std::to_string(high) +
                                        ", for example " + std::to_string(low) + ".")
                      : true;
    if (!whole_between(*at, low, high))
        return fail(where, in_quotes(key) + " must be a whole number from " + std::to_string(low) +
                               " to " + std::to_string(high) + ", for example " +
                               std::to_string(low) + ".");
    out = at->get<int>();
    return true;
}

bool json_reader::words(const nlohmann::json& in, std::string_view key, std::string& out,
                        std::string_view where, bool needed, bool plain) {
    const auto at = in.find(key);
    if (at == in.end())
        return needed ? fail(where, in_quotes(key) +
                                        " is needed: give words in quotes, for example \"Fuel\".")
                      : true;
    if (!at->is_string() || at->get<std::string>().size() > 1000)
        return fail(where,
                    in_quotes(key) +
                        " must be words (at most 1000 bytes) in quotes, for example \"Fuel\".");
    const auto value = at->get<std::string>();
    if (plain && !plain_name(value))
        return fail(where,
                    in_quotes(key) +
                        " must be a plain name (letters, digits, '.', '-', '_'), for example "
                        "\"cargo_1\".");
    out = value;
    return true;
}

bool json_reader::flag(const nlohmann::json& in, std::string_view key, bool& out,
                       std::string_view where) {
    const auto at = in.find(key);
    if (at == in.end())
        return true;
    if (!at->is_boolean())
        return fail(where, in_quotes(key) + " must be true or false, for example true.");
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
        return fail(where, in_quotes(key) + " must be \"left\", \"centre\" or \"right\", for "
                                            "example \"centre\".");
    return true;
}

bool json_reader::space(const nlohmann::json& in, core::layout_space& out, std::string_view where) {
    if (const auto at = in.find("space"); at != in.end()) {
        const auto fits = [](const nlohmann::json& v) { return whole_between(v, 16, 4096); };
        if (!at->is_array() || at->size() != 2 || !fits((*at)[0]) || !fits((*at)[1]))
            return fail(where, "'space' must be two whole numbers from 16 to 4096 (across, down), "
                               "for example [640, 360].");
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
        return fail(where, "'shape' must be \"tall\" or \"square\", for example \"square\".");
    return true;
}

} // namespace starspeed::games::sequence
