#pragma once
// A picture in full colour held small, and had back as it was to the bit: a figure has hundreds of
// frames of which one is shown, and four bytes a pixel for all of them is most of a room's memory.

#include "content/content.h"

#include <cstdint>
#include <vector>

namespace starspeed::games::animation {

/// A picture, packed: pixels alike in a row are one, one that was seen a little before is named by
/// its place, and one near the pixel before it is told by the difference (as the QOI format does).
/// A drawn figure takes about a third of its pixels' room, and is unpacked in a fraction of a
/// millisecond.
class packed_picture {
public:
    packed_picture() = default;
    /// `picture`, in full colour, or the indices of one of at most 256 colours.
    explicit packed_picture(const content::image& picture);

    /// The picture's pixels again.
    std::vector<std::uint8_t> pixels() const;
    content::pixel_format format() const {
        return full_ ? content::pixel_format::rgba8 : content::pixel_format::indexed8;
    }
    int width() const { return width_; }
    int height() const { return height_; }
    std::size_t bytes() const { return packed_.size(); }

private:
    int width_ = 0, height_ = 0;
    bool full_ = true;
    std::vector<std::uint8_t> packed_;
};

} // namespace starspeed::games::animation
