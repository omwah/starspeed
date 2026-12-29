#include "studio/core/strings.h"

#include "studio_words_en.h"

namespace starspeed::studio {

namespace {

/// The studio's English words are added to the program's before the first is asked for.
void with_english() {
    static const bool added = [] {
        core::add_built_in_words(studio_english);
        return true;
    }();
    static_cast<void>(added);
}

} // namespace

const std::string& tr(std::string_view key) {
    with_english();
    return core::tr(key);
}

std::string tr(std::string_view key, std::initializer_list<core::word_value> values) {
    with_english();
    return core::tr(key, values);
}

bool has_words(std::string_view key) {
    with_english();
    return core::has_words(key);
}

std::vector<std::string> load_language(const std::filesystem::path& program,
                                       const std::string& language) {
    const auto own = program / "studio-data" / "lang";
    return core::load_words({program / "lang", own, own / "commands"}, language);
}

} // namespace starspeed::studio
