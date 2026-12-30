#include "games/common/screens/chart_overlay.h"

#include "games/common/ui/colour_places.h"

#include <algorithm>
#include <array>
#include <charconv>

namespace starspeed::games::screens {

namespace {
/// The colour `number` is, from `low` (0, or -1 for none) up.
int colour_in(int number, int low) {
    if (number > ui::own_colour({255, 255, 255}))
        return 255;
    return ui::is_own_colour(number) ? number : std::clamp(number, low, 255);
}
} // namespace

// The text is four numbers with a space after each (the colour, the ring, the name's colour, and 1
// for a dimmed system), then the words.
std::string text_of_mark(const chart_mark& mark) {
    std::string out;
    for (const int number : {mark.colour, mark.ring, mark.name_colour, mark.dim ? 1 : 0})
        out += std::to_string(number) + " ";
    return out + mark.text;
}

chart_mark mark_of_text(std::string_view text) {
    std::array<int, 4> numbers{0, 0, -1, 0};
    for (int& number : numbers) {
        const auto end = std::min(text.find(' '), text.size());
        std::from_chars(text.data(), text.data() + end, number);
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    chart_mark mark;
    mark.colour = colour_in(numbers[0], 0);
    mark.ring = std::clamp(numbers[1], 0, most_mark_ring);
    mark.name_colour = colour_in(numbers[2], -1);
    mark.dim = numbers[3] != 0;
    // (A damaged saved game may hold any words.)
    for (const char c : text.substr(0, most_mark_text))
        if (c >= 0x20 && c < 0x7F)
            mark.text += c;
    return mark;
}

} // namespace starspeed::games::screens
