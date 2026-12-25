#include "games/wide/supply/body_layout_json.h"

#include "core/json_fault.h"

#include <cstdint>
#include <iterator>
#include <nlohmann/json.hpp>

namespace starspeed::games::supply {

using json = nlohmann::json;

bool read_body_place(sequence::json_reader& in, const json& value, const std::string& where,
                     std::array<int, 3>& out) {
    bool good = value.is_array() && value.size() == 3;
    std::int64_t squared = 0;
    for (std::size_t i = 0; good && i < 3; ++i) {
        good = sequence::whole_between(value[i], -farthest_body, farthest_body);
        if (good) {
            out[i] = value[i].get<int>();
            squared += std::int64_t{out[i]} * out[i];
        }
    }
    if (good && squared > 0 && squared <= std::int64_t{farthest_body} * farthest_body)
        return true;
    return in.fail(where, "this does not say where the body is. Give three whole numbers, across, "
                          "ahead and up from the middle of the space, not all 0 and at most "
                          "4000000 units from it, for example \"place\": [0, 25000, 0].");
}

core::result<system_body_layout> read_body_layout(std::string_view text, const std::string& path) {
    json doc;
    try {
        doc = json::parse(text.begin(), text.end());
    } catch (const json::exception&) {
        return core::fail(core::errc::invalid,
                          path +
                              ": the file could not be read as JSON. Check for a missing "
                              "comma, quote or bracket" +
                              core::json_fault_note(text));
    }
    sequence::json_reader in(path);
    system_body_layout out;
    const auto bad = [&]() -> core::result<system_body_layout> {
        return std::unexpected(in.error());
    };
    const std::string example = "for example {\"system\": \"Harbour\", \"bodies\": "
                                "{\"sys.world\": {\"place\": [0, 25000, 0]}}}.";
    if (!doc.is_object()) {
        in.fail("", "the file must hold one system's bodies, written between { and }, " + example);
        return bad();
    }
    // (A key that begins with `_` and holds text is a comment.)
    for (auto it = doc.begin(); it != doc.end();)
        it = it.key().starts_with("_") && it->is_string() ? doc.erase(it) : std::next(it);
    if (!in.keys(doc, {"system", "bodies"}, ""))
        return bad();
    const auto system = doc.find("system");
    const auto bodies = doc.find("bodies");
    if (system == doc.end() || !system->is_string() ||
        system->get_ref<const std::string&>().empty() || bodies == doc.end() ||
        !bodies->is_object()) {
        in.fail("",
                "the file must give 'system' the system's name and list its 'bodies', " + example);
        return bad();
    }
    out.system = system->get<std::string>();
    for (const auto& [id, body] : bodies->items()) {
        const std::string where = "'bodies' '" + id + "'";
        if (!is_body_id(id) || !body.is_object() || !body.contains("place")) {
            in.fail(where, "a system's bodies are sys.world, sys.second and sys.sun, and each is "
                           "given its place, for example \"sys.sun\": {\"place\": "
                           "[-400000, 900000, 0]}.");
            return bad();
        }
        if (!in.keys(body, {"place"}, where) ||
            !read_body_place(in, body.at("place"), where + " 'place'", out.places[id]))
            return bad();
    }
    return out;
}

} // namespace starspeed::games::supply
