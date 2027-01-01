#include "studio/core/pack_lists.h"

#include "core/sha256.h"
#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"
#include "studio/core/strings.h"
#include "studio/core/talk.h"

#include <algorithm>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <set>

namespace starspeed::studio {

namespace {

constexpr std::size_t checksum_size = 64;

struct span {
    std::size_t at = 0, size = 0;
};

/// The lines of `text`, each with its end.
std::vector<span> lines_in(std::string_view text) {
    std::vector<span> out;
    for (std::size_t at = 0; at < text.size();) {
        const auto end = text.find('\n', at);
        const auto next = end == std::string_view::npos ? text.size() : end + 1;
        out.push_back({at, next - at});
        at = next;
    }
    return out;
}

/// What the line `key = "value"` has between its quotes, as a place in `text`; none for another.
std::optional<span> value_of(std::string_view text, const span& line, std::string_view key) {
    const auto words = text.substr(line.at, line.size);
    const auto blank = [&](std::size_t from) {
        return std::min(words.find_first_not_of(" \t", from), words.size());
    };
    auto at = blank(0);
    if (!words.substr(at).starts_with(key))
        return std::nullopt;
    at = blank(at + key.size());
    if (at == words.size() || words[at] != '=')
        return std::nullopt;
    at = blank(at + 1);
    if (at == words.size() || words[at] != '"')
        return std::nullopt;
    const auto end = words.find('"', at + 1);
    if (end == std::string_view::npos)
        return std::nullopt;
    return span{line.at + at + 1, end - at - 1};
}

/// Where the checksum of `file` is.
std::optional<span> checksum_place(std::string_view text, std::string_view file) {
    bool entry = false;
    std::optional<span> found;
    bool named = false;
    for (const auto& line : lines_in(text)) {
        if (text.substr(line.at, line.size).starts_with("[")) {
            if (named && found)
                return found;
            entry = text.substr(line.at, line.size).starts_with("[[file]]");
            named = false;
            found.reset();
        }
        if (!entry)
            continue;
        if (const auto path = value_of(text, line, "path"))
            named = text.substr(path->at, path->size) == file;
        if (const auto sum = value_of(text, line, "sha256"); sum && sum->size == checksum_size)
            found = sum;
    }
    return named ? found : std::nullopt;
}

/// An entry of a ledger: its lines, from `[[file]]` to the last that is not blank.
struct file_entry {
    span lines;
    std::string path;
    bool made_by_command = false; ///< a command of a tool writes the file
};

std::vector<file_entry> entries_in(std::string_view text) {
    std::vector<file_entry> out;
    bool in = false;
    for (const auto& line : lines_in(text)) {
        const auto words = text.substr(line.at, line.size);
        if (words.starts_with("[")) {
            in = words.starts_with("[[file]]");
            if (in)
                out.push_back({line, {}, false});
            continue;
        }
        if (!in || words.find_first_not_of(" \t\r\n") == std::string_view::npos ||
            words.starts_with("#"))
            continue;
        auto& entry = out.back();
        entry.lines.size = line.at + line.size - entry.lines.at;
        if (const auto path = value_of(text, line, "path"))
            entry.path = std::string(text.substr(path->at, path->size));
        if (const auto command = value_of(text, line, "command"))
            entry.made_by_command = command->size > 0;
    }
    return out;
}

/// The folder of `path`, with its `/`, and its name without the folder and the ending.
std::string_view folder_of(std::string_view path) {
    return path.substr(0, path.rfind('/') + 1);
}
std::string stem_of(std::string_view path) {
    const auto name = path.substr(path.rfind('/') + 1);
    return std::string(name.substr(0, name.rfind('.')));
}

/// The id a line of the script lists: only a text in quotes, with a comma or none.
std::optional<std::string> id_of(std::string_view line) {
    const auto from = line.find_first_not_of(" \t");
    if (from == std::string_view::npos || line[from] != '"')
        return std::nullopt;
    const auto to = line.find('"', from + 1);
    if (to == std::string_view::npos || to == from + 1)
        return std::nullopt;
    const auto rest = line.substr(to + 1);
    if (rest.find_first_not_of(", \t\r\n") != std::string_view::npos ||
        std::ranges::count(rest, ',') > 1)
        return std::nullopt;
    return std::string(line.substr(from + 1, to - from - 1));
}

} // namespace

bool is_ledger(std::string_view path) {
    constexpr std::string_view folder = "ledger/";
    return path == "ASSETS.toml" || (path.starts_with(folder) && path.ends_with(".toml") &&
                                     path.find('/', folder.size()) == std::string_view::npos);
}

std::optional<std::string> checksum_in(std::string_view text, std::string_view file) {
    const auto at = checksum_place(text, file);
    return at ? std::optional(std::string(text.substr(at->at, at->size))) : std::nullopt;
}

std::string with_checksum(std::string text, std::string_view file, std::string_view checksum) {
    if (const auto at = checksum_place(text, file))
        text.replace(at->at, at->size, checksum);
    return text;
}

std::optional<std::string> with_new_file(std::string_view text, const std::string& file,
                                         std::string_view checksum) {
    const auto entries = entries_in(text);
    const file_entry* like = nullptr;
    for (const auto& one : entries) {
        if (one.made_by_command || folder_of(one.path) != folder_of(file) ||
            !checksum_place(text, one.path))
            continue;
        // (The list of the conversations is like its graphs only where there is no graph.)
        if (!like || stem_of(like->path) == "conversations")
            like = &one;
    }
    if (!like)
        return std::nullopt;
    std::string made(text.substr(like->lines.at, like->lines.size));
    if (!made.ends_with('\n'))
        made += '\n';
    made = with_checksum(std::move(made), like->path, checksum);
    for (auto at = made.find(like->path); at != std::string::npos;
         at = made.find(like->path, at + file.size()))
        made.replace(at, like->path.size(), file);
    // (A graph made from its words names them.)
    const std::string was = "/" + stem_of(like->path) + ".json", is = "/" + stem_of(file) + ".json";
    for (auto at = made.find(was); at != std::string::npos; at = made.find(was, at + is.size()))
        made.replace(at, was.size(), is);
    std::string out(text);
    for (const auto& one : entries)
        if (one.path > file && folder_of(one.path) == folder_of(file)) {
            // (Above the comments that stand over the next entry.)
            auto at = one.lines.at;
            while (at > 0) {
                const auto line = at < 2 ? std::string::npos : out.rfind('\n', at - 2);
                const auto from = line == std::string::npos ? 0 : line + 1;
                if (out[from] != '#')
                    break;
                at = from;
            }
            return out.insert(at, made + "\n");
        }
    // (After the last of its folder.)
    const file_entry* last = like;
    for (const auto& one : entries)
        if (folder_of(one.path) == folder_of(file))
            last = &one;
    const auto end = last->lines.at + last->lines.size;
    return out.insert(end, (out[end - 1] == '\n' ? "\n" : "\n\n") + made);
}

core::result<ledger_changes> ledgers_after(const project& pack,
                                           const std::vector<file_change>& changes) {
    const auto sum = [](const std::string& text) {
        return core::sha256_hex(
            core::byte_view(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
    };
    ledger_changes out;
    // (The new files of a conversation that no ledger lists yet.)
    std::set<std::string> unlisted;
    for (const auto& one : changes)
        if (!one.before && one.after && talk::is_talk_file(one.path))
            unlisted.insert(one.path);
    bool any_ledger = false;
    for (const auto& ledger : pack.files()) {
        if (!is_ledger(ledger) ||
            std::ranges::any_of(changes, [&](const auto& one) { return one.path == ledger; }))
            continue;
        const auto held = pack.read(ledger);
        if (!held)
            return std::unexpected(held.error());
        if (!*held)
            continue;
        std::string made = **held;
        std::vector<std::string> says;
        any_ledger = true;
        for (const auto& one : changes) {
            const auto listed = checksum_in(made, one.path);
            if (!listed && unlisted.contains(one.path)) {
                if (auto with = with_new_file(made, one.path, sum(*one.after))) {
                    made = std::move(*with);
                    unlisted.erase(one.path);
                    says.push_back(tr("pack_lists.new_file_listed", {one.path, ledger}));
                }
                continue;
            }
            if (listed)
                unlisted.erase(one.path);
            if (!listed || !one.after || one.before == one.after)
                continue;
            // (One that was not the file's before the change either is for a person to look at.)
            if (!one.before || *listed != sum(*one.before)) {
                out.says.push_back(
                    tr("data_edit.has_checksum_wrong_before_change", {ledger, one.path}));
                continue;
            }
            made = with_checksum(std::move(made), one.path, sum(*one.after));
            says.push_back(tr("data_edit.checksum_brought_up_date", {one.path, ledger}));
        }
        if (made == **held)
            continue;
        const auto makers = makers_of(pack);
        if (!makers)
            return std::unexpected(makers.error());
        if (written_by_a_tool(*makers, ledger, **held, made)) {
            out.says.push_back(tr("pack_lists.ledger_written_by_tool",
                                  {ledger, tool_that_writes(*makers, ledger, "")}));
            continue;
        }
        out.says.insert(out.says.end(), says.begin(), says.end());
        out.ledgers.push_back({ledger, **held, std::move(made)});
    }
    if (any_ledger)
        for (const auto& file : unlisted)
            out.says.push_back(tr("pack_lists.new_file_not_listed", {file}));
    return out;
}

bool only_entries_added(std::string_view before, std::string_view after) {
    std::set<std::string> had;
    for (const auto& one : entries_in(before))
        had.insert(one.path);
    std::string left(after);
    auto entries = entries_in(after);
    for (auto one = entries.rbegin(); one != entries.rend(); ++one)
        if (!had.contains(one->path))
            left.erase(one->lines.at, one->lines.size);
    // (The blank line that goes with each entry is of no account.)
    const auto lines = [](std::string_view text) {
        std::string out;
        for (const auto& line : lines_in(text))
            if (const auto words = text.substr(line.at, line.size);
                words.find_first_not_of(" \t\r\n") != std::string_view::npos)
                out += std::string(words.substr(0, words.find_last_not_of("\r\n") + 1)) + "\n";
        return out;
    };
    return only_checksums_differ(lines(before), lines(left));
}

bool only_checksums_differ(std::string_view before, std::string_view after) {
    const auto bare = [](std::string_view text) {
        std::string out(text);
        for (const auto& line : lines_in(text))
            if (const auto sum = value_of(text, line, "sha256"); sum && sum->size == checksum_size)
                std::fill_n(out.begin() + static_cast<std::ptrdiff_t>(sum->at), sum->size, '0');
        return out;
    };
    return bare(before) == bare(after);
}

core::result<std::string> item_list_of(const project& pack) {
    // (Whether the file is written as it must be is told by the list of tools.)
    if (const auto makers = makers_of(pack); !makers)
        return std::unexpected(makers.error());
    const auto text = pack.read(std::string(made_files_path));
    if (!text || !*text)
        return std::string();
    const auto named = json_at(**text, "item_list");
    return named && named->is_string() ? named->get<std::string>() : std::string();
}

std::vector<std::string> ids_listed(std::string_view text) {
    std::vector<std::string> out;
    for (const auto& line : lines_in(text))
        if (auto id = id_of(text.substr(line.at, line.size)))
            out.push_back(std::move(*id));
    return out;
}

std::string with_id(std::string_view text, const std::string& id) {
    std::string out(text);
    const auto lines = lines_in(text);
    for (auto line = lines.rbegin(); line != lines.rend(); ++line) {
        const auto words = text.substr(line->at, line->size);
        if (!id_of(words))
            continue;
        const auto quote = words.find('"'), end = words.find('"', quote + 1) + 1;
        const bool comma = words.find(',', end) != std::string_view::npos;
        // (The new line is as the one before it, whose text may need a comma after it now.)
        const std::string made =
            std::string(words.substr(0, quote)) + "\"" + id + "\"" + std::string(words.substr(end));
        out.insert(line->at + line->size, made);
        if (!comma)
            out.insert(line->at + end, ",");
        break;
    }
    return out;
}

std::string without_id(std::string_view text, const std::string& id) {
    std::string out;
    for (const auto& line : lines_in(text))
        if (const auto words = text.substr(line.at, line.size); id_of(words) != id)
            out += words;
    return out;
}

bool only_ids_differ(std::string_view before, std::string_view after) {
    const auto bare = [](std::string_view text) {
        std::string out;
        for (const auto& line : lines_in(text))
            if (const auto words = text.substr(line.at, line.size); !id_of(words))
                out += words;
        return out;
    };
    return bare(before) == bare(after);
}

} // namespace starspeed::studio
