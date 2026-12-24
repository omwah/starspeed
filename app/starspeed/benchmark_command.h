#pragma once
// `--benchmark`: the run of a benchmark (which starts this program again for each sequence and
// path, and gathers what they find), and the job of one of those processes.

#include "games/common/benchmark/plan.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace starspeed::games {
class session;
class preferences;
} // namespace starspeed::games
namespace starspeed::games::common {
class campaign;
}
namespace starspeed::games::hooks {
class front_end;
}
namespace starspeed::games::host {
class game_host;
}
namespace starspeed::games::present {
class presentation;
}
namespace starspeed::vfs {
class vfs;
}

namespace starspeed::launcher {

/// The benchmark's options of the command line, as they were written.
struct benchmark_options {
    bool run = false;              ///< `--benchmark`
    std::filesystem::path data;    ///< `--data`: that game's own sequences (else the standard set)
    std::filesystem::path set_dir; ///< `--benchmark-set`
    std::filesystem::path out;     ///< `--benchmark-out`
    std::string paths;             ///< `--benchmark-paths`
    std::string profiles;          ///< `--benchmark-profiles`
    std::string scenes;            ///< `--benchmark-scenes`
    std::string resolution;        ///< `--benchmark-resolution`
    bool quick = false;            ///< `--benchmark-quick`
    bool window = false;           ///< `--benchmark-window`
    std::optional<int> antialias;  ///< `--antialias`: the run is then of custom settings
    std::optional<bool> interpolation; ///< `--interpolation`: the same
    std::filesystem::path child;       ///< `--benchmark-child`: the job this process is to run
    /// Whether any option that only a benchmark has was given.
    bool any() const {
        return run || quick || window || !set_dir.empty() || !out.empty() || !paths.empty() ||
               !profiles.empty() || !scenes.empty() || !resolution.empty();
    }
};

/// Runs a benchmark: the program's exit status (0 it finished, 1 a sequence or a file failed, 2 a
/// bad command line).
int run_benchmark(const benchmark_options& options);

/// `--benchmark-compare`: prints the second results file against the first. The program's exit
/// status (0 they were compared, slower or not; 1 a file cannot be read or is not one).
int compare_benchmarks(const std::filesystem::path& a, const std::filesystem::path& b);

/// What the program has made by the time it can run a job.
struct benchmark_stage {
    games::host::game_host& host;
    games::common::campaign* engine; ///< null: the game cannot run one
    games::hooks::front_end& front;
    games::present::presentation& drawing;
    const vfs::vfs& files;
    int tick_rate = 70;
    /// The picture the game names for itself, before the run gave it another size.
    int own_width = 0, own_height = 0;
    /// The job's own folder of saved games, emptied before each pass.
    std::filesystem::path save_dir;
    /// A new session, set up as the program's own is, with the settings of the job.
    std::function<std::unique_ptr<games::session>()> make_session;
};

/// Runs `job` and writes its result to the job's file: the program's exit status.
int run_benchmark_job(const games::benchmark::job& job, const benchmark_stage& stage);

/// The folder of saved games of the job whose result goes to `out`: one of its own.
inline std::filesystem::path save_dir_of(const std::filesystem::path& out) {
    auto name = std::filesystem::path("saves-");
    name += out.stem();
    return out.parent_path() / name;
}

/// A file the benchmark's command line names: `argv[at]`, read as the system wrote it.
std::filesystem::path benchmark_argument_path(int at, const char* given);

/// The job written in the file `path` (none, and said, where it cannot be read).
std::optional<games::benchmark::job> read_benchmark_job(const std::filesystem::path& path);

} // namespace starspeed::launcher
