#pragma once

#include "content/content.h"
#include "formats/original/model.h"
#include "games/common/present/presentation.h"
#include "games/dos16/opening/space_scene.h"
#include "games/dos16/present/kept_models.h"

#include <cstdint>
#include <span>
#include <vector>

namespace starspeed::games::opening {

/// Draws the scene on a 320 x 200 picture of palette indices: black, the stars, then the bodies
/// that are in sight, in the order the original draws them (the camera stays at the origin,
/// looking straight ahead).
class space_view {
public:
    /// `from` draws the bodies (not owned; null: the original presentation).
    explicit space_view(const space3d::trig& trig, present::presentation* from = nullptr);
    /// Draws the models with the rounding of the later game's build.
    void set_later_rounding(bool on) { view3d_.later_rounding = on; }

    /// A picture with holes: colour 0 at the start and end of a row is see-through (what lies in
    /// between is drawn as it is), as the original's sprites are.
    struct sprite {
        int width = 0, height = 0;
        std::vector<std::uint8_t> pixels;
    };
    /// Puts `image` on the picture with its top left at (x, y). With `clear_zero` every pixel of
    /// colour 0 is see-through; without, only a row's start and end are.
    static void blit(std::span<std::uint8_t> pixels, const sprite& image, int x, int y,
                     bool clear_zero = false);
    /// Something that lies between the stars and the bodies.
    struct layer {
        const sprite* image = nullptr;
        int x = 0, y = 0;
        bool clear_zero = false;
    };

    /// Draws `scene` (as `prepare` left it) over `pixels`, which is cleared first. `behind` is put
    /// on after the stars and before the bodies, in order.
    void draw(const space_scene& scene, const formats::model_catalog& models,
              std::span<std::uint8_t> pixels, std::span<const layer> behind = {});

    /// What colour 13 is while it does not blink (the scene sets it to a grey).
    static constexpr content::rgb grey = content::palette::from_vga6(0x20, 0x20, 0x20);
    /// The palette the movie runs with: the logo picture's, with entry 5 (the bodies' glow)
    /// changed. Entry 13 blinks (see `flight::palette_blink`) and is the scene's to set.
    static content::palette movie_palette(const content::palette& logo);

    /// One frame of the parts with the title (the scene must be in one of them): the picture is
    /// drawn, the scene moves on by `ticks`, and the clock counts the frame's second timing call.
    void draw_logo_frame(space_scene& scene, const formats::model_catalog& models,
                         std::span<std::uint8_t> pixels, const sprite& title, int ticks,
                         const sprite* animation = nullptr);

    /// Puts the picture last drawn on the screen with its models drawn by the GPU, where the
    /// presentation does that (kept_models.h); false, with nothing drawn, where it does not.
    bool draw_meshes(render::renderer& r);

private:
    const space3d::trig* trig_;
    present::presentation* from_;
    present::view3d view3d_;
    std::unique_ptr<present::model_painter> painter_;
    present::kept_models kept_; ///< the picture last drawn, its bodies apart
    content::image title_;      ///< the title where it lies over the bodies (no pixels: nowhere)
    int title_x_ = 0, title_y_ = 0;
};

} // namespace starspeed::games::opening
