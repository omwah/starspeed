#pragma once

#include "content/content.h"
#include "core/error.h"
#include "games/common/ui/screen.h"
#include "vfs/vfs.h"

#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::hyperspeed {

/// Hyperspeed (1991) as a game pack. Only the opening is done so far: the logos, which this
/// game plays and then stops at a placeholder title.
class hyperspeed_game {
public:
    /// Reads the game's data from `files` (which must hold a supported Hyperspeed release).
    static core::result<std::unique_ptr<hyperspeed_game>> load(const vfs::vfs& files);

    const content::font& font() const { return font_; }

    /// What the game stops at when the opening is over (the real title is not done).
    std::unique_ptr<ui::screen> make_title_screen();
    /// The first part of the opening: the logos. Null if the pictures are not there.
    std::unique_ptr<ui::screen> make_intro();
    /// The part after the logos: the title's animation. Null if its file is not there.
    std::unique_ptr<ui::screen> make_title_animation();

private:
    hyperspeed_game() = default;

    const vfs::vfs* files_ = nullptr;
    content::font font_;
    std::vector<std::string> logos_; ///< the pictures the game opens with
    std::string title_animation_;    ///< the animation file that follows them
};

} // namespace starspeed::games::hyperspeed
