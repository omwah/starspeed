#include "studio/window/strings.h"

#include "studio/core/project.h"
#include "studio_lang_en.h"

#include <map>
#include <nlohmann/json.hpp>

namespace starspeed::studio {

namespace {

using table = std::map<std::string, std::string, std::less<>>;

/// Lays the texts of the language file `text` over `into`; false if it is no object of texts.
bool lay_over(table& into, std::string_view text) {
    const auto read = nlohmann::json::parse(text, nullptr, false);
    if (!read.is_object())
        return false;
    for (const auto& [key, value] : read.items()) {
        if (!value.is_string())
            return false;
        into[key] = value.get<std::string>();
    }
    return true;
}

const table& english() {
    static const table all = [] {
        table out;
        lay_over(out, english_words);
        return out;
    }();
    return all;
}

table& words() {
    static table all = english();
    return all;
}

} // namespace

const std::string& tr(std::string_view key) {
    auto& all = words();
    auto found = all.find(key);
    if (found == all.end())
        found = all.emplace(std::string(key), std::string(key)).first;
    return found->second;
}

std::string tr(std::string_view key, std::initializer_list<std::string_view> values) {
    const std::string& form = tr(key);
    std::string out;
    for (std::size_t i = 0; i < form.size(); ++i) {
        if (form[i] == '{' && i + 2 < form.size() && form[i + 2] == '}' && form[i + 1] >= '0' &&
            static_cast<std::size_t>(form[i + 1] - '0') < values.size()) {
            out += values.begin()[form[i + 1] - '0'];
            i += 2;
        } else {
            out += form[i];
        }
    }
    return out;
}

bool has_words(std::string_view key) {
    return english().contains(key);
}

core::result<void> load_language(const std::filesystem::path& dir, const std::string& language) {
    for (const char c : language)
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && c != '-' && c != '_')
            return core::fail(core::errc::invalid, tr("error.language_name", {language}));
    table made = english();
    std::string last;
    bool missing = false;
    for (const std::string& name : {std::string("en"), language}) {
        if (name.empty() || name == last)
            continue;
        last = name;
        const auto file = dir / (name + ".json");
        const auto text = read_text(file);
        if (!text)
            return std::unexpected(text.error());
        if (!*text && name == language && name != "en")
            missing = true;
        if (*text && !lay_over(made, **text))
            return core::fail(core::errc::bad_format, tr("error.language_file", {name}));
    }
    words() = std::move(made);
    if (missing) {
        const auto folder = dir.u8string();
        return core::fail(
            core::errc::not_found,
            tr("error.language_missing", {language, std::string(folder.begin(), folder.end())}));
    }
    return {};
}

} // namespace starspeed::studio
