#pragma once
// The pilot a new game of a pack may ask for: what the pack offers (`pilot.json`), what the player
// chose, and the game's text variables that hold the choice.

#include "content/content.h"
#include "games/common/world/text_variables.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// The text variables of the choice, kept with the game as any other: the suit's and the colour
/// scheme's ids and the name. A save without them is the first suit, its first colours and the
/// pack's first name.
inline constexpr std::string_view pilot_suit_variable = "pilot.suit";
inline constexpr std::string_view pilot_scheme_variable = "pilot.scheme";
inline constexpr std::string_view pilot_name_variable = "pilot.name";
/// What the words of a conversation write for the pilot's name.
inline constexpr std::string_view pilot_placeholder = "{pilot}";
/// The most letters a pack may allow a name, and the fewest.
inline constexpr int longest_pilot_name = 24;
inline constexpr int shortest_pilot_name_limit = 16;

/// A run of a suit picture's palette entries that a colour scheme repaints.
struct pilot_ramp {
    std::string id;
    int first = 0, count = 0;
};

struct pilot_scheme {
    std::string id, name;
    std::map<std::string, content::rgb> colours; ///< by ramp: the colour of its middle shade
};

struct pilot_suit {
    std::string id, name;
    std::shared_ptr<const content::image> picture; ///< a palette picture; entry 0 is clear
    std::vector<pilot_ramp> ramps;
    std::vector<pilot_scheme> schemes;
};

/// The words of the pilot screen.
struct pilot_words {
    std::string title, suit, colours, name, another, begin, back;
};

/// What a pack offers at a new game.
struct pilot_page {
    std::shared_ptr<const content::image> background; ///< none: a plain page
    pilot_words words;
    std::vector<pilot_suit> suits;
    std::vector<std::string> names; ///< the suggested names
    int name_length = shortest_pilot_name_limit;
};

struct pilot_choice {
    std::size_t suit = 0, scheme = 0;
    std::string name;
};

/// `name` with what cannot be shown (anything but printable ASCII, which every lettering has) left
/// out, and no longer than the longest name.
inline std::string shown_pilot_name(std::string_view name) {
    std::string out;
    for (const char c : name)
        if (c >= 0x20 && c < 0x7F && out.size() < static_cast<std::size_t>(longest_pilot_name))
            out += c;
    return out;
}

/// The name the variables hold; `otherwise` where they hold none that can be shown.
inline std::string pilot_name_held(const std::map<std::string, std::int64_t>& numbers,
                                   const text_map& texts, std::string_view otherwise) {
    const auto* const held = text_of(numbers, texts, std::string(pilot_name_variable));
    auto name = held ? shown_pilot_name(*held) : std::string();
    return name.empty() ? std::string(otherwise) : name;
}

/// Puts the choice into the game's variables.
inline void keep_pilot(const pilot_page& page, const pilot_choice& chosen,
                       std::map<std::string, std::int64_t>& numbers, text_map& texts) {
    if (chosen.suit >= page.suits.size())
        return;
    const auto& suit = page.suits[chosen.suit];
    (void)set_text(numbers, texts, std::string(pilot_suit_variable), suit.id);
    if (chosen.scheme < suit.schemes.size())
        (void)set_text(numbers, texts, std::string(pilot_scheme_variable),
                       suit.schemes[chosen.scheme].id);
    (void)set_text(numbers, texts, std::string(pilot_name_variable), chosen.name);
}

/// The suit's picture in the colours of `scheme`, in true colour with coverage. Each entry of a
/// ramp takes the scheme's colour as light or dark as that entry is beside the ramp's mean, so the
/// picture keeps its own shading.
content::image pilot_picture(const pilot_suit& suit, std::size_t scheme);

/// A palette picture in true colour with coverage (entry 0 clear only where `clear` is set).
content::image true_colour(const content::image& picture, bool clear);

} // namespace starspeed::games::screens
