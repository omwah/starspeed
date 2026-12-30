#pragma once
// The pictures of a pack that the game can draw only as palette pictures, and those given in full
// colour all the same; and the pictures a cockpit's layout names, for what judges them.

#include "core/error.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/supply/content_source.h"
#include "vfs/vfs.h"

#include <string>
#include <vector>

namespace starspeed::games::pack {

/// A picture named where it cannot be drawn: the file that names it, the place in that file, and
/// what is wrong, in full sentences.
struct picture_fault {
    std::string file, place, what;
    core::error error() const;
};

/// The faults of the trading page's pictures, as `content` names them and `files` has them. A
/// picture that is not there or cannot be read is told of elsewhere. Only the files' headers are
/// looked at, so this takes no time to speak of.
std::vector<picture_fault> palette_picture_faults(const vfs::vfs& files,
                                                  const supply::content_source& content);

/// A picture a layout names, with the file and the place in it.
struct named_picture {
    std::string file, place, name;
    enum class part { whole, dial, glow } what = part::whole; ///< (whole: as large as the space)
};
/// The pictures the cockpit layout `layout`, read from `file`, names: its dials', its glows' and
/// its crafts'.
std::vector<named_picture> cockpit_pictures(const screens::cockpit_layout& layout,
                                            const std::string& file);

} // namespace starspeed::games::pack
