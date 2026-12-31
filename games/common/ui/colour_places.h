#pragma once
// A colour as a pack gives it, and the entry of a screen's palette it is drawn in. A pack may write
// a colour as the number of a palette entry, as red, green and blue, or by a name of its colours
// file. A layout holds each of them in the `int` it holds an entry in: an entry is its own number
// (-1 for none), a colour given as red, green and blue is a number above them all (`own_colour`;
// a name is read as the colour it stands for). A display in full colour draws each such colour as
// it is (`render::ink`), however many a screen has. One of 256 colours draws in entries, so there a
// screen puts each in an entry that nothing on it uses (`colour_places`) before it draws.

#include "content/content.h"
#include "render/renderer.h"

#include <bitset>
#include <functional>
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
    return render::ink(c).number();
}
/// Whether a layout's colour is one of those, and no entry.
constexpr bool is_own_colour(int colour) {
    return render::ink::is_own_number(colour);
}
/// Its red, green and blue.
constexpr content::rgb rgb_of_own(int colour) {
    return render::ink(colour).own();
}
/// What a layout's colour looks like in `shown`: an entry's, or its own.
constexpr content::rgb rgb_in(const content::palette& shown, int colour) {
    return render::ink(colour).seen_in(shown);
}

/// The entries a palette picture's pixels name (none of one in full colour).
std::bitset<256> entries_used(const content::image& picture);

/// What the colours of a record that are no palette entries are read with.
struct own_colours {
    const colour_names* names = nullptr; ///< the names the pack gives (null: any is taken)
    /// The entry a colour (`own_colour`) is drawn in.
    std::function<int(int)> entry;
};

/// Finds the entries a screen's colours are drawn in. The screen says which entries must stay as
/// they are (`keep`: those of its pictures, and every number it draws in), and then asks for each
/// colour. A colour the palette has already takes the entry it has there; another is put in the
/// last entry below 240 that is not kept; where none is left it is drawn in the nearest there is.
class colour_places {
public:
    /// `shown` is the palette of the screen as it is seen: with the toolkit's colours in 240 to
    /// 255, which stay, as does entry 0, which a picture leaves clear.
    /// With `as_they_are` (a display in full colour) no colour is put anywhere: `entry` gives each
    /// back as it was asked for, to be drawn as it is.
    explicit colour_places(const content::palette& shown, bool as_they_are = false);

    /// Keeps the entry `colour`; one that is no entry says nothing.
    void keep(int colour);
    void keep(const std::bitset<256>& entries) { kept_ |= entries; }
    /// Keeps `entry`, and draws no colour in it: what is there changes as the screen is shown.
    void leave(int entry);

    /// The entry `colour` is drawn in: a number is its own.
    int entry(int colour);
    /// The entry `colour` (one that is none) is put in by itself, though the palette has it
    /// already, for what changes the entry as the screen is shown; none where no entry is left (or
    /// colours are drawn as they are).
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
    bool as_they_are_ = false;
    std::bitset<256> kept_, left_;
    std::map<int, int> found_; ///< by the colour as asked for
    std::vector<std::pair<int, content::rgb>> placed_;
    std::vector<content::rgb> left_out_;
};

/// The places of a picture's colours, for what is drawn again and again: found anew only when what
/// they are found from is another.
class kept_places {
public:
    /// For a picture on `shown` that keeps `used` and draws in `colours` (numbers and others); the
    /// entries `left` change as it is shown (`colour_places::leave`).
    colour_places& in(const content::palette& shown, const std::bitset<256>& used,
                      std::vector<int> colours, const std::bitset<256>& left = {});

private:
    content::palette shown_;
    std::bitset<256> used_, left_;
    std::vector<int> colours_;
    std::vector<colour_places> places_; ///< (one, once there is one)
};

/// The colours of a layout as they were given, for a screen that puts the entries they are drawn in
/// in their place in its own copy of the layout, each time it draws. `of` is every colour of that
/// layout, always in the same order.
class given_colours {
public:
    /// Takes the colours as they stand.
    void take(std::span<int* const> of);
    /// Whether one of them is no entry (if none is, there is nothing to put).
    bool any_own() const { return any_own_; }
    const std::vector<int>& all() const { return given_; }
    /// Puts the entries `places` has for them in their place.
    void put(std::span<int* const> of, colour_places& places) const;

private:
    std::vector<int> given_;
    bool any_own_ = false;
};

/// `colour`, or where it is no entry the first of the entries `among` that has that very colour in
/// `shown`, if one has: for a colour that is looked for in a picture drawn in those entries.
int entry_among(int colour, const content::palette& shown, const std::bitset<256>& among);

} // namespace starspeed::games::ui
