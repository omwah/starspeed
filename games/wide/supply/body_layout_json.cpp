#include "games/wide/supply/body_layout_json.h"

#include "core/json_fault.h"
#include "core/words.h"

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
    return in.fail(where, core::tr("body_layout_json.does_not_say_where_body"));
}

core::result<system_body_layout> read_body_layout(std::string_view text, const std::string& path) {
    json doc;
    try {
        doc = json::parse(text.begin(), text.end());
    } catch (const json::exception&) {
        return core::fail(core::errc::invalid, core::tr("body_layout_json.file_could_not_read_json",
                                                        {path, core::json_fault_note(text)}));
    }
    sequence::json_reader in(path);
    system_body_layout out;
    const auto bad = [&]() -> core::result<system_body_layout> {
        return std::unexpected(in.error());
    };
    const std::string example = core::tr("body_layout_json.system_harbour_bodies_sys_world");
    if (!doc.is_object()) {
        in.fail("", core::tr("body_layout_json.file_must_hold_one_systems", {example}));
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
        in.fail("", core::tr("body_layout_json.file_must_give_system_systems", {example}));
        return bad();
    }
    out.system = system->get<std::string>();
    for (const auto& [id, body] : bodies->items()) {
        const std::string where = "'bodies' '" + id + "'";
        if (!is_body_id(id) || !body.is_object() || !body.contains("place")) {
            in.fail(where, core::tr("body_layout_json.systems_bodies_sys_world_sys"));
            return bad();
        }
        if (!in.keys(body, {"place"}, where) ||
            !read_body_place(in, body.at("place"), where + " 'place'", out.places[id]))
            return bad();
    }
    return out;
}

} // namespace starspeed::games::supply
