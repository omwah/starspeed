#include "studio/core/kept_sets.h"

#include "core/bytes.h"
#include "core/sha256.h"
#include "studio/core/feel_facts.h"
#include "studio/core/json_edit.h"

#include <algorithm>
#include <filesystem>
#include <span>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
namespace fs = std::filesystem;

namespace {

constexpr std::ptrdiff_t longest_name = 60; ///< in letters

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

fs::path folder_of(const project& pack) {
    return pack.state_dir() / "fight-sets";
}

/// The file of the set `name`: any name can be a file's so, on any system.
fs::path file_of(const project& pack, const std::string& name) {
    const auto small = in_small_letters(name);
    const auto hash = core::sha256_hex(
        std::span(reinterpret_cast<const std::uint8_t*>(small.data()), small.size()));
    return folder_of(pack) / (hash.substr(0, 16) + ".json");
}

core::result<kept_set> read_set(const fs::path& path) {
    const auto name = path.filename().u8string();
    const std::string unreadable = "The studio cannot read a kept set of values, the file " +
                                   std::string(name.begin(), name.end()) + " in its own folder" +
                                   ". Keep the set again.";
    const auto text = read_text(path);
    if (!text)
        return std::unexpected(text.error());
    const auto doc = *text ? parse_json(**text) : core::result<json>(json());
    if (!doc || !doc->is_object() || !doc->contains("name") || !(*doc)["name"].is_string() ||
        !doc->contains("files") || !(*doc)["files"].is_object())
        return refuse(unreadable);
    kept_set out{(*doc)["name"].get<std::string>(), {}};
    for (const auto& [file, values] : (*doc)["files"].items()) {
        if ((file != fight_numbers_file && file != fight_world_file) || !values.is_object() ||
            std::ranges::any_of(values, [](const json& one) { return !one.is_number_integer(); }))
            return refuse(unreadable);
        out.files[file] = values;
    }
    return out;
}

} // namespace

core::result<void> may_be_called(const std::string& name) {
    // (A letter of another alphabet is several bytes, of which all but the first begin so.)
    const auto letters = std::ranges::count_if(
        name, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; });
    const bool good =
        !name.empty() && letters <= longest_name && name.front() != ' ' && name.back() != ' ' &&
        std::ranges::none_of(name, [](unsigned char c) { return c < 0x20 || c == 0x7f; });
    // (Words that are no UTF-8 cannot be written down.)
    if (!good || !parse_json(json(name).dump(-1, ' ', false, json::error_handler_t::replace)) ||
        json(name).dump(-1, ' ', false, json::error_handler_t::ignore) !=
            json(name).dump(-1, ' ', false, json::error_handler_t::replace))
        return refuse("A set of values needs a name of 1 to " + std::to_string(longest_name) +
                      " letters on one line, without a space before or after it, for example "
                      "name=\"heavy and slow\".");
    return {};
}

kept_set numbers_of(const held_game& game, const std::string& name) {
    kept_set out{name, {}};
    for (const char* const file : {fight_numbers_file, fight_world_file}) {
        const auto text = game.texts->find(file);
        if (text == game.texts->end())
            continue;
        const json doc = json::parse(text->second, nullptr, false);
        json values = json::object();
        for (const auto& one : feel_values())
            if (one.value.file == file && doc.is_object() && doc.contains(one.value.at))
                values[one.value.at] = doc[one.value.at];
        out.files[file] = std::move(values);
    }
    return out;
}

std::vector<kept_set> kept_sets(const project& pack, std::vector<std::string>* troubles) {
    std::vector<kept_set> out;
    std::error_code error;
    for (auto it = fs::directory_iterator(folder_of(pack), error);
         !error && it != fs::directory_iterator(); it.increment(error)) {
        if (it->path().extension() != ".json")
            continue;
        auto set = read_set(it->path());
        if (set)
            out.push_back(std::move(*set));
        else if (troubles)
            troubles->push_back(set.error().message);
    }
    std::ranges::sort(out, {}, [](const kept_set& one) { return in_small_letters(one.name); });
    return out;
}

core::result<kept_set> kept_set_named(const project& pack, const std::string& name) {
    std::error_code error;
    if (const auto file = file_of(pack, name); fs::exists(file, error))
        return read_set(file);
    std::vector<std::string> names;
    for (const auto& one : kept_sets(pack))
        names.push_back(one.name);
    return core::fail(core::errc::not_found,
                      "No set of values is kept under the name " + name + ". " +
                          (names.empty() ? "None is kept yet. fight.keep keeps the values the pack "
                                           "has now, for example fight.keep name=\"as it was\"."
                                         : "The sets kept are: " + listed(names) + "."));
}

core::result<void> keep_set(const project& pack, const kept_set& set) {
    if (auto ok = may_be_called(set.name); !ok)
        return ok;
    json files = json::object();
    for (const auto& [file, values] : set.files)
        files[file] = values;
    return write_text(file_of(pack, set.name),
                      json{{"name", set.name}, {"files", files}}.dump(1) + "\n");
}

core::result<void> forget_set(const project& pack, const std::string& name) {
    std::error_code error;
    if (!fs::remove(file_of(pack, name), error) || error)
        return refuse("The set " + name +
                      " could not be taken away. Check that you may write to the studio's own "
                      "folder.");
    return {};
}

core::result<with_set> put_set(studio_session& on, const held_game& game, const kept_set& set) {
    // (A game with rules of its own must give every number of rules/fight.json. One that the set
    // does not have, as it was kept before the game had it, then stays as the pack has it.)
    for (const bool numbers_stay : {false, true}) {
        data_edit edit(on);
        std::vector<std::string> notes;
        bool took_number = false;
        for (const auto& [group, value] : feel_values()) {
            const auto field = field_of(game, value);
            if (!field)
                continue;
            const auto file = set.files.find(value.file);
            if (file != set.files.end() && file->second.contains(value.at)) {
                const json& kept = file->second[value.at];
                if (field->there && field->value == kept)
                    continue;
                if (const auto ok = set_named(edit, game, value, kept); !ok)
                    return std::unexpected(ok.error());
            } else if (field->there) {
                if (value.file == fight_numbers_file && numbers_stay) {
                    notes.push_back("The set does not have " + value.at +
                                    ", so it stays as the pack has it.");
                    continue;
                }
                took_number = took_number || value.file == fight_numbers_file;
                if (const auto ok = edit.remove(value.file, value.at); !ok)
                    return std::unexpected(ok.error());
            }
        }
        for (const auto& [file, values] : set.files)
            for (const auto& [at, value] : values.items())
                if (std::ranges::none_of(feel_values(),
                                         [&, &where = file, &key = at](const auto& v) {
                                             return v.value.file == where && v.value.at == key;
                                         }))
                    notes.push_back("The set has a value for " + at + " of " + file +
                                    ", which this version of the game does not have. It was left "
                                    "out.");
        std::map<std::string, std::string> texts;
        for (const char* const file : {fight_numbers_file, fight_world_file})
            if (game.texts->contains(file)) {
                auto text = edit.text(file);
                if (!text)
                    return std::unexpected(text.error());
                texts[file] = std::move(*text);
            }
        auto read = read_held_game(on.pack, texts);
        if (read)
            return with_set{std::move(edit), std::move(texts), std::move(*read), std::move(notes)};
        if (numbers_stay || !took_number)
            return refuse("The game would not read the pack with the values of the set " +
                          set.name + " (" + read.error().message + ").");
    }
    return refuse("The set " + set.name + " could not be put in the pack.");
}

std::size_t differs_in(const held_game& game, const kept_set& set) {
    const auto now = numbers_of(game, {});
    const auto number = [](const kept_set& of, const named_value& value) {
        const auto file = of.files.find(value.file);
        return file == of.files.end() ? json() : file->second.value(value.at, json());
    };
    return static_cast<std::size_t>(std::ranges::count_if(feel_values(), [&](const auto& one) {
        return number(now, one.value) != number(set, one.value);
    }));
}

core::result<json> sets_compared(studio_session& on, const held_game& game, const std::string& a,
                                 const std::optional<std::string>& b) {
    const auto of = [&](const std::string& name) -> core::result<with_set> {
        const auto set = kept_set_named(on.pack, name);
        return set ? put_set(on, game, *set) : std::unexpected(set.error());
    };
    const auto first = of(a);
    if (!first)
        return std::unexpected(first.error());
    std::optional<with_set> second;
    if (b) {
        auto put = of(*b);
        if (!put)
            return std::unexpected(put.error());
        second.emplace(std::move(*put));
    }
    const held_game &one = first->game, &other = second ? second->game : game;
    json rows = json::array(), comes_to = json::array(), says = json::array();
    for (const auto& [group, value] : feel_values()) {
        const auto here = field_of(one, value), there = field_of(other, value);
        if (!here || !there || here->value == there->value)
            continue;
        json row{{"value", value.name}, {"group", group}, {"a", here->value}, {"b", there->value}};
        const auto unit = unit_of(value.name, value.file);
        if (!unit.empty())
            row["unit"] = unit_words(unit);
        const auto known = [&](const held_game& in, const json& is) -> std::string {
            if (!is.is_number() || !why_idle(in, value).empty())
                return {};
            const auto flies = number_as_flown(in, value);
            const auto amount = in_known_units(unit, flies ? *flies : is.get<double>());
            return amount ? known_words(*amount) : std::string();
        };
        if (const auto words = known(one, here->value); !words.empty())
            row["a_comes_to"] = words;
        if (const auto words = known(other, there->value); !words.empty())
            row["b_comes_to"] = words;
        rows.push_back(std::move(row));
    }
    const auto theirs = feel_comes_to(other);
    for (const auto& mine : feel_comes_to(one)) {
        const auto same = std::ranges::find(theirs, mine.name, &felt::name);
        json row{{"name", mine.name}, {"what", felt_words(mine.name)}, {"a", known_words(mine.is)}};
        row["b"] = same == theirs.end() ? json(nullptr) : json(known_words(same->is));
        comes_to.push_back(std::move(row));
    }
    if (rows.empty())
        says.push_back("The two are the same.");
    for (const auto& words : first->notes)
        says.push_back(words);
    if (second)
        for (const auto& words : second->notes)
            says.push_back(words);
    json out{{"a", a},
             {"b", b ? json(*b) : json(nullptr)},
             {"differ", std::move(rows)},
             {"comes_to", std::move(comes_to)}};
    if (!b)
        says.push_back("b is the pack as it is now, with the changes held.");
    out["says"] = std::move(says);
    return out;
}

} // namespace starspeed::studio
