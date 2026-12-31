#include "games/common/ui/colour_places.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>

namespace starspeed::games::ui {

namespace {
constexpr std::size_t toolkit_first = 240; ///< the first entry of the toolkit's own colours
}

std::bitset<256> entries_used(const content::image& picture) {
    std::array<bool, 256> found{};
    if (picture.format == content::pixel_format::indexed8)
        for (const auto pixel : picture.pixels)
            found[pixel] = true;
    std::bitset<256> used;
    for (std::size_t i = 0; i < found.size(); ++i)
        used.set(i, found[i]);
    return used;
}

colour_places::colour_places(const content::palette& shown, bool as_they_are)
    : palette_(shown), as_they_are_(as_they_are) {
    kept_.set(0);
    for (std::size_t i = toolkit_first; i < kept_.size(); ++i)
        kept_.set(i);
}

void colour_places::keep(int colour) {
    if (colour >= 0 && colour < 256)
        kept_.set(static_cast<std::size_t>(colour));
}

void colour_places::leave(int entry) {
    keep(entry);
    if (entry >= 0 && entry < 256)
        left_.set(static_cast<std::size_t>(entry));
}

int colour_places::entry(int colour) {
    if (!is_own_colour(colour) || as_they_are_)
        return colour;
    if (const auto at = found_.find(colour); at != found_.end())
        return at->second;
    const auto wanted = rgb_of_own(colour);
    const auto& there = palette_.colors;
    const auto put_at = [&](std::size_t at) {
        kept_.set(at);
        placed_.emplace_back(static_cast<int>(at), wanted);
        return found_[colour] = static_cast<int>(at);
    };
    for (std::size_t i = 1; i < there.size(); ++i)
        if (there[i] == wanted && !left_.test(i))
            return put_at(i);
    for (std::size_t i = toolkit_first; i-- > 1;)
        if (!kept_.test(i)) {
            palette_.colors[i] = wanted;
            return put_at(i);
        }
    left_out_.push_back(wanted);
    std::size_t best = 1;
    int least = std::numeric_limits<int>::max();
    for (std::size_t i = 1; i < there.size(); ++i) {
        const int r = there[i].r - wanted.r, g = there[i].g - wanted.g, b = there[i].b - wanted.b;
        if (const int off = r * r + g * g + b * b; off < least && !left_.test(i))
            least = off, best = i;
    }
    return found_[colour] = static_cast<int>(best);
}

std::optional<int> colour_places::entry_alone(int colour) {
    if (as_they_are_)
        return std::nullopt;
    for (std::size_t i = toolkit_first; i-- > 1;)
        if (!kept_.test(i)) {
            const auto wanted = rgb_of_own(colour);
            palette_.colors[i] = wanted;
            leave(static_cast<int>(i));
            placed_.emplace_back(static_cast<int>(i), wanted);
            return static_cast<int>(i);
        }
    return std::nullopt;
}

void colour_places::place(std::span<int* const> colours) {
    for (const int* const colour : colours)
        keep(*colour);
    // (Those the palette has first, so that no entry of theirs is given away.)
    for (const int* const colour : colours)
        if (is_own_colour(*colour) &&
            std::ranges::find(palette_.colors.begin() + 1, palette_.colors.end(),
                              rgb_of_own(*colour)) != palette_.colors.end())
            entry(*colour);
    for (int* const colour : colours)
        *colour = entry(*colour);
}

void colour_places::show(render::renderer& r) const {
    for (const auto& [entry, colour] : placed_)
        r.set_palette(entry, std::span<const content::rgb>(&colour, 1));
}

void colour_places::show_over(render::renderer& r) const {
    for (const auto& [entry, colour] : placed_)
        if (r.palette().colors[static_cast<std::size_t>(entry)] != colour)
            r.set_free_entry(entry, colour);
}

colour_places& kept_places::in(const content::palette& shown, const std::bitset<256>& used,
                               std::vector<int> colours, const std::bitset<256>& left) {
    std::ranges::sort(colours);
    const auto twice = std::ranges::unique(colours);
    colours.erase(twice.begin(), twice.end());
    if (!places_.empty() && shown.colors == shown_.colors && used == used_ && left == left_ &&
        colours == colours_)
        return places_.front();
    shown_ = shown, used_ = used, left_ = left, colours_ = std::move(colours);
    places_.clear();
    auto& made = places_.emplace_back(shown);
    made.keep(used);
    for (std::size_t i = 0; i < left.size(); ++i)
        if (left.test(i))
            made.leave(static_cast<int>(i));
    auto placed = colours_;
    std::vector<int*> each;
    for (int& colour : placed)
        each.push_back(&colour);
    made.place(each);
    return made;
}

void given_colours::take(std::span<int* const> of) {
    given_.clear();
    for (const int* const colour : of)
        given_.push_back(*colour);
    any_own_ = std::ranges::any_of(given_, is_own_colour);
}

void given_colours::put(std::span<int* const> of, colour_places& places) const {
    for (std::size_t i = 0; i < of.size() && i < given_.size(); ++i)
        *of[i] = places.entry(given_[i]);
}

int entry_among(int colour, const content::palette& shown, const std::bitset<256>& among) {
    if (is_own_colour(colour))
        for (std::size_t i = 1; i < among.size(); ++i)
            if (among.test(i) && shown.colors[i] == rgb_of_own(colour))
                return static_cast<int>(i);
    return colour;
}

} // namespace starspeed::games::ui
