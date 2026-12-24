#pragma once
// What a scene does, as the playlist shows it: the lines of `scene.log` put into tracks. The
// lines say what was called and when; how long a thing lasts is taken from the line where it says
// so, else from the call that ends it.

#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::studio {

/// The kind of a track, which gives its colour.
enum class track_kind { camera, body, sound, effect, words, screen };

struct timeline_item {
    std::int64_t tick = 0;
    std::int64_t end = 0; ///< the tick it is over (`tick`: a moment)
    std::string label;    ///< a short name of it
    std::string call;     ///< the call as the log has it
};

struct timeline_track {
    track_kind kind = track_kind::body;
    std::string name; ///< a body's id, else what the kind is called
    std::vector<timeline_item> items;
};

struct scene_timeline {
    std::int64_t length = 0; ///< the ticks the scene lasts
    bool ends = false;       ///< whether it ended, or was still playing when the game was stopped
    std::vector<timeline_track> tracks;
};

/// The tracks of the lines `scene3d NAME: tick N: <call>`.
scene_timeline read_timeline(const std::vector<std::string>& lines);

} // namespace starspeed::studio
