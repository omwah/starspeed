#pragma once

#include <vector>

namespace starspeed::games::common {

/// Which random numbers pass: the bits of `mask` are looked at, and the number passes when what is left is one of
/// `accept`. A mask of 0 draws no number and passes.
struct draw_test {
    int mask = 0;
    std::vector<int> accept;
    /// Or, when above 0 (and `mask` is 0): the number passes `percent` times in a hundred (it is drawn, as a
    /// 15-bit number, modulo 100).
    int percent = 0;
};

/// Whether a species attacks when met, in one cluster.
struct attack_rule {
    enum class kind {
        always,
        never,
        chance,  ///< when `chance` passes
        standing ///< when a byte of the species' own record compares as asked, and then `chance` passes
    };
    /// How the record's byte, read as a signed one, is compared with `value`.
    enum class compare { at_least, above, equals, not_equals };

    kind what = kind::always;
    unsigned offset =
        1; ///< the record's byte (1 is the standing), or a declared field's place in its layout
    bool whole_values =
        false; ///< the field is read as the whole number it holds, not as a signed byte
    compare test = compare::at_least;
    int value = 0;
    draw_test chance; ///< drawn only after a test that passes
};

} // namespace starspeed::games::common
