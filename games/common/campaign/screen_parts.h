#pragma once
// What the engine room and the ending are made from, loaded from a game's content once and
// checked: the catalogue offers each only when this finds all of it, and the screens are made
// from what this gives.

#include "content/content.h"
#include "core/error.h"
#include "formats/original/pan.h"
#include "games/common/screens/engine_room.h"
#include "games/common/supply/content_source.h"

#include <memory>
#include <vector>

namespace starspeed::games::common {

/// The engine room's layout record with the pictures and the font it names; its palette is the
/// backdrop's own. A failure says what is missing or wrong (the room cannot be made).
core::result<screens::engine_room::assets>
engine_room_parts(const supply::content_source& content);

/// What the ending is drawn from besides its words: its scene, its picture (in which the planet's
/// cut lies), and its fonts (as many as the layout's text and title fonts need).
struct ending_parts {
    std::shared_ptr<const formats::pan_file> scene;
    std::shared_ptr<const content::image> picture;
    std::vector<content::font> fonts;
};
/// The ending's parts, if the content has a layout record, a picture, the program's words, a scene
/// and fonts that fit the record. A failure says what is missing or wrong.
core::result<ending_parts> ending_parts_of(const supply::content_source& content);

} // namespace starspeed::games::common
