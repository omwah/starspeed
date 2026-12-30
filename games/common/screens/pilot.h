#pragma once
// The pilot a new game of a pack may ask for: what the pack offers (`pilot.json`), what the player
// chose, and the game's text variables that hold the choice.

#include "games/common/animation/sprite.h"
#include "games/common/screens/sprite_colour.h"
#include "games/common/world/text_variables.h"
#include "render/renderer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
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

/// What a colour scheme repaints of a costume: a run of its palette entries, or the cloth its dye
/// mask shows in the colour `mask`, with the colours it is drawn in, from its darkest. The ramps of
/// a suit are all of one kind.
struct pilot_ramp {
    std::string id;
    int first = 0, count = 0;
    std::optional<content::rgb> mask{};
    std::vector<content::rgb> drawn{};
};

struct pilot_scheme {
    std::string id, name;
    /// By ramp: the palette entry each entry of the run becomes, as many as the run is long.
    std::map<std::string, std::vector<std::uint8_t>> colours;
    /// By ramp that is a cloth: what each of the colours it is drawn in becomes.
    std::map<std::string, std::vector<content::rgb>> cloths{};
};

struct pilot_suit {
    std::string id, name;
    std::string costume; ///< a sprite of the pack: what the page shows and a room's actor wears
    std::shared_ptr<const animation::sprite_sheet> sheet; ///< that sprite, as read
    std::vector<pilot_ramp> ramps;
    std::vector<pilot_scheme> schemes;
};

/// The words of the pilot screen.
struct pilot_words {
    std::string title, suit, colours, name, another, begin, back;
    /// The title and the button of the page as it changes the looks alone (`r.pilot_looks`; empty:
    /// `title` and `begin`).
    std::string looks_title, looks_done;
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

/// The suit and colours the game's variables hold (the name is `pilot_name_held`'s): what is
/// absent or no longer offered is the first.
inline pilot_choice pilot_chosen(const pilot_page& page,
                                 const std::map<std::string, std::int64_t>& numbers,
                                 const text_map& texts) {
    const auto held = [&](std::string_view variable) -> std::string {
        const auto* const text = text_of(numbers, texts, std::string(variable));
        return text ? *text : std::string();
    };
    pilot_choice out;
    const auto suit = held(pilot_suit_variable);
    for (std::size_t i = 0; i < page.suits.size(); ++i)
        if (page.suits[i].id == suit)
            out.suit = i;
    if (out.suit < page.suits.size()) {
        const auto scheme = held(pilot_scheme_variable);
        const auto& schemes = page.suits[out.suit].schemes;
        for (std::size_t i = 0; i < schemes.size(); ++i)
            if (schemes[i].id == scheme)
                out.scheme = i;
    }
    return out;
}

/// Puts the suit and the colours of the choice into the game's variables, and leaves the name.
inline void keep_pilot_looks(const pilot_page& page, const pilot_choice& chosen,
                             std::map<std::string, std::int64_t>& numbers, text_map& texts) {
    if (chosen.suit >= page.suits.size())
        return;
    const auto& suit = page.suits[chosen.suit];
    (void)set_text(numbers, texts, std::string(pilot_suit_variable), suit.id);
    if (chosen.scheme < suit.schemes.size())
        (void)set_text(numbers, texts, std::string(pilot_scheme_variable),
                       suit.schemes[chosen.scheme].id);
}

/// Puts the choice into the game's variables.
inline void keep_pilot(const pilot_page& page, const pilot_choice& chosen,
                       std::map<std::string, std::int64_t>& numbers, text_map& texts) {
    if (chosen.suit >= page.suits.size())
        return;
    keep_pilot_looks(page, chosen, numbers, texts);
    (void)set_text(numbers, texts, std::string(pilot_name_variable), chosen.name);
}

/// The tag of a costume whose first frame the pilot page shows.
inline constexpr std::string_view pilot_standing_tag = "stand_s";

/// The table of 256 that puts a costume's entries in the colours of `scheme`: every entry is
/// itself but those of the ramps the scheme names.
std::array<render::color_index, 256> pilot_table(const pilot_suit& suit, std::size_t scheme);
/// That table with the suit's ramps, or its cloths, as sprites are drawn with it.
sprite_dye pilot_dye(const pilot_suit& suit, std::size_t scheme);

/// The suit's figure standing, in the colours of `scheme`, in true colour with coverage, cut to
/// what is drawn of it (entry 0 is clear). Empty where the sheet has no colours of its own.
content::image pilot_picture(const pilot_suit& suit, std::size_t scheme);

/// The rectangle of `picture`, in true colour, that holds its pixels at least half opaque: the
/// figure without its soft shadow (none: it has no such pixel).
std::optional<render::rect> solid_part(const content::image& picture);

/// `sheet` with the picture of one frame alone, the one the page shows (the standing tag's first):
/// the frames of a figure that walks are many, and a room reads the costume worn for itself.
std::shared_ptr<const animation::sprite_sheet> standing_only(const animation::sprite_sheet& sheet);

/// A palette picture in true colour with coverage (entry 0 clear only where `clear` is set).
content::image true_colour(const content::image& picture, bool clear);

} // namespace starspeed::games::screens
