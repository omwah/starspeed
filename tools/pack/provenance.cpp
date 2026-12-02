// The provenance check: every file a pack ships is in a ledger with its hash, its licence and
// what made it.
#include "core/sha256.h"
#include "games/common/pack/pack_manifest.h"
#include "pack/pack_tool.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <toml++/toml.hpp>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;

namespace {

/// The largest ledger read, and the most files it may list.
constexpr std::uintmax_t largest_ledger = 8u * 1024u * 1024u;
constexpr std::size_t most_entries = 200000;

/// The text of a file, or nothing if it cannot be read (or is larger than `limit`).
bool read_file(const fs::path& path, std::uintmax_t limit, std::vector<std::uint8_t>& out) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > limit)
        return false;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

/// Whether `text` is 64 lower-case hexadecimal digits.
bool is_sha256(std::string_view text) {
    return text.size() == 64 && std::ranges::all_of(text, [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

/// What the ledger says of one file.
struct entry {
    std::string sha256, licence, generator;
};

/// The ledger, read: its allowed licences and its entries by path.
struct ledger {
    std::set<std::string> allowed;
    std::map<std::string, entry> files;
};

/// Reads the ledger's TOML, adding to `found` whatever is wrong with its form.
ledger read_ledger(const toml::table& table, const std::string& name, std::vector<problem>& found) {
    ledger out;
    const auto bad = [&](const std::string& place, const std::string& what) {
        found.push_back({name, place, what});
    };
    for (const auto& [key, value] : table)
        if (key != "ledger" && key != "file")
            bad(std::string(key.str()), "there is nothing called '" + std::string(key.str()) + "'");

    const auto* const header = table["ledger"].as_table();
    if (!header) {
        bad("[ledger]", "the ledger needs a [ledger] table with 'version' and 'allowed'");
    } else {
        for (const auto& [key, value] : *header)
            if (key != "version" && key != "allowed")
                bad("[ledger]", "there is nothing called '" + std::string(key.str()) + "'");
        const auto version = (*header)["version"].value<std::int64_t>();
        if (!version || *version != 1)
            bad("[ledger] version", "must be 1");
        const auto* const allowed = (*header)["allowed"].as_array();
        if (!allowed) {
            bad("[ledger] allowed", "must be a list of the licences the pack may ship, as text");
        } else {
            for (const auto& item : *allowed) {
                const auto text = item.value<std::string>();
                if (!text || text->empty())
                    bad("[ledger] allowed", "each licence must be some text");
                else
                    out.allowed.insert(*text);
            }
        }
    }

    const auto* const list = table["file"].as_array();
    if (!list) {
        if (table.contains("file"))
            bad("file", "'file' must be a list of [[file]] tables");
        return out;
    }
    if (list->size() > most_entries) {
        bad("file", "lists more than " + std::to_string(most_entries) + " files");
        return out;
    }
    std::size_t number = 0;
    for (const auto& item : *list) {
        ++number;
        const std::string where = "[[file]] " + std::to_string(number);
        const auto* const t = item.as_table();
        if (!t) {
            bad(where, "must be a table");
            continue;
        }
        for (const auto& [key, value] : *t)
            if (key != "path" && key != "sha256" && key != "licence" && key != "generator" &&
                key != "command" && key != "inputs" && key != "seed")
                bad(where, "there is nothing called '" + std::string(key.str()) + "'");
        const auto path = (*t)["path"].value<std::string>();
        if (!path || !games::pack::stays_in_pack(*path)) {
            bad(where + " path", "must be a path inside the pack (relative, no '..')");
            continue;
        }
        if (out.files.contains(*path)) {
            bad(where + " path", "'" + *path + "' is listed twice");
            continue;
        }
        entry e;
        e.sha256 = (*t)["sha256"].value_or(std::string());
        e.licence = (*t)["licence"].value_or(std::string());
        e.generator = (*t)["generator"].value_or(std::string());
        out.files.emplace(*path, std::move(e));
    }
    return out;
}

} // namespace

std::vector<problem> check_provenance(const fs::path& dir, const fs::path& ledger_file) {
    std::vector<problem> found;
    const std::string name = ledger_file.generic_string();
    std::vector<std::uint8_t> bytes;
    if (!read_file(ledger_file, largest_ledger, bytes)) {
        found.push_back({name, "(file)", "the ledger cannot be read"});
        return found;
    }
    toml::table table;
    try {
        table = toml::parse(
            std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    } catch (const toml::parse_error& e) {
        found.push_back(
            {name, "line " + std::to_string(e.source().begin.line), std::string(e.description())});
        return found;
    }
    const auto ledger = read_ledger(table, name, found);

    // (Every file the pack ships is looked for on the disk, the ledger itself apart.)
    std::error_code error;
    const auto ledger_real = fs::weakly_canonical(ledger_file, error);
    std::set<std::string> shipped;
    for (fs::recursive_directory_iterator
             it(dir, fs::directory_options::skip_permission_denied, error),
         end;
         !error && it != end; it.increment(error)) {
        if (!it->is_regular_file(error))
            continue;
        std::error_code same_error;
        if (fs::weakly_canonical(it->path(), same_error) == ledger_real)
            continue;
        shipped.insert(fs::relative(it->path(), dir, error).generic_string());
    }

    for (const auto& path : shipped)
        if (!ledger.files.contains(path))
            found.push_back({path, "(file)", "this file is not listed in the ledger"});
    for (const auto& [path, e] : ledger.files) {
        if (!shipped.contains(path)) {
            found.push_back({path, "(file)", "the ledger lists this file, and it is not there"});
            continue;
        }
        if (!is_sha256(e.sha256)) {
            found.push_back({path, "sha256", "must be 64 lower-case hexadecimal digits"});
        } else {
            std::vector<std::uint8_t> content;
            if (!read_file(dir / fs::path(path), ~std::uintmax_t{0}, content))
                found.push_back({path, "(file)", "the file cannot be read"});
            else if (const auto actual = core::sha256_hex(content); actual != e.sha256)
                found.push_back({path, "sha256",
                                 "the file's hash is " + actual + ", the ledger says " + e.sha256});
        }
        if (!ledger.allowed.contains(e.licence))
            found.push_back({path, "licence",
                             "'" + e.licence + "' is not one of the licences the ledger allows"});
        if (e.generator.empty())
            found.push_back({path, "generator", "says nothing of what made the file"});
    }
    return found;
}

} // namespace starspeed::tools::pack
