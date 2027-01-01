#pragma once
// Everything a pack is made of, as one list: its scenes, models, kinds of particles, pictures,
// sprites, sounds, music, movements, rooms, conversations, encounters, star systems and scripts;
// what names what; and which of them the person has starred or looked at last (kept beside the undo
// history, never in the pack).

#include "core/error.h"
#include "studio/core/project.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

struct studio_session;

/// The kinds of resource, in the order they are listed.
inline constexpr std::string_view resource_kinds[] = {
    "scene",    "model", "particle",     "picture",   "sprite", "sound", "music",
    "movement", "room",  "conversation", "encounter", "system", "script"};

struct resource {
    std::string kind;  ///< one of `resource_kinds`
    std::string name;  ///< as the pack's files give it: `ships:tug`, `music.title`, `fly_by`
    std::string title; ///< what a list calls it
    /// Its files in the pack, the one it is mostly in first (none: it is the program's own).
    std::vector<std::string> files;
    int radius = 0;       ///< a model's, in the game's units
    std::string moves;    ///< a movement's: `body` or `camera`
    std::string backdrop; ///< a room's backdrop, as a file of the pack (empty: it has none)

    /// What the commands call it: `model:ships:tug`.
    std::string id() const { return kind + ":" + name; }
};

struct resource_list {
    std::vector<resource> all; ///< kind by kind, each by name
    /// What could not be listed and why, one sentence each.
    std::vector<std::string> troubles;

    /// The one called `id` (none: null).
    const resource* find(std::string_view id) const;
};

/// What the pack has now, the changes held included.
resource_list resources_of(studio_session& on);

/// The resource called `name`: `model:ships:tug`, or the name alone where only one has it.
core::result<resource> resource_called(const resource_list& list, const std::string& name);

/// What names each resource, by its id: the ids of the scenes, rooms and others whose files do, and
/// the paths of files that are none's. A name a script puts together as it runs is not found.
std::map<std::string, std::vector<std::string>> uses_of(const project& pack,
                                                        const resource_list& list);

/// What names each sound, as `uses_of` tells it, by the sound's name: also a name that `cues.json`
/// does not have. A name is told by its form, `effect.room.door`.
std::map<std::string, std::vector<std::string>> sounds_named(const project& pack,
                                                             const resource_list& list);

/// The kinds of particles a Lua script lets off in bursts: what it gives as `effect` to a call of
/// `burst`, those in comments left out. (The `effect` of a shot is another thing.)
std::set<std::string> bursts_in(std::string_view script);

/// Whether what `path` says is of the game (and not a tool's, a test's or a licence's).
bool is_read(const std::string& path);

/// What one person marked of a pack's resources, by their ids.
struct resource_marks {
    std::vector<std::string> starred;
    std::vector<std::string> recent; ///< the last looked at first
};
core::result<resource_marks> read_marks(const project& pack);
core::result<void> write_starred(const project& pack, const std::vector<std::string>& ids);
/// Puts `id` first among those looked at, and gives the marks as they are now. The stars are not
/// written.
core::result<resource_marks> looked_at(const project& pack, const std::string& id);
/// Whether `id` can be written down: a file name that is no UTF-8 text cannot.
bool can_be_marked(const std::string& id);

/// How a resource is looked at for a picture of it.
struct resource_look {
    int size = 256; ///< the picture's longer side at most, in pixels
    /// Where a model or a star system is seen from: degrees round it (0: from behind) and above it.
    double yaw = 215, down = 22;
    double away = 1; ///< how far off, 1 being where all of it is seen
    std::int64_t tick =
        -1; ///< a scene's, a movement's, particles' or a clip's moment (-1: one that shows it)
    std::string clip; ///< a model's: the clip it plays (empty: it stands as its file leaves it)
    /// A model's: how much of each shape of its face it has, in per cent.
    std::vector<std::pair<std::string, int>> shapes{};
    std::string says{}; ///< a model's: words its mouth says, over and over (empty: none)
    int move = -1;      ///< a model's: which of its movements in flight it makes, over and over
};

} // namespace starspeed::studio
