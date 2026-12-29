#include "vfs/vfs.h"

#include "core/words.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>

namespace starspeed::vfs {

using core::errc;
using core::fail;

std::string normalise_path(std::string_view path) {
    std::string out;
    std::string segment;
    auto flush = [&] {
        if (!segment.empty() && segment != ".") {
            if (!out.empty())
                out += '/';
            out += segment;
        }
        segment.clear();
    };
    for (char c : path) {
        if (c == '/' || c == '\\')
            flush();
        else
            segment += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    flush();
    return out;
}

void memory_source::add(std::string_view path, bytes data) {
    files_[normalise_path(path)] = std::move(data);
}

void memory_source::add(std::string_view path, std::string_view text) {
    add(path, bytes(text.begin(), text.end()));
}

core::result<bytes> memory_source::read(const std::string& path) const {
    auto it = files_.find(path);
    if (it == files_.end())
        return fail(errc::not_found, core::tr("vfs.no_such_file", {path}));
    return it->second;
}

std::vector<std::string> memory_source::list() const {
    std::vector<std::string> out;
    for (const auto& [path, data] : files_)
        out.push_back(path);
    return out;
}

core::result<std::unique_ptr<directory_source>>
directory_source::open(const std::filesystem::path& root) {
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec)) {
        return fail(errc::not_found, core::tr("vfs.not_directory", {root.string()}));
    }
    auto src = std::unique_ptr<directory_source>(new directory_source);
    for (std::filesystem::recursive_directory_iterator it(root, ec), end; !ec && it != end;
         it.increment(ec)) {
        if (!it->is_regular_file(ec))
            continue;
        const auto rel = std::filesystem::relative(it->path(), root, ec).generic_string();
        // If two files differ only by case, keep the first one found in sorted order.
        src->files_.emplace(normalise_path(rel), it->path());
    }
    if (ec)
        return fail(errc::io, core::tr("vfs.cannot_scan", {root.string(), ec.message()}));
    return src;
}

core::result<bytes> directory_source::read(const std::string& path) const {
    auto it = files_.find(path);
    if (it == files_.end())
        return fail(errc::not_found, core::tr("vfs.no_such_file", {path}));
    std::ifstream f(it->second, std::ios::binary);
    if (!f)
        return fail(errc::io, core::tr("vfs.cannot_open", {it->second.string()}));
    // (In large pieces: a pack's sheets and models are of many megabytes.)
    bytes data;
    std::error_code ec;
    if (const auto size = std::filesystem::file_size(it->second, ec); !ec)
        data.resize(static_cast<std::size_t>(size) + 1); // (so that its end is met at once)
    std::size_t had = 0;
    for (;;) {
        if (had == data.size())
            data.resize(had + 65536); // (longer than it said it was)
        f.read(reinterpret_cast<char*>(data.data() + had),
               static_cast<std::streamsize>(data.size() - had));
        had += static_cast<std::size_t>(f.gcount());
        if (!f)
            break;
    }
    data.resize(had);
    if (f.bad())
        return fail(errc::io, core::tr("vfs.cannot_read", {it->second.string()}));
    return data;
}

std::vector<std::string> directory_source::list() const {
    std::vector<std::string> out;
    for (const auto& [path, real] : files_)
        out.push_back(path);
    return out;
}

void vfs::mount(std::string name, std::unique_ptr<file_source> source) {
    mounts_.push_back({std::move(name), std::move(source)});
}

bool vfs::exists(std::string_view path) const {
    return !origin(path).empty();
}

void vfs::allow_only(const std::vector<std::string>& entries) {
    limited_ = true;
    files_allowed_.clear();
    folders_allowed_.clear();
    refused_.clear();
    for (const auto& entry : entries) {
        const bool folder = entry.ends_with('/') || entry.ends_with('\\');
        auto p = normalise_path(entry);
        if (p.empty())
            continue;
        if (folder)
            folders_allowed_.push_back(p + '/');
        else
            files_allowed_.push_back(std::move(p));
    }
}

void vfs::allow_all() {
    limited_ = false;
}

bool vfs::allowed(std::string_view path) const {
    if (!limited_)
        return true;
    const auto p = normalise_path(path);
    if (std::find(files_allowed_.begin(), files_allowed_.end(), p) != files_allowed_.end())
        return true;
    return std::any_of(folders_allowed_.begin(), folders_allowed_.end(),
                       [&](const std::string& folder) { return p.starts_with(folder); });
}

core::error vfs::refuse(const std::string& path) const {
    refused_.push_back(path);
    return {errc::invalid, core::tr("vfs.not_on_list_files_run", {path})};
}

core::result<bytes> vfs::read(std::string_view path) const {
    const auto p = normalise_path(path);
    if (!allowed(p)) {
        if (log_)
            log_->push_back({p, {}, true});
        return std::unexpected(refuse(p));
    }
    for (auto it = mounts_.rbegin(); it != mounts_.rend(); ++it) {
        if (!it->source->exists(p))
            continue;
        if (log_)
            log_->push_back({p, it->name});
        return it->source->read(p);
    }
    if (log_)
        log_->push_back({p, {}});
    return fail(errc::not_found, core::tr("vfs.no_such_file", {p}));
}

core::result<std::vector<file_layer>> vfs::read_layers(std::string_view path) const {
    const auto p = normalise_path(path);
    if (!allowed(p)) {
        if (log_)
            log_->push_back({p, {}, true});
        return std::unexpected(refuse(p));
    }
    std::vector<file_layer> layers;
    if (log_ && !exists(p))
        log_->push_back({p, {}});
    for (const auto& mount : mounts_) {
        if (!mount.source->exists(p))
            continue;
        auto data = mount.source->read(p);
        if (!data)
            return std::unexpected(data.error());
        if (log_)
            log_->push_back({p, mount.name});
        layers.push_back({mount.name, std::move(*data)});
    }
    return layers;
}

std::string vfs::origin(std::string_view path) const {
    const auto p = normalise_path(path);
    for (auto it = mounts_.rbegin(); it != mounts_.rend(); ++it) {
        if (it->source->exists(p))
            return it->name;
    }
    return {};
}

std::vector<std::string> vfs::list() const {
    std::set<std::string> all;
    for (const auto& m : mounts_) {
        for (auto& p : m.source->list())
            all.insert(std::move(p));
    }
    return {all.begin(), all.end()};
}

} // namespace starspeed::vfs
