#pragma once
// The words the programs show and print, by key. The English ones are built into the programs
// from files of words (lang/en.json, and the studio's in app/studio/lang/); the files a program
// finds beside itself are laid over them, so that words are changed with no new build.
// See docs/modding/words.md.

#include <filesystem>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::core {

/// One text of a file of words, as the build puts it into the program.
struct built_in_words {
    std::string_view key, text;
};

/// A value put into a text: words, or one character.
class word_value {
public:
    word_value(std::string_view words) : words_(words) {}
    word_value(const std::string& words) : words_(words) {}
    word_value(const char* words) : words_(words) {}
    word_value(char one) : one_(one), single_(true) {}
    std::string_view text() const { return single_ ? std::string_view(&one_, 1) : words_; }

private:
    std::string_view words_;
    char one_ = 0;
    bool single_ = false;
};

/// The words of `key` (the key itself, where there are none). What it returns stays valid until
/// the program ends, whatever files are read later.
const std::string& tr(std::string_view key);

/// The words of `key`, with `{0}`, `{1}` and on replaced by `values`. A mark with no value, and
/// any other brace, stays as it is written.
std::string tr(std::string_view key, std::initializer_list<word_value> values);

/// Whether the English words built in have `key`.
bool has_words(std::string_view key);

/// Adds English words to those built in (lang/en.json's are there from the start). `words` is
/// kept, not copied.
void add_built_in_words(std::span<const built_in_words> words);

/// Takes the words from here on from the built-in English with, of each of `folders`, `en.json`
/// and then `<language>.json` laid over it (`language` may be empty). A file that is not there is
/// passed over. One that cannot be used is left out whole, so that its words are the built-in
/// English. Returns what went wrong, a warning for each. Called as a program starts, before it has
/// other threads.
std::vector<std::string> load_words(const std::vector<std::filesystem::path>& folders,
                                    const std::string& language);

/// The language asked for: `asked` where it is not empty, else what STARSPEED_LANGUAGE names.
std::string language_asked(const std::string& asked);

} // namespace starspeed::core
