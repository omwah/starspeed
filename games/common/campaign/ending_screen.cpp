#include "games/common/campaign/ending_screen.h"

#include "games/common/audio/cue_names.h"
#include "games/common/hooks/game_data.h"
#include "games/common/screens/drawn_entries.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <cstddef>

namespace starspeed::games::common {

namespace {
// (Where things go is the layout record's; these are the times and motions of the scenes.)
constexpr int narration_from_step = 0x33; // the scene's step from which its words are set
constexpr int pitch_drift = -65;          // the stars' slide, in 64ths of a unit a frame
constexpr int drift_steps = 0x34;         // ... for this many steps of the scene
constexpr int fade_steps = 64;       // the page's colour, and each colour fade
// The steps of the scene at which its tune goes on to its next part.
constexpr std::array<int, cues::ending_scene.size()> scene_sound_steps{0x142, 0x17C, 0x1B6, 0x1F0};
// Times, in the simulation's ticks: the scene steps once in two ticks of the PC's clock (18.2 Hz),
// the planet moves once in a tick and a half of it, and it is held for about ten and a half
// seconds. (Measured against the original's recording.)
constexpr long long clock_scale = 182065, clock_div = 700000;
constexpr int hold_ticks = 738;
// The entries of the grey ramp the stars are drawn in, where they are.
constexpr int first_star_shade = 0x24, star_shades = 36;

std::uint8_t u8_of(int v) { return static_cast<std::uint8_t>(v); }

/// The number of units in a space.
std::size_t area_of(const core::layout_space& space) {
    return static_cast<std::size_t>(space.width) * static_cast<std::size_t>(space.height);
}

/// A picture of the space's size, all clear.
content::image clear_picture(const core::layout_space& space) {
    content::image black;
    black.width = space.width, black.height = space.height;
    black.pixels.assign(area_of(space), 0);
    return black;
}

bool in_full_colour(const std::shared_ptr<const formats::pan_file>& scene) {
    return scene && std::ranges::any_of(scene->sprites, [](const content::image& cel) {
               return cel.format == content::pixel_format::rgba8;
           });
}

/// A clear picture of the space's size of the kind `scene`'s own pictures are.
content::image clear_picture_for(const std::shared_ptr<const formats::pan_file>& scene,
                                 const core::layout_space& space) {
    auto clear = clear_picture(space);
    if (in_full_colour(scene)) {
        clear.format = content::pixel_format::rgba8;
        clear.pixels.assign(area_of(space) * 4, 0);
    }
    return clear;
}
} // namespace

ending_screen::ending_screen(assets a, core::shared_rng chance)
    : assets_(std::move(a)), rng_(std::move(chance)), picture_(area_of(assets_.layout.space)),
      full_(assets_.planet.format == content::pixel_format::rgba8 || assets_.planet_glow ||
            in_full_colour(assets_.scene) || in_full_colour(assets_.closing_scene)) {
    const auto& l = assets_.layout;
    auto black = clear_picture_for(assets_.scene, l.space);
    black.pal = assets_.palette_picture.pal;
    scene_ = std::make_unique<screens::animated_scene>(std::move(black), assets_.scene);
    scene_->play_once();
    const auto& colours = scene_->image().pal->colors;
    for (std::size_t i = 0; i < 256; ++i)
        dac_[i] = {u8_of(colours[i].r >> 2), u8_of(colours[i].g >> 2), u8_of(colours[i].b >> 2)};
    place_colours();
    if (!still_ && !ui::is_own_colour(l.text_colour))
        dac_[static_cast<std::size_t>(l.text_colour)] = {0, 0, 0};
    stars_.scatter(rng_, assets_.star_tables, l.stars.width, l.stars.height);
    planet_y_ = l.planet.start_y;
    layout_page();
    compose();
}

void ending_screen::place_colours() {
    auto& l = assets_.layout;
    const auto colours = ending_colours(l);
    if (std::ranges::none_of(colours, [](const int* c) { return ui::is_own_colour(*c); }))
        return;
    if (assets_.in_full_colour) {
        // (They are drawn as they are, the words as far as they have come.)
        if (ui::is_own_colour(l.text_colour))
            words_ = ui::rgb_of_own(l.text_colour);
        return;
    }
    ui::colour_places places(*scene_->image().pal);
    for (const auto& scene : {assets_.scene, assets_.closing_scene})
        if (scene)
            places.keep(screens::entries_drawn(*scene));
    places.keep(ui::entries_used(assets_.planet));
    // (The stars' colours, and those the fades run on, which change.)
    if (assets_.star_tables.vga_ramp)
        for (int i = 0; i < star_shades; ++i)
            places.keep(first_star_shade + i);
    else
        for (const int star : assets_.star_tables.colours)
            places.keep(star);
    for (int i = l.glow_first; i <= l.glow_last; ++i)
        places.leave(i);
    for (const auto& fade : l.fades)
        for (int i = fade.first; i <= fade.last; ++i)
            places.leave(i);
    for (const int* const colour : colours)
        places.keep(*colour);
    if (ui::is_own_colour(l.text_colour)) {
        const auto wanted = ui::rgb_of_own(l.text_colour);
        // (In an entry of its own, whose colour fades. With none left the words take the nearest
        // there is and do not fade, as the pictures may be drawn in it.)
        if (const auto alone = places.entry_alone(l.text_colour)) {
            l.text_colour = *alone;
            words_ = wanted;
            l.text_shade = {wanted.r >> 2, wanted.g >> 2, wanted.b >> 2};
        } else {
            l.text_colour = places.entry(l.text_colour);
            still_ = true;
        }
    }
    if (l.page_panel && ui::is_own_colour(l.page_panel->colour)) {
        l.page_panel->colour = places.entry(l.page_panel->colour);
        ground_ = places.palette().colors[static_cast<std::size_t>(l.page_panel->colour)];
    }
}

std::array<int, 3> ending_screen::colour(int entry) const {
    const auto& c = dac_[static_cast<std::size_t>(entry)];
    return {c[0] & 63, c[1] & 63, c[2] & 63}; // (the DAC takes six bits of what it is given)
}

void ending_screen::layout_page() {
    // The original adds the words to a line and breaks it at the last space before it is full.
    const auto& font = assets_.font;
    const int line_step = font.rows_in_units();
    // (A line is measured in the font's own pixels: a width in units is that many of them.)
    const auto room_of = [&](int width) { return std::max(1, width) * std::max(1, font.detail); };
    int room = room_of(assets_.layout.page.width);
    int y = 0; // (from the top of the words: they are put at their place as they are drawn)
    auto put = [&](const std::string& line) {
        lines_.push_back(line);
        line_y_.push_back(y);
        y += line_step;
    };
    auto paragraph = [&](const std::string& text) {
        std::string rest = text;
        for (;;) {
            int run = 0;
            std::size_t at = 0, last_space = 0;
            while (at < rest.size() && run < room) {
                run += font.advance(static_cast<unsigned char>(rest[at]));
                if (rest[at] == ' ')
                    last_space = at;
                ++at;
            }
            if (run < room)
                break;
            put(rest.substr(0, last_space));
            rest = rest.substr(std::min(last_space + 1, rest.size()));
        }
        put(rest);
        y += line_step; // (a blank line between paragraphs)
    };
    for (const auto& p : assets_.page.paragraphs)
        paragraph(p);
    put(assets_.page.prompt);
    if (!assets_.page.narration.empty()) {
        // (Hyperspeed sets it over the scene while the scene plays, broken the same way.)
        const auto keep_lines = std::move(lines_);
        const auto keep_y = std::move(line_y_);
        lines_.clear(), line_y_.clear();
        y = 0;
        room = room_of(assets_.layout.narration.width);
        paragraph(assets_.page.narration);
        narration_ = std::move(lines_);
        narration_y_ = std::move(line_y_);
        lines_ = keep_lines, line_y_ = keep_y;
    }
}

void ending_screen::move_stars() {
    const auto& field = assets_.layout.stars;
    flight::starfield::motion m;
    m.pitch = pitch_drift;
    m.field_width = field.width - 1, m.field_height = field.height - 1;
    stars_.step(*assets_.math, rng_, assets_.star_tables, m, field.width - 1, field.height - 1);
}

void ending_screen::compose() {
    stale_ = true;
    if (full_) // (made as it is drawn, for the display it is drawn on)
        return;
    const auto& l = assets_.layout;
    const int width = l.space.width, height = l.space.height;
    const auto put = [&](int x, int y, std::uint8_t v) {
        if (x >= 0 && x < width && y >= 0 && y < height)
            picture_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                     static_cast<std::size_t>(x)] = v;
    };
    std::fill(picture_.begin(), picture_.end(), std::uint8_t{0});
    for (int i = 0; i < stars_.size(); ++i) {
        const auto s = stars_.at(i);
        put(s.x * l.stars.spread + l.stars.centre.x, s.y * l.stars.spread + l.stars.centre.y,
            static_cast<std::uint8_t>(s.colour));
    }
    if (phase_ == phase::planet_in || phase_ == phase::fades || phase_ == phase::hold ||
        phase_ == phase::planet_out || phase_ == phase::closing_in || phase_ == phase::closing_wait) {
        const auto& planet = assets_.planet;
        for (int row = 0; row < planet.height; ++row)
            for (int col = 0; col < planet.width; ++col)
                if (const auto v =
                        planet.pixels[static_cast<std::size_t>(row * planet.width + col)];
                    v != 0)
                    put(l.planet.x + col, planet_y_ + row, v);
        return;
    }
    if (phase_ == phase::closing_scene)
        std::fill(picture_.begin(), picture_.end(), std::uint8_t{0}); // (no stars behind it)
    // (The scene's picture is the space's size; its corner goes where the layout says.)
    const auto& scene = scene_->image();
    for (int y = 0; y < scene.height; ++y)
        for (int x = 0; x < scene.width; ++x)
            if (const auto v = scene.pixels[static_cast<std::size_t>(y * scene.width + x)]; v != 0)
                put(l.scene.x + x, l.scene.y + y, v);
}

void ending_screen::compose_full(const ending_canvas::colours& of, bool in_entries) {
    const auto& l = assets_.layout;
    const auto& planet = assets_.planet;
    // (The entries whose colours change: the words', and those a palette picture's fades run on.)
    std::bitset<256> moving;
    const auto moves = [&moving](int first, int last) {
        for (int i = std::max(first, 0); i <= last && i < 256; ++i)
            moving.set(static_cast<std::size_t>(i));
    };
    moves(l.text_colour, l.text_colour);
    if (planet.format == content::pixel_format::indexed8) {
        moves(l.glow_first, l.glow_last);
        for (const auto& fade : l.fades)
            moves(fade.first, fade.last);
    }
    canvas_.begin(l.space, of, in_entries, moving);
    if (phase_ != phase::closing_scene) // (no stars behind it)
        for (int i = 0; i < stars_.size(); ++i) {
            const auto s = stars_.at(i);
            canvas_.dot(s.x * l.stars.spread + l.stars.centre.x,
                        s.y * l.stars.spread + l.stars.centre.y,
                        static_cast<std::uint8_t>(s.colour));
        }
    switch (phase_) {
    case phase::scene:
    case phase::page_in:
    case phase::page_wait:
    case phase::page_out:
    case phase::closing_scene:
        canvas_.lay(l.scene.x, l.scene.y, scene_->image());
        break;
    default:
        canvas_.lay(l.planet.x, planet_y_, planet);
        if (assets_.planet_glow)
            canvas_.lay(l.planet.x, planet_y_, *assets_.planet_glow, glow_);
        break;
    }
    stale_ = false;
}

void ending_screen::upload_text_colour(int level) {
    level_ = level;
    if (still_ || ui::is_own_colour(assets_.layout.text_colour))
        return;
    // (The words' colour, faded in steps of a 63rd of it.)
    const auto& shade = assets_.layout.text_shade;
    dac_[static_cast<std::size_t>(assets_.layout.text_colour)] = {
        u8_of(shade[0] * level / 63), u8_of(shade[1] * level / 63), u8_of(shade[2] * level / 63)};
}

void ending_screen::begin_page() {
    if (assets_.page.picture_only) { // (no words: the picture is all there is)
        begin_planet();
        return;
    }
    phase_ = phase::page_in;
    ticks_ = 0;
    upload_text_colour(0);
}

void ending_screen::begin_planet() {
    phase_ = phase::planet_in;
    ticks_ = 0;
    planet_y_ = assets_.layout.planet.start_y;
    step_clock_ = steps_ = 0;
    key_seen_ = false;
    glow_ = fade_ticks_ = 0;
    stale_ = true;
    if (assets_.planet.format == content::pixel_format::rgba8)
        return; // (its glow is a picture of its own)
    // The colours the planet's glow will grow from start black.
    for (int i = assets_.layout.glow_first; i <= assets_.layout.glow_last; ++i)
        dac_[static_cast<std::size_t>(i)] = {0, 0, 0};
}

// The colours between two entries are a gradient from the first to the last; the arithmetic is the
// original's (sixteenths in unsigned 16 bits, shared out by the count including both ends).
void ending_screen::gradient(int first, int last) {
    const auto count = static_cast<std::uint16_t>(last - first + 1);
    for (int c = 0; c < 3; ++c) {
        const int from = dac_[static_cast<std::size_t>(first)][static_cast<std::size_t>(c)];
        const int to = dac_[static_cast<std::size_t>(last)][static_cast<std::size_t>(c)];
        auto acc = static_cast<std::uint16_t>(from << 4);
        for (int e = first + 1; e < last; ++e) {
            const int rise = assets_.signed_colour_steps
                                 ? static_cast<std::int16_t>((to - from) * 16) / count
                                 : static_cast<std::uint16_t>((to - from) * 16) / count;
            acc = static_cast<std::uint16_t>(acc + rise);
            dac_[static_cast<std::size_t>(e)][static_cast<std::size_t>(c)] = u8_of(acc >> 4);
        }
    }
}

void ending_screen::begin_fades() {
    phase_ = phase::fades;
    // The fades the outcome runs, in two passes.
    const auto& l = assets_.layout;
    const auto v = static_cast<std::size_t>(
        std::clamp(assets_.variant, 0, std::max(0, static_cast<int>(l.outcomes.size()) - 1)));
    for (std::size_t p = 0; p < 2; ++p) {
        pass_[p].clear();
        if (v >= l.outcomes.size())
            continue;
        for (const int g : l.outcomes[v].passes[p]) {
            if (g < 0 || static_cast<std::size_t>(g) >= l.fades.size())
                continue;
            running r{};
            r.group = g;
            const auto& group = l.fades[static_cast<std::size_t>(g)];
            for (int c = 0; c < 3; ++c) {
                r.delta[c] = static_cast<std::int16_t>((group.to[static_cast<std::size_t>(c)] - group.from[static_cast<std::size_t>(c)]) * 16) / fade_steps;
                r.current[c] = group.from[static_cast<std::size_t>(c)] << 4;
            }
            pass_[p].push_back(r);
        }
    }
    pass_index_ = round_ = in_round_ = 0;
}

void ending_screen::end_fades() {
    glow_ = 255; // (also for an outcome that runs no fade)
    stale_ = true;
    if (assets_.page.closing_title.empty()) {
        phase_ = phase::hold;
        hold_left_ = hold_ticks;
    } else {
        phase_ = phase::closing_in;
        upload_text_colour(0);
    }
}

void ending_screen::leave_closing() {
    if (!assets_.closing_scene) {
        phase_ = phase::done;
        return;
    }
    const auto& space = assets_.layout.space;
    auto black = clear_picture_for(assets_.closing_scene, space);
    content::palette now;
    for (std::size_t i = 0; i < 256; ++i) {
        const auto k = colour(static_cast<int>(i));
        now.colors[i] = content::palette::from_vga6(u8_of(k[0]), u8_of(k[1]), u8_of(k[2]));
    }
    // (The animation brings its own picture to play over, when it is the space's size.)
    if (const auto& own = assets_.closing_scene->background;
        own && own->width == space.width && own->height == space.height)
        black = *own;
    black.pal = now;
    scene_ = std::make_unique<screens::animated_scene>(std::move(black), assets_.closing_scene);
    scene_->play_once();
    const auto& colours = scene_->image().pal->colors;
    for (std::size_t i = 0; i < 256; ++i)
        dac_[i] = {u8_of(colours[i].r >> 2), u8_of(colours[i].g >> 2), u8_of(colours[i].b >> 2)};
    phase_ = phase::closing_scene;
    step_clock_ = next_step_ = 0;
    compose();
}

void ending_screen::apply_group(int index) {
    // (A glow in full colour comes as the fades run, all of them together.)
    ++fade_ticks_;
    glow_ = fade_ticks_ * 255 / (fade_steps * static_cast<int>(pass_[0].size() + pass_[1].size()));
    stale_ = true;
    if (assets_.planet.format == content::pixel_format::rgba8)
        return;
    auto& r = pass_[pass_index_][static_cast<std::size_t>(index)];
    const auto& group = assets_.layout.fades[static_cast<std::size_t>(r.group)];
    for (int c = 0; c < 3; ++c)
        dac_[static_cast<std::size_t>(group.last)][static_cast<std::size_t>(c)] = u8_of(r.current[c] >> 4);
    gradient(group.first, group.last);
    for (int c = 0; c < 3; ++c)
        r.current[c] += r.delta[c];
}

std::string_view ending_screen::outcome_tune() const {
    return cues::ending_outcome[static_cast<std::size_t>(std::clamp(assets_.variant, 0, 2))];
}

ui::screen_action ending_screen::update(ui::screen_context& ctx) {
    const bool key = ctx.input.any_pressed();
    const auto& planet = assets_.layout.planet;
    if (!started_) {
        started_ = true;
        ctx.play(cues::ending_start);
        // (The outcome's tune is long to decode: it is begun now, and heard once the planet is up.
        // Where it would be decoded here and now, it is not: this scene would stand still.)
        if (ctx.sound && ctx.sound->decodes_in_background())
            ctx.prepare(outcome_tune());
    }
    switch (phase_) {
    case phase::scene: {
        if (narrating_ != narration_fade::none) {
            const bool in = narrating_ == narration_fade::in;
            upload_text_colour(in ? level_ + 1 : level_ - 1);
            if (level_ == (in ? 63 : 0)) {
                narrating_ = narration_fade::none;
                if (!in) {
                    ctx.play(cues::ending_page);
                    begin_page();
                }
            }
            break;
        }
        ++ticks_;
        const int clock = static_cast<int>(static_cast<long long>(ticks_) * clock_scale / clock_div);
        // A key ends a scene with words under it once they have been set. Without them the scene
        // plays to its end, unless it has none: a key ends that one too.
        bool leave = key && (narration_.empty() ? assets_.scene->endless
                                                : scene_steps_ > narration_from_step + 1);
        // (Each step is two ticks of the PC's clock.)
        while (!leave && clock >= next_step_) {
            next_step_ += 2;
            for (std::size_t i = 0; i < scene_sound_steps.size(); ++i)
                if (scene_steps_ == scene_sound_steps[i])
                    ctx.play(cues::ending_scene[i]);
            if (scene_steps_ == drift_steps)
                drifting_ = false;
            if (drifting_)
                move_stars();
            if (scene_->finished()) {
                leave = true;
                break;
            }
            scene_->step();
            ++scene_steps_;
            compose();
            if (scene_->finished())
                leave = true;
            if (!narration_.empty() && scene_steps_ == narration_from_step + 1) {
                narrating_ = narration_fade::in;
                break;
            }
        }
        if (leave) {
            if (!narration_.empty() && level_ > 0) {
                narrating_ = narration_fade::out;
            } else {
                ctx.play(cues::ending_page);
                begin_page();
            }
        }
        break;
    }
    case phase::page_in:
        if (++ticks_ >= fade_steps) {
            upload_text_colour(63);
            phase_ = phase::page_wait;
        } else {
            upload_text_colour(ticks_);
        }
        break;
    case phase::page_wait:
        if (key) {
            phase_ = phase::page_out;
            ticks_ = 0;
        }
        break;
    case phase::page_out:
        if (++ticks_ >= fade_steps) {
            upload_text_colour(0);
            begin_planet();
        } else {
            upload_text_colour(63 - ticks_);
        }
        break;
    case phase::planet_in:
    case phase::planet_out: {
        const bool out = phase_ == phase::planet_out;
        key_seen_ = key_seen_ || key;
        // One step in a tick and a half of the PC's clock.
        ++step_clock_;
        const int due = static_cast<int>(static_cast<long long>(step_clock_) * clock_scale * 2 / clock_div) / 3;
        while (steps_ < due && (phase_ == phase::planet_in || phase_ == phase::planet_out)) {
            ++steps_;
            move_stars();
            compose();
            if (!out) {
                if (planet_y_ - 1 <= planet.stop_y) {
                    // The outcome's tune plays first, and the colours wait for its end (at most a minute).
                    ctx.play(outcome_tune());
                    phase_ = phase::tune;
                    ticks_ = 0;
                } else {
                    --planet_y_;
                }
            } else {
                if ((key_seen_ && planet_y_ < 0) || planet_y_ - 1 <= planet.gone_y)
                    phase_ = phase::done;
                else
                    --planet_y_;
            }
        }
        break;
    }
    case phase::tune:
        if (!ctx.sound || ctx.sound->closing_tune_done() || ++ticks_ > 70 * 60)
            begin_fades();
        break;
    case phase::fades: {
        while (pass_index_ < 2 && pass_[pass_index_].empty())
            ++pass_index_;
        if (pass_index_ >= 2) {
            end_fades();
            break;
        }
        // One group a tick (the original waits for the screen to take each colour change).
        const int n = static_cast<int>(pass_[pass_index_].size());
        apply_group(in_round_);
        if (++in_round_ >= n) {
            in_round_ = 0;
            if (++round_ >= fade_steps) {
                round_ = 0;
                if (++pass_index_ >= 2)
                    end_fades();
            }
        }
        break;
    }
    case phase::hold:
        if (key || --hold_left_ <= 0) {
            phase_ = phase::planet_out;
            ticks_ = 0;
            step_clock_ = 0;
            planet_y_ = planet.stop_y;
            steps_ = step_clock_ = 0;
            key_seen_ = false;
        }
        break;
    case phase::closing_in:
        upload_text_colour(level_ + 1);
        if (level_ == 63)
            phase_ = phase::closing_wait;
        break;
    case phase::closing_wait:
        if (key)
            leave_closing();
        break;
    case phase::closing_scene: {
        ++step_clock_;
        const int clock = static_cast<int>(static_cast<long long>(step_clock_) * clock_scale / clock_div);
        if (key)
            phase_ = phase::done;
        while (phase_ == phase::closing_scene && clock >= next_step_) {
            next_step_ += 2;
            scene_->step();
            compose();
            if (scene_->finished())
                phase_ = phase::done;
        }
        break;
    }
    case phase::done:
        break;
    }
    if (phase_ == phase::done) {
        ctx.play(cues::silence);
        return assets_.title ? ui::screen_action::restart(assets_.title()) : ui::screen_action::pop();
    }
    return ui::screen_action::none();
}

void ending_screen::veil(render::renderer& r, const render::rect& area) {
    const auto& space = assets_.layout.space;
    const int left = std::max(area.x, 0), top = std::max(area.y, 0);
    const int right = std::min(area.x + area.w, space.width),
              bottom = std::min(area.y + area.h, space.height);
    if (level_ >= 63 || left >= right || top >= bottom)
        return;
    r.draw_sprite(
        {}, left, top,
        canvas_.part(left, top, right - left, bottom - top, u8_of((63 - level_) * 255 / 63)));
}

void ending_screen::draw(ui::screen_context& ctx) {
    const auto& l = assets_.layout;
    auto& r = ctx.renderer;
    std::array<content::rgb, 256> colours;
    for (std::size_t i = 0; i < 256; ++i) {
        const auto c = colour(static_cast<int>(i));
        colours[i] = content::palette::from_vga6(static_cast<std::uint8_t>(c[0]), static_cast<std::uint8_t>(c[1]),
                                                 static_cast<std::uint8_t>(c[2]));
    }
    // (The colours that are no entries are these to the last bit. The closing scene has its own.)
    if (phase_ != phase::closing_scene) {
        if (ground_)
            colours[static_cast<std::size_t>(l.page_panel->colour)] = *ground_;
        if (words_ && !ui::is_own_colour(l.text_colour))
            colours[static_cast<std::size_t>(l.text_colour)] = {u8_of(words_->r * level_ / 63),
                                                                u8_of(words_->g * level_ / 63),
                                                                u8_of(words_->b * level_ / 63)};
    }
    // (Over a picture in full colour the words fade in themselves, not their colour from black.)
    const bool veiled = full_ && r.draws_full_colour();
    if (veiled && !still_ && !ui::is_own_colour(l.text_colour))
        colours[static_cast<std::size_t>(l.text_colour)] =
            words_.value_or(content::palette::from_vga6(
                u8_of(l.text_shade[0]), u8_of(l.text_shade[1]), u8_of(l.text_shade[2])));
    r.set_palette(0, colours);
    r.clear(0, 0);
    if (full_) {
        const bool in_entries = !r.draws_full_colour();
        if (stale_ || in_entries != (canvas_.picture().format == content::pixel_format::indexed8))
            compose_full(colours, in_entries);
        r.draw_sprite({}, 0, 0, canvas_.picture());
        if (level_ == 0)
            return;
    } else {
        content::image shot;
        shot.width = l.space.width, shot.height = l.space.height;
        shot.pixels = picture_;
        r.draw_sprite({}, 0, 0, shot);
        if (still_ && level_ == 0)
            return;
    }
    render::text_style style;
    style.fg = render::ink(l.text_colour);
    if (style.fg.is_own() && !veiled)
        style.fg = content::rgb{u8_of(words_->r * level_ / 63), u8_of(words_->g * level_ / 63),
                                u8_of(words_->b * level_ / 63)};
    render::rect inked; // (what the words and their ground take of the picture)
    const auto takes = [&inked](const render::rect& a) {
        if (inked.w == 0) {
            inked = a;
            return;
        }
        const int right = std::max(inked.x + inked.w, a.x + a.w),
                  bottom = std::max(inked.y + inked.h, a.y + a.h);
        inked.x = std::min(inked.x, a.x), inked.y = std::min(inked.y, a.y);
        inked.w = right - inked.x, inked.h = bottom - inked.y;
    };
    const auto say = [&](const content::font& font, int x, int y, const std::string& words) {
        r.draw_text({}, font, style, x, y, words);
        // (with room for a letter that leans or hangs out of its cell)
        const int high = font.rows_in_units();
        takes({x - high, y - high, r.text_width(font, words) + 2 * high, 3 * high});
    };
    if (phase_ == phase::scene && scene_steps_ >= narration_from_step && !narration_.empty())
        for (std::size_t i = 0; i < narration_.size(); ++i)
            say(assets_.font, l.narration.at.x, l.narration.at.y + narration_y_[i], narration_[i]);
    if (phase_ == phase::closing_in || phase_ == phase::closing_wait) {
        say(assets_.title_font, l.closing_title.x, l.closing_title.y, assets_.page.closing_title);
        say(assets_.font, l.closing_line.x, l.closing_line.y, assets_.page.closing_line);
    }
    if (phase_ == phase::page_in || phase_ == phase::page_wait || phase_ == phase::page_out) {
        if (l.page_panel) {
            // The ground the words are read on, and its frame in their colour.
            const auto& g = *l.page_panel;
            // (With a foot, it ends that far under the last line, if that is above its bottom.)
            int height = g.height;
            if (g.foot >= 0 && !line_y_.empty())
                height = std::clamp(l.page.at.y + line_y_.back() + assets_.font.rows_in_units() +
                                        g.foot - g.y,
                                    1, g.height);
            r.fill_rect({}, {render::ink(g.colour)}, {g.x, g.y, g.width, height});
            takes({g.x, g.y, g.width, height});
            const int e = std::min({g.edge, g.width / 2, height / 2});
            if (e > 0) {
                const render::pen ink{style.fg};
                r.fill_rect({}, ink, {g.x, g.y, g.width, e});
                r.fill_rect({}, ink, {g.x, g.y + height - e, g.width, e});
                r.fill_rect({}, ink, {g.x, g.y + e, e, height - 2 * e});
                r.fill_rect({}, ink, {g.x + g.width - e, g.y + e, e, height - 2 * e});
            }
        }
        if (l.page_heading && !assets_.page.closing_title.empty())
            say(assets_.title_font, l.page_heading->x, l.page_heading->y,
                assets_.page.closing_title);
        for (std::size_t i = 0; i < lines_.size(); ++i)
            say(assets_.font, l.page.at.x, l.page.at.y + line_y_[i], lines_[i]);
    }
    if (veiled)
        veil(r, inked);
}

} // namespace starspeed::games::common
