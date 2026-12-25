#include "games/common/benchmark/report.h"

#include "benchmark_build.h"
#include "core/fnv.h"
#include "games/common/benchmark/stats.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <tuple>

namespace starspeed::games::benchmark {
namespace {

using nlohmann::json;

/// To a thousandth: finer than a clock tells.
double rounded(double v) {
    return std::round(v * 1000.0) / 1000.0;
}

std::string format(const char* pattern, double v) {
    char out[64];
    std::snprintf(out, sizeof(out), pattern, v);
    return out;
}

std::string padded(const std::string& text, std::size_t width, bool left = false) {
    // (Counted in characters, not bytes: a title may be in any language.)
    const auto length = static_cast<std::size_t>(
        std::ranges::count_if(text, [](char c) { return (c & 0xC0) != 0x80; }));
    if (length >= width)
        return text;
    const std::string space(width - length, ' ');
    return left ? space + text : text + space;
}

std::string text_of(const json& v, const char* key) {
    return v.contains(key) && v[key].is_string() ? v[key].get<std::string>() : std::string();
}

double number_of(const json& v, const char* key) {
    return v.contains(key) && v[key].is_number() ? v[key].get<double>() : 0;
}

/// Whether a result counts toward its score (whatever became of it).
bool is_scored(const json& r) {
    return r.value("scored", false);
}

} // namespace

json result_head(const sequence& seq, std::string_view set, const job& j) {
    return json{{"set", set},
                {"scene", seq.name},
                {"title", seq.title},
                {"group", seq.group.empty() ? json() : json(seq.group)},
                {"order", seq.order},
                {"scored", counts(seq) && !j.feature},
                {"path", name_of(j.path)},
                {"profile", name_of(j.settings_of)},
                {"purpose", j.feature ? "feature" : "score"},
                {"settings", {{"antialias", j.antialias}, {"interpolation", j.interpolation}}}};
}

json result_of(const sequence& seq, std::string_view set, const job& j, const measured& m,
               std::uint64_t peak_memory_mib) {
    json out = result_head(seq, set, j);
    if (!m.error.empty()) {
        out["error"] = m.error;
        return out;
    }
    std::vector<double> all;
    for (const auto& pass : m.pass_frame_ms)
        all.insert(all.end(), pass.begin(), pass.end());
    out["picture"] = seq.draw ? json{m.width, m.height} : json();
    out["frames_per_pass"] = m.frames_per_pass;
    out["ticks_per_pass"] = m.ticks_per_pass;
    const std::size_t passes = seq.draw
                                   ? m.pass_frame_ms.size()
                                   : (m.ticks_per_pass ? m.tick_ms.size() / m.ticks_per_pass : 0);
    out["passes"] = passes;

    std::vector<std::string> flags;
    if (seq.draw) {
        out["fps_avg"] = rounded(fps_average(all));
        out["fps_low1"] = rounded(fps_low1(all));
        out["low1_samples"] = low1_count(all.size());
        out["frame_ms"] = {{"mean", rounded(mean(all))},
                           {"p50", rounded(percentile(all, 0.5))},
                           {"p99", rounded(percentile(all, 0.99))},
                           {"max", rounded(all.empty() ? 0 : *std::ranges::max_element(all))}};
        const auto found = hitches(m.pass_frame_ms);
        out["hitches"] = found ? json(*found) : json();
        out["pass_spread_percent"] = m.pass_frame_ms.size() < 2
                                         ? json()
                                         : json(rounded(pass_spread_percent(m.pass_frame_ms)));
        // (Under 3,000 frames the slowest 1% are too few to say much.)
        if (all.size() < 3000)
            flags.emplace_back("few_samples");
        if (drifting(m.pass_frame_ms))
            flags.emplace_back("drifting");
    }
    out["tick_ms"] = {
        // (To a millionth: a tick is short enough for a thousandth to be a large part of it.)
        {"mean", std::round(mean(m.tick_ms) * 1e6) / 1e6},
        {"p99", rounded(percentile(m.tick_ms, 0.99))},
        {"max", rounded(m.tick_ms.empty() ? 0 : *std::ranges::max_element(m.tick_ms))}};

    // (How far the passes' tick times are apart, which a comparison of two runs holds a change
    // against where nothing is drawn.)
    std::vector<std::vector<double>> ticked;
    for (std::size_t at = 0; m.ticks_per_pass && at + m.ticks_per_pass <= m.tick_ms.size();
         at += m.ticks_per_pass) {
        const auto first = m.tick_ms.begin() + static_cast<std::ptrdiff_t>(at);
        ticked.emplace_back(first, first + static_cast<std::ptrdiff_t>(m.ticks_per_pass));
    }
    out["tick_spread_percent"] =
        ticked.size() < 2 ? json() : json(rounded(pass_spread_percent(ticked)));

    // The stage pass: where the time of a picture goes, and how much of it is waiting for the GPU.
    out["cpu_ms_mean"] = json();
    out["gpu_wait_ms_mean"] = json();
    out["stages_ms"] = json();
    out["read_back_bytes_mean"] = json();
    out["cpu_layers_per_frame"] = json();
    if (m.stages && m.stages->frames > 0) {
        const double frames = m.stages->frames;
        json stages = json::object();
        for (std::size_t i = 0; i < core::stage_count; ++i) {
            const auto s = static_cast<core::stage>(i);
            if (const auto ns = m.stages->totals.at(s)) {
                std::string name = core::stage_name(s);
                std::ranges::replace(name, ' ', '_');
                stages[name] = rounded(static_cast<double>(ns) / 1e6 / frames);
            }
        }
        out["stages_ms"] = std::move(stages);
        const double wait =
            static_cast<double>(m.stages->totals.at(core::stage::mesh_wait)) / 1e6 / frames;
        out["cpu_ms_mean"] = rounded(std::max(0.0, m.stages->frame_ms_mean - wait));
        if (j.path != draw_path::software) {
            out["gpu_wait_ms_mean"] = rounded(wait);
            out["read_back_bytes_mean"] =
                m.stages->totals.read_back / static_cast<std::uint64_t>(m.stages->frames);
            out["cpu_layers_per_frame"] =
                rounded(static_cast<double>(m.stages->totals.cpu_layers) / frames);
        }
    }
    out["peak_memory_mib"] = peak_memory_mib;
    out["content"] = m.content;
    out["state_hash"] = core::hash_text(m.state_hash);
    // What was given to draw, beside what the sequence says is.
    out["drawn_every"] = m.drawn_every;
    out["smoothable"] = m.drawn.smoothable;
    out["bodies"] = seq.draw ? json(m.drawn.bodies) : json();
    out["draws"] = seq.draw ? json(m.drawn.draws) : json();
    json stated;
    for (const auto& e : seq.expect)
        if (stated.is_null() && e.triangles)
            stated = *e.triangles;
    out["triangles"] = {{"stated", stated}, {"drawn", seq.draw ? json(m.drawn.triangles) : json()}};
    for (const auto& e : m.seen) {
        json at{{"tick", e.tick}};
        if (!e.state.empty())
            at["state"] = e.state;
        if (!e.picture.empty())
            at["picture"] = e.picture;
        if (e.triangles) {
            at["bodies"] = *e.bodies;
            at["draws"] = *e.draws;
            at["triangles"] = *e.triangles;
        }
        out["seen"].push_back(std::move(at));
    }
    if (m.faulted)
        flags.emplace_back("gpu_fault");
    if (m.time_limit)
        flags.emplace_back("time_limit");
    out["flags"] = flags;
    json frames = json::array();
    for (const auto& pass : m.pass_frame_ms) {
        json one = json::array();
        for (const double ms : pass)
            one.push_back(rounded(ms));
        frames.push_back(std::move(one));
    }
    out["pass_frame_ms"] = std::move(frames);
    return out;
}

/// The wait for one picture in a window that marks a result as held up.
constexpr double stalled_ms = 1000.0;

json window_result(const sequence& seq, std::string_view set, const job& j, const window_pass& pass,
                   const json& window, std::uint64_t peak_memory_mib) {
    json out = result_head(seq, set, j);
    out["purpose"] = "window";
    out["scored"] = false;
    out["counts"] = counts(seq);
    out["settings"]["vsync"] = pass.vsync;
    out["window"] = window;
    if (!pass.error.empty()) {
        out["error"] = pass.error;
        return out;
    }
    const auto& all = pass.frame_ms;
    out["frames"] = all.size();
    out["vsync_took_effect"] = pass.checked ? json(pass.took_effect) : json(); // (null: unknown)
    out["capped"] = !pass.vsync && !pass.took_effect;
    out["fps_avg"] = rounded(fps_average(all));
    out["fps_low1"] = rounded(fps_low1(all));
    const double longest = all.empty() ? 0 : *std::ranges::max_element(all);
    out["frame_ms"] = {{"mean", rounded(mean(all))},
                       {"p50", rounded(percentile(all, 0.5))},
                       {"p99", rounded(percentile(all, 0.99))},
                       {"max", rounded(longest)}};
    out["longest_gap_ms"] = rounded(longest);
    json times = json::array();
    for (const double each : all)
        times.push_back(rounded(each));
    out["pass_frame_ms"] = json::array({std::move(times)});
    // (Only where each picture waited for a refresh is there one to be missed.)
    const double hz = window.contains("refresh_hz") ? window["refresh_hz"].get<double>() : 0;
    out["missed_refreshes"] =
        pass.vsync && pass.took_effect && hz > 0
            ? json(missed_refreshes(mean(all) * static_cast<double>(all.size()), all.size(),
                                    1000.0 / hz))
            : json();
    out["peak_memory_mib"] = peak_memory_mib;
    if (pass.state_hash)
        out["state_hash"] = core::hash_text(pass.state_hash);
    json flags = json::array();
    if (pass.stopped)
        flags.push_back("time_limit");
    // (A present that waited this long was held by more than the path: a window covered, or a
    // screen that locked, may hold it.)
    if (longest > stalled_ms)
        flags.push_back("stalled");
    out["flags"] = flags;
    return out;
}

json reused_result(const json& standard, const job& j) {
    json out = standard;
    out["profile"] = name_of(j.settings_of);
    out["settings"] = {{"antialias", j.antialias}, {"interpolation", j.interpolation}};
    out["reused_from"] = name_of(profile::standard);
    // (The frames' times are under the Standard result.)
    out.erase("pass_frame_ms");
    return out;
}

json build_info() {
#if defined(__clang__)
    const std::string compiler =
        "clang " + std::to_string(__clang_major__) + "." + std::to_string(__clang_minor__);
#elif defined(__GNUC__)
    const std::string compiler =
        "gcc " + std::to_string(__GNUC__) + "." + std::to_string(__GNUC_MINOR__);
#elif defined(_MSC_VER)
    const std::string compiler = "msvc " + std::to_string(_MSC_VER);
#else
    const std::string compiler = "unknown";
#endif
#ifdef NDEBUG
    constexpr bool assertions = false;
#else
    constexpr bool assertions = true;
#endif
    const std::string config = STARSPEED_BUILD_CONFIG;
    return json{{"version", STARSPEED_BUILD_VERSION},
                {"commit", STARSPEED_BUILD_COMMIT},
                {"compiler", compiler},
                {"config", config.empty() ? "none" : config},
                {"assertions", assertions}};
}

json definitions() {
    return json{
        {"fps_avg", "frames of the timed passes over their time"},
        {"low1", "mean time of the slowest 1% of the timed frames, as frames a second"},
        {"p99", "the time 99% of the timed frames are at or under"},
        {"hitches", "frames over twice the median of the same frame in the other passes, and at "
                    "least 2 ms more"},
        {"cpu_ms_mean", "frame time less the wait for the GPU, from the pass with stage timers"},
        {"gpu_wait_ms_mean",
         "estimate: the wait for the GPU, copying included, from the pass with stage timers"},
        {"triangles_drawn",
         "triangles handed to be drawn at the first tick 'expect' names (else in the last frame), "
         "before any is left out as turned away or outside the picture"},
        {"spread", "the difference of the fastest and slowest timed pass, of their mean"},
        {"read_back_bytes_mean",
         "bytes copied back from the GPU a frame, from the pass with stage timers"},
        {"cpu_layers_per_frame",
         "layers of meshes a frame with a pass drawn by the processor, from the same pass"},
        {"gpu_clocks",
         "not held: a GPU that idles between frames runs slower, so the read-back path's figures "
         "depend on how busy it was"},
        {"drifting", "the first and last timed pass more than 5% apart"},
        {"performance", "100 x the harmonic mean of the scenes' average frames a second"},
        {"smoothness", "100 x the harmonic mean of the scenes' 1% lows"},
        {"window",
         "purpose 'window': presented in a window, from one picture handed over to the next; the "
         "other results send no picture to a window"},
        {"missed_refreshes",
         "with VSync on, refreshes of the display that showed no new picture, over the whole pass"},
        {"capped", "with VSync off asked for, the display held the pictures to its refresh all the "
                   "same: the frame rate is not the path's"}};
}

void mark_differing_states(json& results) {
    std::map<std::pair<std::string, std::string>, std::set<std::string>> states;
    for (const auto& r : results)
        if (r.contains("state_hash"))
            states[{text_of(r, "set"), text_of(r, "scene")}].insert(text_of(r, "state_hash"));
    for (auto& r : results)
        if (r.contains("state_hash") && states[{text_of(r, "set"), text_of(r, "scene")}].size() > 1)
            r["content"] = "differs";
}

json scores_of(const json& results, std::string_view set, std::span<const draw_path> paths,
               std::span<const profile> profiles, const job& j, const std::string& unmeasured,
               std::span<const draw_path> unavailable) {
    json out = json::array();
    std::vector<std::pair<draw_path, profile>> wanted;
    for (const draw_path path : paths)
        for (const profile p : profiles)
            wanted.emplace_back(path, p);
    for (const auto& [path, of_profile] : wanted) {
        std::vector<scored_scene> scenes;
        std::string why = unmeasured;
        bool failed = false, faulted = false, differs = false, assertions = false;
        bool drifted = false;
        for (const auto& r : results) {
            if (text_of(r, "set") != set || text_of(r, "path") != name_of(path) ||
                text_of(r, "profile") != name_of(of_profile) || text_of(r, "purpose") != "score")
                continue;
            if (r.contains("error")) {
                failed = true;
                continue;
            }
            if (r.contains("flags"))
                for (const auto& flag : r["flags"]) {
                    faulted = faulted || flag == "gpu_fault";
                    drifted = drifted || (flag == "drifting" && is_scored(r));
                }
            differs = differs || text_of(r, "content") == "differs";
            if (is_scored(r))
                scenes.push_back({text_of(r, "scene"), text_of(r, "group"), number_of(r, "fps_avg"),
                                  number_of(r, "fps_low1")});
        }
        assertions = build_info()["assertions"].get<bool>();
        const auto scored = score_of(scenes);
        if (std::ranges::find(unavailable, path) != unavailable.end())
            why = "not available";
        else if (why.empty() && assertions)
            why = "built with assertions";
        else if (why.empty() && failed)
            why = "a scene failed";
        else if (why.empty() && faulted)
            why = "the GPU failed to draw something";
        else if (why.empty() && differs)
            why = "content differs";
        else if (why.empty() && !scored)
            why = "no scene is scored";
        json one{{"set", set},
                 {"path", name_of(path)},
                 {"profile", name_of(of_profile)},
                 {"resolution", {j.width, j.height}},
                 {"performance", json()},
                 {"smoothness", json()},
                 {"why_none", why.empty() ? json() : json(why)},
                 {"drifting", drifted}};
        if (why.empty()) {
            one["performance"] = scored->performance;
            one["smoothness"] = scored->smoothness;
        }
        out.push_back(std::move(one));
    }
    return out;
}

std::string with_thousands(long long n) {
    std::string out = std::to_string(n < 0 ? -n : n);
    for (int at = static_cast<int>(out.size()) - 3; at > 0; at -= 3)
        out.insert(static_cast<std::size_t>(at), ",");
    return n < 0 ? "-" + out : out;
}

std::string without_places(std::string text,
                           std::span<const std::pair<std::string, std::string>> places) {
    for (const auto& [place, stand_in] : places) {
        if (place.size() < 2)
            continue;
        for (auto at = text.find(place); at != std::string::npos;
             at = text.find(place, at + stand_in.size()))
            text.replace(at, place.size(), stand_in);
    }
    return text;
}

namespace {

/// Beside a score one of whose scenes' passes drifted.
constexpr const char* drift_mark = "   (drifting: a scene's passes moved over 5%)";

std::string score_words(const json& score) {
    if (score["performance"].is_number())
        return with_thousands(score["performance"].get<long long>()) + " / " +
               with_thousands(score["smoothness"].get<long long>()) +
               (score.value("drifting", false) ? drift_mark : "");
    return "no score (" + text_of(score, "why_none") + ")";
}

/// The words a summary names a profile by.
std::string profile_words(std::string_view name) {
    std::string out(name);
    if (!out.empty())
        out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

/// The scored results of one path and profile, a line to each scene and to each group over its
/// members.
std::string table_of(const json& results, std::string_view path, std::string_view of_profile) {
    std::vector<const json*> rows;
    for (const auto& r : results)
        if (text_of(r, "path") == path && text_of(r, "profile") == of_profile &&
            text_of(r, "purpose") == "score")
            rows.push_back(&r);
    std::ranges::stable_sort(rows, {}, [](const json* r) {
        return std::pair{number_of(*r, "order"), text_of(*r, "scene")};
    });

    // What the scored scenes' times come to: a scene's share of the score is its time of it.
    std::vector<scored_scene> members;
    for (const json* r : rows)
        if (is_scored(*r) && number_of(*r, "fps_avg") > 0)
            members.push_back({text_of(*r, "scene"), text_of(*r, "group"), number_of(*r, "fps_avg"),
                               number_of(*r, "fps_low1")});
    const auto scenes = as_scenes(members);
    double total = 0;
    for (const auto& s : scenes)
        total += s.fps > 0 ? 1.0 / s.fps : 0;
    const auto share = [total](double fps) {
        return total > 0 && fps > 0 ? format("%.0f%%", 100.0 / fps / total) : std::string("-");
    };

    constexpr std::size_t names = 24;
    // (On a GPU path, the wait for the GPU stands beside the frames a second.)
    const bool gpu = path != name_of(draw_path::software);
    std::string out =
        padded(profile_words(of_profile) + ", by scene", names) + padded("avg FPS", 8, true) +
        (gpu ? padded("GPU ms", 8, true) : std::string()) + padded("1% low", 9, true) +
        padded("P99 ms", 9, true) + padded("tick ms", 9, true) + padded("triangles", 11, true) +
        padded("share", 7, true) + "\n";
    const auto line = [&](const std::string& name, const json& r, const std::string& of_score) {
        out += padded(name, names);
        if (r.contains("error")) {
            out += " failed: " + text_of(r, "error") + "\n";
            return;
        }
        const bool drawn = r.contains("fps_avg");
        const bool waited = r.contains("gpu_wait_ms_mean") && r["gpu_wait_ms_mean"].is_number();
        const bool counted = r.contains("triangles") && r["triangles"]["drawn"].is_number();
        out +=
            padded(drawn ? format("%.0f", number_of(r, "fps_avg")) : "-", 8, true) +
            (gpu ? padded(waited ? format("%.2f", number_of(r, "gpu_wait_ms_mean")) : "-", 8, true)
                 : std::string()) +
            padded(drawn ? format("%.0f", number_of(r, "fps_low1")) : "-", 9, true) +
            padded(drawn ? format("%.1f", number_of(r["frame_ms"], "p99")) : "-", 9, true) +
            padded(format("%.2f", number_of(r["tick_ms"], "mean")), 9, true) +
            padded(counted ? with_thousands(r["triangles"]["drawn"].get<long long>()) : "-", 11,
                   true) +
            padded(of_score, 7, true);
        if (text_of(r, "content") == "differs")
            out += "  content differs";
        out += "\n";
    };
    std::set<std::string> groups;
    for (const json* r : rows) {
        const std::string group = text_of(*r, "group");
        if (group.empty()) {
            line("  " + text_of(*r, "title"), *r,
                 is_scored(*r) ? share(number_of(*r, "fps_avg")) : "-");
            continue;
        }
        if (!groups.insert(group).second)
            continue;
        const auto made = std::ranges::find(scenes, group, &scored_scene::group);
        // (A group has a figure only where each of its sequences has one.)
        const bool whole = std::ranges::none_of(rows, [&](const json* m) {
            return text_of(*m, "group") == group && m->contains("error");
        });
        out += padded("  " + group, names);
        if (whole && made != scenes.end())
            out += padded(format("%.0f", made->fps), 8, true) + padded("", gpu ? 8 : 0) +
                   padded(format("%.0f", made->low1), 9, true) + padded("", 29) +
                   padded(share(made->fps), 7, true);
        out += "\n";
        for (const json* member : rows)
            if (text_of(*member, "group") == group)
                line("    " + text_of(*member, "title"), *member, "-");
    }
    return out;
}

/// How far each scene's timed passes can be taken at their word, a column to each path.
std::string steadiness_of(const json& results) {
    std::vector<std::string> paths;
    // (order of the profile, order, scene) -> the line's name and its cell of each path
    std::map<std::tuple<int, double, std::string>,
             std::pair<std::string, std::map<std::string, std::string>>>
        rows;
    for (const auto& r : results) {
        if (r.contains("error") || !r.contains("fps_avg") || r.contains("reused_from") ||
            text_of(r, "purpose") != "score")
            continue;
        const std::string path = text_of(r, "path");
        if (std::ranges::find(paths, path) == paths.end())
            paths.push_back(path);
        std::string cell = r.contains("pass_spread_percent") && r["pass_spread_percent"].is_number()
                               ? format("%.1f%%", number_of(r, "pass_spread_percent"))
                               : std::string("-");
        cell += " " + std::to_string(r.value("passes", 0)) + "p";
        std::string marks;
        if (r.contains("flags"))
            for (const auto& flag : r["flags"]) {
                const std::string name = flag.get<std::string>();
                marks += name == "drifting"      ? "D"
                         : name == "time_limit"  ? "T"
                         : name == "few_samples" ? "F"
                         : name == "gpu_fault"   ? "G"
                                                 : "";
            }
        if (!marks.empty())
            cell += " " + marks;
        const std::string of_profile = text_of(r, "profile");
        const auto known = profile_of(of_profile);
        auto& row = rows[{known ? static_cast<int>(*known) : 3, number_of(r, "order"),
                          text_of(r, "scene")}];
        row.first = text_of(r, "title") + (known && *known != profile::standard
                                               ? " (" + profile_words(of_profile) + ")"
                                               : std::string());
        row.second[path] = std::move(cell);
    }
    if (rows.empty())
        return {};
    constexpr std::size_t names = 34, column = 16;
    std::string out = "\n" + padded("passes: spread, count", names);
    for (const auto& path : paths)
        out += padded(path, column, true);
    out += "\n";
    for (const auto& [key, row] : rows) {
        out += padded("  " + row.first, names);
        for (const auto& path : paths) {
            const auto cell = row.second.find(path);
            out += padded(cell == row.second.end() ? "" : cell->second, column, true);
        }
        out += "\n";
    }
    out +=
        "  D drifting (first and last pass over 5% apart), T stopped at the time limit short of\n"
        "  three passes, F under 3,000 frames (the 1% low says little), G the GPU failed\n";
    return out;
}

/// A wait for the GPU this short, in milliseconds a frame, is none: what such a frame costs is
/// the processor's.
constexpr double no_wait_ms = 0.1;

/// How far a result's frame time can be taken at its word, in milliseconds: its passes' spread
/// (0: one pass, which tells none).
double spread_ms(const json& r) {
    return number_of(r, "pass_spread_percent") * number_of(r["frame_ms"], "mean") / 100.0;
}

/// What the settings that could be told apart cost each scene of one path, in milliseconds a frame:
/// each profile's anti-aliasing, and smooth motion.
std::string costs_of(const json& results, std::string_view path) {
    struct row {
        std::string title;
        std::map<std::string, const json*> of; ///< by "standard", "medium", "high", "motion off"
    };
    std::map<std::pair<double, std::string>, row> rows;
    std::set<std::string> columns;
    for (const auto& r : results) {
        if (text_of(r, "path") != path || r.contains("error") || !r.contains("frame_ms") ||
            text_of(r, "purpose") == "window")
            continue;
        const bool feature = text_of(r, "purpose") == "feature";
        const std::string column = feature ? "motion off" : text_of(r, "profile");
        auto& made = rows[{number_of(r, "order"), text_of(r, "scene")}];
        made.title = text_of(r, "title");
        if (r.contains("reused_from"))
            continue;
        made.of[column] = &r;
        if (column != "standard")
            columns.insert(column);
    }
    const std::vector<std::pair<std::string, std::string>> named{
        {"medium", "AA 4x"}, {"high", "AA 8x"}, {"motion off", "smooth motion"}};
    constexpr std::size_t names = 34, width = 17;
    const bool read_back = path == name_of(draw_path::readback);
    std::string out = "\n" + padded("feature costs, ms a frame", names);
    for (const auto& [column, words] : named)
        if (columns.contains(column))
            out += padded(words, width, true);
    out += "\n";
    bool any = false;
    for (const auto& [key, made] : rows) {
        const auto standard = made.of.find("standard");
        if (standard == made.of.end() || made.of.size() < 2)
            continue;
        any = true;
        out += padded("  " + made.title, names);
        const json& base = *standard->second;
        std::string by_processor;
        for (const auto& [column, words] : named) {
            if (!columns.contains(column))
                continue;
            const auto found = made.of.find(column);
            if (found == made.of.end()) {
                out += padded("-", width, true);
                continue;
            }
            const json& other = *found->second;
            const bool motion = column == "motion off";
            // (Smooth motion costs what the frame takes with it less what it takes without.)
            const double with =
                number_of(base["frame_ms"], "mean") - number_of(other["frame_ms"], "mean");
            const double cost = motion ? with : -with;
            // (A result of one pass has no spread to hold the cost against.)
            const auto spread_known = [](const json& r) {
                return r.contains("pass_spread_percent") && r["pass_spread_percent"].is_number();
            };
            const bool once = !spread_known(base) || !spread_known(other);
            const bool noise =
                !once && motion && std::abs(cost) < std::max(spread_ms(base), spread_ms(other));
            out += padded(noise  ? std::string("within noise")
                          : once ? format("%+.2f (1 pass)", cost)
                                 : format("%+.2f", cost),
                          width, true);
            const auto waited = [](const json& r) {
                return !r.contains("gpu_wait_ms_mean") || !r["gpu_wait_ms_mean"].is_number() ||
                       r["gpu_wait_ms_mean"].get<double>() >= no_wait_ms;
            };
            if (!motion && path == name_of(draw_path::executor) && !waited(base) && !waited(other))
                by_processor += (by_processor.empty() ? "" : ", ") + words;
        }
        if (read_back)
            out += "   clocks not held";
        if (!by_processor.empty())
            out += "   processor cost: " + by_processor;
        out += "\n";
    }
    if (read_back)
        out +=
            "  clocks not held: a GPU that idles between frames runs slower, so these can be far "
            "off, or\n  below nothing\n";
    return any ? out : std::string();
}

/// One scene's two passes in a window on one path.
struct window_scene {
    const json* off = nullptr;
    const json* on = nullptr;
    const json* of(bool vsync) const { return vsync ? on : off; }
};

bool flagged(const json& r, std::string_view flag) {
    return r.contains("flags") &&
           std::ranges::any_of(r["flags"], [&](const json& each) {
               // (MSVC finds two comparisons of a json with a string view, and takes neither.)
               return each.is_string() && each.get_ref<const std::string&>() == flag;
           });
}

/// Why a pass gives no figure to compare (empty: it gives one).
std::string unfit(const json* r) {
    if (!r)
        return "not measured";
    if (r->contains("error"))
        return text_of(*r, "error");
    if (flagged(*r, "gpu_fault"))
        return "the GPU failed while it was measured";
    if (flagged(*r, "present_fault"))
        return "pictures could not be presented";
    return {};
}

/// The times of a pass's first `count` pictures.
std::vector<double> first_frames(const json& r, std::size_t count) {
    std::vector<double> out;
    for (const auto& each : r["pass_frame_ms"][0]) {
        if (out.size() == count)
            break;
        out.push_back(each.get<double>());
    }
    return out;
}

/// A pass's figures over its first `count` pictures.
struct window_figure {
    double fps = 0;
    std::optional<long long> missed; ///< (with VSync on, where it took effect)
    long long shown = 0;
    double longest_ms = 0;
};

window_figure figure_of(const json& r, std::size_t count) {
    const auto times = first_frames(r, count);
    window_figure out;
    out.fps = fps_average(times);
    out.shown = static_cast<long long>(times.size());
    if (times.empty())
        return out;
    out.longest_ms = *std::ranges::max_element(times);
    // (`missed_refreshes` is null where there was no refresh to be missed.)
    const double hz = number_of(r["window"], "refresh_hz");
    if (r["missed_refreshes"].is_number() && hz > 0)
        out.missed = missed_refreshes(mean(times) * static_cast<double>(times.size()), times.size(),
                                      1000.0 / hz);
    return out;
}

/// What the pictures did in a window: the paths ranked, and each scene's figures on each.
std::string window_of(const json& results) {
    std::vector<std::string> paths;
    std::map<std::pair<double, std::string>, std::string> titles; ///< (order, scene)
    std::map<std::string, std::map<std::pair<double, std::string>, window_scene>> of;
    const json* window = nullptr;
    bool unfocused = false, resized = false, mailbox = false, stalled = false, unchecked = false;
    for (const auto& r : results) {
        if (text_of(r, "purpose") != "window")
            continue;
        const std::string path = text_of(r, "path");
        if (std::ranges::find(paths, path) == paths.end())
            paths.push_back(path);
        const std::pair key{number_of(r, "order"), text_of(r, "scene")};
        titles[key] = text_of(r, "title");
        auto& made = of[path][key];
        const bool vsync = r.contains("settings") && r["settings"].value("vsync", false);
        (vsync ? made.on : made.off) = &r;
        if (!window && r.contains("window") && r["window"].contains("pixels"))
            window = &r["window"];
        // (SDL's "gpu" renderer, the read-back path's, takes mailbox where it can too.)
        if (!vsync && r.contains("window")) {
            const auto presenter = text_of(r["window"], "presenter");
            mailbox = mailbox || presenter.ends_with("mailbox") || presenter == "gpu renderer";
        }
        unchecked =
            unchecked || (r.contains("vsync_took_effect") && r["vsync_took_effect"].is_null());
        unfocused = unfocused || flagged(r, "unfocused");
        resized = resized || flagged(r, "resized");
        stalled = stalled || flagged(r, "stalled");
    }
    if (paths.empty())
        return {};
    const auto pair_of = [](const json& in, const char* key) {
        const json& v = in[key];
        return std::to_string(v[0].get<int>()) + "x" + std::to_string(v[1].get<int>());
    };
    const auto shape_of = [&](const json& in) {
        const double hz = number_of(in, "refresh_hz");
        return std::string(in.value("fullscreen", false) ? "full screen" : "window") + " of " +
               pair_of(in, "pixels") + " pixels" +
               (hz > 0 ? " at " + format("%.2f", hz) + " Hz" : std::string(", refresh not known"));
    };
    std::string out = "\nIN A WINDOW: the only figures that compare the paths\n";
    if (window) {
        const double scale = number_of(*window, "display_scale");
        out += "  " + shape_of(*window) + " for a picture of " + pair_of(*window, "picture") +
               ", display " + pair_of(*window, "display") +
               (scale > 0 ? ", desktop scale " + format("%g", scale) : std::string()) + ", " +
               text_of(*window, "video_driver") + "\n";
        if ((*window)["pixels"] != (*window)["picture"])
            out += "  The picture was scaled to fit the window: these are not figures of one "
                   "shown pixel for pixel.\n";
        const double zoom = number_of(*window, "desktop_zoom");
        if (zoom > 0 && zoom != 1)
            out += "  The desktop enlarges the window " + format("%g", zoom) +
                   " times to show it, as it does in play.\n";
    }

    // A path is compared only with every scene's two passes whole and sound.
    std::map<std::string, std::string> why;
    for (const auto& path : paths)
        for (const auto& [key, title] : titles) {
            const auto made = of[path][key];
            auto said = unfit(made.off);
            if (said.empty())
                said = unfit(made.on);
            if (!said.empty() && why[path].empty())
                why[path] = title + ": " + said;
        }
    // Each scene over the pictures that all those paths came to (a pass may stop at its time),
    // and the windows they were shown in, which are to be alike.
    std::map<std::pair<std::pair<double, std::string>, bool>, std::size_t> reached;
    std::vector<std::string> shapes;
    bool cut = false;
    for (const auto& path : paths) {
        if (!why[path].empty())
            continue;
        for (const auto& [key, title] : titles)
            for (const bool vsync : {false, true}) {
                const json& r = *of[path][key].of(vsync);
                const auto count = r["pass_frame_ms"][0].size();
                const auto [at, first] = reached.try_emplace({key, vsync}, count);
                at->second = std::min(at->second, count);
                cut = cut || flagged(r, "time_limit");
                const auto shape = shape_of(r["window"]);
                if (std::ranges::find(shapes, shape) == shapes.end())
                    shapes.push_back(shape);
            }
    }

    std::vector<std::string> ranked, unranked;
    std::vector<window_path> figures;
    for (const auto& path : paths) {
        if (!why[path].empty()) {
            unranked.push_back(path + " (" + why[path] + ")");
            continue;
        }
        std::vector<scored_scene> off;
        long long missed = 0, shown = 0;
        double longest = 0;
        bool capped = false, waited = true;
        for (const auto& [key, title] : titles) {
            const json& a = *of[path][key].off;
            const json& b = *of[path][key].on;
            if (!a.value("counts", false))
                continue;
            capped = capped || a.value("capped", false);
            const auto free = figure_of(a, reached[{key, false}]);
            const auto held = figure_of(b, reached[{key, true}]);
            off.push_back({key.second, text_of(a, "group"), free.fps, 0});
            longest = std::max(longest, held.longest_ms);
            if (held.missed) {
                missed += *held.missed;
                shown += held.shown;
            } else {
                waited = false;
            }
        }
        if (off.empty()) {
            unranked.push_back(path + " (no scene counts)");
            continue;
        }
        window_path made;
        if (!capped) {
            std::vector<double> rates;
            for (const auto& s : as_scenes(off))
                rates.push_back(s.fps);
            made.fps = harmonic_mean(rates);
        }
        made.missed_share = waited && missed + shown > 0
                                ? static_cast<double>(missed) / static_cast<double>(missed + shown)
                                : -1;
        made.longest_ms = longest;
        ranked.push_back(path);
        figures.push_back(made);
    }
    const bool by_fps = rank_paths(figures).by_fps;
    // (Ranked by what is missed, a path whose pictures did not wait for the refresh has nothing to
    // be ranked by.)
    for (std::size_t i = figures.size(); !by_fps && i-- > 0;)
        if (figures[i].missed_share < 0) {
            unranked.push_back(ranked[i] + " (VSync did not take effect)");
            figures.erase(figures.begin() + static_cast<std::ptrdiff_t>(i));
            ranked.erase(ranked.begin() + static_cast<std::ptrdiff_t>(i));
        }
    const auto ranking = rank_paths(figures);
    constexpr std::size_t names = 34, column = 18;
    if (shapes.size() > 1) {
        out += "\n  The paths are not ranked: their windows differ (";
        for (std::size_t i = 0; i < shapes.size(); ++i)
            out += (i ? "; " : "") + shapes[i];
        out += ").\n";
    } else if (!ranking.order.empty()) {
        out += "\n" + padded("  path", names) + padded("FPS, VSync off", column, true) +
               padded("missed, VSync on", column, true) + padded("longest gap", column, true) +
               "\n";
        std::size_t place = 0;
        for (std::size_t n = 0; n < ranking.order.size(); ++n) {
            const auto& f = figures[ranking.order[n]];
            const auto p = path_of(ranked[ranking.order[n]]);
            if (!ranking.tied[n])
                place = n + 1;
            const bool shared =
                ranking.tied[n] || (n + 1 < ranking.order.size() && ranking.tied[n + 1]);
            out += padded("  " + std::to_string(place) + (shared ? "= " : ". ") +
                              (p ? std::string(words_of(*p)) : ranked[ranking.order[n]]),
                          names) +
                   padded(f.fps ? format("%.0f", *f.fps) : "capped", column, true) +
                   padded(f.missed_share < 0 ? std::string("no VSync")
                                             : format("%.1f%%", 100 * f.missed_share),
                          column, true) +
                   padded(format("%.1f ms", f.longest_ms), column, true) + "\n";
        }
        out +=
            by_fps
                ? "  Ranked by frames a second with VSync off (the harmonic mean of the scenes).\n"
                : "  Ranked by the refreshes missed with VSync on, then the longest gap: the "
                  "display held\n  the pictures to its refresh with VSync off too.\n";
        if (std::ranges::find(ranking.tied, true) != ranking.tied.end())
            out += "  Paths marked = are too near to be told apart.\n";
    }
    for (const auto& each : unranked)
        out += "  not ranked: " + each + "\n";

    out += "\n" + padded("  FPS off / missed on, by scene", names);
    for (const auto& path : paths)
        out += padded(path, column, true);
    out += "\n";
    for (const auto& [key, title] : titles) {
        out += padded("  " + title, names);
        for (const auto& path : paths) {
            const auto made = of[path][key];
            const auto cell = [&]() -> std::string {
                if (!made.off && !made.on)
                    return "-";
                if (!unfit(made.off).empty() || !unfit(made.on).empty())
                    return "failed";
                // (A path left out of the ranking for another scene is told by its own pictures.)
                const auto count = [&](bool vsync) {
                    return why[path].empty() ? reached[{key, vsync}]
                                             : (*made.of(vsync))["pass_frame_ms"][0].size();
                };
                const auto free = figure_of(*made.off, count(false));
                const auto held = figure_of(*made.on, count(true));
                const bool stopped =
                    flagged(*made.off, "time_limit") || flagged(*made.on, "time_limit");
                return (made.off->value("capped", false) ? std::string("capped")
                                                         : format("%.0f", free.fps)) +
                       " / " + (held.missed ? std::to_string(*held.missed) : std::string("-")) +
                       (stopped ? " T" : "");
            }();
            out += padded(cell, column, true);
        }
        out += "\n";
    }
    if (cut)
        out += "  T: a pass stopped at its time. Each scene is compared over the pictures that "
               "every ranked path\n  came to.\n";
    if (mailbox)
        out += "  With VSync off the GPU paths may present by mailbox: the rate is then of "
               "pictures handed over,\n  not all of which are shown.\n";
    if (unchecked)
        out += "  The display's refresh rate is not known: whether VSync took effect was not "
               "checked.\n";
    if (unfocused)
        out += "  The window did not have the focus all the time; a desktop may draw such a window "
               "slower.\n";
    if (resized)
        out += "  The window changed its size while it was measured.\n";
    if (stalled)
        out += "  A picture waited over a second to be shown: the window may have been covered or "
               "the screen\n  locked. Run it again, and leave the window alone.\n";
    return out;
}

} // namespace

std::string summary(const json& file, std::string_view set_title) {
    const auto& run = file["run"];
    const auto& build = file["build"];
    const auto& machine = file["machine"];
    std::string out = "STARSPEED BENCHMARK   " + std::string(set_title) + "   " +
                      std::to_string(run["resolution"][0].get<int>()) + "x" +
                      std::to_string(run["resolution"][1].get<int>()) +
                      (run.value("quick", false) ? "   quick" : "") +
                      (run.value("custom", false) ? "   custom settings" : "") + "\n";
    out += (text_of(machine, "cpu").empty() ? "unknown processor" : text_of(machine, "cpu")) +
           ", " + std::to_string(machine.value("threads", 0)) + " threads";
    if (!text_of(machine, "gpu").empty())
        out += " / " + text_of(machine, "gpu") +
               (machine.value("software_gpu", false) ? " (software GPU driver)" : "");
    out += " / " + text_of(machine, "os") + " / " + text_of(build, "config") + " " +
           text_of(build, "commit") + "\n";

    // The headline is the default path (the GPU executor, a pack game's own on a GPU) where it was
    // measured, else the first that was.
    std::string headline;
    for (const auto& score : file["scores"]) {
        if (text_of(score, "why_none") == "not available")
            continue;
        if (headline.empty() || text_of(score, "path") == name_of(draw_path::executor))
            headline = text_of(score, "path");
    }
    if (!headline.empty()) {
        const auto p = path_of(headline);
        out += "\n" + std::string(p == draw_path::executor ? "DEFAULT PATH: " : "PATH: ") +
               std::string(p ? words_of(*p) : "") + "\n";
        // Its score of each profile, and the table of the first.
        std::string first, rows;
        bool numbers = false;
        for (const auto& score : file["scores"]) {
            if (text_of(score, "path") != headline)
                continue;
            if (first.empty())
                first = text_of(score, "profile");
            rows += "  " + padded(profile_words(text_of(score, "profile")), 12);
            if (score["performance"].is_number()) {
                numbers = true;
                rows += padded(with_thousands(score["performance"].get<long long>()), 11, true) +
                        padded(with_thousands(score["smoothness"].get<long long>()), 13, true) +
                        (score.value("drifting", false) ? drift_mark : "") + "\n";
            } else {
                rows += score_words(score) + "\n";
            }
        }
        if (numbers)
            out += "              Performance   Smoothness\n";
        out += rows;
        if (p == draw_path::readback)
            out += "  (clocks not held: see the feature costs)\n";
        out += "\n" + table_of(file["results"], headline, first);
        out += costs_of(file["results"], headline);
    }
    std::string others;
    for (const auto& score : file["scores"]) {
        const std::string path = text_of(score, "path");
        const auto p = path_of(path);
        if (p && path != headline)
            others += "  " + std::string(words_of(*p)) + ", " +
                      profile_words(text_of(score, "profile")) + ": " + score_words(score) + "\n";
    }
    if (!others.empty())
        out += "\nOther paths:\n" + others;
    out += steadiness_of(file["results"]);
    const std::string window = window_of(file["results"]);
    out += "\nOff screen: sending the picture to the window is not included, so these do not say\n"
           "which path is faster in play" +
           std::string(window.empty() ? " (--benchmark-window measures that).\n" : ".\n");
    out += window;
    return out;
}

} // namespace starspeed::games::benchmark
