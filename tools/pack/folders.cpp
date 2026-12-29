// `starspeed-pack folders`: finds the JSON files of a pack that lie in the wrong folder, by what
// they hold, and with --fix moves each to the one place it belongs (with Git where the pack is in
// a Git work tree), changing the paths of the pack's ledgers to match. The judgement of one file
// is games/wide/pack/json_kinds.h's.
#include "core/words.h"
#include "games/wide/pack/json_kinds.h"
#include "games/wide/pack/pack_manifest.h"
#include "pack/pack_tool.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <toml++/toml.hpp>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace starspeed::tools::pack {

namespace {

namespace fs = std::filesystem;
namespace gp = games::pack;
using rule = gp::json_verdict::rule;

/// The text of a file, or nothing if it cannot be read.
std::optional<std::string> text_of(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

/// Writes `text` over the file at `path`.
bool write_text(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    return static_cast<bool>(out);
}

/// `path` from `base`, with `/`; empty if it is not below `base`.
std::string inside(const fs::path& path, const fs::path& base) {
    const auto rel = path.lexically_normal().lexically_relative(base.lexically_normal());
    const std::string text = rel.generic_string();
    if (text.empty() || text == "." || text.starts_with("../") || text == "..")
        return {};
    return text;
}

/// A path from UTF-8 text.
fs::path path_of(const std::string& text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

/// A path as UTF-8 text, as the command lines are given.
std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

#ifdef _WIN32
/// One argument of a command line, quoted as the C runtime reads it back.
std::wstring quoted(const std::wstring& arg) {
    std::wstring out = L"\"";
    std::size_t slashes = 0;
    for (const wchar_t c : arg) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, L'\\');
    return out + L"\"";
}
#endif

/// Runs a program with these arguments (no shell), its output thrown away, and returns its exit
/// status: -1 if it could not be started.
int run_quietly(const std::vector<std::string>& args) {
#ifdef _WIN32
    std::wstring line;
    for (const auto& a : args)
        line += (line.empty() ? L"" : L" ") + quoted(path_of(a).wstring());
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE nul =
        CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    &inherit, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW start{};
    start.cb = sizeof(start);
    start.dwFlags = STARTF_USESTDHANDLES;
    start.hStdInput = start.hStdOutput = start.hStdError = nul;
    PROCESS_INFORMATION made{};
    const BOOL started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW, nullptr, nullptr, &start, &made);
    if (nul != INVALID_HANDLE_VALUE)
        CloseHandle(nul);
    if (!started)
        return -1;
    WaitForSingleObject(made.hProcess, INFINITE);
    DWORD status = 1;
    GetExitCodeProcess(made.hProcess, &status);
    CloseHandle(made.hThread);
    CloseHandle(made.hProcess);
    return static_cast<int>(status);
#else
    std::vector<char*> argv;
    std::vector<std::string> kept = args;
    for (auto& a : kept)
        argv.push_back(a.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    for (const int fd : {0, 1, 2})
        posix_spawn_file_actions_addopen(&actions, fd, "/dev/null", fd == 0 ? O_RDONLY : O_WRONLY,
                                         0);
    pid_t pid = 0;
    const int started = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (started != 0)
        return -1;
    int status = 0;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

/// Renames `from` to `to` unless `to` is there, which it never replaces (`shown`: `to` as a
/// line names it); false and why if it did not.
bool rename_keeping(const fs::path& from, const fs::path& to, const std::string& shown,
                    std::string& why) {
#ifdef _WIN32
    // (Without MOVEFILE_REPLACE_EXISTING a target that is there is refused.)
    if (MoveFileExW(from.c_str(), to.c_str(), 0))
        return true;
    const DWORD fault = GetLastError();
    why = fault == ERROR_ALREADY_EXISTS || fault == ERROR_FILE_EXISTS
              ? shown + " exists"
              : core::tr("folders.cannot_move_windows_error", {std::to_string(fault)});
    return false;
#else
    // (A second name made, then the first taken away: link() refuses a name that is there.)
    if (::link(from.c_str(), to.c_str()) == 0) {
        if (::unlink(from.c_str()) == 0)
            return true;
        const int fault = errno;
        ::unlink(to.c_str());
        why = core::tr("folders.cannot_move", {std::generic_category().message(fault)});
        return false;
    }
    if (errno == EEXIST) {
        why = shown + " exists";
        return false;
    }
    // (A file system without hard links: the place was found free just before; rename is all
    // there is.)
    std::error_code error;
    if (fs::exists(to, error) || error) {
        why = shown + " exists";
        return false;
    }
    fs::rename(from, to, error);
    if (error) {
        why = core::tr("folders.cannot_move", {error.message()});
        return false;
    }
    return true;
#endif
}

/// A tree judged on its own: the pack, or a mod it bundles (or a mod given alone).
struct tree {
    fs::path dir;
    std::string prefix;           ///< its path in the pack, for the lines (`mods/x/`), or empty
    std::vector<fs::path> others; ///< trees below it, judged on their own
};

/// One JSON file and what is said of it.
struct finding {
    const tree* in = nullptr;
    std::string path; ///< in its tree, with `/`
    gp::json_verdict verdict;
    bool judged = true;  ///< in a folder the judgement looks at (else a note under --all)
    std::string picture; ///< the picture a 2D scene takes along, by its plain name
    std::string refused; ///< why it is not moved, if it is misplaced and cannot go
    bool moved = false;
};

/// The folder part of a path in a tree (`scenes/` of `scenes/a.json`), empty at the top.
std::string folder_of(std::string_view path) {
    const auto last = path.rfind('/');
    return last == std::string_view::npos ? std::string() : std::string(path.substr(0, last + 1));
}

bool hidden(const fs::path& p) {
    const auto name = p.filename().generic_string();
    return name.starts_with(".");
}

/// The JSON files of a tree, sorted, below no hidden folder and no other tree.
std::vector<std::string> json_files(const tree& t) {
    std::vector<std::string> out;
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(
             t.dir, fs::directory_options::skip_permission_denied, error);
         !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        const auto& p = it->path();
        // (A file that cannot be asked about is passed over; the walk goes on.)
        std::error_code ignored;
        if (it->is_directory(ignored)) {
            if (hidden(p) || std::ranges::any_of(t.others, [&](const fs::path& o) {
                    return fs::equivalent(o, p, ignored);
                }))
                it.disable_recursion_pending();
            continue;
        }
        if (it->is_regular_file(ignored) && p.extension() == ".json" && !hidden(p))
            out.push_back(inside(p, t.dir));
    }
    std::ranges::sort(out);
    return out;
}

/// Every text file of a tree (none with a byte 0), below no hidden folder, with its path.
std::vector<std::pair<std::string, std::string>> text_files(const fs::path& dir) {
    std::vector<std::pair<std::string, std::string>> out;
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(
             dir, fs::directory_options::skip_permission_denied, error);
         !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (hidden(it->path())) {
            if (it->is_directory(ignored))
                it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ignored))
            continue;
        auto text = text_of(it->path());
        if (text && text->find('\0') == std::string::npos)
            out.emplace_back(inside(it->path(), dir), std::move(*text));
    }
    std::ranges::sort(out);
    return out;
}

/// The mods a pack's game.toml bundles (`mods`), each a folder in the pack.
std::vector<std::string> bundled_mods(const fs::path& dir) {
    std::vector<std::string> out;
    const auto text = text_of(dir / "game.toml");
    if (!text)
        return out;
    try {
        const auto doc = toml::parse(*text);
        if (const auto* list = doc["mods"].as_array())
            for (const auto& item : *list)
                if (const auto name = item.value<std::string>();
                    name && gp::stays_in_pack(*name) && fs::is_directory(dir / path_of(*name)))
                    out.push_back(*name);
    } catch (const toml::parse_error&) {
        // (`check` says what is wrong with it; the folders are judged all the same.)
    }
    return out;
}

/// A ledger and the folder its paths are from.
struct ledger_file {
    fs::path file;
    fs::path base;
};

/// Changes each `path = "<from>"` line of `text` to `<to>`; how many it changed.
int change_ledger_paths(std::string& text, const std::string& from, const std::string& to) {
    int changed = 0;
    std::size_t at = 0;
    const std::string quoted_from = "\"" + from + "\"";
    while (at < text.size()) {
        const auto end = std::min(text.find('\n', at), text.size());
        std::size_t i = at;
        while (i < end && (text[i] == ' ' || text[i] == '\t'))
            ++i;
        if (text.compare(i, 4, "path") == 0) {
            std::size_t j = i + 4;
            while (j < end && (text[j] == ' ' || text[j] == '\t'))
                ++j;
            if (j < end && text[j] == '=') {
                ++j;
                while (j < end && (text[j] == ' ' || text[j] == '\t'))
                    ++j;
                if (text.compare(j, quoted_from.size(), quoted_from) == 0) {
                    const std::size_t after = j + quoted_from.size();
                    std::size_t k = after;
                    while (k < end && (text[k] == ' ' || text[k] == '\t' || text[k] == '\r'))
                        ++k;
                    if (k == end || text[k] == '#') {
                        text.replace(j + 1, from.size(), to);
                        ++changed;
                    }
                }
            }
        }
        at = text.find('\n', at);
        if (at == std::string::npos)
            break;
        ++at;
    }
    return changed;
}

/// What the run does.
class folder_run {
public:
    folder_run(const fs::path& dir, const folders_options& options, std::ostream& out)
        : dir_(dir), options_(options), out_(out) {}

    int run() {
        // (The pack, and each mod it bundles as a tree of its own.)
        trees_.push_back({dir_, "", {}});
        for (const auto& mod : bundled_mods(dir_)) {
            trees_.front().others.push_back(dir_ / path_of(mod));
            trees_.push_back({dir_ / path_of(mod), mod + "/", {}});
        }
        for (const auto& t : trees_)
            judge(t);
        carry_pictures();
        tell();
        return remaining_ > 0 ? 1 : 0;
    }

private:
    void judge(const tree& t) {
        for (const auto& path : json_files(t)) {
            finding f;
            f.in = &t;
            f.path = path;
            f.judged = gp::judged_place(path);
            if (!f.judged && !options_.all)
                continue;
            const auto text = text_of(t.dir / path_of(path));
            if (!text)
                continue;
            f.verdict = gp::judge_json_file(path, *text);
            if (f.verdict.found == rule::not_json || f.verdict.found == rule::right)
                continue;
            if (f.verdict.found == rule::misplaced && f.judged &&
                f.verdict.kinds.front()->name.starts_with("2d scene"))
                f.picture = gp::scene_picture(*text);
            found_.push_back(std::move(f));
        }
    }

    static std::string at_words(const finding& f) { return f.in->prefix + f.path; }

    /// Where a misplaced file goes, as a folder of its tree; empty if it stays.
    static std::string going_to(const finding& f) {
        if (f.verdict.found != rule::misplaced || !f.judged || !f.verdict.target ||
            !f.refused.empty())
            return {};
        return folder_of(*f.verdict.target);
    }

    /// A 2D scene takes its picture along from its folder, unless another file there names the
    /// same picture and goes elsewhere or stays.
    void carry_pictures() {
        for (auto& f : found_) {
            if (f.picture.empty())
                continue;
            const bool plain = f.picture.find('/') == std::string::npos &&
                               f.picture.find('\\') == std::string::npos &&
                               f.picture.find(':') == std::string::npos && // (no `C:x`)
                               !f.picture.starts_with(".");
            const auto from = f.in->dir / path_of(folder_of(f.path) + f.picture);
            std::error_code error;
            if (!plain || !fs::is_regular_file(from, error)) {
                f.picture.clear(); // (the reader says it is missing; the scene goes alone)
                continue;
            }
        }
        // (With --fix, what cannot go is known first: a file stays when its place, or its
        // picture's, is taken, so a picture it shares stays with it.)
        // (Each place is claimed by the first file that goes to it: two files of one name from two
        // folders, or two pictures of one name, never go to the same place.)
        if (options_.fix)
            for (auto& f : found_) {
                if (f.verdict.found != rule::misplaced || !f.judged)
                    continue;
                const auto& t = *f.in;
                std::error_code error;
                if (!f.verdict.target) {
                    f.refused = core::tr(
                        "folders.name_cannot_one",
                        {at_words(f), gp::home_words(f.verdict.kinds.front()->homes.front())});
                    continue;
                }
                const auto target = t.dir / path_of(*f.verdict.target);
                const std::string picture_to = folder_of(*f.verdict.target) + f.picture;
                const auto picture_target = t.dir / path_of(picture_to);
                const auto picture_source = t.dir / path_of(folder_of(f.path) + f.picture);
                const auto claim = claimed_.find(key_of(target));
                const auto picture_claim =
                    f.picture.empty() ? claimed_.end() : claimed_.find(key_of(picture_target));
                if (fs::exists(target, error))
                    f.refused = t.prefix + *f.verdict.target + " exists";
                else if (claim != claimed_.end())
                    f.refused = core::tr("folders.where_goes",
                                         {t.prefix, *f.verdict.target, claim->second.second});
                else if (!f.picture.empty() && fs::exists(picture_target, error))
                    f.refused = t.prefix + picture_to + " exists";
                else if (picture_claim != claimed_.end() &&
                         picture_claim->second.first != key_of(picture_source))
                    f.refused = core::tr("folders.where_goes",
                                         {t.prefix, picture_to, picture_claim->second.second});
                if (!f.refused.empty())
                    continue;
                claimed_[key_of(target)] = {key_of(t.dir / path_of(f.path)), at_words(f)};
                if (!f.picture.empty())
                    claimed_[key_of(picture_target)] = {key_of(picture_source),
                                                        t.prefix + folder_of(f.path) + f.picture};
            }
        // (Until nothing changes: a scene that stays keeps the picture, and so the others that
        // name it stay too.)
        for (bool changed = true; changed;) {
            changed = false;
            for (auto& f : found_) {
                if (f.picture.empty() || !f.refused.empty())
                    continue;
                const std::string to = going_to(f);
                // (Every other JSON file of the folder that names the same picture.)
                for (const auto& [path, text] : texts_or_read(*f.in, folder_of(f.path))) {
                    if (path == f.path || gp::scene_picture(text) != f.picture)
                        continue;
                    const auto* other = finding_at(*f.in, path);
                    const std::string theirs = other ? going_to(*other) : std::string();
                    if (theirs == to)
                        continue;
                    f.refused = core::tr(
                        "folders.picture_also_named_which",
                        {f.picture, f.in->prefix, path,
                         (theirs.empty() ? core::tr("folders.stays")
                                         : core::tr("folders.goes", {f.in->prefix, theirs}))});
                    changed = true;
                    break;
                }
            }
        }
    }

    /// The JSON files directly in `folder` of a tree, with their text.
    std::vector<std::pair<std::string, std::string>> texts_or_read(const tree& t,
                                                                   const std::string& folder) {
        std::vector<std::pair<std::string, std::string>> out;
        std::error_code error;
        for (const auto& e : fs::directory_iterator(t.dir / path_of(folder), error)) {
            if (!e.is_regular_file(error) || e.path().extension() != ".json")
                continue;
            const std::string path = inside(e.path(), t.dir);
            if (auto text = text_of(e.path()))
                out.emplace_back(path, std::move(*text));
        }
        std::ranges::sort(out);
        return out;
    }

    finding* finding_at(const tree& t, const std::string& path) {
        for (auto& f : found_)
            if (f.in == &t && f.path == path)
                return &f;
        return nullptr;
    }

    /// Whether the tree is in a Git work tree (asked once of git itself).
    bool in_git(const tree& t) {
        const auto key = t.dir.generic_string();
        if (const auto it = git_.find(key); it != git_.end())
            return it->second;
        const bool yes =
            run_quietly({"git", "-C", utf8(t.dir), "rev-parse", "--is-inside-work-tree"}) == 0;
        git_[key] = yes;
        return yes;
    }

    /// Moves one file of a tree; false (and why) if it could not be.
    bool move(const tree& t, const std::string& from, const std::string& to, std::string& why) {
        const auto source = t.dir / path_of(from);
        const auto target = t.dir / path_of(to);
        std::error_code error;
        fs::create_directories(target.parent_path(), error);
        if (error) {
            why = core::tr("folders.cannot_make", {t.prefix, folder_of(to), error.message()});
            return false;
        }
        // (Nothing is ever moved over a file that is there, whatever came between the judgement
        // and the move.)
        if (fs::exists(target, error) || error) {
            why = t.prefix + to + " exists";
            return false;
        }
        // (Git keeps the move as a rename, and a picture kept as a pointer stays one; `git mv`
        // without -f refuses a target that is there. A file Git does not hold is moved as any
        // other, by a rename that does not replace.)
        if (in_git(t) && run_quietly({"git", "-C", utf8(t.dir), "mv", "--", from, to}) == 0)
            return true;
        return rename_keeping(source, target, t.prefix + to, why);
    }

    /// The key a place is claimed by.
    static std::string key_of(const fs::path& p) { return p.lexically_normal().generic_string(); }

    void note_move(const tree& t, const std::string& from, const std::string& to) {
        moves_.emplace_back(t.dir / path_of(from), t.dir / path_of(to));
    }

    /// Says what was found (and, with --fix, moves what can go), then the ledgers and the count.
    void tell() {
        int to_move = 0, unclear = 0, unknown = 0, unlike = 0, moved = 0, not_moved = 0;
        for (auto& f : found_) {
            const std::string at = f.in->prefix + f.path;
            const std::string words = gp::verdict_words(at, f.verdict, f.picture);
            if (!f.judged) {
                // (A folder of the pack's own: told only of what looks like a file of the program.)
                if (f.verdict.found == rule::misplaced || f.verdict.found == rule::unclear)
                    out_ << "note: " << words << "\n";
                continue;
            }
            const bool is_error = f.verdict.error;
            out_ << (is_error ? "error: " : "warning: ") << words << "\n";
            switch (f.verdict.found) {
            case rule::unclear:
                ++unclear;
                break;
            case rule::unknown:
                ++unknown;
                break;
            case rule::unlike_place:
                ++unlike;
                break;
            default:
                break;
            }
            if (f.verdict.found != rule::misplaced) {
                if (is_error || f.verdict.found == rule::unclear)
                    ++remaining_;
                continue;
            }
            ++to_move;
            tell_mentions(f);
            if (!options_.fix) {
                ++remaining_;
                continue;
            }
            const auto& t = *f.in;
            const std::string folder = f.verdict.target ? folder_of(*f.verdict.target) : "";
            const std::string picture_from = folder_of(f.path) + f.picture;
            const std::string picture_to = folder + f.picture;
            // (Two scenes of one picture that go to one folder: the first takes it along.)
            const bool picture_gone =
                !f.picture.empty() &&
                std::ranges::find(moves_, std::pair(t.dir / path_of(picture_from),
                                                    t.dir / path_of(picture_to))) != moves_.end();
            std::string why;
            if (f.refused.empty()) {
                if (move(t, f.path, *f.verdict.target, why)) {
                    note_move(t, f.path, *f.verdict.target);
                    if (!f.picture.empty() && !picture_gone) {
                        if (move(t, picture_from, picture_to, why))
                            note_move(t, picture_from, picture_to);
                        else {
                            out_ << "error: " << t.prefix << picture_from << ": " << why << "\n";
                            ++remaining_;
                        }
                    }
                    f.moved = true;
                } else {
                    f.refused = why;
                }
            }
            if (f.moved) {
                ++moved;
                out_ << "moved " << at << " to " << t.prefix << *f.verdict.target
                     << (f.picture.empty() ? "" : " (with " + f.picture + ")") << "\n";
            } else {
                ++not_moved;
                ++remaining_;
                out_ << core::tr("folders.not_moved", {f.refused});
            }
        }
        if (options_.fix && !moves_.empty())
            change_ledgers();
        out_ << "folders: ";
        if (options_.fix)
            out_ << core::tr("folders.moved_not_moved", {moved, not_moved});
        else
            out_ << core::tr("folders.move", {to_move});
        out_ << core::tr("folders.unclear_unknown_unlike_their_place", {unclear, unknown, unlike});
    }

    /// The other text files of the tree that name a file to move (or its picture) by its path:
    /// told, not changed (generators and notes are the author's).
    void tell_mentions(const finding& f) {
        const auto& t = *f.in;
        const auto key = t.dir.generic_string();
        if (!text_files_.contains(key)) {
            std::set<std::string> ledgers;
            for (const auto& l : ledgers_of(t))
                ledgers.insert(inside(l.file, t.dir));
            auto& kept = text_files_[key];
            for (auto& [path, text] : text_files(t.dir))
                if (!ledgers.contains(path))
                    kept.emplace_back(std::move(path), std::move(text));
        }
        const auto& files = text_files_.at(key);
        std::vector<std::string> olds{f.path};
        if (!f.picture.empty())
            olds.push_back(folder_of(f.path) + f.picture);
        for (const auto& [path, text] : files) {
            if (path == f.path)
                continue;
            for (const auto& old : olds) {
                std::size_t line = 1, at = 0;
                for (std::size_t hit = text.find(old); hit != std::string::npos;
                     hit = text.find(old, hit + old.size())) {
                    line += static_cast<std::size_t>(
                        std::count(text.begin() + static_cast<std::ptrdiff_t>(at),
                                   text.begin() + static_cast<std::ptrdiff_t>(hit), '\n'));
                    at = hit;
                    out_ << core::tr("folders.note_also_mentions",
                                     {t.prefix, old, t.prefix, path, line});
                }
            }
        }
    }

    /// The ledgers of a tree: its ASSETS.toml and ledger/*.toml (and, for the pack, each
    /// --ledger).
    std::vector<ledger_file> ledgers_of(const tree& t) const {
        std::vector<ledger_file> out;
        std::error_code error;
        if (fs::is_regular_file(t.dir / "ASSETS.toml", error))
            out.push_back({t.dir / "ASSETS.toml", t.dir});
        std::vector<fs::path> listed;
        for (const auto& e : fs::directory_iterator(t.dir / "ledger", error))
            if (e.is_regular_file(error) && e.path().extension() == ".toml")
                listed.push_back(e.path());
        std::ranges::sort(listed);
        for (const auto& p : listed)
            out.push_back({p, t.dir});
        if (t.prefix.empty())
            for (const auto& l : options_.ledgers)
                out.push_back({l, t.dir});
        return out;
    }

    void change_ledgers() {
        std::vector<ledger_file> all;
        for (const auto& t : trees_)
            for (auto& l : ledgers_of(t))
                if (std::ranges::none_of(all, [&](const ledger_file& a) {
                        return a.file == l.file && a.base == l.base;
                    }))
                    all.push_back(std::move(l));
        // (A mod's files are in the pack's ledgers too, by their paths in the pack: the pack's
        // ledgers are read from the pack's folder, which holds the mod's.)
        std::map<fs::path, int> changed;
        std::map<fs::path, std::string> texts;
        for (const auto& l : all) {
            if (!texts.contains(l.file)) {
                const auto text = text_of(l.file);
                if (!text)
                    continue;
                texts[l.file] = *text;
            }
            for (const auto& [from, to] : moves_) {
                const auto old_path = inside(from, l.base);
                const auto new_path = inside(to, l.base);
                if (!old_path.empty() && !new_path.empty())
                    changed[l.file] += change_ledger_paths(texts[l.file], old_path, new_path);
            }
        }
        for (const auto& [file, count] : changed) {
            if (count == 0)
                continue;
            if (!write_text(file, texts[file])) {
                out_ << core::tr("folders.error_cannot_written", {file.generic_string()});
                ++remaining_;
                continue;
            }
            const auto shown = inside(file, dir_);
            out_ << (shown.empty() ? file.generic_string() : shown) << ": " << count
                 << (count == 1 ? " path" : " paths") << " changed\n";
        }
    }

    fs::path dir_;
    const folders_options& options_;
    std::ostream& out_;
    std::vector<tree> trees_;
    std::vector<finding> found_;
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> text_files_;
    std::map<std::string, bool> git_;
    /// The places files go to with --fix: the source's key and its words, by the place's key.
    std::map<std::string, std::pair<std::string, std::string>> claimed_;
    std::vector<std::pair<fs::path, fs::path>> moves_;
    int remaining_ = 0;
};

/// The words of a line that tells of `at`, without `at` itself.
std::string after_path(const std::string& words, const std::string& at) {
    if (words.starts_with(at + ": "))
        return words.substr(at.size() + 2);
    if (words.starts_with(at + " "))
        return words.substr(at.size() + 1);
    return words;
}

} // namespace

std::vector<folder_finding> judge_folders(const fs::path& dir) {
    std::vector<tree> trees{{dir, "", {}}};
    for (const auto& mod : bundled_mods(dir)) {
        trees.front().others.push_back(dir / path_of(mod));
        trees.push_back({dir / path_of(mod), mod + "/", {}});
    }
    std::vector<folder_finding> out;
    for (const auto& t : trees)
        for (const auto& path : json_files(t)) {
            if (!gp::judged_place(path))
                continue;
            const auto text = text_of(t.dir / path_of(path));
            if (!text)
                continue;
            const auto verdict = gp::judge_json_file(path, *text);
            if (verdict.found == rule::not_json || verdict.found == rule::right)
                continue;
            const std::string at = t.prefix + path;
            const bool scene = verdict.found == rule::misplaced &&
                               verdict.kinds.front()->name.starts_with("2d scene");
            std::string words;
            // (A file left in scenes/ itself is told what the launcher tells of it, unless it is
            // plainly a file of another kind, which is told where that kind goes.)
            if (gp::in_old_scenes_folder(path) && (scene || verdict.found != rule::misplaced))
                words = gp::old_scene_words(at, scene ? gp::scene_picture(*text) : std::string());
            else
                words = gp::verdict_words(at, verdict, scene ? gp::scene_picture(*text) : "");
            out.push_back({at, verdict.error, after_path(words, at)});
        }
    return out;
}

int find_folders(const fs::path& dir, const folders_options& options, std::ostream& out,
                 std::ostream& err) {
    std::error_code error;
    if (!fs::is_directory(dir, error)) {
        err << core::tr("folders.starspeed_pack_folders_not_folder", {dir.generic_string()});
        return 2;
    }
    for (const auto& l : options.ledgers)
        if (!fs::is_regular_file(l, error)) {
            err << core::tr("folders.starspeed_pack_folders_ledger_there", {l.generic_string()});
            return 2;
        }
    folder_run run(dir, options, out);
    return run.run();
}

} // namespace starspeed::tools::pack
