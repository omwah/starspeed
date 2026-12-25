#pragma once
// A conversation on the stage: the game's own talk screen, put at a state with values set by
// hand, at one of its captions.

#include "core/error.h"
#include "studio/core/project.h"
#include "studio/core/talk.h"
#include "studio/window/stage.h"

#include <filesystem>

namespace starspeed::studio {

/// What is on the stage once a talk is shown.
struct talk_shown {
    int caption = 0;  ///< the caption shown, from 0
    int captions = 0; ///< how many there are (0: the talk has no captions)
};

/// Shows `what` on `on`, which was opened with the project that holds the conversation.
core::result<talk_shown> show_talk(stage& on, const project& pack,
                                   const talk::picture_request& what);

/// Draws `what` into the .png file `out`, in software.
core::result<void> draw_talk(const project& pack, const talk::picture_request& what,
                             const std::filesystem::path& out);

} // namespace starspeed::studio
