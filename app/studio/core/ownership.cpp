#include "studio/core/ownership.h"

#include "core/sha256.h"
#include "studio/core/json_edit.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace starspeed::studio {

namespace {

constexpr std::string_view first_line =
    "-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: ";

std::string checksum(std::string_view body) {
    std::string plain(body);
    std::erase(plain, '\r');
    return core::sha256_hex(
        std::span(reinterpret_cast<const std::uint8_t*>(plain.data()), plain.size()));
}

} // namespace

std::string owned_script(std::string_view body) {
    return std::string(first_line) + checksum(body) + "\n" + std::string(body);
}

script_owner owner_of(std::string_view text) {
    if (!text.starts_with(first_line))
        return script_owner::hand;
    const auto end = text.find('\n');
    if (end == std::string_view::npos)
        return script_owner::changed;
    std::string_view said = text.substr(first_line.size(), end - first_line.size());
    if (said.ends_with('\r'))
        said.remove_suffix(1);
    return said == checksum(text.substr(end + 1)) ? script_owner::studio : script_owner::changed;
}

namespace {

constexpr std::string_view encounter_line =
    "starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: ";

} // namespace

std::string owned_encounter(const nlohmann::ordered_json& doc) {
    const auto quoted = [](std::string_view text) {
        return nlohmann::ordered_json(std::string(text)).dump();
    };
    std::string out = "{\n  " + quoted(encounter_owner_key) + ": " +
                      quoted(std::string(encounter_line) + checksum(doc.dump()));
    for (const auto& [key, value] : doc.items()) {
        out += ",\n  " + quoted(key) + ": ";
        const bool rows = value.is_array() && !value.empty() && value.front().is_object();
        if (!rows) {
            out += one_line(value);
            continue;
        }
        out += "[";
        for (std::size_t i = 0; i < value.size(); ++i)
            out += (i ? ",\n    " : "\n    ") + one_line(value[i]);
        out += "\n  ]";
    }
    return out + "\n}\n";
}

script_owner owner_of_encounter(std::string_view text) {
    auto doc = nlohmann::ordered_json::parse(text.begin(), text.end(), nullptr, false);
    if (!doc.is_object())
        return script_owner::hand;
    const auto found = doc.find(encounter_owner_key);
    if (found == doc.end() || !found->is_string() ||
        !found->get_ref<const std::string&>().starts_with(encounter_line))
        return script_owner::hand;
    const std::string said = found->get<std::string>().substr(encounter_line.size());
    doc.erase(std::string(encounter_owner_key));
    return said == checksum(doc.dump()) ? script_owner::studio : script_owner::changed;
}

std::string_view owner_words(script_owner owner) {
    return owner == script_owner::hand     ? "hand-written"
           : owner == script_owner::studio ? "studio"
                                           : "changed by hand";
}

} // namespace starspeed::studio
