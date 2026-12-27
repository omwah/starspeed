#pragma once
// What a game's `content/lighting.json` says: that its 3D pictures are to be lit, and how strongly
// (see `games/wide/supply/lighting_json.h`). No painter draws by it yet.

namespace starspeed::games::supply {

/// The strengths of a game's lighting, each in per cent from 0 to 200, where 100 is the usual look.
struct pack_lighting {
    int sun = 100;         ///< the light of the sun
    int shade = 100;       ///< how dark it is where the sun does not reach
    int lamps = 100;       ///< the light of lamps
    int shine = 100;       ///< how much smooth surfaces catch the light
    int particles = 100;   ///< how many particles there are
    int shadow_edge = 100; ///< how soft the edges of shadows are
};

} // namespace starspeed::games::supply
