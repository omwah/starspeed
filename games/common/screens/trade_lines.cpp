#include "games/common/screens/trade_lines.h"

#include <algorithm>
#include <cctype>

namespace starspeed::games::screens {

std::string trade_heading_words(const std::string& family) {
    std::string out;
    for (const char ch : family)
        out += ch == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return out;
}

std::vector<trade_line> trade_lines(const trade::item_table& items,
                                    const std::function<bool(int)>& listed,
                                    const std::function<bool(int)>& first) {
    std::vector<trade_line> out;
    for (const auto& family : items.families()) {
        std::vector<int> held;
        for (const int item : items.in_family(family))
            if (listed(item))
                held.push_back(item);
        if (held.empty())
            continue;
        if (first)
            std::ranges::stable_partition(held, first);
        out.push_back({-1, trade_heading_words(family)});
        for (const int item : held)
            out.push_back({item, {}});
    }
    return out;
}

bool is_item_line(const std::vector<trade_line>& lines, std::size_t at) {
    return at < lines.size() && lines[at].item >= 0;
}

bool has_item_line(const std::vector<trade_line>& lines) {
    return std::ranges::any_of(lines, [](const trade_line& l) { return l.item >= 0; });
}

std::size_t next_item_line(const std::vector<trade_line>& lines, std::size_t at, int by) {
    for (std::size_t i = at;;) {
        if (by > 0 ? i + 1 >= lines.size() : i == 0)
            return at;
        i = by > 0 ? i + 1 : i - 1;
        if (lines[i].item >= 0)
            return i;
    }
}

void settle_line_cursor(const std::vector<trade_line>& lines, std::size_t& cursor) {
    if (lines.empty()) {
        cursor = 0;
        return;
    }
    cursor = std::min(cursor, lines.size() - 1);
    if (is_item_line(lines, cursor))
        return;
    for (std::size_t i = cursor; i < lines.size(); ++i)
        if (lines[i].item >= 0) {
            cursor = i;
            return;
        }
    for (std::size_t i = cursor; i-- > 0;)
        if (lines[i].item >= 0) {
            cursor = i;
            return;
        }
}

void keep_line_in_view(std::size_t& first, std::size_t cursor, int rows,
                       const std::vector<trade_line>& lines) {
    const auto shown = static_cast<std::size_t>(std::max(rows, 1));
    if (cursor < first)
        first = cursor;
    if (cursor >= first + shown)
        first = cursor + 1 - shown;
    if (shown >= 2 && first == cursor && cursor > 0 && !is_item_line(lines, cursor - 1))
        first = cursor - 1;
    first = std::min(first, lines.size() > shown ? lines.size() - shown : 0);
}

} // namespace starspeed::games::screens
