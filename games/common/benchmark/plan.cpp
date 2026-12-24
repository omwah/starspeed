#include "games/common/benchmark/plan.h"

#include <nlohmann/json.hpp>

namespace starspeed::games::benchmark {
namespace {

namespace fs = std::filesystem;

std::string utf8(const fs::path& p) {
    const auto text = p.u8string();
    return std::string(text.begin(), text.end());
}

fs::path path_from(const std::string& text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

} // namespace

std::optional<draw_path> path_of(std::string_view name) {
    for (std::size_t i = 0; i < path_names.size(); ++i)
        if (path_names[i] == name)
            return static_cast<draw_path>(i);
    return std::nullopt;
}

std::string_view words_of(draw_path p) {
    switch (p) {
    case draw_path::software:
        return "Software";
    case draw_path::readback:
        return "GPU with read-back";
    case draw_path::executor:
        break;
    }
    return "GPU executor";
}

std::optional<profile> profile_of(std::string_view name) {
    for (const profile p : scored_profiles)
        if (name_of(p) == name)
            return p;
    return std::nullopt;
}

std::string_view name_of(profile p) {
    switch (p) {
    case profile::standard:
        return "standard";
    case profile::medium:
        return "medium";
    case profile::high:
        return "high";
    case profile::custom:
        break;
    }
    return "custom";
}

std::optional<std::pair<int, int>> resolution_of(std::string_view text) {
    for (const auto& [w, h] : resolutions)
        if (text == std::to_string(w) + "x" + std::to_string(h))
            return std::pair{w, h};
    return std::nullopt;
}

std::string job_text(const job& j) {
    const nlohmann::json out{{"data", utf8(j.data)},
                             {"sequence", utf8(j.sequence)},
                             {"out", utf8(j.out)},
                             {"path", std::string(name_of(j.path))},
                             {"profile", static_cast<int>(j.settings_of)},
                             {"width", j.width},
                             {"height", j.height},
                             {"antialias", j.antialias},
                             {"interpolation", j.interpolation},
                             {"quick", j.quick},
                             {"feature", j.feature},
                             {"passes", j.passes},
                             {"window", j.window}};
    return out.dump(2);
}

core::result<job> parse_job(std::string_view text) {
    const auto in = nlohmann::json::parse(text, nullptr, false);
    const auto bad = [] { return core::fail(core::errc::bad_format, "not a benchmark job"); };
    if (!in.is_object())
        return bad();
    for (const char* key : {"data", "sequence", "out", "path"})
        if (!in.contains(key) || !in[key].is_string())
            return bad();
    for (const char* key : {"profile", "width", "height", "antialias", "passes"})
        if (!in.contains(key) || !in[key].is_number_integer())
            return bad();
    for (const char* key : {"interpolation", "quick", "feature", "window"})
        if (!in.contains(key) || !in[key].is_boolean())
            return bad();
    const auto path = path_of(in["path"].get<std::string>());
    const int settings = in["profile"].get<int>();
    job out;
    out.width = in["width"].get<int>();
    out.height = in["height"].get<int>();
    out.antialias = in["antialias"].get<int>();
    out.passes = in["passes"].get<int>();
    if (!path || out.passes < 0 || settings < 0 || settings > static_cast<int>(profile::custom) ||
        out.width < 1 || out.height < 1 || out.antialias < 0)
        return bad();
    out.data = path_from(in["data"].get<std::string>());
    out.sequence = path_from(in["sequence"].get<std::string>());
    out.out = path_from(in["out"].get<std::string>());
    out.path = *path;
    out.settings_of = static_cast<profile>(settings);
    out.interpolation = in["interpolation"].get<bool>();
    out.quick = in["quick"].get<bool>();
    out.feature = in["feature"].get<bool>();
    out.window = in["window"].get<bool>();
    return out;
}

} // namespace starspeed::games::benchmark
