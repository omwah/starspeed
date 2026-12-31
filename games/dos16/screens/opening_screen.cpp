#include "games/dos16/screens/opening_screen.h"

#include "games/common/hooks/game_data.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <iterator>

namespace starspeed::games::screens {

namespace {
// A frame of the movie is four ticks of the movie's clock (the shortest the original lets one be),
// and that clock is 80 Hz: measured against the original's frames, a frame of four takes three and a
// half ticks of the 70 Hz simulation, so it gains one tick in every seven.
constexpr int ticks_per_frame = 4;
constexpr int ticks_per_extra = 7;
// The sound effects the movie asks for: its tune from the first moment, and, if the title is cut
// short, the cockpit's quiet and the end of the tune. The bay's steps (counted from one) at which
// the arrival's sound turns, and at which it turns back.
constexpr int bay_turns[] = {101, 160, 221, 280}, bay_turns_back = 341;
// The first of the entries that run along the cockpit's panels.
constexpr int glow_first = 26;

} // namespace

opening_screen::opening_screen(assets a, core::shared_rng chance, bool arrival)
    : assets_(std::move(a)), rng_(std::move(chance)),
      scene_({assets_.math.get(), &assets_.star_tables, &rng_, 15, ticks_per_frame}),
      view_(*assets_.trig, assets_.presentation),
      palette_(opening::space_view::movie_palette(assets_.palette)),
      picture_(static_cast<std::size_t>(opening::space_scene::screen_width *
                                        opening::space_scene::screen_height)),
      arrival_(arrival) {
    view_.set_later_rounding(assets_.later_rounding);
    if (arrival_) {
        // The arrival at the home base plays the movie's last stretch (no title) and the bay.
        scene_.begin_arrival();
        scene_.set_frame_timing(4, ticks_per_frame);
        frame_length_ = 2 * ticks_per_frame;
        frame();
        return;
    }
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
    if (scene_.ended) { // (the scene's last picture has had its frame on the screen: what follows begins)
        if (assets_.bay_animation)
            begin_bay();
        else
            finished_ = true;
        return;
    }
    if (arrival_) {
        scene_.prepare();
        view_.draw(scene_, *assets_.models, picture_);
        scene_.advance(ticks_per_frame);
        scene_.advance_second_call(ticks_per_frame);
    } else if (scene_.current_part() == opening::space_scene::part::space) {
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
}

void opening_screen::begin_bay() {
    phase_ = phase::dissolving;
    auto pan = assets_.bay_animation;
    bay_scene_ = std::make_unique<animated_scene>(*pan->background, pan);
    bay_scene_->play_once();
    bay_shown_ = bay_scene_->image();
    bay_shown_.pixels = picture_; // (the last frame of the movie, in the bay's colours)
    dissolve_.begin();
}

void opening_screen::begin_cockpit(bool credits) {
    constexpr int light_off = 73, light_on = 174, door_fill = 0xD9;
    constexpr int view_x = 0x20, view_y = 1, view_w = 0xFF, view_h = 0x6A, width = 320;
    phase_ = credits ? phase::credits : phase::cockpit;
    if (assets_.cockpit_view) {
        std::vector<int> changing{flight::palette_blink::flash_entry};
        for (int i = 0; i < flight::palette_cycle::length; ++i)
            changing.push_back(glow_first + i);
        cockpit_full_ = cockpit_view(assets_.cockpit_view, assets_.cockpit,
                                     {view_x, view_y, view_w, view_h}, changing);
    }
    content::image picture = *assets_.cockpit;
    for (auto& p : picture.pixels)
        if (p == light_off) // (every light on the panels shows lit)
            p = light_on;
    for (int y = view_y; y < view_y + view_h; ++y)
        for (int x = view_x; x < view_x + view_w; ++x)
            picture.pixels[static_cast<std::size_t>(y * width + x)] = credits ? 0 : door_fill;
    bay_scene_ = std::make_unique<animated_scene>(std::move(picture),
                                                  credits ? assets_.credits_animation : assets_.doors_animation);
    bay_scene_->play_once();
    bay_scene_->set_origin(view_x, view_y);
    bay_shown_ = bay_scene_->image();
    if (!credits)
        std::fill(bay_shown_.pixels.begin(), bay_shown_.pixels.end(), 0);
    credit_clock_ = 0;
    cockpit_clock_ = 0;
    cockpit_next_step_ = 2;
    cockpit_shown_ = false;
    glow_phase_ = 0;
    const auto& colours = bay_scene_->image().pal->colors;
    auto at = [&](int entry) {
        const auto& c = colours[static_cast<std::size_t>(entry)];
        return flight::palette_cycle::colour{c.r, c.g, c.b};
    };
    std::array<flight::palette_cycle::colour, flight::palette_cycle::length> start;
    std::array<flight::palette_cycle::colour, flight::palette_cycle::loop> shades;
    for (int i = 0; i < flight::palette_cycle::length; ++i)
        start[static_cast<std::size_t>(i)] = at(glow_first + i);
    for (int i = 0; i < flight::palette_cycle::loop; ++i)
        shades[static_cast<std::size_t>(i)] = at(assets_.glow_shades[static_cast<std::size_t>(i)] & 0xFF);
    glow_ = flight::palette_cycle(start, shades);
    blink_ = flight::palette_blink(assets_.blink_tables);
}

void opening_screen::cockpit_update() {
    blink_.step();
    // The glow moves along a step every 3.56 simulation ticks times ten, as the original's frames
    // there come (measured against its recording).
    if ((glow_phase_ += 10) >= cockpit_glow_period) {
        glow_phase_ -= cockpit_glow_period;
        glow_.step();
    }
    // The doors open a step every two ticks of the PC's clock, the first two of which are black.
    const int clock = static_cast<int>(static_cast<long long>(++bay_ticks_) * 182065 / 700000);
    if (clock < 2)
        return;
    if (!cockpit_shown_) {
        cockpit_shown_ = true;
        cockpit_next_step_ = clock + 2;
        bay_shown_.pixels = bay_scene_->image().pixels;
        return;
    }
    while (clock >= cockpit_next_step_) {
        cockpit_next_step_ += 2;
        bay_scene_->step();
        if (bay_scene_->finished()) {
            if (assets_.credits_animation)
                begin_cockpit(true);
            else
                finished_ = true;
            return;
        }
    }
    bay_shown_.pixels = bay_scene_->image().pixels;
}

void opening_screen::credits_update() {
    blink_.step();
    // The credits take a step with each frame of the movie's loop: four ticks of its 80 Hz clock,
    // which gains a tick every seventh simulation tick.
    const int counted = ++skip_ >= ticks_per_extra ? (skip_ = 0, 2) : 1;
    credit_clock_ += counted;
    while (credit_clock_ >= ticks_per_frame) {
        credit_clock_ -= ticks_per_frame;
        // The timing routine adds four to its count with each frame and takes the movie's clock
        // on a tick for each fifteen; the glow moves along when the clock leaves an even tick.
        if ((glow_phase_ += ticks_per_frame) > 15) {
            glow_phase_ -= 15;
            if ((glow_clock_++ & 1) == 0)
                glow_.step();
        }
        bay_scene_->step();
        if (bay_scene_->finished()) {
            finished_ = true;
            return;
        }
    }
    bay_shown_.pixels = bay_scene_->image().pixels;
}

void opening_screen::bay_update() {
    if (phase_ == phase::credits) {
        credits_update();
        return;
    }
    if (phase_ == phase::cockpit) {
        cockpit_update();
        return;
    }
    if (phase_ == phase::dissolving) {
        dissolve_.step(bay_shown_.pixels, bay_scene_->image().pixels);
        if (dissolve_.done()) {
            phase_ = phase::bay;
            bay_ticks_ = 0;
            bay_next_step_ = 1;
            if (assets_.bay_sounds)
                cues_.push_back(cues::bay_arrival);
        }
        return;
    }
    ++bay_ticks_;
    const int clock = static_cast<int>(static_cast<long long>(bay_ticks_) * 182065 / 700000);
    while (clock >= bay_next_step_) {
        ++bay_next_step_;
        bay_scene_->step();
        if (assets_.bay_sounds) {
            ++bay_steps_;
            if (std::find(std::begin(bay_turns), std::end(bay_turns), bay_steps_) != std::end(bay_turns))
                cues_.push_back(cues::bay_turn);
            else if (bay_steps_ == bay_turns_back)
                cues_.push_back(cues::bay_arrival);
        }
        if (bay_scene_->finished()) {
            if (assets_.cockpit && assets_.doors_animation)
                begin_cockpit();
            else
                finished_ = true;
            return;
        }
    }
    bay_shown_.pixels = bay_scene_->image().pixels;
}

ui::screen_action opening_screen::update(ui::screen_context& ctx) {
    if (finished_)
        return ui::screen_action::pop();
    if (!tune_started_) {
        tune_started_ = true;
        if (!arrival_)
            ctx.play(cues::title);
    }
    if (ctx.input.any_pressed()) {
        if (arrival_)
            return ui::screen_action::pop();
        if (phase_ == phase::movie && scene_.current_part() == opening::space_scene::part::space) {
            scene_.clock = 400;
            scene_.begin_logo();
        } else if (phase_ == phase::movie) {
            result_->title_skipped = true;
            ctx.play(cues::engines_quiet);
            ctx.play(cues::stop);
            return ui::screen_action::pop();
        } else if (phase_ == phase::dissolving || phase_ == phase::bay) {
            if (!assets_.cockpit || !assets_.doors_animation)
                return ui::screen_action::pop();
            begin_cockpit();
        } else {
            result_->key_waiting = true;
        }
    }
    if (phase_ != phase::movie) {
        bay_update();
        for (const auto cue : cues_)
            ctx.play(cue);
        cues_.clear();
        return ui::screen_action::none(); // (the update after the last one leaves)
    }
    blink_.step();
    // (A seventh tick counts twice.)
    const int counted = ++skip_ >= ticks_per_extra ? (skip_ = 0, 2) : 1;
    for (int n = 0; n < counted && !finished_ && phase_ == phase::movie; ++n)
        if (++frame_clock_ >= frame_length_) {
            frame_clock_ = 0;
            frame();
        }
    return ui::screen_action::none();
}

void opening_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    if (phase_ != phase::movie) {
        ui::install_image_palette(r, bay_shown_);
        if ((phase_ == phase::cockpit || phase_ == phase::credits) && bay_shown_.pal) {
            auto colours = bay_shown_.pal->colors;
            for (int i = 0; i < flight::palette_cycle::length; ++i) {
                const auto& c = glow_.entries()[static_cast<std::size_t>(i)];
                colours[static_cast<std::size_t>(glow_first + i)] =
                    content::palette::from_vga6(c[0], c[1], c[2]);
            }
            if (blink_.has(flight::palette_blink::flash_entry)) {
                const auto c = blink_.at(flight::palette_blink::flash_entry);
                colours[flight::palette_blink::flash_entry] = content::palette::from_vga6(c[0], c[1], c[2]);
            }
            r.set_palette(0, colours);
        }
        r.clear(0, 0);
        // (Black until the cockpit comes up.)
        if ((phase_ == phase::cockpit && cockpit_shown_) || phase_ == phase::credits) {
            if (cockpit_full_.seen_on(r)) {
                auto shown = bay_shown_;
                cockpit_full_.lay_under(r, shown);
                r.draw_sprite({}, 0, 0, shown);
                cockpit_full_.lay_over(r);
                return;
            }
        }
        r.draw_sprite({}, 0, 0, bay_shown_);
        return;
    }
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
    if (view_.draw_meshes(r))
        return;
    content::image shot;
    shot.width = opening::space_scene::screen_width;
    shot.height = opening::space_scene::screen_height;
    shot.pixels = picture_;
    r.draw_sprite({}, 0, 0, shot);
}

namespace {
class original_openings final : public opening_maker {
public:
    made make(opening_parts parts, core::shared_rng chance, bool arrival) const override {
        opening_screen::assets a;
        a.models = std::move(parts.models);
        a.trig = std::move(parts.trig);
        a.math = std::move(parts.math);
        a.star_tables = std::move(parts.star_tables);
        a.later_rounding = parts.later_rounding;
        a.presentation = parts.presentation;
        a.palette = parts.palette;
        if (const auto& logo = parts.logo_picture) {
            // (The title is cut from the picture's top: a row of pixels in from the left, 21 down.)
            a.logo.width = 0x127, a.logo.height = 0x24;
            a.logo.pixels.resize(static_cast<std::size_t>(a.logo.width * a.logo.height));
            for (int y = 0; y < a.logo.height; ++y)
                for (int x = 0; x < a.logo.width; ++x)
                    a.logo.pixels[static_cast<std::size_t>(y * a.logo.width + x)] =
                        logo->pixels[static_cast<std::size_t>((0x15 + y) * logo->width + 1 + x)];
        }
        a.title_animation = std::move(parts.title_animation);
        a.bay_animation = std::move(parts.bay_animation);
        a.cockpit = std::move(parts.cockpit);
        a.cockpit_view = std::move(parts.cockpit_view);
        a.doors_animation = std::move(parts.doors_animation);
        a.credits_animation = std::move(parts.credits_animation);
        a.bay_sounds = parts.bay_sounds;
        a.glow_shades = parts.glow_shades;
        a.blink_tables = std::move(parts.blink_tables);
        auto screen = std::make_unique<opening_screen>(std::move(a), std::move(chance), arrival);
        auto left = screen->result();
        return {std::move(screen), std::move(left)};
    }
};
} // namespace

std::unique_ptr<opening_maker> make_original_opening_maker() {
    return std::make_unique<original_openings>();
}

} // namespace starspeed::games::screens
