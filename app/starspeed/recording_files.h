#pragma once
// The files that go with a recording: where it started, kept in a folder beside it, the name of its
// camera file, and the working copy of saved games that its replay reads and writes.

#include "core/error.h"

#include <filesystem>
#include <optional>
#include <string>

namespace starspeed::launcher {

/// The folder beside a recording that holds where it started: the saved games (`save`) and the
/// settings (`settings.toml`) there were.
std::filesystem::path start_folder(const std::filesystem::path& recording);
/// The camera file beside a recording (`run.txt.camera`).
std::filesystem::path camera_file(const std::filesystem::path& recording);

/// A recording being made, and the start folder that goes with it. Where it started is copied to a
/// folder beside (`run.txt.start.new`) as the run begins; at a clean end the recording, that folder
/// and no old camera file are put in place together. A run that does not end so leaves an earlier
/// recording of the name and its start as they were.
class new_recording {
public:
    new_recording() = default;
    /// Takes away what was prepared and not put in place.
    ~new_recording();
    new_recording(const new_recording&) = delete;
    new_recording& operator=(const new_recording&) = delete;
    /// Copies where the recording starts. Refused where the saves folder or the settings file is
    /// inside a start folder of the recording, which putting it in place would write over.
    core::result<void> prepare(const std::filesystem::path& recording,
                               const std::filesystem::path& save_dir,
                               const std::filesystem::path& settings_file);
    /// Writes the recording's `text` and puts it and its start folder in place.
    /// @return where the camera file of an earlier recording of the name now is, if there was one.
    core::result<std::optional<std::filesystem::path>> finish(const std::string& text);

private:
    std::filesystem::path recording_;
};

/// A copy of the saved games a replay starts from, for it to read and write: taken away again with
/// this.
class start_copy {
public:
    start_copy() = default;
    ~start_copy();
    start_copy(const start_copy&) = delete;
    start_copy& operator=(const start_copy&) = delete;
    /// Copies the saved games in the folder `saves`, after taking away the copies that runs since
    /// ended without doing so have left. @return where they are now.
    core::result<std::filesystem::path> make(const std::filesystem::path& saves);

private:
    std::filesystem::path made_;
};

} // namespace starspeed::launcher
