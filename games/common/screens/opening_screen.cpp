#include "games/common/screens/opening_screen.h"

namespace starspeed::games::screens {

namespace {
// A frame of the movie is four ticks of the game's 60 Hz clock (the shortest the original lets one
// be), and its clock misses one simulation tick in seven, as in a fight.
constexpr int ticks_per_frame = 4;
constexpr int ticks_per_skip = 7;

} // namespace

opening_screen::opening_screen(assets a, std::uint32_t seed)
    : assets_(std::move(a)),
      scene_({assets_.math.get(), &assets_.star_tables, &rng_, 15, ticks_per_frame}),
      view_(*assets_.trig),
      palette_(opening::space_view::movie_palette(assets_.palette)),
      picture_(static_cast<std::size_t>(opening::space_scene::screen_width *
                                        opening::space_scene::screen_height)) {
    rng_.seed(seed);
    if (assets_.title_animation) {
        // The picture the animation is drawn on is black: the movie draws it afresh every frame.
        content::image black;
        black.width = opening::space_scene::screen_width;
        black.height = opening::space_scene::screen_height;
        black.pixels.assign(static_cast<std::size_t>(black.width * black.height), 0);
        black.pal = assets_.palette;
        actors_.width = black.width, actors_.height = black.height;
        title_scene_ = std::make_unique<animated_scene>(std::move(black), assets_.title_animation);
        title_scene_->bake_hidden(false);
    }
    scene_.begin();
    // The first frame follows the set-up, which the original times as a long one: its turns are
    // divided by four, not fifteen.
    scene_.set_frame_timing(4, ticks_per_frame);
    frame();
}

void opening_screen::frame() {
    if (scene_.current_part() == opening::space_scene::part::space) {
        scene_.prepare();
        view_.draw(scene_, *assets_.models, picture_);
        scene_.advance(ticks_per_frame);
        if (scene_.clock >= 400)
            scene_.begin_logo();
    } else {
        // (The animation shows its picture and then takes its next step.)
        const bool coming = scene_.current_part() == opening::space_scene::part::logo_in;
        if (coming && title_scene_)
            actors_.pixels = title_scene_->image().pixels;
        view_.draw_logo_frame(scene_, *assets_.models, picture_, assets_.logo, ticks_per_frame,
                              coming && title_scene_ ? &actors_ : nullptr);
        if (coming && title_scene_)
            title_scene_->step();
        frame_length_ = 2 * ticks_per_frame;
    }
    if (scene_.ended)
        finished_ = true;
}

ui::screen_action opening_screen::update(ui::screen_context& ctx) {
    if (finished_ || ctx.input.any_pressed())
        return ui::screen_action::pop();
    blink_.step();
    if (++skip_ >= ticks_per_skip)
        skip_ = 0;
    else if (++frame_clock_ >= frame_length_) {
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
