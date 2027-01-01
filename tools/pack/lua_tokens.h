#pragma once
// A Lua script taken apart into its names, texts and signs, for the checks that look for what a
// script writes out. It is gone through once from its first letter to its last, so that a script
// takes time by its length alone, whatever is in it. (Patterns of `std::regex` do not promise
// that: some take time by the square of the length, some go a call deeper for each letter.)

#include <cstddef>
#include <string_view>
#include <vector>

namespace starspeed::tools::pack {

struct lua_token {
    enum class kind {
        name,   ///< a name or a word of Lua's own (`function`)
        number, ///< digits, with the letters in and after them (`0x1f`; `1.5` is three tokens)
        text,   ///< what is between the quotes or long brackets, as it is written
        sign,   ///< any other single letter
    };
    kind is = kind::sign;
    std::string_view text; ///< (in the script given)
    int line = 1;          ///< where it begins, from 1
};

/// The tokens of `script` in order, without its comments. They show into `script`, which has to
/// stay. What is no Lua is taken apart all the same: a text without its end goes to the end of the
/// line, a long one to the end of the script.
std::vector<lua_token> lua_tokens(std::string_view script);

} // namespace starspeed::tools::pack
