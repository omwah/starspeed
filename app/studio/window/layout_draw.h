#pragma once
// What the layout views draw with: words that keep clear of each other, marks and distances.

#include "studio/core/encounter_look.h"
#include "studio/window/layout_scene.h"
#include "studio/window/layout_view.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <string>
#include <vector>

namespace starspeed::studio::drawn {

inline constexpr int turn = 65536;
inline constexpr double farthest = 1000000; ///< the game's own limit of a place
/// Where a ship held by the pointer is shown at most: past that limit, so that what is asked for is
/// what is refused.
inline constexpr double farthest_shown = 2000000;
inline constexpr double drawn_size = .72; ///< how much of its radius a ship's model fills

/// Whether an eye at `at` is where a scene holds it.
bool in_reach(const layout::vec3& at);
/// Brings the camera nearer to what it looks at, or moves it, until its eye is where a scene holds
/// it.
void keep_in_reach(layout::orbit& eye);
/// The part of the way `by` from `at` that ends where a scene holds it, from 0 to 1.
double part_in_reach(const layout::vec3& at, const layout::vec3& by);

layout::vec3 at_of(const layout_item& one);
layout::vec3 at_of(const layout_body& one);
/// Degrees of a 16-bit angle, from -180 to 180.
double degrees(int angle);
/// The angle of `deg` degrees, to the nearest 5.
int snapped(double deg);
/// A distance to the nearest 10 units, as ships have always been put.
double tens(double v);
std::string whole(double v);
/// How far something is, in words short enough for a map.
std::string distance_words(double v);
/// A round distance for the grid's lines, `about` or more.
double round_step(double about);
/// Words with a shadow, over several lines where they are wider than `wrap` (0: never).
void words(ImDrawList* d, ImVec2 at, ImU32 ink, const std::string& text, float wrap = 0);
/// Puts words in `room`, as near to `at` as they lie over none of those `taken`, and adds them to
/// those: beside, above or below, each time a line further. (Where none is free: at `at`.)
/// (With `own`, the words stay nearer to that point than to each of `others`, if there is room.)
void words_clear(ImDrawList* d, ImVec2 at, ImU32 ink, const std::string& text, const ImRect& room,
                 std::vector<ImRect>& taken, const ImVec2* own = nullptr,
                 const std::vector<ImVec2>& others = {});
bool near_to(ImVec2 a, ImVec2 b, float within);
std::string body_words(const std::string& id);
ImU32 body_ink(const std::string& id);
/// An arrow's head at `at` that points the way (`dx`, `dy`), a point long.
void arrow_head(ImDrawList* d, ImVec2 at, float dx, float dy, ImU32 ink);

/// The whole of `texture` from `at` to `end`, in tiles: SDL's drawing without a graphics card
/// leaves out a triangle as large as half a large picture.
void picture(ImDrawList* d, ImTextureID texture, ImVec2 at, ImVec2 end);

} // namespace starspeed::studio::drawn
