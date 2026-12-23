#include "games/hyperspeed/briefing_screen.h"

#include "games/common/audio/cue_names.h"
#include "games/common/screens/dissolve_into.h"
#include "games/common/ui/ui.h"
#include "games/dos16/present/original_presentation.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::hyperspeed {

namespace {
/// The two colours the pages of words take turns in, and the colours of the panel's frame.
constexpr int page_colour[2] = {0xC0, 0xC1};
constexpr int panel_colours[4] = {213, 214, 215, 216};
constexpr int text_x = 195, text_y_top = 10, text_y_bottom = 98, line_step = 7;
constexpr int change_ticks = 4; ///< sim ticks from the colours being replaced to the next animation loading
constexpr int finish_step = briefing_screen::page_steps - 6; ///< the step of a page at which it is finishing
constexpr int model_frames = 100, big_view_frames = 120, pause_ticks = 15, steps_between = 4;
/// The windows of a ship page: where, and from which side each looks (camera tilt, turn of the model).
struct window {
    int x, y, w, h;
};
constexpr window ship_windows[4] = {{0x19, 2, 0x62, 0x5c}, {0xc, 0x5c, 0x7e, 0x26},
                                    {0xaf, 0x5c, 0x7b, 0x26}, {0x9c, 2, 0x90, 0x5a}};
constexpr window big_window = {8, 10, 0x96, 0x78};
constexpr int big_view_distance = 0x8fc;
// Updates the last picture stays before it is dissolved into the credits' cockpit (measured against
// the original's frames).
constexpr int wait_before_dissolve = 14;
// ... and the updates the credits' cockpit stays still after it, before the first page's words come up.
constexpr int hold_after_dissolve = 2;

content::rgb green(int level) {
    // (The original sets a DAC entry to 0, level, 0; the palette here holds 8-bit colours.)
    return content::palette::from_vga6(0, static_cast<std::uint8_t>(std::clamp(level, 0, 63)), 0);
}
} // namespace

briefing_screen::briefing_screen(briefing_assets assets) : assets_(std::move(assets)) {
    if (!assets_.figure || !assets_.figure->background) {
        finished_ = true;
        return;
    }
    scene_ = std::make_unique<screens::animated_scene>(*assets_.figure->background, assets_.figure);
    shown_ = scene_->image();
    now_ = *scene_->image().pal;

    // What the briefing shows, in order: five pages of words, the first ships, two more pages,
    // the other four sets of ships and a last page.
    const auto page = [&](int string) {
        if (static_cast<std::size_t>(string) < assets_.pages.size())
            plan_.push_back({false, string});
    };
    const auto ships = [&](std::size_t first, std::size_t last) {
        if (assets_.trig)
            for (std::size_t i = first; i < last && i < assets_.ships.size(); ++i)
                plan_.push_back({true, static_cast<int>(i)});
    };
    for (int i = 0; i < 5; ++i)
        page(i);
    ships(0, 1);
    page(14);
    page(15);
    ships(1, 5);
    page(16);
}

const content::image& briefing_screen::image() const { return shown_; }

void briefing_screen::step_animation() {
    scene_->step();
    ++steps_;
}

void briefing_screen::apply_colours() {
    // From the first step on, the briefing's own colours replace the figure file's.
    if (steps_ >= 2 && phase_ != phase::done && !colours_loaded_) {
        now_ = assets_.colours;
        colours_loaded_ = true;
    }
}

ui::screen_action briefing_screen::update(ui::screen_context& ctx) {
    if (finished_)
        return ui::screen_action::pop();
    const bool back = ctx.input.pressed("ui.back");
    if (back || ctx.input.any_pressed()) {
        // In the closing animations a key ends the opening (the menu follows, without the credits).
        if (finale_ || phase_ == phase::change) {
            finished_ = true;
            return ui::screen_action::pop();
        }
        if (back) {
            // Escape leaves the words and the ships for the closing animations, from an empty screen.
            text_.clear();
            fading_text_.clear();
            std::fill(shown_.pixels.begin(), shown_.pixels.end(), std::uint8_t{0});
            leaving_ = 0;
            phase_ = phase::change;
        } else {
            hurry_ = true; // (any other key ends the wait the page or the model is in)
        }
    }
    ++ticks_;
    // The original counts the time a frame takes on its own clock, which runs a little slower than
    // ours (measured: eleven beats in thirteen).
    if (++beat_ * 2 % 13 >= 2)
        ++counter_;
    clock_ = static_cast<int>(static_cast<long long>(ticks_) * 182065 / 700000);
    ++frame_;
    switch (phase_) {
    case phase::walk:
        if (clock_ >= next_step_) {
            next_step_ = clock_ + 2;
            step_animation();
            shown_ = scene_->image();
            apply_colours();
            if (steps_ >= walk_steps) {
                phase_ = phase::panel_in;
                frame_ = 0;
            }
        }
        break;
    case phase::panel_in: {
        // Level L of the panel's four colours is set over three frames: two of them now, two a frame on.
        const int at = frame_ - 1 + fade_lead, level = at / fade_frames, sub = at % fade_frames;
        if (level < fade_levels) {
            if (sub == 0) {
                now_.colors[panel_colours[0]] = green(level);
                now_.colors[panel_colours[1]] = green(level + 1);
            } else if (sub == 1) {
                now_.colors[panel_colours[2]] = green(level);
                now_.colors[panel_colours[3]] = green(level + 1);
            }
        } else {
            // The animation takes a step, and then the page it has built is dissolved in.
            next_step_ = clock_ + 2;
            step_animation();
            phase_ = phase::dissolve;
            frame_ = 0;
            dissolve_.begin();
        }
        break;
    }
    case phase::dissolve: {
        dissolve_.step(shown_.pixels, scene_->image().pixels, dissolve_per_frame);
        if (dissolve_.done()) {
            if (finale_) {
                // (The walking figure's first picture is the one just dissolved in; its steps follow.)
                phase_ = phase::walk_anim;
                next_step_ = clock_ + 1;
                break;
            }
            step_animation();
            if (stage_ < 0)
                begin_stage();
            else
                enter_stage(true);
        }
        break;
    }
    case phase::page_fade: {
        // Two levels a frame: the new page's colour comes up, then (after the first page) the
        // last page's goes down.
        if (up_ < 63) {
            up_ = std::min(63, up_ + 2);
            now_.colors[colour_] = green(up_);
        } else if (pages_shown_ > 1 && down_ > 16) {
            down_ = std::max(16, down_ - 2);
            now_.colors[other_colour_] = green(down_);
        } else {
            fading_text_.clear();
            phase_ = phase::page_hold;
            hold_ = 0;
        }
        break;
    }
    case phase::page_hold:
        // A key ends the hold, not the steps after it: the commander is still told to have finished, which
        // is what takes the picture behind him away before the ships.
        if (hold_ < finish_step && std::exchange(hurry_, false))
            hold_ = finish_step;
        if (clock_ >= next_step_) {
            next_step_ = clock_ + 2;
            step_animation();
            shown_ = scene_->image();
            // A few steps before the page ends the game tells the animation (variable one) that
            // the commander has finished speaking.
            if (hold_ == finish_step)
                scene_->set_variable(1, 1);
            if (++hold_ >= page_steps)
                begin_stage();
        }
        break;
    case phase::ship_wait:
        if (ticks_ < wait_until_ || clock_ < next_step_)
            break;
        if (big_view_) {
            next_step_ = clock_ + 2;
            begin_stage();
            break;
        }
        {
            const auto& set = assets_.ships[static_cast<std::size_t>(ship_set_)];
            if (static_cast<std::size_t>(++ship_model_) >= set.order.size()) {
                if (!set.big_view) {
                    next_step_ = clock_ + 2;
                    begin_stage();
                    break;
                }
                big_view_ = true;
            }
            ship_frame_ = 0;
            phase_ = phase::ship_frames;
        }
        [[fallthrough]];
    case phase::ship_frames:
        if (std::exchange(hurry_, false)) // (this frame is the model's last)
            ship_frame_ = std::max(ship_frame_, (big_view_ ? big_view_frames : model_frames) - 1);
        if (clock_ >= next_step_ && ticks_ >= wait_until_) {
            next_step_ = clock_ + 2;
            step_animation();
            ship_frame();
        }
        break;
    case phase::ship_steps:
        if (clock_ >= next_step_) {
            next_step_ = clock_ + 2;
            const auto before = scene_->image().pixels;
            step_animation();
            // These steps redraw only what moved.
            const auto& now = scene_->image().pixels;
            for (std::size_t i = 0; i < now.size(); ++i)
                if (now[i] != before[i]) {
                    shown_.pixels[i] = now[i];
                    if (!kept_.empty())
                        kept_.under_pixels()[i] = now[i];
                }
            if (++ship_steps_ >= steps_between) {
                set_panel_brightness(false);
                phase_ = phase::ship_clear;
            }
        }
        break;
    case phase::ship_clear:
        if (clock_ >= next_step_) {
            next_step_ = clock_ + 2;
            step_animation();
            shown_ = scene_->image();
            text_.clear();
            wait_until_ = ticks_ + (big_view_ ? 0 : pause_ticks);
            phase_ = phase::ship_wait;
        }
        break;
    case phase::end_clear:
        // The last page is wiped, and the panel's frame fades away.
        if (clock_ >= next_step_) {
            next_step_ = clock_ + 2;
            step_animation();
            shown_ = scene_->image();
            text_.clear();
            fading_text_.clear();
            leaving_ = 0;
            phase_ = phase::fade_out;
        }
        break;
    case phase::fade_out: {
        // The reverse of the panel's fade-in, a level every three frames.
        const int at = leaving_++ + fade_lead, level = fade_levels - 1 - at / fade_frames, sub = at % fade_frames;
        if (at >= 0 && level >= 0) {
            if (sub == 0) {
                now_.colors[panel_colours[0]] = green(level);
                now_.colors[panel_colours[1]] = green(level + 1);
            } else if (sub == 1) {
                now_.colors[panel_colours[2]] = green(level);
                now_.colors[panel_colours[3]] = green(level + 1);
            }
        }
        if (level < 0) {
            leaving_ = 0;
            phase_ = phase::end_steps;
        }
        break;
    }
    case phase::end_steps:
        if (clock_ >= next_step_) {
            next_step_ = clock_ + 2;
            step_animation();
            shown_ = scene_->image();
            if (++leaving_ >= end_steps) {
                leaving_ = 0;
                phase_ = phase::change;
            }
        }
        break;
    case phase::change:
        // The screen's colours are replaced, and a moment later the walking figure is loaded and
        // its picture dissolved in over the room.
        if (leaving_ == 0 && !assets_.end_colours.colors.empty())
            now_ = assets_.end_colours;
        if (leaving_ == 0)
            ctx.play(cues::opening_next); // (the music goes on to its next part at its next beat)
        if (++leaving_ >= change_ticks) {
            if (!assets_.walk || !assets_.walk->background) {
                phase_ = phase::done;
                break;
            }
            load_animation(assets_.walk);
            finale_ = true;
            phase_ = phase::dissolve;
            frame_ = 0;
            dissolve_.begin();
        }
        break;
    case phase::walk_anim:
    case phase::drop_anim:
        if (clock_ >= next_step_) {
            next_step_ = clock_ + 2;
            step_animation();
            shown_ = scene_->image();
            if (scene_->finished()) {
                if (phase_ == phase::walk_anim && assets_.drop && assets_.drop->background) {
                    load_animation(assets_.drop);
                    shown_ = scene_->image();
                    phase_ = phase::drop_anim;
                } else {
                    phase_ = phase::done;
                }
            }
        }
        break;
    case phase::done:
        finished_ = true;
        if (assets_.after)
            if (auto next = assets_.after()) {
                content::image last = shown_;
                last.pal = now_;
                last.pal_first = 0;
                last.pal_last = 255;
                return ui::screen_action::replace(
                    std::make_unique<screens::dissolve_into>(std::move(last), std::move(next), wait_before_dissolve, hold_after_dissolve));
            }
        return ui::screen_action::pop();
    }
    return ui::screen_action::none();
}

void briefing_screen::load_animation(std::shared_ptr<const formats::pan_file> pan) {
    scene_ = std::make_unique<screens::animated_scene>(*pan->background, std::move(pan));
    scene_->play_once();
    now_ = *scene_->image().pal;
}

void briefing_screen::set_panel_brightness(bool bright) {
    now_.colors[213] = bright ? content::palette::from_vga6(5, 24, 5) : green(16);
    now_.colors[214] = bright ? content::palette::from_vga6(4, 21, 4) : green(17);
}

void briefing_screen::begin_stage() {
    ++stage_;
    if (stage_ >= static_cast<int>(plan_.size())) {
        phase_ = phase::end_clear;
        return;
    }
    // After ships the page of words is dissolved in.
    if (!plan_[static_cast<std::size_t>(stage_)].ship && stage_ > 0 &&
        plan_[static_cast<std::size_t>(stage_ - 1)].ship) {
        step_animation();
        phase_ = phase::dissolve;
        frame_ = 0;
        dissolve_.begin();
        return;
    }
    enter_stage(false);
}

void briefing_screen::enter_stage(bool dissolved) {
    const auto& st = plan_[static_cast<std::size_t>(stage_)];
    if (st.ship)
        begin_ship(st.index);
    else
        begin_page(st.index, dissolved || pages_shown_ == 0);
}

void briefing_screen::begin_page(int string, bool both) {
    page_ = string;
    phase_ = phase::page_fade;
    frame_ = 0;
    up_ = 16;
    colour_ = page_colour[pages_shown_ & 1];
    other_colour_ = page_colour[(pages_shown_ + 1) & 1];
    ++pages_shown_;
    now_.colors[colour_] = green(16);
    if (both)
        now_.colors[other_colour_] = green(16);
    down_ = 63;
    fading_text_ = std::move(text_);
    text_ = {{string, text_x, (string & 1) == 0 ? text_y_top : text_y_bottom, colour_}};
}

void briefing_screen::begin_ship(int set) {
    ship_set_ = set;
    ship_model_ = 0;
    ship_frame_ = 0;
    big_view_ = false;
    angle_ = 0;
    phase_ = phase::ship_frames;
    now_.colors[page_colour[0]] = green(63);
    now_.colors[page_colour[1]] = green(63);
    wait_until_ = 0;
}

void briefing_screen::ship_frame() {
    const auto& set = assets_.ships[static_cast<std::size_t>(ship_set_)];
    shown_ = scene_->image();
    kept_.clear();
    if (assets_.presentation && assets_.presentation->draws_meshes())
        kept_.under(shown_.pixels);
    set_panel_brightness(true);
    // The two captions' colours: those of the pages of words, in turn.
    const int first = page_colour[pages_shown_ & 1], second = page_colour[(pages_shown_ + 1) & 1];
    text_.clear();
    fading_text_.clear();
    if (big_view_) {
        draw_big_view();
        text_.push_back({13, 0xbf, 0x2a, second});
    } else {
        const int model = set.order[static_cast<std::size_t>(ship_model_)];
        draw_ship_windows(set, model);
        const int string = set.first_text + 2 * ship_model_;
        text_.push_back({string, 0xe, 0x8e, first});
        if (set.label >= 0)
            text_.push_back({(ship_frame_ & 0xf) > 10 ? 0x2f : set.label, 0x26, 0x9e, first});
        text_.push_back({string + 1, 0xbf, 0x8e, second});
    }
    // The model turns by what the frame took, in ticks of the 70 Hz clock (as many as 20).
    const int took = std::clamp(counter_, 4, 20);
    angle_ = static_cast<std::uint16_t>(angle_ + took * 0x80);
    counter_ = 0;
    if (++ship_frame_ >= (big_view_ ? big_view_frames : model_frames)) {
        scene_->set_variable(1, 1);
        ship_steps_ = 0;
        phase_ = phase::ship_steps;
    }
}

namespace {
space3d::view_window view_of(const window& w) {
    space3d::view_window v;
    v.left = w.x;
    v.top = w.y;
    v.right = w.x + w.w;
    v.bottom = w.y + w.h;
    v.centre_x = w.x + ((w.w + 2) >> 1) - 1;
    v.centre_y = w.y + ((w.h + 2) >> 1) - 1;
    return v;
}
std::uint16_t negated(std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); }
} // namespace

void briefing_screen::draw_ship_windows(const ship_set& set, int model) {
    if (!set.models || static_cast<std::size_t>(model) >= set.models->objects.size() ||
        static_cast<std::size_t>(model) >= set.distances.size())
        return;
    const auto& t = *assets_.trig;
    const auto d = static_cast<std::int16_t>(set.distances[static_cast<std::size_t>(model)]);
    const auto painter = present::make_painter_or_original(assets_.presentation, t);
    present::view3d view;
    view.colours = &present::own_colours;
    view.later_rounding = true;
    const auto look = [&](const window& w, std::uint16_t tilt, std::int16_t y, std::int16_t z,
                          const space3d::mat3& orientation) {
        view.window = view_of(w);
        view.camera = space3d::rotation_zyx(t, 0, negated(tilt), 0);
        auto shape = present::object_of(*set.models, static_cast<std::size_t>(model));
        shape.y = y, shape.z = z;
        shape.orientation = orientation;
        painter->begin(view, {shown_.pixels.data(), 320});
        painter->draw(shape);
        painter->end();
        if (!kept_.empty()) {
            kept_.view(view);
            kept_.model(shape);
        }
    };
    // From the front, from the side and from the back, and then a turning view from above.
    look(ship_windows[0], 0xC000, static_cast<std::int16_t>(-d), 0,
         space3d::object_orientation(t, 0, 0, 0));
    look(ship_windows[1], 0, 0, static_cast<std::int16_t>(-d),
         space3d::object_orientation(t, 0x8000, 0, 0));
    look(ship_windows[2], 0, 0, static_cast<std::int16_t>(-d),
         space3d::object_orientation(t, 0x4000, 0, 0));
    look(ship_windows[3], 0xF000, static_cast<std::int16_t>(-t.scaled_sin(d, 0x1000)),
         static_cast<std::int16_t>(-t.scaled_cos(d, 0x1000)),
         space3d::object_orientation(t, angle_, 0, 0));
}

void briefing_screen::draw_big_view() {
    const auto& set = assets_.ships[static_cast<std::size_t>(ship_set_)];
    if (!set.models || set.models->objects.size() < 4)
        return;
    const auto& t = *assets_.trig;
    const auto painter = present::make_painter_or_original(assets_.presentation, t);
    present::view3d view;
    view.colours = &present::own_colours;
    view.later_rounding = true;
    view.window = view_of(big_window);
    view.camera = space3d::rotation_zyx(t, 0, negated(0xEC00), 0);
    auto shape = present::object_of(*set.models, 3);
    shape.y = static_cast<std::int16_t>(-t.scaled_sin(big_view_distance, 0x1400));
    shape.z = static_cast<std::int16_t>(-t.scaled_cos(big_view_distance, 0x1400));
    shape.orientation = space3d::object_orientation(t, angle_, 0, 0);
    painter->begin(view, {shown_.pixels.data(), 320});
    painter->draw(shape);
    painter->end();
    if (!kept_.empty()) {
        kept_.view(view);
        kept_.model(shape);
    }
}

void briefing_screen::draw(ui::screen_context& ctx) {
    if (!scene_)
        return;
    auto& r = ctx.renderer;
    const bool own_picture = phase_ == phase::dissolve || phase_ == phase::walk || phase_ == phase::panel_in ||
                             phase_ == phase::ship_frames || phase_ == phase::ship_steps ||
                             phase_ == phase::ship_clear || phase_ == phase::ship_wait || phase_ == phase::end_clear ||
                             phase_ == phase::fade_out || phase_ == phase::end_steps || phase_ == phase::change ||
                             phase_ == phase::walk_anim || phase_ == phase::drop_anim;
    content::image frame = own_picture ? shown_ : scene_->image();
    frame.pal = now_;
    frame.pal_first = 0;
    frame.pal_last = 255;
    ui::install_image_palette(r, frame);
    r.clear(0, 0);
    const bool ships = phase_ == phase::ship_frames || phase_ == phase::ship_steps;
    if (ships && !kept_painter_ && !kept_.empty())
        kept_painter_ = present::make_painter_or_original(assets_.presentation, *assets_.trig);
    // (The ships drawn by the GPU over the picture without them, where the presentation does so.)
    if (!ships || !kept_painter_ || !kept_.draw(r, assets_.presentation, *kept_painter_))
        r.draw_sprite({}, 0, 0, frame);
    // A page stays where it was drawn while its colour fades away; once the next page has faded
    // in, the room is cleared of it.
    if (phase_ == phase::dissolve)
        return;
    for (const auto* items : {&fading_text_, &text_}) {
        for (const auto& item : *items) {
            if (static_cast<std::size_t>(item.string) >= assets_.pages.size())
                continue;
            render::text_style style;
            style.fg = static_cast<render::color_index>(item.colour);
            int y = item.y;
            const std::string& text = assets_.pages[static_cast<std::size_t>(item.string)];
            std::size_t from = 0;
            while (from <= text.size()) {
                const std::size_t to = text.find('\r', from);
                const std::string line =
                    text.substr(from, to == std::string::npos ? std::string::npos : to - from);
                r.draw_text({}, assets_.font, style, item.x, y, line);
                y += line_step;
                if (to == std::string::npos)
                    break;
                from = to + 1;
            }
        }
    }
}

} // namespace starspeed::games::hyperspeed
