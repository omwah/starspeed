#include "games/common/screens/opening_screen.h"

namespace starspeed::games::screens {

namespace {
// A frame of the movie is four ticks of the game's 60 Hz clock (the shortest the original lets one
// be), and its clock misses one simulation tick in seven, as in a fight.
constexpr int ticks_per_frame = 4;
constexpr int ticks_per_skip = 7;
// The movie's first part ends when its clock reaches this many quarter seconds.
constexpr int end_clock = 400;
} // namespace

opening_screen::opening_screen(assets a, std::uint32_t seed)
    : assets_(std::move(a)),
      scene_({assets_.math.get(), &assets_.star_tables, &rng_, 15, ticks_per_frame}),
      view_(*assets_.trig),
      palette_(opening::space_view::movie_palette(assets_.palette)),
      picture_(static_cast<std::size_t>(opening::space_scene::screen_width *
                                        opening::space_scene::screen_height)) {
    rng_.seed(seed);
    scene_.begin();
    // The first frame follows the set-up, which the original times as a long one: its turns are
    // divided by four, not fifteen.
    scene_.set_frame_timing(4, ticks_per_frame);
    frame();
}

void opening_screen::frame() {
    scene_.prepare();
    view_.draw(scene_, *assets_.models, picture_);
    scene_.advance(ticks_per_frame);
    if (scene_.clock >= end_clock)
        finished_ = true;
}

ui::screen_action opening_screen::update(ui::screen_context& ctx) {
    if (finished_ || ctx.input.any_pressed())
        return ui::screen_action::pop();
    blink_.step();
    if (++skip_ >= ticks_per_skip)
        skip_ = 0;
    else if (++frame_clock_ >= ticks_per_frame) {
        frame_clock_ = 0;
        frame();
    }
    return ui::screen_action::none();
}

void opening_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    // Colour 13 blinks on the bodies' lights, unless the script has turned it grey.
    auto colours = palette_.colors;
    if (scene_.flashing && blink_.has(flight::palette_blink::flash_entry)) {
        const auto c = blink_.at(flight::palette_blink::flash_entry);
        colours[flight::palette_blink::flash_entry] = content::palette::from_vga6(c[0], c[1], c[2]);
    } else if (!scene_.flashing) {
        colours[flight::palette_blink::flash_entry] = opening::space_view::grey;
    }
    r.set_palette(0, colours);
    r.clear(0, 0);
    content::image shot;
    shot.width = opening::space_scene::screen_width;
    shot.height = opening::space_scene::screen_height;
    shot.pixels = picture_;
    r.draw_sprite({}, 0, 0, shot);
}

} // namespace starspeed::games::screens
