#include "studio/core/fight_values.h"

#include "games/common/combat/fight_pace.h"
#include "studio/core/data_fields.h"
#include "studio/core/json_edit.h"

#include <charconv>
#include <optional>
#include <string_view>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

flown_numbers flown(const held_game& game) {
    const auto& data = game.data();
    flown_numbers out{data.fight_numbers, data.fight_world, data.fight_shape};
    games::combat::apply_pace(out.numbers, out.world, out.shape);
    return out;
}

json pace_shown(const held_game& game) {
    const auto& world = game.data().fight_world;
    return {{"pace_percent", world.pace_percent},
            {"ship_speed_percent", world.ship_speed_percent},
            {"file", "rules/fight_world.json"}};
}

namespace {

template <class Whole, class Fields>
std::optional<int> number_of(const Whole& whole, const Fields& fields, std::string_view name) {
    for (const auto& field : fields)
        if (field.key == name)
            return whole.*field.member;
    return std::nullopt;
}

/// A number of a kind of launched craft as the fight takes it; none for what is no number, and for
/// where it starts (a place that depends on the fight).
std::optional<int> craft_number(const held_game& game, std::string_view at) {
    const auto& all = game.data().fight_shape.launch_types;
    std::size_t index = 0;
    const auto [end, error] = std::from_chars(at.data(), at.data() + at.size(), index);
    if (error != std::errc{} || end == at.data() + at.size() || *end != '/' || index >= all.size())
        return std::nullopt;
    const std::string_view name(end + 1, at.data() + at.size());
    const auto& craft = all[index];
    // (What a craft does not say of itself is the fight's.)
    if (name == "turn_rate")
        return craft.turn_rate > 0 ? craft.turn_rate : game.data().fight_numbers.missile_turn_rate;
    if (name == "missile_mass")
        return craft.missile_mass > 0 ? craft.missile_mass : game.data().fight_world.missile_mass;
    if (name == "top_speed")
        return craft.top_speed > 0 ? craft.top_speed : craft.speed;
    if (name == "model")
        return craft.model >= 0 ? craft.model : (craft.damage > 0 ? 2 : 0);
    using games::combat::launch_type;
    static constexpr std::pair<std::string_view, int launch_type::*> numbers[] = {
        {"damage", &launch_type::damage},
        {"parts", &launch_type::parts},
        {"guidance", &launch_type::guidance},
        {"speed", &launch_type::speed},
        {"accel", &launch_type::accel},
        {"turn_gain", &launch_type::turn_gain},
        {"steer_after", &launch_type::steer_after},
        {"eject_speed", &launch_type::eject_speed},
        {"eject_frames", &launch_type::eject_frames},
        {"eject_release_frames", &launch_type::eject_release_frames}};
    for (const auto& [called, member] : numbers)
        if (called == name)
            return craft.*member;
    return std::nullopt;
}

/// The number the game has for a value its file leaves out.
std::optional<int> number_in_game(const held_game& game, const named_value& value) {
    const auto& data = game.data();
    if (value.file == "rules/fight.json")
        return number_of(data.fight_numbers, games::combat::fight_number_fields(), value.at);
    if (value.file == "rules/fight_world.json")
        return number_of(data.fight_world, games::combat::fight_world_fields(), value.at);
    if (value.file == "rules/numbers.json") {
        if (value.at == "tank")
            return data.numbers.tank;
        if (value.at == "craft_store")
            return data.numbers.craft_store;
        if (value.at == "starting_pods")
            return data.numbers.starting_pods;
    }
    if (value.file == "rules/ship.json" && data.ship.hull) {
        if (value.at == "hull/points_per_percent")
            return data.ship.hull->points_per_percent;
        if (value.at == "hull/low")
            return data.ship.hull->low;
        if (value.at == "hull/plating_percent")
            return data.ship.hull->plating_percent;
    }
    constexpr std::string_view craft = "launch_types/";
    if (value.file == "rules/fight_shape.json" && value.at.starts_with(craft))
        return craft_number(game, std::string_view(value.at).substr(craft.size()));
    return std::nullopt;
}

} // namespace

std::optional<data_field> field_of(const held_game& game, const named_value& value) {
    const auto text = game.texts->find(value.file);
    const json doc =
        text == game.texts->end() ? json::object() : json::parse(text->second, nullptr, false);
    auto field = data_field_at(value.file, doc, value.at);
    // (Left out of the file, it is what the game takes it for.)
    if (field && !field->there) {
        const auto held = number_in_game(game, value);
        field->value = held ? json(*held) : field->usual;
    }
    return field;
}

std::optional<int> number_as_flown(const held_game& game, const named_value& value) {
    const auto flies = [&]() -> std::optional<int> {
        if (value.file == "rules/fight.json")
            return number_of(flown(game).numbers, games::combat::fight_number_fields(), value.at);
        if (value.file == "rules/fight_world.json")
            return number_of(flown(game).world, games::combat::fight_world_fields(), value.at);
        return std::nullopt;
    }();
    return flies == number_in_game(game, value) ? std::nullopt : flies;
}

json value_shown(const held_game& game, const named_value& value) {
    json out;
    if (const auto field = field_of(game, value)) {
        out["value"] = field->value;
        out["there"] = field->there;
        if (!field->meaning.empty())
            out["meaning"] = field->meaning;
        out["may_be"] = range_words(*field);
        if (!field->usual.is_null())
            out["usual"] = field->usual;
    }
    out["file"] = value.file;
    out["at"] = value.at;
    return out;
}

core::result<void> set_named(data_edit& edit, const held_game& game, const named_value& value,
                             const json& now) {
    if (from_program(game, value.file))
        return core::fail(core::errc::invalid, copy_it_first(game, value.file));
    const auto text = edit.text(value.file);
    if (!text) {
        if (text.error().code != core::errc::not_found)
            return std::unexpected(text.error());
        return core::fail(core::errc::invalid,
                          "The studio cannot change " + value.name + ", because the pack has no " +
                              value.file +
                              ", where it lies. The game takes the program's own value. Make the "
                              "file first; docs/modding/experimental/packs.md says what is in it.");
    }
    const auto field = data_field_at(value.file, json::parse(*text, nullptr, false), value.at);
    if (!field)
        return core::fail(core::errc::invalid, value.file + " can have no value at " + value.at +
                                                   ", so " + value.name + " was not changed.");
    if (now.is_null() && !field->needed && !field->or_null)
        return edit.remove(value.file, value.at);
    if (!may_be(*field, now))
        return core::fail(core::errc::invalid,
                          "The value of " + value.name + " must be " + range_words(*field) + ".");
    return edit.set(value.file, value.at, now);
}

std::vector<std::string> value_names(const std::vector<named_value>& values) {
    std::vector<std::string> out;
    for (const auto& one : values)
        out.push_back(one.name);
    return out;
}

std::string with_article(const std::string& name, bool capital) {
    const bool vowel = !name.empty() && std::string_view("aeiou").contains(name.front());
    return std::string(capital ? "A" : "a") + (vowel ? "n " : " ") + name;
}

} // namespace starspeed::studio
