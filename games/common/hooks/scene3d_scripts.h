#pragma once
/// The 3D scenes the scripts have registered (`ss.scene3d`), as the game finds them by name to play
/// one: a playing is the scene's story, ready to run on the scene's screen. Provided by the scripts'
/// loader where the program runs scripts; a game without it has no 3D scenes.


#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::scene3d {
struct scene_options;
class scene_script;
} // namespace starspeed::games::scene3d

namespace starspeed::games::hooks {

/// (What a scene is and how it is played are the wide side's: scene3d/scene3d_script.h.)

class scene3d_scripts {
public:
    virtual ~scene3d_scripts() = default;
    /// The scenes registered, by name, in the order they were.
    virtual std::vector<std::string> names() const = 0;
    /// How the scene `name` is played, as its script registered it (none: no such scene).
    virtual std::optional<scene3d::scene_options> options(std::string_view name) const = 0;
    /// The id of the mod that registered the scene `name` (empty: none did).
    virtual std::string mod_of(std::string_view name) const = 0;
    /// A playing of the scene `name`, given `arguments` (a table as JSON; empty: an empty one).
    /// Null where there is none (`why` says why: no such scene, its script switched off).
    virtual std::shared_ptr<scene3d::scene_script>
    play(std::string_view name, const std::string& arguments, std::string& why) = 0;
};

} // namespace starspeed::games::hooks
