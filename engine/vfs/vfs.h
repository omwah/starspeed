#pragma once

#include "core/error.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::vfs {

using bytes = std::vector<std::uint8_t>;

/// Normalises a virtual path: lower case, '/' separators, no leading slash,
/// "." and empty segments removed. Lookups are case-insensitive because the
/// original game's files are DOS names (LIGHTSPD.EXE) that users may have
/// copied in either case.
std::string normalise_path(std::string_view path);

/// One place files can come from. Paths passed in are already normalised.
class file_source {
public:
    virtual ~file_source() = default;
    virtual bool exists(const std::string& path) const = 0;
    virtual core::result<bytes> read(const std::string& path) const = 0;
    /// Every file in the source (normalised paths), sorted.
    virtual std::vector<std::string> list() const = 0;
};

/// Files held in memory. Used by tests to provide synthetic data, and by
/// extensions that generate content.
class memory_source final : public file_source {
public:
    void add(std::string_view path, bytes data);
    void add(std::string_view path, std::string_view text);

    bool exists(const std::string& path) const override { return files_.contains(path); }
    core::result<bytes> read(const std::string& path) const override;
    std::vector<std::string> list() const override;

private:
    std::map<std::string, bytes> files_;
};

/// The files below a real directory, found by scanning it once at creation.
class directory_source final : public file_source {
public:
    /// @return an error if `root` is not a readable directory.
    static core::result<std::unique_ptr<directory_source>> open(const std::filesystem::path& root);

    bool exists(const std::string& path) const override { return files_.contains(path); }
    core::result<bytes> read(const std::string& path) const override;
    std::vector<std::string> list() const override;

private:
    std::map<std::string, std::filesystem::path> files_;
};

/// One mount's copy of a file.
struct file_layer {
    std::string origin; ///< the mount's name
    bytes data;
};

/// One time a file was asked for.
struct file_read {
    std::string path;   ///< as it is looked up (see `normalise_path`)
    std::string origin; ///< the mount that provided it; empty if none has it
    bool denied =
        false; ///< refused because the allowed list (see `vfs::allow_only`) does not name it
};

/// A stack of file sources. Sources mounted later take priority, so a mod's
/// files shadow the game's, and the user's files shadow both.
class vfs {
public:
    /// `name` is only used in diagnostics (see `origin`).
    void mount(std::string name, std::unique_ptr<file_source> source);

    bool exists(std::string_view path) const;
    core::result<bytes> read(std::string_view path) const;
    /// Every mount's copy of `path`, lowest priority first: for a file whose copies add to one
    /// another.
    core::result<std::vector<file_layer>> read_layers(std::string_view path) const;
    /// The name of the mount that currently provides `path`, or empty.
    std::string origin(std::string_view path) const;
    /// All distinct paths across all mounts, sorted.
    std::vector<std::string> list() const;
    /// Writes down in `log` every file asked for with `read` or `read_layers` from here on, found
    /// or not: for tests and tools that must show what was used. Null stops it. `log` must last
    /// as long as it is written to.
    void log_reads(std::vector<file_read>* log) { log_ = log; }
    /// From here on a file is read only if `entries` name it: an entry is a file's path, or a
    /// folder's with a slash at its end (everything below it). Paths are compared as
    /// `normalise_path` has them. Asking for any other file, found or not, is refused with an error
    /// and written down in `refused`, so that a run can be failed at the first file nobody
    /// declared. A file named but absent is an ordinary absence. An empty list allows nothing.
    void allow_only(const std::vector<std::string>& entries);
    /// Stops limiting what may be read.
    void allow_all();
    /// Whether `path` may be read now.
    bool allowed(std::string_view path) const;
    /// Every file refused since `allow_only`, in the order asked (each time it was asked).
    const std::vector<std::string>& refused() const { return refused_; }

private:
    struct mount_entry {
        std::string name;
        std::unique_ptr<file_source> source;
    };
    std::vector<mount_entry> mounts_; // lowest priority first
    std::vector<file_read>* log_ = nullptr;
    bool limited_ = false;
    std::vector<std::string> files_allowed_,
        folders_allowed_; ///< as normalised; folders end in '/'
    mutable std::vector<std::string> refused_;

    /// Notes a refused request.
    core::error refuse(const std::string& path) const;
};

} // namespace starspeed::vfs
