// The files that go with a recording (see the header).
#include "recording_files.h"

#include "platform/child_process.h"

#include <charconv>
#include <chrono>
#include <fstream>
#include <string_view>
#include <system_error>
#include <vector>

namespace starspeed::launcher {

namespace fs = std::filesystem;
using core::errc;
using core::fail;

namespace {

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

fs::path with_ending(const fs::path& path, const char* ending) {
    fs::path out = path;
    out += ending;
    return out;
}

/// The largest saved game copied.
constexpr std::uintmax_t most_save_bytes = 64u * 1024 * 1024;

/// The files directly in `from` (not its folders, which hold pictures and other things no game
/// reads), copied into `to`.
core::result<void> copy_saves(const fs::path& from, const fs::path& to) {
    std::error_code error;
    fs::create_directories(to, error);
    if (error)
        return fail(errc::io,
                    "The folder " + utf8(to) + " could not be made: " + error.message() + ".");
    if (!fs::is_directory(from, error))
        return {};
    for (fs::directory_iterator at(from, error), end; !error && at != end; at.increment(error)) {
        std::error_code one;
        if (!at->is_regular_file(one) || at->file_size(one) > most_save_bytes)
            continue;
        const auto copy = to / at->path().filename();
        fs::copy_file(at->path(), copy, fs::copy_options::overwrite_existing, one);
        // (With its time: the pages of saved games list them by it.)
        if (!one) {
            const auto written = fs::last_write_time(at->path(), one);
            if (!one)
                fs::last_write_time(copy, written, one);
        }
        if (one)
            return fail(errc::io, "The saved game " + utf8(at->path()) +
                                      " could not be copied to " + utf8(to) + ": " + one.message() +
                                      ".");
    }
    if (error)
        return fail(errc::io,
                    "The folder " + utf8(from) + " could not be read: " + error.message() + ".");
    return {};
}

/// Whether `path` is `folder` or somewhere in it, by its name or by the folders it really is in.
bool is_within(const fs::path& path, const fs::path& folder) {
    std::error_code error;
    const auto real = [&error](const fs::path& p) {
        auto out = fs::weakly_canonical(fs::absolute(p, error), error);
        return (error ? p : out).lexically_normal();
    };
    const auto inner = real(path), outer = real(folder);
    for (auto at = inner;; at = at.parent_path()) {
        if (at == outer || fs::equivalent(at, outer, error))
            return true;
        if (at == at.parent_path() || at.empty())
            return false;
    }
}

/// Refuses a folder that holds what no recording puts in a start folder, so that nothing else is
/// ever taken away.
core::result<void> only_a_start(const fs::path& folder) {
    std::error_code error;
    if (!fs::exists(folder, error))
        return {};
    for (fs::directory_iterator at(folder, error), end; !error && at != end; at.increment(error))
        if (const auto name = at->path().filename(); name != "save" && name != "settings.toml")
            return fail(errc::invalid,
                        "The folder " + utf8(folder) + " holds " + utf8(name) +
                            ", which no recording put there. Record under another name, or move "
                            "that folder away.");
    if (error)
        return fail(errc::io,
                    "The folder " + utf8(folder) + " could not be read: " + error.message() + ".");
    return {};
}

/// The name of a replay's working folder starts so; the process's number and a stamp follow.
constexpr std::string_view replay_folder_start = "starspeed-replay-";

/// Takes away the working folders of replays whose process has ended without doing so.
void clear_left_copies(const fs::path& base) {
    std::error_code error;
    std::vector<fs::path> left;
    for (fs::directory_iterator at(base, error), end; !error && at != end; at.increment(error)) {
        const auto name = utf8(at->path().filename());
        if (!name.starts_with(replay_folder_start))
            continue;
        const char* const last = name.data() + name.size();
        long long process = 0, stamp = 0;
        const auto first = std::from_chars(name.data() + replay_folder_start.size(), last, process);
        if (first.ec != std::errc() || first.ptr == last || *first.ptr != '-' || process <= 0)
            continue;
        const auto second = std::from_chars(first.ptr + 1, last, stamp);
        std::error_code one;
        // (A folder of this program's own making, not a link to one.)
        if (second.ec != std::errc() || second.ptr != last ||
            !fs::is_directory(at->symlink_status(one)) || platform::process_runs(process))
            continue;
        left.push_back(at->path());
    }
    for (const auto& folder : left)
        fs::remove_all(folder, error);
}

} // namespace

fs::path start_folder(const fs::path& recording) {
    return with_ending(recording, ".start");
}

fs::path camera_file(const fs::path& recording) {
    return with_ending(recording, ".camera");
}

new_recording::~new_recording() {
    std::error_code ignored;
    if (recording_.empty())
        return;
    fs::remove_all(with_ending(start_folder(recording_), ".new"), ignored);
    fs::remove(with_ending(recording_, ".part"), ignored);
}

core::result<void> new_recording::prepare(const fs::path& recording, const fs::path& save_dir,
                                          const fs::path& settings_file) {
    const auto start = start_folder(recording);
    const auto next = with_ending(start, ".new"), before = with_ending(start, ".old");
    for (const auto& folder : {start, next, before}) {
        const auto refuse = [&folder](const std::string& what, const std::string& else_where) {
            return fail(errc::invalid,
                        what + " is inside " + utf8(folder) +
                            ", where a recording keeps a copy of where it started, so recording "
                            "would write over it. " +
                            else_where + ", or record under another name.");
        };
        if (is_within(save_dir, folder))
            return refuse("The folder of saved games " + utf8(save_dir),
                          "Name a folder elsewhere with --save-dir");
        if (!settings_file.empty() && is_within(settings_file, folder))
            return refuse("The settings file " + utf8(settings_file),
                          "Name a file elsewhere with --settings");
    }
    std::error_code error;
    // (An earlier run stopped half way through putting its start in place.)
    if (!fs::exists(start, error) && fs::is_directory(before, error))
        fs::rename(before, start, error);
    for (const auto& folder : {start, next, before})
        if (auto ours = only_a_start(folder); !ours)
            return ours;
    fs::remove_all(before, error);
    fs::remove_all(next, error);
    recording_ = recording;
    if (auto copied = copy_saves(save_dir, next / "save"); !copied)
        return copied;
    if (fs::is_regular_file(settings_file, error)) {
        fs::copy_file(settings_file, next / "settings.toml", fs::copy_options::overwrite_existing,
                      error);
        if (error)
            return fail(errc::io, "The settings " + utf8(settings_file) +
                                      " could not be copied: " + error.message() + ".");
    }
    return {};
}

core::result<std::optional<fs::path>> new_recording::finish(const std::string& text) {
    using out = core::result<std::optional<fs::path>>;
    const auto start = start_folder(recording_);
    const auto next = with_ending(start, ".new"), before = with_ending(start, ".old");
    const auto part = with_ending(recording_, ".part");
    const auto failed = [this](const std::string& why) {
        return out(fail(errc::io, "The recording " + utf8(recording_) +
                                      " could not be written: " + why +
                                      ". Check that its folder can be written to and has room."));
    };
    {
        std::ofstream file(part, std::ios::binary);
        file << text;
        file.close();
        if (file.fail())
            return failed("its file could not be filled");
    }
    std::error_code error;
    const bool had = fs::exists(start, error);
    if (had)
        fs::rename(start, before, error);
    if (!error)
        fs::rename(next, start, error);
    if (!error)
        fs::rename(part, recording_, error);
    if (error) {
        const auto why = error.message();
        // (The earlier recording's start goes back.)
        std::error_code ignored;
        if (had && fs::exists(before, ignored)) {
            fs::remove_all(start, ignored);
            fs::rename(before, start, ignored);
        }
        return failed(why);
    }
    fs::remove_all(before, error);
    const auto camera = camera_file(recording_);
    std::optional<fs::path> moved;
    if (fs::is_regular_file(camera, error)) {
        const auto old = with_ending(camera, ".old");
        fs::rename(camera, old, error);
        if (error)
            return out(fail(
                errc::io, "The recording was written, but the camera file " + utf8(camera) +
                              " of the recording before it could not be moved: " + error.message() +
                              ". Move or delete it before making a video."));
        moved = old;
    }
    return moved;
}

start_copy::~start_copy() {
    std::error_code ignored;
    if (!made_.empty())
        fs::remove_all(made_, ignored);
}

core::result<fs::path> start_copy::make(const fs::path& saves) {
    std::error_code error;
    const auto base = fs::temp_directory_path(error);
    if (error)
        return fail(errc::io, "No folder for working files was found: " + error.message() + ".");
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    clear_left_copies(base);
    made_ = base / (std::string(replay_folder_start) + std::to_string(platform::process_id()) +
                    "-" + std::to_string(stamp));
    if (auto copied = copy_saves(saves, made_); !copied)
        return core::result<fs::path>(fail(errc::io, copied.error().message));
    return made_;
}

} // namespace starspeed::launcher
