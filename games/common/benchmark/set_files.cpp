#include "games/common/benchmark/set_files.h"

#include "core/sha256.h"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <system_error>

namespace starspeed::games::benchmark {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr const char* list_name = "SET.json";

std::string utf8_of(const fs::path& path) {
    const auto text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

std::string read_bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string hash_of(const std::string& text) {
    return core::sha256_hex(
        core::byte_view(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

json read_json_list(const fs::path& dir) {
    return json::parse(read_bytes(dir / list_name), nullptr, false);
}

} // namespace

std::map<std::string, std::string> file_hashes(const fs::path& dir) {
    std::map<std::string, std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator at(dir, ec), end; !ec && at != end; at.increment(ec)) {
        const auto name = utf8_of(at->path().filename());
        if (name.starts_with(".") || name == "__pycache__") {
            if (at->is_directory(ec))
                at.disable_recursion_pending();
            continue;
        }
        if (!at->is_symlink(ec) && at->is_regular_file(ec))
            out.emplace(utf8_of(at->path().lexically_relative(dir)),
                        hash_of(read_bytes(at->path())));
    }
    return out;
}

std::string hash_of_files(const std::map<std::string, std::string>& files) {
    std::string list;
    for (const auto& [name, hash] : files)
        list += name + '\n' + hash + '\n';
    return hash_of(list);
}

std::vector<std::string> differences_from_set_list(const fs::path& dir) {
    const json list = read_json_list(dir);
    if (!list.is_object() || !list.contains("files") || !list["files"].is_object())
        return {std::string(list_name) + " is missing or does not list the set's files"};
    auto there = file_hashes(dir);
    there.erase(list_name);
    std::vector<std::string> out;
    for (const auto& [name, hash] : list["files"].items()) {
        const auto found = there.find(name);
        if (found == there.end()) {
            out.push_back(name + " is missing");
            continue;
        }
        if (!hash.is_string() || hash.get<std::string>() != found->second)
            out.push_back(name + " has changed");
        there.erase(found);
    }
    for (const auto& [name, hash] : there)
        out.push_back(name + " is not listed");
    return out;
}

std::optional<set_list> read_set_list(const fs::path& dir) {
    const json list = read_json_list(dir);
    if (!list.is_object())
        return std::nullopt;
    set_list out;
    if (list.contains("set") && list["set"].is_string())
        out.set = list["set"].get<std::string>();
    if (list.contains("version") && list["version"].is_number_integer())
        out.version = list["version"].get<int>();
    out.frozen =
        list.contains("frozen") && list["frozen"].is_boolean() && list["frozen"].get<bool>();
    return out;
}

} // namespace starspeed::games::benchmark
