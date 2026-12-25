#include "games/wide/supply/encounter_base.h"

#include "core/sha256.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <span>
#include <utility>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

std::string lower(std::string_view name) {
    std::string out(name);
    std::ranges::transform(out, out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

json parsed(std::string_view text) {
    json out = json::parse(text.begin(), text.end(), nullptr, false);
    return out.is_object() ? out : json::object();
}

std::string text_of(const json& doc, const char* key) {
    const auto found = doc.find(key);
    return found != doc.end() && found->is_string() ? found->get<std::string>() : std::string();
}

} // namespace

core::result<void> replace_improved(std::vector<place_encounter>& all) {
    const auto find = [&](const std::string& name) {
        return std::ranges::find_if(
            all, [&](const place_encounter& one) { return lower(one.name) == lower(name); });
    };
    const auto refuse = [](const place_encounter& one, const std::string& why) {
        return core::fail(core::errc::invalid,
                          "encounters/" + one.name + ".json: 'improves': " + why);
    };
    std::map<std::string, std::string> taken; // the original -> the version of it
    for (const auto& one : all) {
        if (one.improves.empty())
            continue;
        const std::string from = lower(one.improves);
        if (from == lower(one.name))
            return refuse(one, "a file cannot be the improved version of itself. Name the "
                               "encounter it was copied from, or leave 'improves' out.");
        if (const auto original = find(one.improves);
            original != all.end() && !original->improves.empty())
            return refuse(one, "'" + one.improves +
                                   "' is itself an improved version, of '" + original->improves +
                                   "'. Name '" + original->improves + "' here, and keep only one "
                                   "improved version of it.");
        if (const auto [it, added] = taken.emplace(from, one.name); !added)
            return refuse(one, "'" + one.improves + "' already has the improved version '" +
                                   it->second +
                                   "', and the game can play only one in its place. Take one of "
                                   "the two files away, or take its 'improves' out.");
    }
    std::map<std::string, std::string> names; // the original -> its name as the game has it
    std::erase_if(all, [&](const place_encounter& one) {
        const bool replaced = one.improves.empty() && taken.contains(lower(one.name));
        if (replaced)
            names.emplace(lower(one.name), one.name);
        return replaced;
    });
    for (auto& one : all) {
        if (one.improves.empty())
            continue;
        const auto found = names.find(lower(one.improves));
        one.file = std::exchange(one.name,
                                 found != names.end() ? found->second : lower(one.improves));
    }
    return {};
}

std::map<std::string, std::string> encounter_parts(std::string_view text) {
    std::map<std::string, std::string> out;
    const json doc = parsed(text);
    for (const auto& [key, value] : doc.items()) {
        if (key.starts_with("_") || key == "improves" || key == "base_print")
            continue;
        if ((key == "player" || key == "keeps" || key == "bodies") && value.is_object()) {
            for (const auto& [member, inner] : value.items())
                out[key + "." + member] = inner.dump();
        } else {
            out[key] = value.dump();
        }
    }
    return out;
}

std::string encounter_print(std::string_view text) {
    std::string all;
    for (const auto& [name, value] : encounter_parts(text))
        all += name + "=" + value + "\n";
    return core::sha256_hex(
        std::span(reinterpret_cast<const std::uint8_t*>(all.data()), all.size()));
}

std::optional<std::string> original_moved_on(const std::string& path, std::string_view copy,
                                             const std::string& original_path,
                                             std::string_view original,
                                             const std::optional<std::string>& base) {
    const std::string from = text_of(parsed(copy), "base_print");
    if (from.empty() || encounter_print(original) == from)
        return std::nullopt;
    std::string what = " The version you copied was not kept, so which parts changed cannot be "
                       "told.";
    if (base && encounter_print(*base) == from) {
        const auto before = encounter_parts(*base), now = encounter_parts(original);
        std::vector<std::string> names;
        for (const auto& [name, value] : now)
            if (const auto old = before.find(name); old == before.end() || old->second != value)
                names.push_back(name);
        for (const auto& [name, value] : before)
            if (!now.contains(name))
                names.push_back(name);
        what = " Changed there:";
        for (std::size_t i = 0; i < names.size(); ++i)
            what += (i == 0 ? " " : i + 1 == names.size() ? " and " : ", ") + names[i];
        what += ".";
    }
    return path + " is your improved version of " + original_path + ", and " + original_path +
           " has changed since you copied it." + what +
           " The game plays your version, so those changes are not in it. Nothing is merged by "
           "itself: the studio's command encounter.merge takes what you did not change, or copy "
           "what you want by hand and then run encounter.seen_new.";
}

} // namespace starspeed::games::supply
