#pragma once
/// What of a 3D model can be moved: its clips and its named parts, read without its meshes and
/// pictures. For looks alone: no rule of a game reads it.

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::formats {
struct model_motion;
}

namespace starspeed::games::supply {

struct model_moves {
    struct clip {
        std::string name;
        std::int64_t microseconds = 0; ///< how long it is
    };
    std::vector<clip> clips;
    std::vector<std::string> parts; ///< the names of its parts, each once
    /// What they do (null: nothing of the model can be moved).
    std::shared_ptr<const formats::model_motion> motion;
    double scale = 1; ///< the game's units to one of the file's
    /// Why nothing of it can be moved, in a sentence, where the file's own account of it is
    /// damaged (empty: it is not).
    std::string fault;

    /// The clip of the name (the first of them), or null.
    const clip* clip_of(std::string_view name) const {
        for (const auto& one : clips)
            if (one.name == name)
                return &one;
        return nullptr;
    }
    bool has_part(std::string_view name) const {
        for (const auto& one : parts)
            if (one == name)
                return true;
        return false;
    }
};

} // namespace starspeed::games::supply
