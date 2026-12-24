#include "games/common/benchmark/sequence_json.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <system_error>

namespace starspeed::games::benchmark {
namespace {

using nlohmann::json;
namespace fs = std::filesystem;

constexpr std::size_t most_bytes = 1024 * 1024;

/// The keys of every kind, and those of one.
constexpr std::array<std::string_view, 13> common_keys{
    "format",   "title",  "kind",  "seed",  "skip_ticks", "frames",
    "draw",     "scored", "order", "group", "expect",     "cost_of_interpolation",
    "antialias"};

bool belongs_to(std::string_view key, sequence_kind kind) {
    switch (kind) {
    case sequence_kind::scene3d:
        return key == "scene3d" || key == "args" || key == "answers";
    case sequence_kind::room:
        return key == "room" || key == "entry" || key == "args" || key == "answers";
    case sequence_kind::replay:
        return key == "recording" || key == "fight";
    }
    return false;
}

bool whole(const json& v, long long low, long long high) {
    if (v.is_number_unsigned())
        return v.get<std::uint64_t>() <= static_cast<std::uint64_t>(high) &&
               static_cast<long long>(v.get<std::uint64_t>()) >= low;
    return v.is_number_integer() && v.get<long long>() >= low && v.get<long long>() <= high;
}

bool words(const json& v, std::size_t most) {
    if (!v.is_string())
        return false;
    const auto& s = v.get_ref<const std::string&>();
    // (Counted in characters, not bytes: words may be in any language.)
    const auto length = static_cast<std::size_t>(
        std::ranges::count_if(s, [](char c) { return (c & 0xC0) != 0x80; }));
    return !s.empty() && length <= most;
}

bool hash(const json& v) {
    if (!v.is_string())
        return false;
    const auto& s = v.get_ref<const std::string&>();
    return s.size() == 16 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}

} // namespace

core::result<sequence> parse_sequence(std::string_view text, const std::string& name) {
    const auto fail = [&name](const std::string& what) {
        return core::fail(core::errc::invalid, "benchmarks/" + name + ".json: " + what);
    };
    const auto top = json::parse(text, nullptr, false);
    if (!top.is_object())
        return fail("it is not a JSON object");
    const auto needed = [&](const char* key) { return !top.contains(key); };
    for (const char* key : {"format", "title", "kind", "frames"})
        if (needed(key))
            return fail(std::string("'") + key + "' is needed");
    if (!whole(top["format"], 1, 1))
        return fail("'format' must be 1");

    sequence out;
    out.name = name;
    if (!words(top["title"], 40))
        return fail("'title' must be 1 to 40 characters");
    out.title = top["title"].get<std::string>();
    const std::string kind = top["kind"].is_string() ? top["kind"].get<std::string>() : "";
    if (kind == "scene3d")
        out.kind = sequence_kind::scene3d;
    else if (kind == "room")
        out.kind = sequence_kind::room;
    else if (kind == "replay")
        out.kind = sequence_kind::replay;
    else
        return fail("'kind' must be \"scene3d\", \"room\" or \"replay\"");
    for (const auto& [key, value] : top.items())
        if (std::ranges::find(common_keys, key) == common_keys.end() && !belongs_to(key, out.kind))
            return fail("there is no '" + key + "' in a sequence of kind \"" + kind + "\"");

    const char* const subject = out.kind == sequence_kind::scene3d ? "scene3d"
                                : out.kind == sequence_kind::room  ? "room"
                                                                   : "recording";
    if (needed(subject))
        return fail(std::string("'") + subject + "' is needed");
    if (!words(top[subject], 128))
        return fail(std::string("'") + subject + "' must be a name");
    if (out.kind == sequence_kind::replay) {
        out.recording = top[subject].get<std::string>();
        if (out.recording.find_first_of("/\\:") != std::string::npos || out.recording == "..")
            return fail("'recording' must be the name of a file in recordings/");
    } else {
        out.scene = top[subject].get<std::string>();
    }
    if (top.contains("entry")) {
        if (!words(top["entry"], 128))
            return fail("'entry' must be a name");
        out.entry = top["entry"].get<std::string>();
    }
    if (top.contains("args")) {
        if (!top["args"].is_object())
            return fail("'args' must be an object");
        out.arguments = top["args"].dump();
    }
    if (top.contains("answers")) {
        const auto& list = top["answers"];
        if (!list.is_array() || list.size() > 4096 ||
            !std::ranges::all_of(list, [](const json& v) { return whole(v, 1, 4096); }))
            return fail("'answers' must be a list of whole numbers from 1 to 4096");
        out.answers = list.get<std::vector<int>>();
    }
    if (top.contains("fight")) {
        const auto& f = top["fight"];
        practice_fight fight;
        if (!f.is_object() || !f.contains("species") || !whole(f["species"], 1, 65535) ||
            (f.contains("level") && !whole(f["level"], 0, 3)) ||
            f.size() != (f.contains("level") ? 2u : 1u))
            return fail("'fight' must be {\"species\": N, \"level\": 0 to 3}");
        fight.species = f["species"].get<int>();
        if (f.contains("level"))
            fight.level = f["level"].get<int>();
        out.fight = fight;
    }

    // Numbers and switches.
    const auto number = [&](const char* key, long long low, long long high) {
        return !top.contains(key) || whole(top[key], low, high);
    };
    if (!whole(top["frames"], fewest_frames, most_frames))
        return fail("'frames' must be a whole number from 60 to 36000");
    out.frames = top["frames"].get<int>();
    if (!number("seed", 0, 0xffffffffll))
        return fail("'seed' must be a whole number from 0 to 4294967295");
    if (top.contains("seed"))
        out.seed = top["seed"].get<std::uint32_t>();
    if (!number("skip_ticks", 0, 1'000'000))
        return fail("'skip_ticks' must be a whole number from 0 to 1000000");
    if (top.contains("skip_ticks"))
        out.skip_ticks = top["skip_ticks"].get<std::uint64_t>();
    if (!number("order", -1'000'000, 1'000'000))
        return fail("'order' must be a whole number");
    if (top.contains("order"))
        out.order = top["order"].get<int>();
    for (const auto& [key, into] :
         {std::pair{"draw", &out.draw}, {"scored", &out.scored}, {"antialias", &out.antialias}}) {
        if (!top.contains(key))
            continue;
        if (!top[key].is_boolean())
            return fail(std::string("'") + key + "' must be true or false");
        *into = top[key].get<bool>();
    }
    if (top.contains("group")) {
        if (!words(top["group"], 40))
            return fail("'group' must be 1 to 40 characters");
        out.group = top["group"].get<std::string>();
    }
    if (top.contains("cost_of_interpolation")) {
        if (!top["cost_of_interpolation"].is_boolean())
            return fail("'cost_of_interpolation' must be true or false");
        out.cost_of_interpolation = top["cost_of_interpolation"].get<bool>();
    }
    if (top.contains("expect")) {
        const auto& list = top["expect"];
        if (!list.is_array() || list.size() > 1024)
            return fail("'expect' must be a list");
        for (const auto& e : list) {
            expectation at;
            const auto has = [&e](const char* key) { return e.is_object() && e.contains(key); };
            const bool picture = has("picture"), state = has("state");
            std::size_t keys = 1u + picture + state;
            bool counted = true;
            for (const auto& [key, to] :
                 {std::pair{"bodies", &at.bodies}, std::pair{"draws", &at.draws},
                  std::pair{"triangles", &at.triangles}}) {
                if (!has(key))
                    continue;
                ++keys;
                if (whole(e[key], 0, 1'000'000'000))
                    *to = e[key].template get<std::uint64_t>();
                else
                    counted = false;
            }
            if (!has("tick") || !whole(e["tick"], 0, 100'000'000) || !counted || keys < 2 ||
                (picture && !hash(e["picture"])) || (state && !hash(e["state"])) ||
                e.size() != keys)
                return fail("each of 'expect' must have a 'tick' and at least one of 'picture' "
                            "and 'state' (sixteen hex digits), 'bodies', 'draws' and 'triangles' "
                            "(whole numbers)");
            at.tick = e["tick"].get<std::uint64_t>();
            if (picture)
                at.picture = e["picture"].get<std::string>();
            if (state)
                at.state = e["state"].get<std::string>();
            out.expect.push_back(std::move(at));
        }
    }
    return out;
}

std::vector<fs::path> sequence_files(const fs::path& folder) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator at(folder, ec), end; !ec && at != end; at.increment(ec))
        if (at->is_regular_file(ec) && at->path().extension() == ".json")
            out.push_back(at->path());
    std::ranges::sort(out);
    return out;
}

core::result<sequence> read_sequence(const fs::path& path) {
    const auto name = path.stem().u8string();
    const std::string stem(name.begin(), name.end());
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size > most_bytes)
        return core::fail(core::errc::invalid,
                          "benchmarks/" + stem + ".json: it cannot be read, or is over 1 MiB");
    std::ifstream in(path, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return parse_sequence(text, stem);
}

} // namespace starspeed::games::benchmark
