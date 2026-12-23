#pragma once
/// A rotation in real numbers, for the painters of meshes. The original games turn their models
/// and their camera by Q15 matrices (`mat3`); a game of files keeps its attitudes in 32 bits and
/// gives its painters of meshes the same rotations unrounded, so that a large model far off is
/// placed and turned as finely as its attitude says.

#include <array>
#include <cstddef>

namespace starspeed::games::space3d {

/// A 3x3 rotation matrix in real numbers (1.0 is 1), row by row, laid out as a `mat3` is: where a
/// `mat3` holds `32768 * x`, this holds `x`.
using real_mat3 = std::array<std::array<double, 3>, 3>;

inline real_mat3 transpose(const real_mat3& m) {
    real_mat3 out{};
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            out[c][r] = m[r][c];
    return out;
}

} // namespace starspeed::games::space3d
