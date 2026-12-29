#include "games/wide/supply/hit_boxes_json.h"

#include "core/json_fault.h"
#include "core/words.h"

#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

core::error bad(const std::string& where, const std::string& why) {
    return core::error{core::errc::invalid, where + ": " + why};
}

/// Reads three whole numbers (each from `low` to 32767) from `value` into `out`; the empty string
/// if all is well, else what is wrong.
std::string three(const json& value, int low, std::int16_t* out) {
    if (!value.is_array() || value.size() != 3)
        return core::tr("hit_boxes_json.must_list_three_whole_numbers");
    for (std::size_t i = 0; i < 3; ++i) {
        const auto& v = value[i];
        if (!v.is_number_integer() || v.get<long long>() < low || v.get<long long>() > 32767)
            return core::tr("hit_boxes_json.must_whole_numbers_from_32767", {std::to_string(low)});
        out[i] = static_cast<std::int16_t>(v.get<long long>());
    }
    return {};
}

/// Reads one model's list of at most `most` boxes at `place`.
core::result<std::vector<combat::hit_box>> read_boxes(const json& list, const std::string& where,
                                                      const std::string& place, std::size_t most) {
    if (!list.is_array())
        return std::unexpected(bad(where, core::tr("hit_boxes_json.must_list_boxes", {place})));
    if (list.size() > most)
        return std::unexpected(bad(
            where, core::tr("hit_boxes_json.has_more_than_boxes", {place, std::to_string(most)})));
    std::vector<combat::hit_box> out;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::string here = place + " box " + std::to_string(i);
        const auto& box = list[i];
        if (!box.is_object())
            return std::unexpected(bad(where, core::tr("hit_boxes_json.must_object", {here})));
        for (const auto& [key, value] : box.items())
            if (key != "from" && key != "size" && key != "mass" && key != "turn")
                return std::unexpected(
                    bad(where, core::tr("hit_boxes_json.not_key_box", {here, key})));
        if (!box.contains("from") || !box.contains("size"))
            return std::unexpected(bad(where, core::tr("hit_boxes_json.from_size_needed", {here})));
        std::int16_t from[3]{}, size[3]{};
        if (const auto why = three(box.at("from"), -32768, from); !why.empty())
            return std::unexpected(bad(where, core::tr("hit_boxes_json.from", {here, why})));
        if (const auto why = three(box.at("size"), 0, size); !why.empty())
            return std::unexpected(bad(where, core::tr("hit_boxes_json.size", {here, why})));
        combat::hit_box made;
        made.x = from[0], made.y = from[1], made.z = from[2];
        made.dx = size[0], made.dy = size[1], made.dz = size[2];
        if (box.contains("turn")) {
            std::int16_t turn[3]{};
            if (const auto why = three(box.at("turn"), -32768, turn); !why.empty())
                return std::unexpected(bad(where, core::tr("hit_boxes_json.turn", {here, why})));
            made.yaw = turn[0], made.pitch = turn[1], made.roll = turn[2];
        }
        if (box.contains("mass")) {
            const auto& mass = box.at("mass");
            if (!mass.is_number_integer() || mass.get<long long>() < 0 ||
                mass.get<long long>() > 65535)
                return std::unexpected(
                    bad(where, core::tr("hit_boxes_json.mass_must_whole_number_from", {here})));
            made.mass = static_cast<std::uint16_t>(mass.get<long long>());
        }
        out.push_back(made);
    }
    return out;
}

/// Reads a file's worth of models, each a list of boxes, at `place`.
core::result<std::vector<std::vector<combat::hit_box>>>
read_models(const json& models, const std::string& where, const std::string& place) {
    if (!models.is_array())
        return std::unexpected(bad(where, core::tr("hit_boxes_json.must_list_models", {place})));
    if (models.size() > hit_boxes_most_models)
        return std::unexpected(
            bad(where, core::tr("hit_boxes_json.has_more_than_128_models", {place})));
    std::vector<std::vector<combat::hit_box>> out;
    for (std::size_t i = 0; i < models.size(); ++i) {
        auto boxes = read_boxes(models[i], where, place + " model " + std::to_string(i),
                                hit_boxes_most_boxes);
        if (!boxes)
            return std::unexpected(boxes.error());
        out.push_back(std::move(*boxes));
    }
    return out;
}

} // namespace

core::result<std::vector<combat::hit_box>> read_hit_box_list(const nlohmann::json& list,
                                                             const std::string& where,
                                                             const std::string& place,
                                                             std::size_t most) {
    return read_boxes(list, where, place, most);
}

core::result<combat::hit_boxes::lists> read_hit_boxes_json(std::string_view text,
                                                           const std::string& where) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(
            bad(where, core::tr("hit_boxes_json.not_json", {core::json_fault_note(text)})));
    if (!in.is_object())
        return std::unexpected(bad(where, core::tr("hit_boxes_json.must_object_2")));
    for (const auto& [key, value] : in.items())
        if (key != "player" && key != "species")
            return std::unexpected(bad(where, core::tr("hit_boxes_json.not_key_boxes", {key})));
    combat::hit_boxes::lists out;
    if (in.contains("player")) {
        auto player = read_models(in.at("player"), where, "'player'");
        if (!player)
            return std::unexpected(player.error());
        out.player = std::move(*player);
    }
    if (in.contains("species")) {
        const auto& species = in.at("species");
        if (!species.is_array())
            return std::unexpected(
                bad(where, core::tr("hit_boxes_json.species_must_list_files_models")));
        if (species.size() > hit_boxes_most_species)
            return std::unexpected(bad(where, core::tr("hit_boxes_json.species_has_more_than_64")));
        for (std::size_t s = 0; s < species.size(); ++s) {
            auto models = read_models(species[s], where, "'species' " + std::to_string(s));
            if (!models)
                return std::unexpected(models.error());
            out.species.push_back(std::move(*models));
        }
    }
    return out;
}

} // namespace starspeed::games::supply
