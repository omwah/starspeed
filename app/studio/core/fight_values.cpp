#include "studio/core/fight_values.h"

#include "games/common/combat/fight_pace.h"
#include "studio/core/data_fields.h"
#include "studio/core/json_edit.h"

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

json value_shown(const held_game& game, const named_value& value) {
    json out;
    const auto text = game.texts->find(value.file);
    const json doc =
        text == game.texts->end() ? json::object() : json::parse(text->second, nullptr, false);
    const auto field = data_field_at(value.file, doc, value.at);
    if (field) {
        // (Left out of the file, it is what the game's readers take it for.)
        out["value"] = field->there ? field->value : field->usual;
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
