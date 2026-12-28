#include "studio/core/project.h"

#include "core/sha256.h"
#include "core/utf8.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence.h"
#include "games/wide/room/room_set.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/supply/body_layout_json.h"
#include "games/wide/supply/place_encounter_json.h"
#include "studio/core/held_game.h"
#include "studio/core/hold_slots.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/made_files.h"
#include "studio/core/ownership.h"
#include "studio/core/pack_lists.h"
#include "studio/core/particles.h"
#include "studio/core/room_model.h"
#include "studio/core/script_syntax.h"
#include "studio/core/sounds.h"
#include "studio/core/star_map.h"
#include "studio/core/talk.h"
#include "studio/core/trade_page.h"
#include "studio/core/word_links.h"
#include "studio/core/word_places.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <random>
#include <set>
#include <span>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#endif

namespace starspeed::studio {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

/// The largest file the studio reads into a change: the game's own ceiling of a set file.
constexpr std::uintmax_t largest_file = games::scene3d::ceilings::file_bytes;

fs::path path_of(std::string_view text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::string utf8(const fs::path& path) {
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

std::string hash_of(std::string_view text) {
    return core::sha256_hex(
        std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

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

/// Writes `text` to `path` whole or not at all: into a file beside it, then put in its place.
core::result<void> write_whole(const fs::path& path, std::string_view text) {
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    // (A name nobody can have put a file or a link at beforehand, hidden from `files`.)
    std::random_device random;
    fs::path temporary = path.parent_path() / ".";
    temporary += path.filename();
    temporary += "." + std::to_string(random()) + std::to_string(random()) + ".studio-writing";
    std::FILE* const out = new_file(temporary);
    if (!out)
        return core::fail(core::errc::io, "The studio cannot write " + utf8(path) + ".");
    const bool wrote = std::fwrite(text.data(), 1, text.size(), out) == text.size();
    if (std::fclose(out) != 0 || !wrote) {
        fs::remove(temporary, error);
        return core::fail(core::errc::io, "The studio cannot write " + utf8(path) + ".");
    }
    // (The file keeps who may read and write it.)
    if (const auto was = fs::status(path, error); !error && fs::exists(was))
        fs::permissions(temporary, was.permissions(), error);
    fs::rename(temporary, path, error);
    if (error) {
        const std::string why = error.message();
        fs::remove(temporary, error);
        return core::fail(core::errc::io, "The studio cannot write " + utf8(path) +
                                              ". The system says: " + why + ".");
    }
    return {};
}

/// The set file's reader for `path`, if it is one the studio changes: nothing to say if `text`
/// is read, else why not.
std::optional<core::error> unreadable_set(const std::string& path, std::string_view text) {
    if (path.starts_with("rooms/")) {
        if (const auto read = games::room::read_set(text, path); !read)
            return read.error();
    } else if (const auto read = games::scene3d::read_set(text, path); !read) {
        return read.error();
    }
    // (And by the studio's own reader, which the change is made with.)
    if (const auto read = parse_json(text); !read)
        return core::error{read.error().code, path + ": " + read.error().message};
    return std::nullopt;
}

bool is_set_file(std::string_view path) {
    const auto in = [&](std::string_view folder) {
        return path.starts_with(folder) && path.ends_with(".json") &&
               path.find('/', folder.size()) == std::string_view::npos;
    };
    return in("scenes/3d/") || in("rooms/");
}

bool is_encounter_file(std::string_view path) {
    constexpr std::string_view folder = "encounters/";
    return path.starts_with(folder) && path.ends_with(".json") && path.size() > folder.size() + 5 &&
           path.find('/', folder.size()) == std::string_view::npos;
}

bool is_body_file(std::string_view path) {
    constexpr std::string_view folder = "bodies/";
    return path.starts_with(folder) && path.ends_with(".json") && path.size() > folder.size() + 5 &&
           path.find('/', folder.size()) == std::string_view::npos;
}

/// Whether a room's set file says a person has taken it over from what made it.
bool takes_over(std::string_view after) {
    const auto set = parse_json(after);
    return set && set->is_object() && set->contains("improved_from") && !set->contains("made_by");
}

/// Why the game would not read the text of one of the files that only their words are changed in
/// and that no other reader judges; nothing where it would.
std::optional<std::string> unreadable_words(const std::string& path, const std::string& text) {
    if (path == "menus.json") {
        if (const auto read = games::sequence::read_menus(text, path); !read)
            return read.error().message;
    } else if (path.starts_with("sequences/")) {
        if (const auto read = games::sequence::read_sequence(text, path); !read)
            return read.error().message;
    } else if (is_encounter_file(path)) {
        const auto name = path.substr(11, path.size() - 16);
        if (const auto read = games::supply::read_place_encounter(text, name, path); !read)
            return read.error().message;
    }
    return std::nullopt;
}

/// Whether the change is only of words for the player: of a file that a person wrote, or of the
/// copies that a tool of the pack's makes in a file of its own.
bool changes_words_alone(const file_change& change, const std::vector<maker>& makers) {
    if (!change.before || is_set_file(change.path))
        return false;
    if (is_encounter_file(change.path) &&
        owner_of_encounter(*change.before) == script_owner::studio)
        return false; // (its checksum changes too)
    return only_words_differ(change.path, *change.before, *change.after) ||
           std::ranges::any_of(makers, [&](const maker& one) {
               return only_copied_words_differ(one, change.path, *change.before, *change.after);
           });
}

/// Whether the studio may make `change` (see project.h).
core::result<void> judge(const file_change& change, const std::vector<maker>& makers,
                         const std::string& item_list) {
    const std::string& path = change.path;
    const auto refuse = [&](const std::string& why) {
        return core::fail(core::errc::invalid, "The studio did not change " + path + ", because " +
                                                   why + ". Nothing was written.");
    };
    if (!change.after)
        return refuse("the studio takes no file away");
    if (is_sun_picture(path)) {
        for (const auto& bytes : {change.before.value_or(*change.after), *change.after})
            if (!is_png(bytes))
                return refuse("it is not a PNG picture");
        return {};
    }
    if (!core::utf8_text(*change.after) || (change.before && !core::utf8_text(*change.before)))
        return refuse("it is not text the studio can read (UTF-8)");
    // (A pack whose script does not load does not load either. One that did not before the change
    // is no fault of it.)
    if (path.ends_with(".lua") && (!change.before || !script_fault(path, *change.before)))
        if (const auto why = script_fault(path, *change.after))
            return refuse("the game could not load it then (" + *why + ")");
    if (is_ledger(path)) {
        if (!change.before || !only_checksums_differ(*change.before, *change.after))
            return refuse("the studio changes only the checksums in it");
        return {};
    }
    if (!item_list.empty() && path == item_list) {
        if (!change.before || !only_ids_differ(*change.before, *change.after))
            return refuse("the studio changes only the lines of the items' ids in it");
        return {};
    }
    if (changes_words_alone(change, makers)) {
        if (const auto why = unreadable_words(path, *change.after))
            return refuse("the game would not read it (" + *why + ")");
        return {};
    }
    if (path == trade_page_file) {
        // (Whether the game reads it is judged with the rest of the change.)
        if (!change.before)
            return refuse("the studio makes no trading page");
        if (!only_items_differ(*change.before, *change.after))
            return refuse("the studio changes only what the trading page has for each item");
        return {};
    }
    if (path == engine_room_file) {
        if (!change.before)
            return refuse("the studio makes no engine room");
        if (!only_room_items_differ(*change.before, *change.after, true, true, true))
            return refuse("the studio changes only what the engine room has for the items in the "
                          "hold and for the parts without pictures, and what it says of empty "
                          "sockets");
        return {};
    }
    if (const auto fault = change.before
                               ? trade_source_fault(makers, path, *change.before, *change.after)
                               : std::nullopt) {
        if (!fault->empty())
            return refuse(*fault);
        return {};
    }
    if (is_set_file(path)) {
        if (change.before)
            if (const auto why = unreadable_set(path, *change.before))
                return refuse("the game cannot read it as it is, so the studio leaves it alone (" +
                              why->message + ")");
        if (const auto why = unreadable_set(path, *change.after))
            return refuse("the game would not read it (" + why->message + ")");
        return {};
    }
    if (is_data_file(path)) {
        // (Whether the game reads it is judged with the rest of the change.)
        // (What asks for lighting, what gives models their lamps, what particles there are, what
        // the sounds are and how the star map looks are the five it makes.)
        if (!change.before && path != lighting_file && path != looks_file &&
            path != particles_file && path != cues_file && path != star_map_file)
            return refuse("the studio makes no new data file");
        for (const auto& text : {change.before.value_or("{}"), *change.after})
            if (const auto read = parse_json(text); !read)
                return refuse("it cannot be read (" + read.error().message + ")");
        return {};
    }
    if (change.before && is_system_words_file(path, *change.before)) {
        // (The second copy of the systems' lines and of the items' names: only those change.)
        auto was = parse_json(*change.before), is = parse_json(*change.after);
        if (!was || !is || !is->is_object() || !is->contains("systems"))
            return refuse("it cannot be read");
        const auto& lines = is->at("systems");
        if (!lines.is_array() || lines.size() < was->at("systems").size() ||
            !std::ranges::all_of(lines, [](const auto& line) { return line.is_string(); }))
            return refuse("its list of the systems' lines must keep the texts it has");
        was->erase("systems");
        is->erase("systems");
        // (What its pages call each item, which part.rename changes: the words alone.)
        const json::json_pointer names("/names/items");
        if (was->contains(names) && is->contains(names)) {
            auto &old = was->at(names), &now = is->at(names);
            const auto alike = [](const json& a, const json& b) {
                return a.type() == b.type() && a.size() == b.size();
            };
            if (!alike(old, now))
                return refuse("its names of the items must stay a word for each");
            for (const auto& [id, word] : old.items())
                if (!now.is_object() || !now.contains(id) || !alike(word, now[id]))
                    return refuse("its names of the items must stay a word for each");
            old = now;
        }
        // (The trading page's lines of the items, where a tool reads them here.)
        for (const auto& one : makers) {
            if (!one.trade_page || path != one.trade_page->words_file)
                continue;
            json::json_pointer at;
            for (const auto& key : place_parts(one.trade_page->words_at))
                at /= key;
            if (!was->contains(at) || !is->contains(at))
                continue;
            const auto& now = is->at(at);
            if (!now.is_object() ||
                !std::ranges::all_of(now, [](const json& line) { return line.is_string(); }))
                return refuse("its lines for the trading page must be a text for each item");
            was->at(at) = now;
        }
        if (*was != *is)
            return refuse("the studio changes only the systems' lines, the items' names and the "
                          "trading page's lines in it");
        return {};
    }
    if (talk::is_talk_file(path)) {
        if (!change.before)
            return refuse("the studio makes no new conversation file");
        if (const auto why = talk::unreadable(path, *change.before))
            return refuse("the game cannot read it as it is, so the studio leaves it alone (" +
                          *why + ")");
        if (const auto why = talk::unreadable(path, *change.after))
            return refuse("the game would not read it (" + *why + ")");
        return {};
    }
    if (is_encounter_file(path)) {
        if (change.before && owner_of_encounter(*change.before) != script_owner::studio)
            return refuse("it was written or changed by hand, so the studio only reads it. The "
                          "command encounter.improve makes a copy that stands in for it, and "
                          "encounter.copy one that is a new encounter");
        if (owner_of_encounter(*change.after) != script_owner::studio)
            return refuse("an encounter the studio writes says so under the key _studio");
        const auto name = path.substr(11, path.size() - 16);
        if (const auto read = games::supply::read_place_encounter(*change.after, name, path); !read)
            return refuse("the game would not read it (" + read.error().message + ")");
        return {};
    }
    if (is_body_file(path)) {
        if (change.before && owner_of_encounter(*change.before) != script_owner::studio)
            return refuse("it was written or changed by hand, so the studio only reads it");
        if (owner_of_encounter(*change.after) != script_owner::studio)
            return refuse("a system's layout the studio writes says so under the key _studio");
        if (const auto read = games::supply::read_body_layout(*change.after, path); !read)
            return refuse("the game would not read it (" + read.error().message + ")");
        return {};
    }
    // (The kept copy of the version a room was taken over from, or an encounter copied from.)
    if ((path.starts_with("rooms/") || path.starts_with("encounters/")) &&
        path.ends_with(".json.base"))
        return {};
    if (path.ends_with(".lua")) {
        if (!change.before) {
            if (owner_of(*change.after) != script_owner::studio)
                return refuse("a script the studio makes says so in its first line");
            return {};
        }
        if (owner_of(*change.before) == script_owner::studio &&
            owner_of(*change.after) == script_owner::studio)
            return {};
        return refuse("it was written or changed by hand, so the studio only reads it");
    }
    return refuse("the studio writes set files (scenes/3d/, rooms/), conversations (dialog/, "
                  "words/), encounters (encounters/), system layouts (bodies/), "
                  "data files (such as prices.json, clusters/1.json, rules/ and content/) and "
                  "scripts only");
}

/// The undo history on disk: the changes done and taken back, their texts kept in files named by
/// their checksums.
struct stored_history {
    fs::path dir;
    std::vector<step> done, undone;

    core::result<void> load() {
        const auto text = read_text(dir / "history.json");
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            return {};
        const json doc = json::parse(**text, nullptr, false);
        const auto broken = [&]() {
            return core::fail(core::errc::bad_format,
                              "The studio cannot read the undo history in " +
                                  utf8(dir / "history.json") +
                                  ". Move that file away to go on; the pack itself is not "
                                  "changed.");
        };
        if (!doc.is_object())
            return broken();
        try {
            for (const auto& [name, list] :
                 {std::pair{"done", &done}, std::pair{"undone", &undone}})
                for (const auto& one : doc.at(name)) {
                    step s{one.at("command"), one.at("author"), {}};
                    for (const auto& file : one.at("files")) {
                        file_change change{file.at("path"), std::nullopt, std::nullopt};
                        for (const auto& [key, into] : {std::pair{"before", &change.before},
                                                        std::pair{"after", &change.after}}) {
                            if (file.at(key).is_null())
                                continue;
                            const auto blob =
                                read_text(dir / "blobs" / path_of(file.at(key).get<std::string>()));
                            if (!blob || !*blob)
                                return broken();
                            *into = **blob;
                        }
                        s.changes.push_back(std::move(change));
                    }
                    list->push_back(std::move(s));
                }
        } catch (const json::exception&) {
            return broken();
        }
        return {};
    }

    core::result<void> store() const {
        json doc = {{"done", json::array()}, {"undone", json::array()}};
        for (const auto& [name, list] : {std::pair{"done", &done}, std::pair{"undone", &undone}})
            for (const auto& s : *list) {
                json files = json::array();
                for (const auto& change : s.changes) {
                    json file = {{"path", change.path}, {"before", nullptr}, {"after", nullptr}};
                    for (const auto& [key, text] :
                         {std::pair{"before", &change.before}, std::pair{"after", &change.after}}) {
                        if (!*text)
                            continue;
                        const std::string hash = hash_of(**text);
                        std::error_code error;
                        if (!fs::exists(dir / "blobs" / hash, error))
                            if (auto ok = write_whole(dir / "blobs" / hash, **text); !ok)
                                return ok;
                        file[key] = hash;
                    }
                    files.push_back(std::move(file));
                }
                doc[name].push_back(
                    {{"command", s.command}, {"author", s.author}, {"files", std::move(files)}});
            }
        return write_whole(dir / "history.json",
                           doc.dump(1, ' ', false, json::error_handler_t::replace));
    }
};

/// Held while one program writes the pack and its history.
class lock {
public:
    static core::result<lock> take(const fs::path& state) {
        std::error_code error;
        fs::create_directories(state, error);
        const fs::path held = state / "lock";
        if (!fs::create_directory(held, error) || error)
            return core::fail(
                core::errc::io,
                "Another starspeed-studio is writing this pack, so nothing was written. "
                "Wait for it to finish. If none is running, remove the folder " +
                    utf8(held) + " and try again.");
        return lock(held);
    }
    lock(lock&& other) noexcept : held_(std::exchange(other.held_, {})) {}
    lock(const lock&) = delete;
    lock& operator=(const lock&) = delete;
    lock& operator=(lock&&) = delete;
    ~lock() {
        std::error_code ignored;
        if (!held_.empty())
            fs::remove(held_, ignored);
    }

private:
    explicit lock(fs::path held) : held_(std::move(held)) {}
    fs::path held_;
};

} // namespace

core::result<std::optional<std::string>> read_text(const fs::path& path) {
    std::error_code error;
    const auto status = fs::status(path, error);
    if (status.type() == fs::file_type::not_found)
        return std::optional<std::string>();
    if (error || status.type() != fs::file_type::regular)
        return core::fail(core::errc::io, "The studio cannot read " + utf8(path) +
                                              ", because it is not an ordinary file.");
    const auto size = fs::file_size(path, error);
    if (error)
        return core::fail(core::errc::io, "The studio cannot read " + utf8(path) +
                                              ". The system says: " + error.message() + ".");
    if (size > largest_file)
        return core::fail(core::errc::io, "The studio did not read " + utf8(path) +
                                              ", because it has " + std::to_string(size) +
                                              " bytes and the studio reads at most " +
                                              std::to_string(largest_file) + ".");
    std::ifstream in(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (!in || text.size() != size)
        return core::fail(core::errc::io, "The studio cannot read " + utf8(path) +
                                              ". Check that you may read the file.");
    return std::optional(std::move(text));
}

core::result<void> write_text(const fs::path& path, std::string_view text) {
    return write_whole(path, text);
}

fs::path default_state_dir() {
    // (On Windows the variables are read as wide text: `getenv` gives them in the ANSI code
    // page, which is not UTF-8.)
    const auto set = [](const char* name) -> std::optional<fs::path> {
#ifdef _WIN32
        const std::wstring wide(name, name + std::string_view(name).size());
        const wchar_t* const value = _wgetenv(wide.c_str());
#else
        const char* const value = std::getenv(name);
#endif
        if (!value || !*value)
            return std::nullopt;
        return fs::path(value);
    };
    if (auto own = set("STARSPEED_STUDIO_STATE"))
        return *own;
    fs::path base;
    if (auto xdg = set("XDG_STATE_HOME"))
        base = *xdg;
    else if (auto local = set("LOCALAPPDATA"))
        base = *local;
    else if (auto home = set("HOME"))
        base = *home / ".local" / "state";
    else
        base = fs::temp_directory_path();
    return base / "starspeed-studio";
}

core::result<project> project::open(const fs::path& dir, const fs::path& state_dir) {
    std::error_code error;
    const fs::path real = fs::canonical(dir, error);
    if (error || !fs::is_regular_file(real / "game.toml", error))
        return core::fail(core::errc::not_found,
                          utf8(dir) +
                              " is not a pack. Give the folder of a pack, which has a file named "
                              "game.toml in it.");
    project out;
    out.dir_ = real;
    out.state_ = fs::absolute(state_dir) / hash_of(utf8(real)).substr(0, 16);
    return out;
}

core::result<fs::path> project::place_of(const std::string& path) const {
    const auto refuse = [&]() {
        return core::fail(
            core::errc::invalid,
            "The studio cannot use '" + path +
                "', because it is not a file of the pack's own. The studio follows no "
                "links and does not go outside the pack's folder.");
    };
    if (path.empty() || path.front() == '/' || path.find('\\') != std::string::npos ||
        path.find(':') != std::string::npos || path.find('\0') != std::string::npos)
        return refuse();
    fs::path at = dir_;
    for (const auto& part : path_of(path)) {
        if (part == ".." || part == ".")
            return refuse();
        at /= part;
        // (Only plain files and folders: a link, or a Windows junction, is neither.)
        std::error_code error;
        const auto type = fs::symlink_status(at, error).type();
        if (type != fs::file_type::not_found && type != fs::file_type::regular &&
            type != fs::file_type::directory)
            return refuse();
    }
    // (And whatever the folders are, the file is in the pack.)
    std::error_code error;
    const auto inside = fs::weakly_canonical(at.parent_path(), error).lexically_relative(dir_);
    if (error || inside.empty() || *inside.begin() == "..")
        return refuse();
    return at;
}

core::result<std::optional<std::string>> project::read(const std::string& path) const {
    for (auto s = staged_.rbegin(); s != staged_.rend(); ++s)
        for (const auto& change : s->changes)
            if (change.path == path)
                return change.after;
    const auto at = place_of(path);
    if (!at)
        return std::unexpected(at.error());
    return read_text(*at);
}

std::vector<std::string> project::files() const {
    std::set<std::string> found;
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(
             dir_, fs::directory_options::skip_permission_denied, error);
         !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        const bool hidden = utf8(it->path().filename()).starts_with(".");
        std::error_code ignored;
        // (Links are not files of the pack's own: none is listed or gone into.)
        const auto type = it->symlink_status(ignored).type();
        if (type == fs::file_type::directory) {
            if (hidden)
                it.disable_recursion_pending();
        } else if (type != fs::file_type::regular) {
            it.disable_recursion_pending();
        } else if (!hidden) {
            found.insert(utf8(it->path().lexically_relative(dir_)));
        }
    }
    for (const auto& s : staged_)
        for (const auto& change : s.changes)
            found.insert(change.path);
    return {found.begin(), found.end()};
}

namespace {

/// Whether the change of a pack's data files and layouts leaves a game the program reads: the
/// game's own readers judge the pack as a whole, since the files name what is in each other.
core::result<void> judge_data(const project& pack, const step& change) {
    std::map<std::string, std::string> after;
    std::string named;
    for (const auto& file : change.changes)
        if ((is_data_file(file.path) || file.path.starts_with("layouts/")) && file.after) {
            after.emplace(file.path, *file.after);
            named += (named.empty() ? "" : ", ") + file.path;
        }
    if (after.empty())
        return {};
    const auto refuse = [&](const std::string& why) {
        return core::fail(core::errc::invalid, "The studio did not change " + named + ", because " +
                                                   why + ". Nothing was written.");
    };
    if (const auto read = read_held_game(pack, after); !read) {
        if (const auto before = read_held_game(pack); !before)
            return refuse("the game cannot read the pack as it is (" + before.error().message +
                          ")");
        return refuse("the game would not read it (" + read.error().message + ")");
    }
    return {};
}

} // namespace

core::result<void> project::spelled_so(const std::string& path) const {
    const auto all = files();
    const auto meant = vfs::normalise_path(path);
    for (const auto& other : all)
        if (other != path && vfs::normalise_path(other) == meant)
            return core::fail(
                core::errc::invalid,
                std::ranges::find(all, path) != all.end()
                    ? "The pack has both " + other + " and " + path +
                          ", which the game takes for one file. Keep one of them, named " + path +
                          ", and run the command again. Nothing was written."
                    : "The pack's file " + other + " must be named " + path +
                          ", with the same large and small letters, for the studio to use it. "
                          "Rename it, and run the command again. Nothing was written.");
    return {};
}

core::result<void> project::stage(step change, const texts_before& made_from) {
    for (auto& file : change.changes) {
        if (const auto at = place_of(file.path); !at)
            return std::unexpected(at.error());
        auto before = read(file.path);
        if (!before)
            return std::unexpected(before.error());
        if (const auto from = made_from.find(file.path);
            from != made_from.end() && *before != from->second)
            return core::fail(core::errc::invalid,
                              "The studio did not change " + file.path + ", because it was " +
                                  (from->second ? "changed" : "made") +
                                  " by something else while the command "
                                  "ran. Nothing was written. Run the command again.");
        // (Also where the file was read: a filesystem that takes large and small letters for one
        // reads another spelling's file.)
        if (file.after)
            if (auto ok = spelled_so(file.path); !ok)
                return ok;
        file.before = std::move(*before);
    }
    std::erase_if(change.changes, [](const file_change& f) { return f.before == f.after; });
    if (change.changes.empty())
        return {};
    const auto makers = makers_of(*this);
    if (!makers)
        return std::unexpected(makers.error());
    const auto item_list = item_list_of(*this);
    if (!item_list)
        return std::unexpected(item_list.error());
    for (const auto& file : change.changes) {
        if (auto ok = judge(file, *makers, *item_list); !ok)
            return ok;
        if (const auto why = written_by_a_tool(*makers, file.path, file.before.value_or(""),
                                               file.after.value_or("")))
            return core::fail(core::errc::invalid, "The studio did not change " + file.path +
                                                       ", because " + *why +
                                                       ". Nothing was written.");
        // (A room's set file that something else makes would be made again over the change.)
        if (file.before && file.path.starts_with("rooms/") && file.path.ends_with(".json"))
            if (const auto by = room_made_by(*this, file.path, *file.before);
                by && !(file.after && takes_over(*file.after)))
                return core::fail(core::errc::invalid,
                                  "The studio did not change " + file.path +
                                      ", because it is made by " + *by +
                                      ", which would write over the change. Change that and "
                                      "make the file again, take the file over with the command "
                                      "room.take_over, or copy the room with room.copy. Nothing "
                                      "was written.");
    }
    if (auto ok = judge_data(*this, change); !ok)
        return ok;
    staged_.push_back(std::move(change));
    taken_back_.clear();
    saved_undone_ = 0;
    return {};
}

core::result<std::vector<std::string>> project::save() {
    std::vector<std::string> written;
    if (staged_.empty())
        return written;
    const auto held = lock::take(state_);
    if (!held)
        return std::unexpected(held.error());
    stored_history history{state_, {}, {}};
    if (auto ok = history.load(); !ok)
        return std::unexpected(ok.error());

    // Each file once: what it held when first read, and what it is to hold.
    std::map<std::string, file_change> files;
    for (const auto& s : staged_)
        for (const auto& change : s.changes) {
            const auto [at, added] = files.emplace(change.path, change);
            if (!added)
                at->second.after = change.after;
        }
    // (All are looked at before any is written.)
    for (const auto& [path, change] : files) {
        const auto at = place_of(path);
        if (!at)
            return std::unexpected(at.error());
        const auto now = read_text(*at);
        if (!now)
            return std::unexpected(now.error());
        if (*now != change.before)
            return core::fail(core::errc::invalid,
                              "The studio wrote nothing, because " + path +
                                  " was changed by something else since the studio read it. "
                                  "Discard the changes held, then make them again.");
    }
    // (The history first: a change the history does not hold could not be taken back.)
    const auto done_before = history.done;
    const auto undone_before = history.undone;
    history.done.insert(history.done.end(), staged_.begin(), staged_.end());
    history.undone.clear();
    if (auto ok = history.store(); !ok)
        return std::unexpected(ok.error());
    for (const auto& [path, change] : files) {
        const auto ok = write_whole(dir_ / path_of(path), *change.after);
        if (!ok) {
            // (What was written is put back, and the history.)
            for (const auto& back : written) {
                const auto& was = files.at(back).before;
                std::error_code ignored;
                if (was)
                    static_cast<void>(write_whole(dir_ / path_of(back), *was));
                else
                    fs::remove(dir_ / path_of(back), ignored);
            }
            history.done = done_before;
            history.undone = undone_before;
            static_cast<void>(history.store());
            return std::unexpected(ok.error());
        }
        written.push_back(path);
    }
    staged_.clear();
    return written;
}

void project::discard() {
    staged_.clear();
    taken_back_.clear();
    saved_undone_ = 0;
}

namespace {

/// Makes the file at `at` hold `text`, or (none) takes it away: only a file the studio made goes.
core::result<void> put(const fs::path& at, const std::optional<std::string>& text) {
    if (text)
        return write_whole(at, *text);
    std::error_code error;
    fs::remove(at, error);
    if (error)
        return core::fail(core::errc::io, "The studio cannot remove " + utf8(at) + ".");
    return {};
}

/// Puts the files of `change` from what one side holds to what the other does: `back` takes the
/// change back. All of them, or (where one cannot be written) none.
core::result<void> apply(const fs::path& dir, const step& change, bool back) {
    for (const auto& file : change.changes) {
        const auto now = read_text(dir / path_of(file.path));
        if (!now)
            return std::unexpected(now.error());
        if (*now != (back ? file.after : file.before))
            return core::fail(core::errc::invalid,
                              std::string("The studio did not ") + (back ? "undo" : "redo") +
                                  " the change, because " + file.path +
                                  " was changed by something else since. Nothing was written.");
    }
    for (std::size_t i = 0; i < change.changes.size(); ++i) {
        const auto& file = change.changes[i];
        const auto ok = put(dir / path_of(file.path), back ? file.before : file.after);
        if (ok)
            continue;
        while (i-- > 0) {
            const auto& made = change.changes[i];
            static_cast<void>(put(dir / path_of(made.path), back ? made.after : made.before));
        }
        return ok;
    }
    return {};
}

} // namespace

core::result<step> project::undo() {
    if (!staged_.empty()) {
        taken_back_.push_back(std::move(staged_.back()));
        staged_.pop_back();
        return taken_back_.back();
    }
    const auto held = lock::take(state_);
    if (!held)
        return std::unexpected(held.error());
    stored_history history{state_, {}, {}};
    if (auto ok = history.load(); !ok)
        return std::unexpected(ok.error());
    if (history.done.empty())
        return core::fail(
            core::errc::not_found,
            "There is nothing to undo, because no saved change to this pack is left to take "
            "back.");
    const step last = history.done.back();
    for (const auto& file : last.changes)
        if (const auto at = place_of(file.path); !at)
            return std::unexpected(at.error());
    if (auto ok = apply(dir_, last, true); !ok)
        return std::unexpected(ok.error());
    history.done.pop_back();
    history.undone.push_back(last);
    if (auto ok = history.store(); !ok) {
        static_cast<void>(apply(dir_, last, false)); // (the history still says it is done)
        return std::unexpected(ok.error());
    }
    ++saved_undone_;
    return last;
}

core::result<step> project::redo() {
    // (The last taken back comes first: a saved change undone after the held ones were.)
    if (saved_undone_ == 0 && !taken_back_.empty()) {
        staged_.push_back(std::move(taken_back_.back()));
        taken_back_.pop_back();
        return staged_.back();
    }
    if (!staged_.empty())
        return core::fail(
            core::errc::not_found,
            "There is nothing to redo, because a new change is held. Save or discard it "
            "first.");
    const auto held = lock::take(state_);
    if (!held)
        return std::unexpected(held.error());
    stored_history history{state_, {}, {}};
    if (auto ok = history.load(); !ok)
        return std::unexpected(ok.error());
    if (history.undone.empty())
        return core::fail(
            core::errc::not_found,
            "There is nothing to redo, because no change has been undone since the last "
            "new one.");
    const step next = history.undone.back();
    for (const auto& file : next.changes)
        if (const auto at = place_of(file.path); !at)
            return std::unexpected(at.error());
    if (auto ok = apply(dir_, next, false); !ok)
        return std::unexpected(ok.error());
    history.undone.pop_back();
    history.done.push_back(next);
    if (auto ok = history.store(); !ok) {
        static_cast<void>(apply(dir_, next, true));
        return std::unexpected(ok.error());
    }
    if (saved_undone_ > 0)
        --saved_undone_;
    return next;
}

core::result<std::vector<step>> project::history() const {
    stored_history history{state_, {}, {}};
    if (auto ok = history.load(); !ok)
        return std::unexpected(ok.error());
    return std::move(history.done);
}

std::vector<std::string> project::earlier_texts(const std::string& path) const {
    auto steps = history().value_or(std::vector<step>{});
    steps.insert(steps.end(), staged_.begin(), staged_.end());
    std::vector<std::string> out;
    for (auto s = steps.rbegin(); s != steps.rend(); ++s)
        for (const auto& change : s->changes)
            if (change.path == path)
                for (const auto* const text : {&change.after, &change.before})
                    if (*text && (out.empty() || out.back() != **text))
                        out.push_back(**text);
    return out;
}

core::result<void> project::copy_to(const fs::path& to) const {
    // (Folders and plain files only: what a link leads to is not copied.)
    std::error_code error;
    fs::create_directories(to, error);
    for (auto it = fs::recursive_directory_iterator(dir_, error);
         !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        const auto type = it->symlink_status(error).type();
        const fs::path at = to / it->path().lexically_relative(dir_);
        if (type == fs::file_type::directory)
            fs::create_directory(at, error);
        else if (type == fs::file_type::regular)
            fs::copy_file(it->path(), at, error);
        else
            it.disable_recursion_pending();
        if (error)
            break;
    }
    if (error)
        return core::fail(
            core::errc::io,
            "The studio could not copy the pack to check or preview it. The system says: " +
                error.message() + ".");
    for (const auto& s : staged_)
        for (const auto& change : s.changes)
            if (change.after)
                if (auto ok = write_whole(to / path_of(change.path), *change.after); !ok)
                    return ok;
    return {};
}

} // namespace starspeed::studio
