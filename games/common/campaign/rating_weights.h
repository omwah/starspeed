#pragma once

namespace starspeed::games::common {

/// A species' weights in the rating of an expedition, in one cluster.
struct rating_weights {
    int destroyed = 0;
    int treaty = 0;
};

} // namespace starspeed::games::common
