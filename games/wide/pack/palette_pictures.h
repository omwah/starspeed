#pragma once
// The pictures of a pack that the game can draw only as palette pictures, and those given in full
// colour all the same: the pixels of a dial or a craft's panel are taken as colour numbers, so one
// of red, green and blue would be drawn as noise.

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

/// The faults of the cockpit's pictures (its own, the missile's panel with the target's bracket,
/// the dials' and the crafts' panels) and of the trading page's, as `content` names them and
/// `files` has them. A picture that is not there or cannot be read is told of elsewhere. Only the
/// files' headers are looked at, so this takes no time to speak of.
std::vector<picture_fault> palette_picture_faults(const vfs::vfs& files,
                                                  const supply::content_source& content);

/// The same of the dials of the cockpit layout `layout`, read from `file`.
std::vector<picture_fault> dial_picture_faults(const vfs::vfs& files,
                                               const screens::cockpit_layout& layout,
                                               const std::string& file);

/// The same of a picture (`pictures/<name>.png`) that a 3D scene's cockpit names at `place` of
/// `file` to be drawn around its instruments.
std::vector<picture_fault> cockpit_picture_faults(const vfs::vfs& files, const std::string& name,
                                                  const std::string& file,
                                                  const std::string& place);

} // namespace starspeed::games::pack
