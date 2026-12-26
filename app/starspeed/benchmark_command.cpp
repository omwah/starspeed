#include "benchmark_command.h"

#include "core/bytes.h"
#include "core/process_stats.h"
#include "core/utf8.h"
#include "games/builtin_modules.h"
#include "games/common/benchmark/compare.h"
#include "games/common/benchmark/report.h"
#include "games/common/benchmark/set_files.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/front_end.h"
#include "games/common/host/game_host.h"
#include "games/common/host/run_policy.h"
#include "games/common/module/front_end_requests.h"
#include "games/common/present/presentation.h"
#include "games/common/session.h"
#include "games/wide/room/room_screen.h"
#include "input/recording.h"
#include "platform/gpu.h"
#include "settings/settings_file.h"
#include "vfs/vfs.h"

#ifdef STARSPEED_HAVE_SDL
#include "platform/child_process.h"
#include "platform/sdl_platform.h"
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <system_error>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace starspeed::launcher {
namespace {

namespace fs = std::filesystem;
namespace bench = games::benchmark;
using nlohmann::json;

std::string utf8(const fs::path& p) {
    const auto text = p.u8string();
    return std::string(text.begin(), text.end());
}

fs::path path_from(const std::string& text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::optional<std::string> read_text(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return std::nullopt;
    return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool write_text(const fs::path& file, const std::string& text) {
    std::ofstream out(file, std::ios::binary);
    out << text;
    return static_cast<bool>(out);
}

/// The text of a result or of a results file: bytes that are not UTF-8 are replaced.
std::string json_text(const json& v) {
    return v.dump(1, ' ', false, json::error_handler_t::replace) + "\n";
}

std::vector<std::string> list_of(const std::string& text) {
    std::vector<std::string> out;
    std::stringstream in(text);
    for (std::string item; std::getline(in, item, ',');)
        if (!item.empty())
            out.push_back(item);
    return out;
}

/// The file a job's process says it goes on in, a byte at a time.
fs::path beat_file(const fs::path& out) {
    fs::path beats = out;
    beats += ".beat";
    return beats;
}

/// The places no result may tell, each with what stands for it.
std::vector<std::pair<std::string, std::string>> private_places(const fs::path& data,
                                                                const fs::path& temp) {
    std::vector<std::pair<std::string, std::string>> out;
    std::error_code ec;
    const auto add = [&](const fs::path& p, const char* as) {
        if (p.empty())
            return;
        out.emplace_back(utf8(fs::absolute(p, ec)), as);
        out.emplace_back(utf8(p), as);
    };
    add(data, "<game>");
    add(temp, "<temp>");
    for (const char* name : {"HOME", "USERPROFILE"})
        if (const char* home = std::getenv(name))
            add(home, "<home>");
    return out;
}

#ifdef STARSPEED_HAVE_SDL

/// The standard set's folder, as it is named under the folders looked in.
const fs::path standard_set = fs::path("packs") / "benchmark" / "standard-1";

/// The standard set's folder: `named`, else under the current folder, beside the program, or in one
/// of the five folders above it. `looked` is told each place.
fs::path find_standard_set(const fs::path& named, const fs::path& program,
                           std::vector<fs::path>& looked) {
    std::error_code ec;
    const auto holds = [&](const fs::path& dir) {
        looked.push_back(dir);
        return fs::is_regular_file(dir / "game.toml", ec);
    };
    if (!named.empty())
        return holds(named) ? named : fs::path();
    if (const auto here = fs::current_path(ec) / standard_set; holds(here))
        return here;
    fs::path at = program.parent_path();
    for (int up = 0; up <= 5 && !at.empty(); ++up) {
        if (holds(at / standard_set))
            return at / standard_set;
        if (at == at.parent_path())
            break;
        at = at.parent_path();
    }
    return {};
}

/// The game in `dir`: its name for files and its title (none, and said, where it is not a pack
/// whose picture can be `width` x `height`).
std::optional<std::pair<std::string, std::string>> pack_in(const fs::path& dir, int width,
                                                           int height) {
    auto source = vfs::directory_source::open(dir);
    if (!source) {
        std::fprintf(stderr, "%s\n", source.error().message.c_str());
        return std::nullopt;
    }
    vfs::vfs files;
    files.mount("game", std::move(*source));
    auto policy = games::run_policy_for(files);
    if (!policy) {
        std::fprintf(stderr, "%s\n", policy.error().message.c_str());
        return std::nullopt;
    }
    if ((*policy)->pack_id().empty()) {
        std::fprintf(stderr,
                     "benchmark: Only a game made of files (a pack) can be measured. Give the "
                     "folder of a pack with --data.\n");
        return std::nullopt;
    }
    if (!(*policy)->set_picture_size(width, height)) {
        std::fprintf(stderr,
                     "benchmark: %s is not drawn in true colour, so the size of its "
                     "picture cannot be set: it cannot be measured\n",
                     (*policy)->window_title().c_str());
        return std::nullopt;
    }
    return std::pair{(*policy)->pack_id(), (*policy)->window_title()};
}

/// A folder of this run's own for the jobs, gone when the run ends.
struct temp_folder {
    fs::path path;
    temp_folder() {
        std::error_code ec;
        const auto base = fs::temp_directory_path(ec);
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int i = 0; !ec && i < 100; ++i) {
            const auto made = base / ("starspeed-benchmark-" + std::to_string(stamp + i));
            if (fs::create_directory(made, ec)) {
                path = made;
                break;
            }
        }
    }
    ~temp_folder() {
        std::error_code ec;
        if (!path.empty())
            fs::remove_all(path, ec);
    }
    temp_folder(const temp_folder&) = delete;
    temp_folder& operator=(const temp_folder&) = delete;
};

std::string now_text(const char* pattern) {
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char out[32];
    return std::strftime(out, sizeof(out), pattern, &utc) ? std::string(out) : std::string();
}

/// Whether `inner` is `outer` or a place under it.
bool under(const fs::path& inner, const fs::path& outer) {
    std::error_code ec;
    const auto a = fs::weakly_canonical(fs::absolute(inner, ec), ec);
    const auto b = fs::weakly_canonical(fs::absolute(outer, ec), ec);
    const auto rest = a.lexically_relative(b);
    return !rest.empty() && *rest.begin() != "..";
}

/// How long a sequence's process may run before it is taken to hang: half an hour, and half a
/// minute more for each frame it measures (and a second for each tick it skips), which software
/// drawing the largest models at the largest size on a slow machine is well inside.
std::chrono::seconds time_limit(const bench::sequence& seq) {
    return std::chrono::seconds(1800 + static_cast<long long>(seq.skip_ticks) +
                                30 * static_cast<long long>(seq.frames));
}

/// How long a sequence's process may say nothing before it is taken to hang. It says it goes on
/// after each tick and each picture, the slowest of which in software takes seconds.
constexpr std::chrono::minutes silence_limit{5};
/// And a job in a window, where a present that is held (a window the desktop does not draw) says
/// nothing for as long as it is.
constexpr std::chrono::minutes window_silence_limit{1};

struct wanted_run {
    std::vector<bench::draw_path> paths{bench::draw_path::software, bench::draw_path::executor};
    std::vector<bench::profile> profiles{bench::scored_profiles.begin(),
                                         bench::scored_profiles.end()};
    int width = 1920, height = 1080;
};

/// The paths and the size asked for (none, and said, where the words are not ones).
std::optional<wanted_run> wanted_of(const benchmark_options& o) {
    wanted_run out;
    if (!o.paths.empty()) {
        out.paths.clear();
        for (const auto& name : list_of(o.paths)) {
            const auto path = bench::path_of(name);
            if (name == bench::removed_path_name) {
                std::fprintf(
                    stderr,
                    "benchmark: The drawing path 'readback' has been removed: a pack game is drawn "
                    "either wholly by the GPU or wholly by the processor. The paths are software "
                    "and executor, as in --benchmark-paths software,executor.\n");
                return std::nullopt;
            }
            if (!path) {
                std::fprintf(
                    stderr,
                    "benchmark: There is no drawing path named '%s'. The paths are software "
                    "and executor, as in --benchmark-paths software,executor.\n",
                    name.c_str());
                return std::nullopt;
            }
            if (std::ranges::find(out.paths, *path) == out.paths.end())
                out.paths.push_back(*path);
        }
        if (out.paths.empty())
            return std::nullopt;
    }
    if (!o.profiles.empty()) {
        out.profiles.clear();
        for (const auto& name : list_of(o.profiles)) {
            const auto p = bench::profile_of(name);
            if (!p) {
                std::fprintf(
                    stderr,
                    "benchmark: There is no profile named '%s'. The profiles are standard, medium "
                    "and high, as in --benchmark-profiles standard,high.\n",
                    name.c_str());
                return std::nullopt;
            }
            if (std::ranges::find(out.profiles, *p) == out.profiles.end())
                out.profiles.push_back(*p);
        }
        if (out.profiles.empty())
            return std::nullopt;
        // (Standard first: the others take from it what their settings do not touch.)
        std::ranges::sort(out.profiles);
    }
    // (A quick run is of Standard alone.)
    if (o.quick)
        out.profiles = {bench::profile::standard};
    if (!o.resolution.empty()) {
        const auto size = bench::resolution_of(o.resolution);
        if (!size) {
            std::fprintf(stderr, "benchmark: --benchmark-resolution takes one of 1280x720, "
                                 "1920x1080, 2560x1440 or 3840x2160.\n");
            return std::nullopt;
        }
        std::tie(out.width, out.height) = *size;
    }
    return out;
}

#endif

#ifdef STARSPEED_HAVE_SDL

/// The frames a quick run presents of a sequence in a window.
constexpr int quick_window_frames = 300;
/// How long one pass in a window may take.
constexpr double window_pass_ms = 60'000;
/// How long a window that cannot be seen is waited for.
constexpr std::chrono::seconds hidden_wait{10};
/// The pictures after which a window is taken to be measured: the first are its warming.
constexpr int settled_pictures = 30;

/// Runs a job in `window`, presenting as the program does in play, and tells what became of it.
template <class Tell>
int present_in_window(const bench::job& job, const bench::sequence& seq,
                      const benchmark_stage& stage, bench::stage_host& host,
                      platform::sdl_platform& window, render::gpu_surface* gpu,
                      const json& gpu_told, const input::recording* recording, const Tell& tell) {
    struct watched {
        std::vector<input::input_event> events;
        int shown = 0;
        int width = 0, height = 0; ///< the window's pixels as it was first measured
        bool closed = false, unfocused = false, resized = false;
        std::uint64_t waited = 0; ///< nanoseconds waited for the window to be seen
    };
    watched seen;
    // Takes the window's events and says why its pictures cannot be measured (empty: they can).
    const auto attend = [&window, &seen]() -> std::string {
        seen.events.clear(); // (what is typed or clicked is nobody's)
        const auto closed = [&] {
            seen.closed = true;
            return std::string("the window was closed");
        };
        if (!window.poll(seen.events))
            return closed();
        const bool hidden = !window.window_visible();
        const auto began = std::chrono::steady_clock::now();
        const auto until = began + hidden_wait;
        while (!window.window_visible() && std::chrono::steady_clock::now() < until) {
            if (!window.poll(seen.events))
                return closed();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        if (hidden)
            seen.waited +=
                static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                               std::chrono::steady_clock::now() - began)
                                               .count());
        if (!window.window_visible() || (hidden && seen.shown >= settled_pictures))
            return "the window was hidden, minimised or covered: not measured";
        if (++seen.shown < settled_pictures)
            return {};
        const auto now = window.report();
        if (seen.width == 0) {
            seen.width = now.pixel_width;
            seen.height = now.pixel_height;
        }
        seen.resized =
            seen.resized || now.pixel_width != seen.width || now.pixel_height != seen.height;
        seen.unfocused = seen.unfocused || !window.window_focused();
        return {};
    };
    const bool on_executor = job.path == bench::draw_path::executor;
    host.show = [&](games::session& session, std::int32_t sub_tick, int& width,
                    int& height) -> std::string {
        if (auto why = attend(); !why.empty())
            return why;
        core::result<void> presented;
        if (on_executor) {
            const auto frame = session.draw_frame(sub_tick);
            width = frame.picture ? frame.picture->width : frame.width;
            height = frame.picture ? frame.picture->height : frame.height;
            presented = window.present_frame(frame);
        } else {
            const auto& picture = session.draw(sub_tick);
            width = picture.width;
            height = picture.height;
            presented = window.present(picture);
        }
        if (!presented)
            return presented.error().message;
        if (on_executor && !window.executor_active())
            return "the GPU executor was given up: " + window.executor_trouble();
        return {};
    };

    host.idle = [&seen] { return std::exchange(seen.waited, 0); };

    std::vector<std::string> presenters;
    bench::window_hooks hooks;
    hooks.set_vsync = [&](bool on) {
        const bool done = window.set_vsync(on);
        presenters.push_back(window.report().presenter);
        return done;
    };
    hooks.again = [&]() -> std::string {
        if (auto why = attend(); !why.empty())
            return why;
        const auto presented = window.present_again();
        return presented ? std::string() : presented.error().message;
    };
    hooks.refresh_ms = [&window] {
        return static_cast<double>(window.refresh_interval_ns()) / 1e6;
    };

    bench::run_options options;
    options.most_frames = job.quick ? quick_window_frames : 0;
    options.stop_after_ms = window_pass_ms;
    options.warm_ns = 1'000'000'000;
    options.width = job.width;
    options.height = job.height;
    options.own_width = stage.own_width;
    options.own_height = stage.own_height;
    options.between_ticks = job.interpolation;
    options.judge_pictures = false;
    options.tick_rate = stage.tick_rate;
    options.recording = recording;
    const std::uint64_t faults = gpu ? gpu->faults() : 0;
    const auto passes = bench::measure_window(seq, host, hooks, options);

    const auto made = window.report();
    json info{{"picture", {job.width, job.height}},
              {"window", {made.width, made.height}},
              {"pixels", {made.pixel_width, made.pixel_height}},
              {"display", {made.display_width, made.display_height}},
              {"display_scale", made.display_scale},
              {"desktop_zoom", std::round(made.desktop_zoom * 1000.0) / 1000.0},
              {"refresh_hz", std::round(made.refresh_hz * 1000.0) / 1000.0},
              {"fullscreen", made.fullscreen},
              {"video_driver", made.video_driver}};
    json results = json::array();
    for (std::size_t i = 0; i < passes.size(); ++i) {
        if (i < presenters.size())
            info["presenter"] = presenters[i];
        auto result = bench::window_result(seq, "", job, passes[i], info, core::peak_memory_mib());
        if (result.contains("flags")) {
            if (seen.unfocused)
                result["flags"].push_back("unfocused");
            if (seen.resized)
                result["flags"].push_back("resized");
            if (gpu && (gpu->faults() != faults || gpu->lost()))
                result["flags"].push_back("gpu_fault");
            if (window.present_faults() != 0)
                result["flags"].push_back("present_fault");
        }
        results.push_back(std::move(result));
    }
    json told{{"results", std::move(results)}, {"closed", seen.closed}};
    if (!gpu_told.is_null())
        told["gpu"] = gpu_told;
    return tell(told);
}

#endif

} // namespace

int run_benchmark(const benchmark_options& o) {
#ifndef STARSPEED_HAVE_SDL
    (void)o;
    std::fprintf(stderr, "benchmark: this build has no SDL3, which the benchmark needs\n");
    return 1;
#else
    const auto wanted = wanted_of(o);
    if (!wanted)
        return 2;
    const auto program = path_from(platform::own_program());
    if (program.empty()) {
        std::fprintf(stderr,
                     "benchmark: The program cannot find its own file, so it cannot start the "
                     "processes that measure. Start it by its full path.\n");
        return 1;
    }

    // What is measured: a game's own sequences, or the standard set's.
    const bool from_set = o.data.empty();
    fs::path dir = o.data;
    if (from_set) {
        std::vector<fs::path> looked;
        dir = find_standard_set(o.set_dir, program, looked);
        if (dir.empty()) {
            std::fprintf(stderr, "benchmark: the standard set was not found. Looked in:\n");
            for (const auto& place : looked)
                std::fprintf(stderr, "  %s\n", utf8(place).c_str());
            std::fprintf(stderr, "Name it with --benchmark-set, or measure a pack's own "
                                 "sequences with --data.\n");
            return 1;
        }
    } else if (!o.set_dir.empty()) {
        std::fprintf(
            stderr, "benchmark: --data and --benchmark-set cannot be given together. Use --data to "
                    "measure a pack's own sequences, or --benchmark-set to name the "
                    "standard set.\n");
        return 2;
    }
    std::error_code ec;
    dir = fs::absolute(dir, ec);
    // (A job names its files as text, which is to be UTF-8.)
    const temp_folder temp;
    if (temp.path.empty()) {
        std::fprintf(
            stderr, "benchmark: No temporary folder can be made, so nothing can be measured. Check "
                    "that the system's temporary folder can be written to.\n");
        return 1;
    }
    const std::array<std::pair<fs::path, const char*>, 3> named{
        {{dir, "the game's folder"},
         {program, "the program's file"},
         {temp.path, "the temporary folder"}}};
    for (const auto& [path, what] : named)
        if (!core::utf8_text(utf8(path))) {
            std::fprintf(stderr,
                         "benchmark: the path of %s is not valid UTF-8: it cannot be "
                         "measured there\n",
                         what);
            return 1;
        }
    if (!o.out.empty() && under(o.out, dir)) {
        std::fprintf(stderr, "benchmark: --benchmark-out is inside the game's folder, whose files "
                             "are what is measured: name a place outside it\n");
        return 1;
    }
    const auto pack = pack_in(dir, wanted->width, wanted->height);
    if (!pack)
        return 1;
    auto files = bench::sequence_files(dir / "benchmarks");
    if (files.empty()) {
        std::fprintf(stderr, "benchmark: %s has no sequences (benchmarks/*.json)\n",
                     pack->second.c_str());
        return 1;
    }
    // (Only a folder whose list says it is the standard set is called that.)
    const auto said = bench::read_set_list(dir);
    const bool standard = from_set && said && said->set == "standard";
    if (from_set && !standard)
        std::fprintf(stderr, "benchmark: this is not the standard set (its SET.json does not say "
                             "so): it is measured as a pack's own sequences\n");
    const std::string set = standard                    ? "standard"
                            : pack->first == "standard" ? "pack-standard"
                                                        : pack->first;

    // Each file read, so that the order is the summary's and a bad one is said at once.
    struct entry {
        fs::path file;
        std::optional<bench::sequence> read;
        std::string error;
        std::string name() const { return read ? read->name : utf8(file.stem()); }
        int order() const { return read ? read->order : 0; }
    };
    std::vector<entry> entries;
    for (const auto& file : files) {
        if (!core::utf8_text(utf8(file))) {
            std::fprintf(stderr, "benchmark: a sequence's file name is not valid UTF-8\n");
            return 1;
        }
        entry e{file, std::nullopt, {}};
        if (auto read = bench::read_sequence(file))
            e.read = std::move(*read);
        else {
            e.error = read.error().message;
            std::fprintf(stderr, "benchmark: %s\n", e.error.c_str());
        }
        entries.push_back(std::move(e));
    }
    std::ranges::stable_sort(entries, {},
                             [](const entry& e) { return std::pair{e.order(), e.name()}; });
    bool left_out = false;
    if (!o.scenes.empty()) {
        const auto names = list_of(o.scenes);
        for (const auto& name : names)
            if (std::ranges::none_of(entries, [&](const entry& e) { return e.name() == name; })) {
                std::string there;
                for (const auto& e : entries)
                    there += (there.empty() ? "" : ", ") + e.name();
                std::fprintf(stderr, "benchmark: there is no sequence '%s'. There are: %s\n",
                             name.c_str(), there.c_str());
                return 1; // (not 2: the usage text would bury the list)
            }
        const auto before = entries.size();
        std::erase_if(entries, [&](const entry& e) {
            return std::ranges::find(names, e.name()) == names.end();
        });
        left_out = entries.size() != before;
    }

    const bool custom = o.antialias || o.interpolation;
    bench::job base;
    base.data = dir;
    base.settings_of = custom ? bench::profile::custom : bench::profile::standard;
    const auto settings = bench::settings_of(bench::profile::standard);
    base.antialias = o.antialias.value_or(settings.antialias);
    base.interpolation = o.interpolation.value_or(settings.interpolation);
    base.width = wanted->width;
    base.height = wanted->height;
    base.quick = o.quick;
    // (A set that lists its files gives figures only while they are those; the standard set
    // always does.)
    std::error_code listed;
    std::vector<std::string> changed;
    if (from_set || fs::is_regular_file(dir / "SET.json", listed))
        changed = bench::differences_from_set_list(dir);
    if (!changed.empty()) {
        std::fprintf(stderr, "benchmark: the set's files are not those SET.json lists, so there is "
                             "no score:\n");
        for (std::size_t i = 0; i < changed.size() && i < 10; ++i)
            std::fprintf(stderr, "  %s\n", changed[i].c_str());
        if (changed.size() > 10)
            std::fprintf(stderr, "  ... and %zu more\n", changed.size() - 10);
    }
    const std::string unmeasured = custom             ? "custom settings"
                                   : o.quick          ? "quick run"
                                   : left_out         ? "scenes were left out"
                                   : !changed.empty() ? "the set's files differ from SET.json"
                                                      : "";

    const std::string id = now_text("%Y%m%d-%H%M%S");
    fs::path out = o.out;
    if (out.empty()) {
        const auto folder = settings::default_data_dir() / "benchmarks";
        fs::create_directories(folder, ec);
        out = folder / (id + ".json");
        for (int i = 2; fs::exists(out, ec); ++i)
            out = folder / (id + "-" + std::to_string(i) + ".json");
    }

    json file{
        {"format", bench::results_format},
        {"run",
         {{"id", id},
          {"utc", now_text("%Y-%m-%dT%H:%M:%SZ")},
          {"custom", custom},
          {"quick", o.quick},
          {"complete", false},
          {"resolution", {base.width, base.height}}}},
        {"build", bench::build_info()},
        {"machine",
         {{"os", core::os_name()},
          {"cpu", core::cpu_name()},
          {"threads", core::cpu_threads()},
          {"ram_mib", core::ram_mib()},
          {"gpu", json()},
          {"gpu_driver", json()},
          {"software_gpu", json()}}},
        {"definitions", bench::definitions()},
        {"sets", json::array({{{"id", set},
                               {"version", said && said->version ? json(*said->version) : json()},
                               {"frozen", said ? json(said->frozen) : json()},
                               {"kind", standard ? "standard" : "pack"},
                               {"files_sha256", bench::hash_of_files(bench::file_hashes(dir))}}})},
        {"scores", json::array()},
        {"results", json::array()}};
    std::string set_title = pack->second;
    if (standard) {
        set_title = "Standard set";
        if (said->version)
            set_title += " " + std::to_string(*said->version);
    }
    if (said && !said->frozen)
        set_title += " (not frozen)";

    // (Written once before anything is run: a file that cannot be written is found now.)
    if (!write_text(out, json_text(file))) {
        std::fprintf(stderr,
                     "benchmark: The results file %s cannot be written. Check that its folder "
                     "exists and can be written to, or name another place with "
                     "--benchmark-out.\n",
                     utf8(out).c_str());
        return 1;
    }
    const auto places = private_places(dir, temp.path);
    platform::child_environment environment;
    environment.drop_prefix = "STARSPEED_";
    // (SDL reads each of these under two names.)
    environment.drop = {"SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER"};
    environment.set = {{"SDL_AUDIODRIVER", "dummy"}, {"SDL_AUDIO_DRIVER", "dummy"}};
#ifdef __linux__
    // (No window and no display: the GPU is opened on SDL's off-screen driver.)
    environment.set.emplace_back("SDL_VIDEODRIVER", "offscreen");
    environment.set.emplace_back("SDL_VIDEO_DRIVER", "offscreen");
#endif

    // (A window's process is on the desktop's own display, through whatever driver the player's
    // environment names.)
    platform::child_environment window_environment;
    window_environment.drop_prefix = "STARSPEED_";
    window_environment.set = {{"SDL_AUDIODRIVER", "dummy"}, {"SDL_AUDIO_DRIVER", "dummy"}};
    std::vector<bench::draw_path> unavailable;
    bool failed = false, gpu_lost = false;
    int measured = 0, number = 0;
    // What is run of each path: every sequence with each profile's settings, then those whose
    // smooth motion is told apart once more without it.
    const std::vector<bench::profile> profiles =
        custom ? std::vector<bench::profile>{bench::profile::custom} : wanted->profiles;
    const bool with_features = !o.quick && !custom && profiles.front() == bench::profile::standard;
    const auto scores = [&] {
        return bench::scores_of(file["results"], set, wanted->paths, profiles, base, unmeasured,
                                unavailable);
    };
    // (For the progress lines: how many jobs there are at most; what a profile does not touch is
    // taken from Standard and is over at once.)
    const auto drawn = static_cast<std::size_t>(
        std::ranges::count_if(entries, [](const entry& e) { return e.read && e.read->draw; }));
    const auto told_apart =
        static_cast<std::size_t>(std::ranges::count_if(entries, [](const entry& e) {
            return e.read && e.read->draw && e.read->cost_of_interpolation;
        }));
    const std::size_t jobs =
        wanted->paths.size() * (profiles.size() * entries.size() +
                                (with_features ? told_apart : 0) + (o.window ? drawn : 0));
    std::size_t at_job = 0;
    const auto run_began = std::chrono::steady_clock::now();
    const auto progress = [&](bench::draw_path path, const std::string& what) {
        const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                                 std::chrono::steady_clock::now() - run_began)
                                 .count();
        std::fprintf(stderr, "benchmark: [%zu/%zu, %lld:%02lld] %s: %s\n", at_job, jobs,
                     static_cast<long long>(seconds / 60), static_cast<long long>(seconds % 60),
                     std::string(bench::name_of(path)).c_str(), what.c_str());
    };
    // Runs one job in a process of its own: what it told, or why it told nothing.
    const auto run_one = [&](bench::job& j, const bench::sequence& seq,
                             const platform::child_environment& env, std::chrono::minutes silence,
                             std::string& why) -> std::optional<json> {
        j.out = temp.path / ("result-" + std::to_string(++number) + ".json");
        const auto job_file = temp.path / ("job-" + std::to_string(number) + ".json");
        if (!write_text(job_file, bench::job_text(j))) {
            why = "cannot write a job";
            return std::nullopt;
        }
        // (Read, not asked for its size: a folder may tell an old size of a file held open.)
        const platform::child_watch watch{[beats = beat_file(j.out)] {
                                              const auto told = read_text(beats);
                                              return told ? std::uint64_t{told->size()} : 0;
                                          },
                                          silence};
        const auto status = platform::run_child(
            {utf8(program), "--benchmark-child", utf8(job_file)}, env, time_limit(seq), watch);
        const auto text = read_text(j.out);
        auto told = text ? json::parse(*text, nullptr, false) : json();
        if (!status || !told.is_object()) {
            why = !status ? status.error().message
                          : "its process ended without a result (status " +
                                std::to_string(*status) + "): see the messages above";
            return std::nullopt;
        }
        return told;
    };
    for (const auto path : wanted->paths) {
        bool gpu_opened = false;
        for (const auto& [e, of, feature] : [&] {
                 std::vector<std::tuple<const entry&, bench::profile, bool>> out;
                 for (const auto p : profiles)
                     for (const auto& each : entries) {
                         out.emplace_back(each, p, false);
                         // (What it is compared with has just been measured.)
                         if (with_features && p == bench::profile::standard && each.read &&
                             each.read->cost_of_interpolation && each.read->draw)
                             out.emplace_back(each, p, true);
                     }
                 return out;
             }()) {
            bench::job j = base;
            j.path = path;
            j.settings_of = of;
            j.feature = feature;
            if (of != bench::profile::custom) {
                const auto wants = bench::settings_of(of);
                j.antialias = e.read && !e.read->antialias ? 0 : wants.antialias;
                j.interpolation = wants.interpolation && !feature;
            }
            j.sequence = e.file;
            ++at_job;
            // What the result says where there is nothing measured.
            const auto failure = [&](const std::string& why) {
                bench::sequence unread;
                unread.name = e.name();
                unread.title = unread.name;
                auto result = bench::result_head(e.read ? *e.read : unread, set, j);
                if (!e.read)
                    result["scored"] = true;
                result["error"] = bench::without_places(why, places);
                return result;
            };
            if (!e.read) {
                file["results"].push_back(failure(e.error));
                failed = true;
                continue;
            }
            // (What a profile's settings do not touch is not run again.)
            const auto& results = file["results"];
            const auto standard = std::ranges::find_if(results, [&](const json& r) {
                return r.value("path", "") == bench::name_of(path) &&
                       r.value("profile", "") == bench::name_of(bench::profile::standard) &&
                       r.value("purpose", "") == "score" && r.value("scene", "") == e.name() &&
                       !r.contains("error");
            });
            if (feature && standard != results.end())
                j.passes = standard->value("passes", 0);
            if (standard != results.end() && !feature &&
                bench::reuses_standard(of,
                                       standard->value("smoothable", true) && e.read->antialias)) {
                progress(path,
                         std::string(bench::name_of(of)) + ": " + e.read->title + ": as Standard");
                json again = bench::reused_result(*standard, j);
                file["results"].push_back(std::move(again));
                file["scores"] = scores();
                continue;
            }
            progress(path, std::string(bench::name_of(of)) + ": " + e.read->title +
                               (feature ? " (smooth motion off)" : ""));
            std::string why;
            const auto answer = run_one(j, *e.read, environment, silence_limit, why);
            if (!answer) {
                std::fprintf(stderr, "benchmark: %s: %s\n", e.read->title.c_str(), why.c_str());
                file["results"].push_back(failure(why));
                failed = true;
                continue;
            }
            const json& told = *answer;
            if (told.contains("unavailable") && gpu_opened) {
                // (It opened for a sequence before this one: it has been lost since.)
                const std::string why =
                    "the GPU was lost: " + told["unavailable"].get<std::string>();
                std::fprintf(stderr, "benchmark: %s: %s\n", e.read->title.c_str(), why.c_str());
                file["results"].push_back(failure(why));
                failed = gpu_lost = true;
                continue;
            }
            if (told.contains("unavailable")) {
                std::fprintf(stderr, "benchmark: %s is not available: %s\n",
                             std::string(bench::words_of(path)).c_str(),
                             told["unavailable"].get<std::string>().c_str());
                unavailable.push_back(path);
                break;
            }
            gpu_opened = gpu_opened || told.contains("gpu");
            gpu_lost = gpu_lost || told.value("gpu_lost", false);
            if (told.contains("gpu"))
                for (const char* key : {"gpu", "gpu_driver", "software_gpu"})
                    file["machine"][key] = told["gpu"].value(key, json());
            auto result = told.value("result", failure("its result cannot be read"));
            result["set"] = set;
            if (result.contains("error")) {
                result["error"] = bench::without_places(result["error"].get<std::string>(), places);
                std::fprintf(stderr, "benchmark: %s: %s\n", e.read->title.c_str(),
                             result["error"].get<std::string>().c_str());
                failed = true;
            } else {
                ++measured;
                if (result.contains("fps_avg"))
                    std::fprintf(stderr, "benchmark:   %.0f fps\n",
                                 result["fps_avg"].get<double>());
            }
            file["results"].push_back(std::move(result));
            bench::mark_differing_states(file["results"]);
            file["scores"] = scores();
            write_text(out, json_text(file));
        }
    }
    // The window pass: each sequence that draws, on each path, presented with VSync off and then
    // on.
    bool window_closed = false;
    for (const auto path : o.window ? wanted->paths : std::vector<bench::draw_path>{}) {
        if (window_closed || std::ranges::find(unavailable, path) != unavailable.end())
            continue;
        for (const auto& e : entries) {
            if (!e.read || !e.read->draw)
                continue;
            bench::job j = base;
            j.path = path;
            j.window = true;
            if (!custom && !e.read->antialias)
                j.antialias = 0;
            j.sequence = e.file;
            ++at_job;
            progress(path, "in a window: " + e.read->title);
            std::string why;
            const auto answer = run_one(j, *e.read, window_environment, window_silence_limit, why);
            const auto add = [&](json result) {
                result["set"] = set;
                if (result.contains("error"))
                    result["error"] =
                        bench::without_places(result["error"].get<std::string>(), places);
                file["results"].push_back(std::move(result));
            };
            // (With nothing measured, one result says why.)
            const auto nothing = [&](const std::string& said) {
                std::fprintf(stderr, "benchmark:   %s\n", said.c_str());
                auto result = bench::result_head(*e.read, set, j);
                result["purpose"] = "window";
                result["scored"] = false;
                result["error"] = said;
                add(std::move(result));
            };
            if (!answer) {
                // (What held one scene's window up would hold the next's: the path is given up.)
                nothing(why);
                failed = true;
                write_text(out, json_text(file));
                break;
            } else if (answer->contains("unavailable")) {
                nothing("no window: " + (*answer)["unavailable"].get<std::string>());
                break;
            } else if (!answer->contains("results")) {
                // (It failed before there was a window.)
                nothing(answer->value("result", json::object())
                            .value("error", std::string("its result cannot be read")));
                failed = true;
            } else {
                for (const auto& result : (*answer)["results"]) {
                    const bool vsync = result["settings"].value("vsync", false);
                    if (result.contains("error"))
                        std::fprintf(stderr, "benchmark:   VSync %s: %s\n", vsync ? "on" : "off",
                                     result["error"].get<std::string>().c_str());
                    else
                        std::fprintf(stderr, "benchmark:   VSync %s: %.0f fps%s\n",
                                     vsync ? "on" : "off", result["fps_avg"].get<double>(),
                                     result.value("capped", false) ? " (capped by the display)"
                                                                   : "");
                    measured += result.contains("error") ? 0 : 1;
                    add(result);
                }
                window_closed = answer->value("closed", false);
            }
            bench::mark_differing_states(file["results"]);
            write_text(out, json_text(file));
            if (window_closed) {
                std::fprintf(stderr, "benchmark: the window was closed: no more are opened\n");
                break;
            }
        }
    }
    file["run"]["complete"] = !gpu_lost && !window_closed;
    bench::mark_differing_states(file["results"]);
    file["scores"] = scores();
    if (!write_text(out, json_text(file))) {
        std::fprintf(stderr,
                     "benchmark: The results file %s cannot be written. Check that its folder "
                     "exists and can be written to, or name another place with "
                     "--benchmark-out.\n",
                     utf8(out).c_str());
        return 1;
    }
    std::fputs(bench::summary(file, set_title).c_str(), stdout);
    std::printf("Saved: %s\n", utf8(out).c_str());
    return failed || measured == 0 ? 1 : 0;
#endif
}

int compare_benchmarks(const fs::path& a, const fs::path& b) {
    std::array<json, 2> files;
    for (const auto& [path, at] : {std::pair{&a, 0}, std::pair{&b, 1}}) {
        std::error_code ec;
        const auto size = fs::file_size(*path, ec);
        const auto text = !ec && size <= bench::max_results_bytes ? read_text(*path) : std::nullopt;
        if (!text) {
            std::fprintf(stderr, "benchmark: The results file %s cannot be read. %s\n",
                         utf8(*path).c_str(),
                         !ec && size > bench::max_results_bytes
                             ? "It is larger than any results file this program reads."
                             : "Check that it is there and that you may read it.");
            return 1;
        }
        auto read = bench::parse_results(*text);
        if (!read) {
            std::fprintf(stderr, "benchmark: %s: %s\n", utf8(*path).c_str(),
                         read.error().message.c_str());
            return 1;
        }
        files[static_cast<std::size_t>(at)] = std::move(*read);
    }
    std::fputs(bench::comparison_text(bench::compare(files[0], files[1])).c_str(), stdout);
    return 0;
}

fs::path benchmark_argument_path(int at, const char* given) {
#ifdef STARSPEED_HAVE_SDL
    return path_from(platform::argument_utf8(at, given));
#else
    static_cast<void>(at);
    return fs::path(given);
#endif
}

std::optional<bench::job> read_benchmark_job(const fs::path& path) {
    const auto text = read_text(path);
    if (!text) {
        std::fprintf(
            stderr, "benchmark: The job file %s cannot be read, so this measuring process stops.\n",
            utf8(path).c_str());
        return std::nullopt;
    }
    auto job = bench::parse_job(*text);
    if (!job) {
        std::fprintf(stderr, "benchmark: %s\n", job.error().message.c_str());
        return std::nullopt;
    }
    return std::move(*job);
}

int run_benchmark_job(const bench::job& job, const benchmark_stage& stage) {
    const auto tell = [&job](const json& told) {
        if (write_text(job.out, json_text(told)))
            return 0;
        std::fprintf(stderr,
                     "benchmark: This measuring process could not write its result. Check that the "
                     "system's temporary folder can be written to.\n");
        return 1;
    };
    const auto read = bench::read_sequence(job.sequence);
    if (!read) {
        std::fprintf(stderr, "benchmark: %s\n", read.error().message.c_str());
        return 1;
    }
    const bench::sequence& seq = *read;
    const auto fail = [&](const std::string& why) {
        bench::measured m;
        m.error = why;
        // (The set is the parent's to say: it is put in as the result is gathered.)
        return tell({{"result", bench::result_of(seq, "", job, m, 0)}});
    };

#ifdef STARSPEED_HAVE_SDL
    // (Made before anything that draws on it, so that it goes after.)
    std::unique_ptr<platform::sdl_platform> window;
    if (job.window) {
        platform::platform_config config;
        config.title = "starspeed benchmark: " + seq.title;
        config.logical_width = config.window_width = job.width;
        config.logical_height = config.window_height = job.height;
        config.sound = false;
        config.gpu = job.path == bench::draw_path::executor;
        config.vsync = false;
        // (As a pack's game is played: nothing changes renderer, so the window's is SDL's own
        // choice.)
        config.executor_switchable = false;
        auto made = platform::sdl_platform::create(config);
        if (!made)
            return tell({{"unavailable", made.error().message}});
        window = std::move(*made);
        if (config.gpu && !window->executor_active())
            return tell({{"unavailable", !window->gpu_trouble().empty()
                                             ? window->gpu_trouble()
                                             : window->executor_trouble()}});
    }
#endif
    std::shared_ptr<render::gpu_surface> gpu;
    json gpu_told;
    std::shared_ptr<platform::offscreen_executor> executor;
    if (job.path != bench::draw_path::software) {
#if defined(STARSPEED_HAVE_SDL) && defined(STARSPEED_HAVE_GPU)
        if (window) {
            gpu = window->gpu();
        } else {
            auto opened = platform::open_gpu();
            if (!opened)
                return tell({{"unavailable", opened.error().message}});
            gpu = std::move(*opened);
        }
        stage.drawing.use_gpu(gpu);
        std::string name = gpu->name();
        std::string lower = name;
        for (auto& c : lower)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const std::string driver = gpu->driver(), version = gpu->driver_version();
        gpu_told = {{"gpu", name},
                    {"gpu_driver", version.empty() ? driver : driver + " " + version},
                    {"software_gpu", lower.find("llvmpipe") != std::string::npos ||
                                         lower.find("lavapipe") != std::string::npos ||
                                         lower.find("swiftshader") != std::string::npos}};
        if (job.path == bench::draw_path::executor && !window) {
            auto made = platform::make_offscreen_executor(gpu);
            if (!made)
                return tell({{"unavailable", made.error().message}});
            executor = std::move(*made);
        }
#else
        return tell({{"unavailable", "this build has no GPU path"}});
#endif
    }

    if (!stage.engine)
        return fail("The game cannot run a campaign, so it cannot be measured. The game says: " +
                    stage.host.why_no_campaign());

    std::optional<input::recording> recording;
    if (seq.kind == bench::sequence_kind::replay) {
        const std::string name = "recordings/" + seq.recording;
        const auto bytes = stage.files.read(name);
        if (!bytes)
            return fail("The recording " + name + " cannot be read. Check that the pack has it.");
        if (bytes->size() > input::max_recording_bytes)
            return fail("The recording " + name + " has more than " +
                        std::to_string(input::max_recording_bytes) +
                        " bytes, the most a recording may have.");
        auto parsed = input::parse_recording(std::string(bytes->begin(), bytes->end()), name);
        if (!parsed)
            return fail(parsed.error().message);
        recording = std::move(*parsed);
    }
    const std::uint32_t seed = seq.seed                           ? *seq.seed
                               : recording && recording->has_seed ? recording->seed
                                                                  : 1;

    bench::stage_host host;
    const auto empty_saves = [&stage] {
        std::error_code ec;
        std::filesystem::remove_all(stage.save_dir, ec);
        std::filesystem::create_directories(stage.save_dir, ec);
    };
    host.events = &stage.host.events();
    // (Kept open: opening a file is time of the frame it happens in.)
    host.beat = [beats = std::make_shared<std::ofstream>(beat_file(job.out),
                                                         std::ios::binary | std::ios::app),
                 last = std::chrono::steady_clock::time_point()]() mutable {
        // (Once a second at most.)
        const auto now = std::chrono::steady_clock::now();
        if (now - last < std::chrono::seconds(1))
            return;
        last = now;
        *beats << '.' << std::flush;
    };
    host.state = [&stage] { return stage.engine->state_hash(); };
    if (gpu)
        host.faults = [gpu] { return gpu->faults() + (gpu->lost() ? 1u : 0u); };
    host.start = [&](std::string& why) -> std::unique_ptr<games::session> {
        empty_saves();
        stage.host.random().seed(seed);
        auto session = stage.make_session();
        games::hooks::launch_request request;
        request.intro = recording && recording->has_intro && recording->intro;
        if (seq.fight) {
            request.species = seq.fight->species;
            request.level = seq.fight->level;
        }
        stage.engine->set_scene3d_answers(seq.answers);
        stage.engine->set_room_answers(seq.answers);
        auto screens = stage.front.start(stage.host, request);
        if (!screens) {
            why = screens.error().message;
            return nullptr;
        }
        if (seq.kind == bench::sequence_kind::scene3d) {
            auto scene = stage.engine->make_scene3d(seq.scene, seq.arguments, why);
            if (!scene) {
                why = "scene3d " + seq.scene + ": " + why;
                return nullptr;
            }
            screens->clear();
            screens->push_back(std::move(scene));
        } else if (seq.kind == bench::sequence_kind::room) {
            static_cast<void>(
                stage.engine->start_new_game(games::common::walk_cluster_of(stage.files)));
            auto room =
                stage.engine->make_room(seq.scene, seq.arguments, why, {seq.entry, 0, nullptr});
            if (!dynamic_cast<games::room::screen*>(room.get())) {
                why = "room " + seq.scene + ": " + why;
                return nullptr;
            }
            screens->clear();
            screens->push_back(std::move(room));
        }
        for (auto& screen : *screens)
            session->screens().push(std::move(screen));
        if (job.path == bench::draw_path::executor)
            session->describe_frames(true);
        return session;
    };
#if defined(STARSPEED_HAVE_SDL) && defined(STARSPEED_HAVE_GPU)
    if (executor)
        host.show = [executor](games::session& session, std::int32_t sub_tick, int& width,
                               int& height) {
            const auto frame = session.draw_frame(sub_tick);
            width = frame.width;
            height = frame.height;
            const auto made = executor->present(frame);
            return made ? std::string() : made.error().message;
        };
#endif
    // (With answers given, a page opened over a room is closed at once, as nobody is there.)
    if (seq.kind == bench::sequence_kind::room && seq.answers)
        host.after_tick = [](games::session& session) {
            auto& stack = session.screens();
            if (stack.size() > 1 && !dynamic_cast<const games::room::screen*>(stack.top()))
                stack.pop();
        };

#ifdef STARSPEED_HAVE_SDL
    if (window)
        return present_in_window(job, seq, stage, host, *window, gpu.get(), gpu_told,
                                 recording ? &*recording : nullptr, tell);
#endif

    bench::run_options options;
    if (job.quick) {
        options.rules = bench::quick_rules;
        options.timed_every = 4;
    }
    if (job.feature) {
        const int passes = std::max(1, job.passes);
        options.rules = {passes, 0, passes, 120};
        options.stage_timers = false;
    }
    // (Software drawing is what takes the run its time: the passes that measure nothing by the
    // frame draw some of them. A GPU is given every picture, and drawn to its pace first.)
    if (job.path == bench::draw_path::software) {
        options.check_every = 20;
        options.stage_every = 10;
    } else {
        options.warm_ns = 1'000'000'000;
    }
    options.width = job.width;
    options.height = job.height;
    options.own_width = stage.own_width;
    options.own_height = stage.own_height;
    options.between_ticks = job.interpolation;
    // (An expected picture is of the size the game names for itself, without anti-aliasing. One
    // with it is hashed all the same, and told.)
    options.hash_pictures =
        job.path == bench::draw_path::software &&
        (stage.own_width <= 0 || (job.width == stage.own_width && job.height == stage.own_height));
    options.judge_pictures = job.antialias == 0;
    options.tick_rate = stage.tick_rate;
    options.recording = recording ? &*recording : nullptr;
    auto measured = bench::measure(seq, host, options);
    const bool lost = gpu && gpu->lost();
    if (lost)
        measured.error = "the GPU was lost during the run";

    json told{{"result", bench::result_of(seq, "", job, measured, core::peak_memory_mib())}};
    if (!gpu_told.is_null())
        told["gpu"] = gpu_told;
    if (lost)
        told["gpu_lost"] = true;
    return tell(told);
}

} // namespace starspeed::launcher
