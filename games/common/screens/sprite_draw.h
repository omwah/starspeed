#pragma once
// Drawing sprites (games/common/animation/sprite.h), and a talk's speaker that is a sprite: it
// plays its `talk` tag while a node's words are being said and its `idle` tag otherwise, its
// layers (a mouth) following it.

#include "games/common/animation/sprite.h"
#include "render/renderer.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// A scale of whole numbers: `num` units drawn for every `den` (1 to 1 by default).
struct sprite_scale {
    int num = 1, den = 1;
    /// `v` scaled, rounded down.
    int of(int v) const;
};

/// Draws frame `frame` of `sheet` with the frame's origin at (`x`, `y`) of `v`, flipped left to
/// right where `flipped` (about the origin), each colour put through `remap` where it is given
/// (`renderer::draw_sprite_remapped`). With a `scale`, (`x`, `y`) is in scaled units and the frame
/// is stretched nearest-neighbour from the place its top left corner scales to the place its
/// bottom right one does, so that frames side by side stay side by side. Returns what was drawn.
std::optional<render::rect>
draw_sprite_frame(render::renderer& r, const render::view& v, int x, int y,
                  const animation::sprite_sheet& sheet, int frame, bool flipped,
                  const std::array<render::color_index, 256>* remap = nullptr,
                  sprite_scale scale = {});

/// A talk's speaker that is a sprite, as it plays.
class sprite_speaker_view {
public:
    explicit sprite_speaker_view(std::shared_ptr<const animation::sprite_speaker> speaker);

    /// The speaker says words of `letters` letters: it plays its `talk` tag (from its start)
    /// for as long as the speaker's `talk_ticks` give, then its `idle` tag. Words they give no
    /// ticks (a `least` of 0 and no letters) are not talked: it plays `idle`.
    void speak(int letters);
    /// One tick of the game's clock.
    void step();
    bool talking() const { return talk_left_ > 0; }

    /// Draws the speaker on the scene whose top left corner is at (`x`, `y`) of `v`: the sprite's
    /// origin at the speaker's `at` of the scene, its layers over it; all of it at `scale`.
    void draw(render::renderer& r, const render::view& v, int x, int y,
              sprite_scale scale = {}) const;
    /// The size of the scene: the speaker's `space`, or else what its first frame reaches from the
    /// scene's corner (at least a unit each way).
    std::pair<int, int> space() const;

    const animation::sprite_player& body() const { return body_; }
    const animation::sprite_player& layer(std::size_t i) const { return layers_[i]; }
    const animation::sprite_speaker& speaker() const { return *speaker_; }

private:
    void show(const std::string& tag);
    std::shared_ptr<const animation::sprite_speaker> speaker_;
    animation::sprite_player body_;
    std::vector<animation::sprite_player> layers_;
    int talk_left_ = 0;
};

/// The number of letters of `words` a speaker says: those that are not spaces or line breaks.
int spoken_letters(std::string_view words);

} // namespace starspeed::games::screens
