#include "core/words.h"

#include "core/json_fault.h"
#include "starspeed_words_en.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <unordered_map>
#include <utility>

namespace starspeed::core {

namespace {

struct hash {
    using is_transparent = void;
    std::size_t operator()(std::string_view key) const {
        return std::hash<std::string_view>{}(key);
    }
};
using table = std::unordered_map<std::string, std::string, hash, std::equal_to<>>;

struct all_words {
    table english;
    /// The files read, over the English. (The earlier ones are kept: what `tr` gave of them stays
    /// valid.)
    std::vector<std::unique_ptr<const table>> read;
    /// The keys asked for that have no words.
    table unknown;
    std::mutex adding;

    all_words() { add(starspeed_english); }
    void add(std::span<const built_in_words> words) {
        english.reserve(english.size() + words.size());
        for (const auto& one : words)
            english.emplace(one.key, one.text);
    }
};

all_words& words() {
    // (Never taken down: a thread, or what is taken down as the program ends, may still ask.)
    static auto& all = *new all_words;
    return all;
}

/// More than any file of words needs; a longer one is not read.
constexpr std::uintmax_t most_bytes = 16 << 20;

/// Lays the texts of `file` over `into`; says why, where it cannot be used.
std::optional<std::string> lay_over(table& into, const std::filesystem::path& file) {
    std::error_code error;
    if (const auto size = std::filesystem::file_size(file, error); !error && size > most_bytes)
        return tr("words.is_too_large");
    std::ifstream in(file, std::ios::binary);
    const std::string text(std::istreambuf_iterator<char>(in), {});
    const auto read = nlohmann::json::parse(text, nullptr, false);
    if (read.is_discarded())
        return tr("words.is_not_json", {json_fault_note(text)});
    if (!read.is_object())
        return tr("words.is_no_object");
    for (const auto& [key, value] : read.items())
        if (!value.is_string())
            return tr("words.is_no_text", {key});
    // (An empty text is as good as none: the studio's window cannot have a button of no words, and
    // a text that begins with a NUL is empty to it.)
    for (const auto& [key, value] : read.items())
        if (const auto& words = value.get_ref<const std::string&>();
            !words.empty() && !words.contains('\0'))
            into.insert_or_assign(key, words);
    return std::nullopt;
}

std::string utf8(const std::filesystem::path& path) {
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

} // namespace

const std::string& tr(std::string_view key) {
    auto& all = words();
    if (!all.read.empty())
        if (const auto found = all.read.back()->find(key); found != all.read.back()->end())
            return found->second;
    if (const auto found = all.english.find(key); found != all.english.end())
        return found->second;
    const std::lock_guard lock(all.adding);
    return all.unknown.try_emplace(std::string(key), key).first->second;
}

std::string tr(std::string_view key, std::initializer_list<word_value> values) {
    const std::string& form = tr(key);
    std::string out;
    out.reserve(form.size() + 32);
    for (std::size_t i = 0; i < form.size(); ++i) {
        std::size_t number = 0, at = i + 1;
        while (form[i] == '{' && at < form.size() && at < i + 3 && form[at] >= '0' &&
               form[at] <= '9')
            number = number * 10 + static_cast<std::size_t>(form[at++] - '0');
        if (at > i + 1 && at < form.size() && form[at] == '}' && number < values.size()) {
            out += values.begin()[number].text();
            i = at;
        } else {
            out += form[i];
        }
    }
    return out;
}

bool has_words(std::string_view key) {
    return words().english.contains(key);
}

void add_built_in_words(std::span<const built_in_words> more) {
    words().add(more);
}

std::vector<std::string> load_words(const std::vector<std::filesystem::path>& folders,
                                    const std::string& language) {
    auto& all = words();
    // (The warnings are in the built-in English: the files are what may be wrong.)
    all.read.push_back(std::make_unique<const table>());
    std::vector<std::string> wrong;
    std::string wanted = language;
    if (!std::ranges::all_of(language, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                   c == '-' || c == '_';
        })) {
        wrong.push_back(tr("words.language_name", {language}));
        wanted.clear();
    }
    auto made = std::make_unique<table>();
    bool found = false;
    for (const auto& folder : folders)
        for (const std::string& name : {std::string("en"), wanted == "en" ? "" : wanted}) {
            if (name.empty())
                continue;
            const auto file = folder / (name + ".json");
            std::error_code error;
            if (!std::filesystem::is_regular_file(file, error))
                continue;
            found = found || name == wanted;
            if (const auto why = lay_over(*made, file))
                wrong.push_back(tr("words.file_left_out", {utf8(file), *why}));
        }
    if (!wanted.empty() && wanted != "en" && !found) {
        std::string where;
        for (const auto& folder : folders)
            where += (where.empty() ? "" : ", ") + utf8(folder);
        wrong.push_back(tr("words.language_missing", {wanted, where}));
    }
    all.read.push_back(std::move(made));
    return wrong;
}

std::string language_asked(const std::string& asked) {
    const char* const named = std::getenv("STARSPEED_LANGUAGE");
    return !asked.empty() || !named ? asked : std::string(named);
}

} // namespace starspeed::core
