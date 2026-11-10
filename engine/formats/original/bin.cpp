#include "formats/original/bin.h"

namespace starspeed::formats {

std::string unwrap_text(std::string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\r' || c == '\n') {
            if (!out.empty() && out.back() == '-') {
                out.pop_back(); // a word hyphenated across the line break
            } else if (!out.empty() && out.back() != ' ') {
                out += ' ';
            }
            continue;
        }
        if (c == ' ' && !out.empty() && out.back() == ' ')
            continue;
        if (c == ' ' && out.empty())
            continue;
        out += c;
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

std::vector<text_run> find_text_runs(core::byte_view file, std::size_t min_length) {
    std::vector<text_run> runs;
    std::size_t start = 0;
    bool in_run = false;
    auto printable = [](std::uint8_t c) {
        return (c >= 0x20 && c < 0x7F) || c == '\n' || c == '\r';
    };
    auto close = [&](std::size_t end) {
        if (in_run && end - start >= min_length) {
            runs.push_back({start, std::string(file.begin() + static_cast<std::ptrdiff_t>(start),
                                               file.begin() + static_cast<std::ptrdiff_t>(end))});
        }
        in_run = false;
    };
    for (std::size_t i = 0; i < file.size(); ++i) {
        if (printable(file[i])) {
            if (!in_run) {
                in_run = true;
                start = i;
            }
        } else {
            close(i);
        }
    }
    close(file.size());
    return runs;
}

} // namespace starspeed::formats
