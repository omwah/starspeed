#include "games/common/benchmark/compare.h"

#include "games/common/benchmark/plan.h"
#include "games/common/benchmark/report.h"
#include "games/common/benchmark/stats.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <tuple>

namespace starspeed::games::benchmark {
namespace {

using nlohmann::json;

// (A results file is anyone's: every value is asked for its kind before it is read.)

/// The member `key` of `v` (null where `v` has none).
const json& member(const json& v, const char* key) {
    static const json none;
    if (!v.is_object())
        return none;
    const auto found = v.find(key);
    return found == v.end() ? none : *found;
}

/// Text without what a terminal would take as more than text.
std::string plain(std::string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        // (U+0080 to U+009F, the second set of control characters.)
        const bool second =
            c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) < 0xA0;
        if (second)
            ++i;
        out += c < 0x20 || c == 0x7F || second ? '?' : text[i];
    }
    return out;
}

std::string word(const json& v, const char* key) {
    const json& m = member(v, key);
    return m.is_string() ? plain(m.get_ref<const std::string&>()) : std::string();
}

std::optional<double> number(const json& v, const char* key) {
    const json& m = member(v, key);
    if (!m.is_number())
        return std::nullopt;
    const double n = m.get<double>();
    return std::isfinite(n) && n >= 0 ? std::optional(n) : std::nullopt;
}

bool truth(const json& v, const char* key) {
    const json& m = member(v, key);
    return m.is_boolean() && m.get<bool>();
}

bool flagged(const json& r, std::string_view flag) {
    const json& flags = member(r, "flags");
    return flags.is_array() && std::ranges::any_of(flags, [&](const json& each) {
               return each.is_string() && each.get_ref<const std::string&>() == flag;
           });
}

/// How deep a results file's arrays and objects may lie in one another; one written here has five.
constexpr int max_depth = 64;

/// Whether `text` nests no deeper than that, told before it is read: what reads a value of JSON
/// through (to compare it or write it out) goes down a call for each level.
bool shallow(std::string_view text) {
    int depth = 0;
    bool quoted = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quoted) {
            if (c == '\\')
                ++i;
            else if (c == '"')
                quoted = false;
        } else if (c == '"') {
            quoted = true;
        } else if (c == '[' || c == '{') {
            if (++depth > max_depth)
                return false;
        } else if (c == ']' || c == '}') {
            --depth;
        }
    }
    return true;
}

/// What one result is matched by: the set, the sequence, the path, the profile, what it was
/// measured for and, in a window, VSync.
using key = std::tuple<std::string, std::string, std::string, std::string, std::string, bool>;

key key_of(const json& r) {
    return {word(r, "set"),     word(r, "scene"),   word(r, "path"),
            word(r, "profile"), word(r, "purpose"), truth(member(r, "settings"), "vsync")};
}

std::string path_words(const std::string& name) {
    const auto p = path_of(name);
    if (name == removed_path_name)
        return "GPU with read-back";
    return p ? std::string(words_of(*p)) : name;
}

/// Why a result of one file alone is not compared: `only` says which file has it.
std::string only_in(const json& r, std::string only) {
    if (word(r, "path") == removed_path_name)
        only += ", and that way of drawing has been removed";
    return only;
}

/// The words a result that is not compared is told by.
std::string label(const json& r) {
    std::string out = word(r, "title");
    if (out.empty())
        out = word(r, "scene");
    out += " (" + path_words(word(r, "path")) + ", " + word(r, "profile");
    if (word(r, "purpose") == "feature")
        out += ", smooth motion off";
    if (word(r, "purpose") == "window")
        out += truth(member(r, "settings"), "vsync") ? ", window, VSync on" : ", window, VSync off";
    return out + ")";
}

/// The set `id` as a file tells of it.
const json& set_of(const json& file, const std::string& id) {
    static const json none;
    const json& sets = member(file, "sets");
    if (sets.is_array())
        for (const auto& s : sets)
            if (word(s, "id") == id)
                return s;
    return none;
}

/// Why two results of one key are not of the same measurement (empty: they are).
std::string differs(const json& file_a, const json& file_b, const json& a, const json& b) {
    const std::string set = word(a, "set");
    const json &sa = set_of(file_a, set), &sb = set_of(file_b, set);
    if (sa.is_null() || sb.is_null())
        return "a file does not say what its set is";
    if (member(sa, "version") != member(sb, "version"))
        return "the set's version differs";
    if (word(sa, "files_sha256").empty() || word(sa, "files_sha256") != word(sb, "files_sha256"))
        return "the set's files differ";
    for (const auto* r : {&a, &b}) {
        const std::string run = r == &a ? "A" : "B";
        if (!member(*r, "error").is_null())
            return "it failed in " + run + ": " + word(*r, "error");
        if (flagged(*r, "gpu_fault") || flagged(*r, "present_fault"))
            return "the GPU or the window failed while it was measured in " + run;
    }
    if (member(a, "settings") != member(b, "settings"))
        return "the settings differ";
    if (member(member(file_a, "run"), "resolution") !=
            member(member(file_b, "run"), "resolution") ||
        member(a, "picture") != member(b, "picture"))
        return "the picture's size differs";
    if (word(a, "purpose") == "window") {
        // (A quick run presents the first pictures alone.)
        if (truth(member(file_a, "run"), "quick") != truth(member(file_b, "run"), "quick"))
            return "different frames were measured (a quick run beside a full one?)";
        const json &wa = member(a, "window"), &wb = member(b, "window");
        for (const char* of : {"pixels", "refresh_hz", "fullscreen"})
            if (member(wa, of) != member(wb, of))
                return "the windows differ";
        if (truth(a, "capped") || truth(b, "capped"))
            return "the display held the pictures to its refresh";
        return {};
    }
    for (const char* of : {"frames_per_pass", "ticks_per_pass", "drawn_every"})
        if (member(a, of) != member(b, of))
            return "different frames were measured (a quick run beside a full one?)";
    return {};
}

/// The times of a window result's pictures.
std::vector<double> window_times(const json& r) {
    std::vector<double> out;
    const json& passes = member(r, "pass_frame_ms");
    if (passes.is_array() && !passes.empty() && passes[0].is_array())
        for (const auto& each : passes[0])
            if (each.is_number())
                out.push_back(each.get<double>());
    return out;
}

void add_measure(compared_result& out, const char* name, std::optional<double> a,
                 std::optional<double> b) {
    if (!a || !b)
        return;
    compared_measure m{name, *a, *b, std::nullopt};
    if (*a > 0)
        m.percent = (*b - *a) / *a * 100.0;
    out.measures.push_back(std::move(m));
}

/// What a change says: nothing unless it is over `noise_percent` and over both spreads.
verdict judge(const std::vector<compared_measure>& measures, std::string_view by,
              bool more_is_faster, std::optional<double> spread_a, std::optional<double> spread_b) {
    const auto found = std::ranges::find(measures, by, &compared_measure::name);
    if (found == measures.end() || !found->percent)
        return verdict::unknown;
    const double change = *found->percent;
    if (std::abs(change) <= noise_percent)
        return verdict::noise;
    if (!spread_a || !spread_b)
        return verdict::unknown;
    if (std::abs(change) <= std::max(*spread_a, *spread_b))
        return verdict::noise;
    return (change > 0) == more_is_faster ? verdict::faster : verdict::slower;
}

compared_result compared_of(const json& a, const json& b) {
    compared_result out;
    out.title = word(a, "title");
    out.path = word(a, "path");
    out.profile = word(a, "profile");
    out.purpose = word(a, "purpose");
    out.vsync = truth(member(a, "settings"), "vsync");
    if (out.purpose == "window") {
        // (A pass may stop at its time: both are taken over the pictures both came to.)
        auto ta = window_times(a), tb = window_times(b);
        const std::size_t both = std::min(ta.size(), tb.size());
        if (both && ta.size() != tb.size())
            out.notes.push_back("over the first " + std::to_string(both) +
                                " pictures, which both came to");
        ta.resize(both);
        tb.resize(both);
        if (both) {
            add_measure(out, "avg FPS", fps_average(ta), fps_average(tb));
            add_measure(out, "1% low", fps_low1(ta), fps_low1(tb));
            add_measure(out, "P99 ms", percentile(ta, 0.99), percentile(tb, 0.99));
        }
    } else {
        add_measure(out, "avg FPS", number(a, "fps_avg"), number(b, "fps_avg"));
        add_measure(out, "1% low", number(a, "fps_low1"), number(b, "fps_low1"));
        add_measure(out, "P99 ms", number(member(a, "frame_ms"), "p99"),
                    number(member(b, "frame_ms"), "p99"));
        add_measure(out, "tick ms", number(member(a, "tick_ms"), "mean"),
                    number(member(b, "tick_ms"), "mean"));
    }
    add_measure(out, "memory MiB", number(a, "peak_memory_mib"), number(b, "peak_memory_mib"));
    // (A result with frame times in one run alone is one with a damaged file, not one of ticks.)
    out.drawn = out.purpose == "window" || !member(a, "fps_avg").is_null() ||
                !member(b, "fps_avg").is_null();
    const char* spread = out.drawn ? "pass_spread_percent" : "tick_spread_percent";
    const char* by = out.drawn ? "avg FPS" : "tick ms";
    out.said = judge(out.measures, by, out.drawn, number(a, spread), number(b, spread));
    if (out.said == verdict::unknown) {
        const auto found = std::ranges::find(out.measures, by, &compared_measure::name);
        out.why_unknown = found == out.measures.end() ? "one run does not have the measure"
                          : !found->percent           ? "A's value is 0"
                                                      : "the passes tell no spread";
    }

    if (word(a, "content") == "differs" || word(b, "content") == "differs")
        out.notes.emplace_back("content differs from what was expected or between passes");
    if (!word(a, "state_hash").empty() && !word(b, "state_hash").empty() &&
        word(a, "state_hash") != word(b, "state_hash")) {
        // (Another game was played: its speed is of other work.)
        out.said = verdict::unknown;
        out.why_unknown = "the game's state at the end differs between the runs";
    }
    const auto drawn_count = [&](const char* name, const json& va, const json& vb) {
        if (va.is_number() && vb.is_number() && va != vb)
            out.notes.push_back(std::string("the ") + name + " given to draw differ: " + va.dump() +
                                " / " + vb.dump());
    };
    drawn_count("triangles", member(member(a, "triangles"), "drawn"),
                member(member(b, "triangles"), "drawn"));
    drawn_count("bodies", member(a, "bodies"), member(b, "bodies"));
    drawn_count("draws", member(a, "draws"), member(b, "draws"));
    return out;
}

/// The line that says what a run is.
std::string run_line(const json& file) {
    const json &run = member(file, "run"), &build = member(file, "build"),
               &machine = member(file, "machine");
    std::string out = word(run, "utc") + "   " + word(build, "config") + " " +
                      word(build, "commit") + " (" + word(build, "compiler") + ")   " +
                      word(machine, "cpu");
    if (!word(machine, "gpu").empty())
        out += " / " + word(machine, "gpu");
    return out + " / " + word(machine, "os");
}

std::vector<std::string> warnings_of(const json& a, const json& b) {
    std::vector<std::string> out;
    const json &ma = member(a, "machine"), &mb = member(b, "machine");
    const auto shown = [](const json& v) {
        if (v.is_string())
            return plain(v.get_ref<const std::string&>());
        if (v.is_boolean())
            return std::string(v.get<bool>() ? "yes" : "no");
        return plain(v.dump(-1, ' ', false, json::error_handler_t::replace));
    };
    const auto differ = [&](const json& va, const json& vb, const std::string& what) {
        // (A run of the software path alone names no GPU.)
        if (va != vb && !va.is_null() && !vb.is_null())
            out.push_back(what + " differs: " + shown(va) + " / " + shown(vb));
    };
    differ(member(ma, "os"), member(mb, "os"), "the system");
    differ(member(ma, "cpu"), member(mb, "cpu"), "the processor");
    differ(member(ma, "threads"), member(mb, "threads"), "the number of threads");
    // (What the system says it has moves a little from start to start.)
    const auto ra = number(ma, "ram_mib"), rb = number(mb, "ram_mib");
    if (ra && rb && std::abs(*ra - *rb) > 0.05 * std::max(*ra, *rb))
        differ(member(ma, "ram_mib"), member(mb, "ram_mib"), "the memory, in MiB,");
    differ(member(ma, "gpu"), member(mb, "gpu"), "the GPU");
    differ(member(ma, "gpu_driver"), member(mb, "gpu_driver"), "the GPU's driver");
    differ(member(ma, "software_gpu"), member(mb, "software_gpu"), "a software GPU driver");
    const json &ba = member(a, "build"), &bb = member(b, "build");
    differ(member(ba, "config"), member(bb, "config"), "the build type");
    differ(member(ba, "assertions"), member(bb, "assertions"), "a build with assertions");
    for (const auto* file : {&a, &b}) {
        const json& run = member(*file, "run");
        const std::string name = file == &a ? "A" : "B";
        if (member(run, "complete").is_boolean() && !truth(run, "complete"))
            out.push_back("run " + name + " did not finish");
        if (truth(run, "quick"))
            out.push_back("run " + name + " is a quick one: one pass each tells no spread");
    }
    return out;
}

/// `text` in a column of `width` characters (not bytes), at its left or its right.
std::string column(const std::string& text, std::size_t width, bool right = false) {
    const auto length = static_cast<std::size_t>(
        std::ranges::count_if(text, [](char c) { return (c & 0xC0) != 0x80; }));
    const std::string space(width > length ? width - length : 0, ' ');
    return right ? space + text : text + space;
}

std::string value_of(const std::string& name, double v) {
    char out[64];
    // (A tick may take under a thousandth of a millisecond.)
    const char* pattern = name == "tick ms"                   ? (v < 0.01 ? "%.6f" : "%.3f")
                          : name == "memory MiB" || v >= 1000 ? "%.0f"
                          : name == "P99 ms"                  ? "%.2f"
                                                              : "%.1f";
    std::snprintf(out, sizeof(out), pattern, v);
    return out;
}

std::string words_of_verdict(verdict v) {
    switch (v) {
    case verdict::faster:
        return "faster";
    case verdict::slower:
        return "slower";
    case verdict::noise:
        return "within noise";
    case verdict::unknown:
        break;
    }
    return "no verdict";
}

std::string heading_of(const compared_result& r) {
    std::string out = path_words(r.path) + ", " + r.profile;
    if (r.purpose == "window")
        out += std::string(", in a window, VSync ") + (r.vsync ? "on" : "off");
    return out;
}

} // namespace

core::result<json> parse_results(std::string_view text) {
    if (!shallow(text))
        return core::fail(
            core::errc::bad_format,
            "The file is nested too deeply to be a results file. Give a JSON file that "
            "--benchmark wrote.");
    json file = json::parse(text, nullptr, false);
    if (!file.is_object() || !member(file, "format").is_number_integer())
        return core::fail(core::errc::bad_format,
                          "The file is not a benchmark's results file. Give a JSON file that "
                          "--benchmark wrote.");
    if (member(file, "format") != results_format)
        return core::fail(core::errc::unsupported,
                          "The file's format is " + plain(member(file, "format").dump()) +
                              ", and this program reads format " + std::to_string(results_format) +
                              ". Compare it with the program that wrote it, or run the benchmark "
                              "again.");
    if (!member(file, "results").is_array() || !member(file, "sets").is_array() ||
        !member(file, "run").is_object())
        return core::fail(core::errc::bad_format,
                          "The file lacks 'results', 'sets' or 'run', so it is not a whole results "
                          "file. Run the benchmark again to make one.");
    for (const auto& r : member(file, "results"))
        if (!r.is_object())
            return core::fail(
                core::errc::bad_format,
                "One of the entries in the file's 'results' is not a JSON object, so the "
                "file is damaged. Run the benchmark again.");
    return file;
}

comparison compare(const json& a, const json& b) {
    comparison out;
    out.runs = {run_line(a), run_line(b)};
    out.warnings = warnings_of(a, b);

    std::map<key, const json*> in_b;
    for (const auto& r : member(b, "results"))
        in_b.try_emplace(key_of(r), &r);
    std::map<key, const json*> matched;
    for (const auto& r : member(a, "results")) {
        const key of = key_of(r);
        if (!matched.try_emplace(of, &r).second)
            continue;
        const auto other = in_b.find(of);
        if (other == in_b.end()) {
            out.left_out.push_back({label(r), only_in(r, "only in A")});
            continue;
        }
        const json& s = *other->second;
        // (A result taken over from Standard says in both what Standard's says.)
        if (!member(r, "reused_from").is_null() && !member(s, "reused_from").is_null())
            continue;
        if (const auto why = differs(a, b, r, s); !why.empty()) {
            out.left_out.push_back({label(r), why});
            continue;
        }
        auto made = compared_of(r, s);
        if (made.measures.empty())
            out.left_out.push_back({label(r), "it has no measures"});
        else
            out.results.push_back(std::move(made));
    }
    for (const auto& r : member(b, "results")) {
        const key of = key_of(r);
        if (matched.try_emplace(of, &r).second)
            out.left_out.push_back({label(r), only_in(r, "only in B")});
    }
    return out;
}

std::string comparison_text(const comparison& c) {
    std::string out = "STARSPEED BENCHMARK, TWO RUNS COMPARED\n";
    for (std::size_t i = 0; i < c.runs.size(); ++i)
        out += std::string("  ") + (i ? "B" : "A") + ": " + c.runs[i] + "\n";
    for (const auto& warning : c.warnings)
        out += "Warning: " + warning + "\n";
    char limit[32];
    std::snprintf(limit, sizeof(limit), "%g%%", noise_percent);
    out += std::string("Changes are of B against A. 'faster' and 'slower' go by the average FPS "
                       "(the tick time where nothing is\ndrawn), for a change of over ") +
           limit + " that is also over both runs' spread between passes.\n";

    const auto count = [&](verdict v) {
        return std::to_string(std::ranges::count(c.results, v, &compared_result::said));
    };
    out += "\n" + count(verdict::faster) + " faster, " + count(verdict::slower) + " slower, " +
           count(verdict::noise) + " within noise, " + count(verdict::unknown) +
           " with no verdict, " + std::to_string(c.left_out.size()) + " not compared.\n";

    std::size_t names = 20;
    for (const auto& r : c.results)
        names = std::max(names, static_cast<std::size_t>(std::ranges::count_if(
                                    r.title, [](char ch) { return (ch & 0xC0) != 0x80; })) +
                                    (r.purpose == "feature" ? 22 : 4));
    // The results under their path and settings, in the order each first comes in A.
    std::vector<std::string> headings;
    for (const auto& r : c.results)
        if (std::ranges::find(headings, heading_of(r)) == headings.end())
            headings.push_back(heading_of(r));
    for (const auto& heading : headings) {
        out += "\n" + heading + "\n" + column("  scene", names) + column("measure", 12) +
               column("A", 10, true) + column("B", 10, true) + column("change", 10, true) + "\n";
        for (const auto& r : c.results) {
            if (heading_of(r) != heading)
                continue;
            std::string name =
                "  " + r.title + (r.purpose == "feature" ? " (smooth motion off)" : "");
            for (const auto& m : r.measures) {
                char change[32] = "-";
                if (m.percent)
                    std::snprintf(change, sizeof(change), "%+.1f%%", *m.percent);
                out += column(name, names) + column(m.name, 12) +
                       column(value_of(m.name, m.a), 10, true) +
                       column(value_of(m.name, m.b), 10, true) + column(change, 10, true);
                if (m.name == (r.drawn ? "avg FPS" : "tick ms"))
                    out += "  " + words_of_verdict(r.said) +
                           (r.why_unknown.empty() ? "" : ": " + r.why_unknown);
                out += "\n";
                name.clear();
            }
            if (std::ranges::find(r.measures, r.drawn ? "avg FPS" : "tick ms",
                                  &compared_measure::name) == r.measures.end())
                out += column(name, names) + words_of_verdict(r.said) + ": " + r.why_unknown + "\n";
            for (const auto& note : r.notes)
                out += "      " + note + "\n";
        }
    }
    if (!c.left_out.empty()) {
        out += "\nNot compared:\n";
        for (const auto& each : c.left_out)
            out += "  " + each.what + ": " + each.why + "\n";
    }
    return out;
}

} // namespace starspeed::games::benchmark
