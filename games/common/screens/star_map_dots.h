#pragma once
// The pictures a star map draws its systems with: a shaded ball, a ring, a square and a star in a
// colour, and a game's own small picture of a sun, cut round or left square. Each is made once, as
// an RGBA picture larger than it is shown.

#include "content/content.h"
#include "games/common/supply/cockpit_content.h"
#include "games/common/supply/star_map_look.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::screens::star_map {

/// A colour for a system called `key` that nothing gives one: one of a fixed list, always the same.
content::rgb colour_picked_for(std::string_view key);

/// The colours of the systems' suns, palette entries by the system's name in lower case: those of
/// their dots on the radar, of the fight's sky where it has the sun, else of the places' models. A
/// system whose sun has none is not in it.
std::map<std::string, int, std::less<>> sun_colours_of(const supply::cockpit_content& cockpit);

/// The colour a system has on the map where the look file sets none, and what gives it.
struct automatic_colour {
    enum class source { sun, holder, name };
    content::rgb colour;
    source from = source::name;
};
/// That of the system the game's files call `key`, held by the species `holder` (0: nobody): its
/// sun's (`suns`, see `sun_colours_of`), else its holder's, or with `holder_first` the other way
/// round. A holder the game gives no entry in `holders` has a colour picked by its number, and a
/// system with neither one picked by its name. The entries are those of `colours`.
automatic_colour automatic_colour_of(std::string_view key, std::size_t holder, bool holder_first,
                                     const std::map<std::string, int, std::less<>>& suns,
                                     const std::vector<std::uint8_t>& holders,
                                     const content::palette& colours);

/// `colour` as a place that has gone dark is drawn: dull and dark.
content::rgb dimmed(const content::rgb& colour);
/// An RGBA picture with each of its colours dimmed.
content::image dimmed(content::image picture);

/// The picture of a dot of the shape `form` in `colour` (a flat dot for `dot` and `picture`).
content::image dot_picture(supply::star_map_look::shape form, const content::rgb& colour);

/// A game's picture made ready: an RGBA picture at most 192 pixels wide and high (a palette
/// picture in its own palette, or in `colours`, its entry 0 clear), cut to a circle where `round`,
/// with an edge in `edge` if given. A picture that is not whole gives an empty one.
content::image framed_picture(const content::image& picture, const content::palette& colours,
                              bool round, const std::optional<content::rgb>& edge);

/// The pictures of a game's dots, each made once for all the systems that look alike and kept for
/// as long as the game is played, so that the map opens at once the next time.
class dot_store {
public:
    /// What a picture is made of: a shape in a colour, or a game's picture and how it is framed.
    struct recipe {
        supply::star_map_look::shape form = supply::star_map_look::shape::ball;
        content::rgb colour;
        std::string picture;
        bool round = false;
        std::optional<content::rgb> edge;
        friend bool operator==(const recipe&, const recipe&) = default;
    };
    class dot {
    public:
        explicit dot(content::image shown)
            : shown_(std::make_shared<const content::image>(std::move(shown))) {}
        const std::shared_ptr<const content::image>& shown() const { return shown_; }
        /// The same dimmed, made when it is first asked for.
        const std::shared_ptr<const content::image>& dim();

    private:
        std::shared_ptr<const content::image> shown_, dim_;
    };
    using picture_source = std::function<std::shared_ptr<const content::image>(const std::string&)>;
    /// The dot of a recipe (null: it wants a picture that is not there or is not whole). `colours`
    /// is the palette of a palette picture that has none; the dots are made anew when it changes.
    std::shared_ptr<dot> of(const recipe& wanted, const content::palette& colours,
                            const picture_source& picture_of);

private:
    std::vector<std::pair<recipe, std::shared_ptr<dot>>> made_;
    content::palette colours_;
};

} // namespace starspeed::games::screens::star_map
