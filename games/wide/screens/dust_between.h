#pragma once
// How far the dust is seen shifted in a picture drawn between the ticks, so that it goes by as
// evenly as the eye: the specks were last moved (`flight::dust::advance`, by the combat screen's
// `move_dust_wide`) for the eye at `dust_at` (whole units), by what the eye moved, plus what the
// ship's speed glided them where its body did not move (`glided`, a frame's worth), the whole
// times `pace` per cent (the drive speeds the dust up). A picture between the ticks draws the eye
// at `eye` (whole units), `behind` 65536ths of a frame before the frame the specks were moved at
// (the render clock's reading against the newest frame; 0 for a camera stepped at every tick,
// which glides nothing). The specks are seen moved back by what the same rule moves them for the
// way from there to `dust_at`: the eye's move, and the glide of the part of a frame not yet gone,
// times the pace. Whole numbers only; for drawing alone.

#include <array>
#include <cstdint>

namespace starspeed::games::screens {

inline std::array<int, 3> dust_shift_between(const std::array<int, 3>& dust_at,
                                             const std::array<int, 3>& eye,
                                             const std::array<int, 3>& glided, std::int64_t behind,
                                             int pace) {
    std::array<int, 3> out{};
    for (std::size_t k = 0; k < 3; ++k) {
        const std::int64_t gone = std::int64_t{dust_at[k]} - eye[k] + glided[k] * behind / 65536;
        out[k] = static_cast<int>(gone * pace / 100);
    }
    return out;
}

} // namespace starspeed::games::screens
