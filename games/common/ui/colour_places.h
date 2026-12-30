#pragma once
// A colour as a pack gives it, and the entry of a screen's palette it is drawn in. A pack may write
// a colour as the number of a palette entry, as red, green and blue, or by a name of its colours
// file. A layout holds each of them in the `int` it holds an entry in: an entry is its own number
// (-1 for none), a colour given as red, green and blue is a number above them all (`own_colour`;
// a name is read as the colour it stands for). What is drawn is drawn in entries, so a screen puts
// each such colour in an entry that nothing on it uses (`colour_places`) before it draws.

#include "content/content.h"
#include "render/renderer.h"

#include <bitset>
#include <initializer_list>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::ui {

/// The colours a pack gives names to (its colours file).
using colour_names = std::map<std::string, content::rgb, std::less<>>;

/// The colour `c` as a layout holds one that is no entry.
constexpr int own_colour(const content::rgb& c) {
    return 1 << 24 | c.r << 16 | c.g << 8 | c.b;
}
/// Whether a layout's colour is one of those, and no entry.
constexpr bool is_own_colour(int colour) {
    return colour >= 1 << 24;
}
/// Its red, green and blue.
constexpr content::rgb rgb_of_own(int colour) {
    return {static_cast<std::uint8_t>(colour >> 16 & 0xFF),
            static_cast<std::uint8_t>(colour >> 8 & 0xFF),
            static_cast<std::uint8_t>(colour & 0xFF)};
}

/// The entries a palette picture's pixels name (none of one in full colour).
std::bitset<256> entries_used(const content::image& picture);

/// Finds the entries a screen's colours are drawn in. The screen says which entries must stay as
/// they are (`keep`: those of its pictures, and every number it draws in), and then asks for each
/// colour. A colour the palette has already takes the entry it has there; another is put in the
/// last entry below 240 that is not kept; where none is left it is drawn in the nearest there is.
class colour_places {
public:
    /// `shown` is the palette of the screen as it is seen: with the toolkit's colours in 240 to
    /// 255, which stay, as does entry 0, which a picture leaves clear.
    explicit colour_places(const content::palette& shown);

    /// Keeps the entry `colour`; one that is no entry says nothing.
    void keep(int colour);
    void keep(const std::bitset<256>& entries) { kept_ |= entries; }
    /// Keeps `entry`, and draws no colour in it: what is there changes as the screen is shown.
    void leave(int entry);

    /// The entry `colour` is drawn in: a number is its own.
    int entry(int colour);
    /// The entry `colour` (one that is none) is put in by itself, though the palette has it
    /// already, for what changes the entry as the screen is shown; none where no entry is left.
    std::optional<int> entry_alone(int colour);
    /// Puts an entry in place of each of `colours` that is none, all their numbers kept first.
    void place(std::span<int* const> colours);

    /// The palette with the colours put in it.
    const content::palette& palette() const { return palette_; }
    /// The entries that are kept, with those the colours asked for are in.
    const std::bitset<256>& kept() const { return kept_; }
    /// The entries the colours asked for are drawn in, each with its colour.
    const std::vector<std::pair<int, content::rgb>>& placed() const { return placed_; }
    /// The colours no entry was left for.
    const std::vector<content::rgb>& left_out() const { return left_out_; }
    /// Puts the colours in the palette of `r`.
    void show(render::renderer& r) const;
    /// The same over a picture that is drawn already, where the entries kept are all it shows.
    void show_over(render::renderer& r) const;

private:
    content::palette palette_;
    std::bitset<256> kept_, left_;
    std::map<int, int> found_; ///< by the colour as asked for
    std::vector<std::pair<int, content::rgb>> placed_;
    std::vector<content::rgb> left_out_;
};

/// The places of a picture's colours, for what is drawn again and again: found anew only when what
/// they are found from is another.
class kept_places {
public:
    /// For a picture on `shown` that keeps `used` and draws in `colours` (numbers and others).
    colour_places& in(const content::palette& shown, const std::bitset<256>& used,
                      std::vector<int> colours);

private:
    content::palette shown_;
    std::bitset<256> used_;
    std::vector<int> colours_;
    std::vector<colour_places> places_; ///< (one, once there is one)
};

} // namespace starspeed::games::ui
