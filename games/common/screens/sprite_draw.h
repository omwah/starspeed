#pragma once
// Drawing sprites (games/common/animation/sprite.h), and a talk's speaker that is a sprite: it
// plays its `talk` tag while a node's words are being said and its `idle` tag otherwise, its
// layers (a mouth) following it.

#include "games/common/animation/sprite.h"
#include "games/common/screens/live_speaker.h"
#include "games/common/screens/sprite_colour.h"
#include "render/renderer.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// A scale of whole numbers: `num` units drawn for every `den` (1 to 1 by default).
struct sprite_scale {
    int num = 1, den = 1;
    /// `v` scaled, rounded down.
    int of(int v) const;
};

/// Draws frame `frame` of `sheet` with the frame's origin at (`x`, `y`) of `v`, flipped left to
/// right where `flipped` (about the origin), its colours those `dye` makes of them where it is
/// given (`renderer::draw_sprite_remapped`; a frame in full colour by its dye mask, and unchanged
/// without one). With a `scale`, (`x`, `y`) is in scaled units and the frame is stretched
/// nearest-neighbour from the place its top left corner scales to the place its bottom right one
/// does, so that frames side by side stay side by side; a frame in full colour is scaled with
/// smooth edges. `kept` holds the pictures made of frames in full colour from one drawing to the
/// next (none: they are made each time). Returns what was drawn.
std::optional<render::rect> draw_sprite_frame(render::renderer& r, const render::view& v, int x,
                                              int y, const animation::sprite_sheet& sheet,
                                              int frame, bool flipped,
                                              const sprite_dye* dye = nullptr,
                                              sprite_scale scale = {},
                                              sprite_pictures* kept = nullptr);

/// Draws `picture`, one in full colour, with its corner at (`left`, `top`) of a scene, unscaled,
/// the scene's corner at (`x`, `y`) of `v`: as `draw_sprite_frame` draws a frame in full colour.
std::optional<render::rect> draw_full_picture(render::renderer& r, const render::view& v, int x,
                                              int y, int left, int top,
                                              const content::image& picture, sprite_scale scale,
                                              sprite_pictures& kept);

/// A sprite as it plays, with its layers (a mouth) following it: the body plays a tag, each layer
/// the tag the sprite's `tags` names for it there, or one of the same name, or its first frame,
/// still; a tag the body comes to by `next` is followed by its layers.
class sprite_figure {
public:
    explicit sprite_figure(std::shared_ptr<const animation::sprite_sheet> sheet);

    /// Plays the tag `tag` from its start, the layers following. False, and nothing changes,
    /// where the sprite has no such tag.
    bool show(std::string_view tag);
    /// Goes on in the tag `tag` where the body is, where both go through the same frames (a figure
    /// with layers does not). False, and nothing changes, where it cannot.
    bool go_on_as(std::string_view tag) {
        return layers_.empty() && body_.go_on_as(sheet_->tag_index(tag));
    }
    /// One tick of the game's clock.
    void step();
    /// Whether the last `step` ended the body's tag (it holds its last frame, or went on to its
    /// `next`).
    bool ended() const { return ended_; }

    /// Draws the figure with its origin at (`origin_x`, `origin_y`) of a scene whose top left
    /// corner is at (`x`, `y`) of `v`, all of it at `scale` and in `light` (none: in its own
    /// colours): the body, its layers over it.
    void draw(render::renderer& r, const render::view& v, int x, int y, int origin_x, int origin_y,
              sprite_scale scale = {}, const sprite_dye* dye = nullptr,
              const sprite_light* light = nullptr) const;
    /// The rectangle of the body's frame shown, its origin at (`origin_x`, `origin_y`) (none:
    /// no frame).
    std::optional<render::rect> bounds(int origin_x, int origin_y) const;
    /// Whether (`x`, `y`), from the origin, hits the body's frame shown, as the sprite's `hit`
    /// says.
    bool hits(int x, int y) const;
    /// Where the sprite's point `name` is on the body's frame shown, its origin at (`origin_x`,
    /// `origin_y`) (none: the frame has no such point).
    std::optional<std::pair<int, int>> point(std::string_view name, int origin_x,
                                             int origin_y) const;
    /// The tag the body plays (empty: none).
    std::string_view tag() const;

    const animation::sprite_player& body() const { return body_; }
    const animation::sprite_player& layer(std::size_t i) const { return layers_[i]; }
    std::size_t layer_count() const { return layers_.size(); }
    const animation::sprite_sheet& sheet() const { return *sheet_; }

private:
    void follow(const std::string& tag);
    std::shared_ptr<const animation::sprite_sheet> sheet_;
    animation::sprite_player body_;
    std::vector<animation::sprite_player> layers_;
    bool ended_ = false;
    mutable sprite_pictures kept_; ///< of its frames in full colour, as they were last drawn
};

/// A talk's speaker that is a sprite, or a 3D model in its place, as it plays.
class sprite_speaker_view {
public:
    explicit sprite_speaker_view(std::shared_ptr<const animation::sprite_speaker> speaker);

    /// The speaker says words of `letters` letters: it plays its `talk` tag (from its start)
    /// for as long as the speaker's `talk_ticks` give, then its `idle` tag. Words they give no
    /// ticks (a `least` of 0 and no letters) are not talked: it plays `idle`.
    void speak(int letters);
    /// The speaker says `words`, for as long as their letters take: a model's mouth moves with
    /// them.
    void speak(std::string_view words);
    /// A model's face comes to the expression `look` (empty: to the one it has of itself). False
    /// where the model has none of that name; a sprite has no face, and nothing is done.
    bool express(std::string_view look) { return !live_ || live_->express(look); }
    /// Whether it is a 3D model.
    bool live() const { return live_ != nullptr; }
    /// One tick of the game's clock.
    void step();
    bool talking() const { return talk_left_ > 0; }

    /// Draws the speaker on the scene whose top left corner is at (`x`, `y`) of `v`: the sprite's
    /// origin at the speaker's `at` of the scene, its layers over it; all of it at `scale`. A
    /// model is drawn on `stage` (none: on the speaker's own `space`, at `scale`).
    void draw(render::renderer& r, const render::view& v, int x, int y, sprite_scale scale = {},
              const speaker_stage* stage = nullptr) const;
    /// The size of the scene: the speaker's `space`, or else what its first frame reaches from the
    /// scene's corner (at least a unit each way).
    std::pair<int, int> space() const;

    const animation::sprite_player& body() const { return figure_.body(); }
    const animation::sprite_player& layer(std::size_t i) const { return figure_.layer(i); }
    const animation::sprite_speaker& speaker() const { return *speaker_; }

private:
    /// The tag `tag` begins. (A model that plays it already goes on in it.)
    void show(const std::string& tag);
    std::shared_ptr<const animation::sprite_speaker> speaker_;
    sprite_figure figure_;
    std::unique_ptr<live_speaker> live_;
    int talk_left_ = 0;
};

/// The number of letters of `words` a speaker says: those that are not spaces or line breaks.
int spoken_letters(std::string_view words);

} // namespace starspeed::games::screens
