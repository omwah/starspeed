#include "pack/written_together.h"

#include "core/words.h"
#include "pack/tiled_tiles.h"

#include <cstdio>
#include <optional>
#include <random>
#include <utility>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#endif

namespace starspeed::tools::pack {

namespace fs = std::filesystem;

namespace {

/// A new file at `path` to write into; none if anything is there already, a link included.
std::FILE* new_file(const fs::path& path) {
#ifdef _WIN32
    int file = -1;
    if (_wsopen_s(&file, path.c_str(), _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _SH_DENYRW,
                  _S_IREAD | _S_IWRITE) != 0)
        return nullptr;
    std::FILE* const out = _fdopen(file, "wb");
    if (!out)
        _close(file);
    return out;
#else
    return std::fopen(path.c_str(), "wbx");
#endif
}

/// Writes `bytes` into a new file beside `place`, of a name that cannot be foreseen; its path, or
/// none.
std::optional<fs::path> beside(const fs::path& place, std::string_view bytes, const char* ending) {
    std::random_device random;
    fs::path path = place.parent_path() / ".";
    path += place.filename();
    path += "." + std::to_string(random()) + std::to_string(random()) + ending;
    std::FILE* const out = new_file(path);
    if (!out)
        return std::nullopt;
    const bool wrote = std::fwrite(bytes.data(), 1, bytes.size(), out) == bytes.size();
    if (std::fclose(out) != 0 || !wrote) {
        std::error_code ignored;
        fs::remove(path, ignored);
        return std::nullopt;
    }
    return path;
}

} // namespace

written_together::written_together(mover move) : move_(std::move(move)) {
    if (!move_)
        move_ = [](const fs::path& from, const fs::path& to, std::error_code& error) {
            fs::rename(from, to, error);
        };
}

written_together::~written_together() {
    std::error_code ignored;
    for (const auto& f : files_)
        for (const auto& path : {f.fresh, f.old})
            if (!path.empty())
                fs::remove(path, ignored);
}

core::result<void> written_together::add(const fs::path& place, std::string_view bytes) {
    std::error_code error;
    if (!place.parent_path().empty())
        fs::create_directories(place.parent_path(), error);
    const auto fresh = beside(place, bytes, ".importing");
    if (!fresh)
        return core::fail(
            core::errc::io,
            core::tr("written_together.cannot_written_nothing_written", {utf8_of_path(place)}));
    files_.push_back({place, *fresh, {}});
    return {};
}

core::result<void> written_together::put() {
    for (std::size_t i = 0; i < files_.size(); ++i) {
        auto& f = files_[i];
        std::error_code error;
        std::string why;
        // (The last needs no copy of the file there before: nothing can fail after it.)
        if (std::error_code none; i + 1 < files_.size() && fs::exists(f.place, none)) {
            const auto was = read_bounded(f.place, 64u << 20, utf8_of_path(f.place));
            const auto old = was ? beside(f.place, *was, ".old") : std::nullopt;
            if (old) {
                f.old = *old;
                fs::permissions(f.old, fs::status(f.place, none).permissions(), none);
            } else {
                why = core::tr("written_together.file_there_before_cannot_copied");
            }
        }
        if (why.empty()) {
            move_(f.fresh, f.place, error);
            if (!error)
                continue;
            why = error.message();
        }
        // Put back what was moved before it. A copy that cannot be put back is kept, and named.
        std::string left;
        for (std::size_t k = 0; k < i; ++k) {
            auto& before = files_[k];
            std::error_code back;
            if (before.old.empty()) {
                fs::remove(before.place, back);
                if (back)
                    left += core::tr("written_together.new_could_not_taken_away",
                                     {utf8_of_path(before.place)});
                continue;
            }
            move_(before.old, before.place, back);
            if (back)
                left += core::tr("written_together.new_one_one_there_before",
                                 {utf8_of_path(before.place), utf8_of_path(before.old),
                                  utf8_of_path(before.place.filename())});
            before.old.clear();
        }
        return core::fail(
            core::errc::io,
            core::tr("written_together.cannot_written",
                     {utf8_of_path(f.place), why,
                      (left.empty() ? core::tr("written_together.nothing_written") : left)}));
    }
    return {};
}

} // namespace starspeed::tools::pack
