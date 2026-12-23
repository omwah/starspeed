#include "games/common/campaign/ending_text.h"

namespace starspeed::games::common {

std::vector<std::string> parse_ending_strings(const std::vector<std::uint8_t>& file) {
    auto word = [&](std::size_t at) { return static_cast<std::size_t>(file[at] | file[at + 1] << 8); };
    std::vector<std::string> out;
    if (file.size() < 4)
        return out;
    const std::size_t n = word(0), text = 2 + 2 * n + 2;
    if (text > file.size())
        return out;
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t at = text + word(2 + 2 * i);
        std::string s;
        while (at < file.size() && file[at] != 0)
            s.push_back(static_cast<char>(file[at++]));
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<std::string> split_strings(const std::vector<std::uint8_t>& bytes) {
    std::vector<std::string> out;
    std::string s;
    for (const auto b : bytes) {
        if (b == 0) {
            out.push_back(std::move(s));
            s.clear();
        } else {
            s.push_back(static_cast<char>(b));
        }
    }
    return out;
}

} // namespace starspeed::games::common
