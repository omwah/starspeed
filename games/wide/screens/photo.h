#pragma once
// What photo mode is made of wherever it is (a flight, a 3D scene, a room): whether the game has
// it, the name in the top right corner, the picture made above the screen's size, and its saving.

#include "games/common/screens/cinematic_layout.h"
#include "games/common/ui/screen.h"
#include "games/wide/screens/view_banner.h"
#include "render/renderer.h"

#include <functional>
#include <span>
#include <string_view>

namespace starspeed::games::screens {

/// The keys of the names flashed in the top right corner.
inline constexpr std::string_view free_camera_name = "photo.free_camera_name",
                                  photo_mode_name = "photo.photo_mode_name",
                                  picture_saved_words = "photo.picture_saved_words",
                                  picture_failed_words = "photo.picture_failed_words";

/// The ticks a held step key waits before it goes on by itself, and between its steps.
inline constexpr int photo_step_wait = 24, photo_step_every = 4;

/// The free camera and photo mode are offered: a game with cinematic views, and the player's
/// "Free camera" on.
inline bool free_camera_offered(const cinematic_layout* views, const cinematic_choice* chosen) {
    return views && !views->views.empty() && chosen && chosen->free_camera;
}

/// Puts `name` up for as long as the game's views show theirs (nothing where they show none).
void show_name(view_banner& banner, const cinematic_banner& look, const cinematic_choice* chosen,
               std::string_view name);
/// The name over a picture that is no flight's: in the game's banner colour, or entry `colour`.
void draw_name(ui::screen_context& ctx, const view_banner& banner, const cinematic_banner& look,
               int colour);

/// The picture `draw` makes, `per_unit` pixels to a unit of `space`, in the colours the screen
/// has now.
content::image picture_at(ui::screen_context& ctx, const core::layout_space& space, int per_unit,
                          const std::function<void(ui::screen_context&)>& draw);
/// Saves a picture and puts up what came of it (why it failed goes to the error output).
void keep_photo(const cinematic_choice& chosen, const content::image& picture, view_banner& banner,
                const cinematic_banner& look);

/// The part `part` (units) of a picture of `per_unit` pixels to a unit, made `width` by `height`
/// pixels, each the blend of the four nearest.
content::image resampled(const content::image& of, const render::rect& part, int per_unit,
                         int width, int height);

} // namespace starspeed::games::screens
