#include "games/common/campaign/old_ending_screen.h"

#include "games/common/audio/cue_names.h"
#include "games/common/hooks/game_data.h"
#include "games/common/ui/ui.h"

#include <algorithm>

namespace starspeed::games::common {

namespace {
constexpr int width = 320, height = 200;
constexpr int centre_x = 159, centre_y = 99; // the middle the stars are measured from
constexpr int text_pen = 10;
constexpr int narration_top = 20, narration_from_step = 0x33;
constexpr int closing_title_x = 0x5F, closing_line_y = 0xBE;
constexpr int pitch_drift = -65;  // the stars' slide, in 64ths of a pixel a frame
constexpr int drift_steps = 0x34; // ... for this many steps of the scene
constexpr int planet_x = 0x28, planet_start = 0x7D, planet_stop = 1, planet_gone = -200;
constexpr int fade_steps = 64; // the page's colour, and each colour fade
// The steps of the scene at which its tune goes on to its next part.
constexpr std::array<int, cues::ending_scene.size()> scene_sound_steps{0x142, 0x17C, 0x1B6, 0x1F0};
// Times, in the simulation's ticks: the scene steps once in two ticks of the PC's clock (18.2 Hz),
// the planet moves once in a tick and a half of it, and it is held for about ten and a half
// seconds. (Measured against the original's recording.)
constexpr long long clock_scale = 182065, clock_div = 700000;
constexpr int hold_ticks = 738;

std::uint8_t u8_of(int v) {
    return static_cast<std::uint8_t>(v);
}
} // namespace

old_ending_screen::old_ending_screen(assets a, core::shared_rng chance)
    : assets_(std::move(a)), rng_(std::move(chance)),
      picture_(static_cast<std::size_t>(width * height)) {
    content::image black;
    black.width = width, black.height = height;
    black.pixels.assign(static_cast<std::size_t>(width * height), 0);
    black.pal = assets_.palette_picture.pal;
    scene_ = std::make_unique<screens::animated_scene>(std::move(black), assets_.scene);
    scene_->play_once();
    const auto& colours = scene_->image().pal->colors;
    for (std::size_t i = 0; i < 256; ++i)
        dac_[i] = {u8_of(colours[i].r >> 2), u8_of(colours[i].g >> 2), u8_of(colours[i].b >> 2)};
    dac_[text_pen] = {0, 0, 0};
    stars_.scatter(rng_, assets_.star_tables, width, height);
    layout_page();
    compose();
}

std::array<int, 3> old_ending_screen::colour(int entry) const {
    const auto& c = dac_[static_cast<std::size_t>(entry)];
    return {c[0] & 63, c[1] & 63, c[2] & 63}; // (the DAC takes six bits of what it is given)
}

void old_ending_screen::layout_page() {
    // The original adds the words to a line and breaks it at the last space before it is full.
    const auto& font = assets_.font;
    const int line_step = font.rows_in_units();
    // (A line is measured in the font's own pixels: the page's width is that many of them.)
    const int room = width * std::max(1, font.detail);
    int y = 0;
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
        // (Hyperspeed sets it from the twenty-first line down while the scene plays, broken the
        // same way.)
        const auto keep_lines = std::move(lines_);
        const auto keep_y = std::move(line_y_);
        lines_.clear(), line_y_.clear();
        y = narration_top;
        paragraph(assets_.page.narration);
        narration_ = std::move(lines_);
        narration_y_ = std::move(line_y_);
        lines_ = keep_lines, line_y_ = keep_y;
    }
}

void old_ending_screen::move_stars() {
    flight::starfield::motion m;
    m.pitch = pitch_drift;
    m.field_width = width - 1, m.field_height = height - 1;
    stars_.step(*assets_.math, rng_, assets_.star_tables, m, width - 1, height - 1);
}

void old_ending_screen::compose() {
    std::fill(picture_.begin(), picture_.end(), std::uint8_t{0});
    for (int i = 0; i < flight::starfield::count; ++i) {
        const auto s = stars_.at(i);
        const int x = s.x + centre_x, y = s.y + centre_y;
        if (x >= 0 && x < width && y >= 0 && y < height)
            picture_[static_cast<std::size_t>(y * width + x)] = static_cast<std::uint8_t>(s.colour);
    }
    if (phase_ == phase::planet_in || phase_ == phase::fades || phase_ == phase::hold ||
        phase_ == phase::planet_out || phase_ == phase::closing_in ||
        phase_ == phase::closing_wait) {
        const auto& planet = assets_.planet;
        for (int row = 0; row < planet.height; ++row) {
            const int y = planet_y_ + row;
            if (y < 0 || y >= height)
                continue;
            for (int col = 0; col < planet.width; ++col) {
                const int x = planet_x + col;
                const auto v = planet.pixels[static_cast<std::size_t>(row * planet.width + col)];
                if (v != 0 && x >= 0 && x < width)
                    picture_[static_cast<std::size_t>(y * width + x)] = v;
            }
        }
        return;
    }
    if (phase_ == phase::closing_scene)
        std::fill(picture_.begin(), picture_.end(), std::uint8_t{0}); // (no stars behind it)
    const auto& scene = scene_->image().pixels;
    for (std::size_t i = 0; i < picture_.size(); ++i)
        if (scene[i] != 0)
            picture_[i] = scene[i];
}

void old_ending_screen::upload_text_colour(int level) {
    level_ = level;
    dac_[text_pen] = {0, u8_of(level), 0};
}

void old_ending_screen::begin_page() {
    phase_ = phase::page_in;
    ticks_ = 0;
    upload_text_colour(0);
}

void old_ending_screen::begin_planet() {
    phase_ = phase::planet_in;
    ticks_ = 0;
    planet_y_ = planet_start;
    step_clock_ = steps_ = 0;
    key_seen_ = false;
    // The colours the planet's glow will grow from start black.
    for (int i = 0x40; i <= 0x5F; ++i)
        dac_[static_cast<std::size_t>(i)] = {0, 0, 0};
}

// The colours between two entries are a gradient from the first to the last; the arithmetic is the
// original's (sixteenths in unsigned 16 bits, shared out by the count including both ends).
void old_ending_screen::gradient(int first, int last) {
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

void old_ending_screen::begin_fades() {
    phase_ = phase::fades;
    // The groups each outcome runs: first three or four at once, then three.
    static const int by_variant[3][2][4] = {{{9, 11, 7, -1}, {10, 12, 8, -1}},
                                            {{3, 5, 1, -1}, {4, 6, 2, -1}},
                                            {{3, 5, 1, 0}, {4, 6, 2, -1}}};
    const int v = std::clamp(assets_.variant, 0, 2);
    for (int p = 0; p < 2; ++p) {
        pass_[p].clear();
        for (const int g : by_variant[v][p]) {
            if (g < 0)
                continue;
            running r{};
            r.group = g;
            const auto& group = assets_.groups[static_cast<std::size_t>(g)];
            for (int c = 0; c < 3; ++c) {
                r.delta[c] = static_cast<std::int16_t>((group.to[static_cast<std::size_t>(c)] -
                                                        group.from[static_cast<std::size_t>(c)]) *
                                                       16) /
                             fade_steps;
                r.current[c] = group.from[static_cast<std::size_t>(c)] << 4;
            }
            pass_[p].push_back(r);
        }
    }
    pass_index_ = round_ = in_round_ = 0;
}

void old_ending_screen::end_fades() {
    if (assets_.page.closing_title.empty()) {
        phase_ = phase::hold;
        hold_left_ = hold_ticks;
    } else {
        phase_ = phase::closing_in;
        upload_text_colour(0);
    }
}

void old_ending_screen::leave_closing() {
    if (!assets_.closing_scene) {
        phase_ = phase::done;
        return;
    }
    content::image black;
    black.width = width, black.height = height;
    black.pixels.assign(static_cast<std::size_t>(width * height), 0);
    content::palette now;
    for (std::size_t i = 0; i < 256; ++i) {
        const auto k = colour(static_cast<int>(i));
        now.colors[i] = content::palette::from_vga6(u8_of(k[0]), u8_of(k[1]), u8_of(k[2]));
    }
    // (The animation brings its own picture to play over.)
    if (const auto& own = assets_.closing_scene->background;
        own && own->width == width && own->height == height)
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

void old_ending_screen::apply_group(int index) {
    auto& r = pass_[pass_index_][static_cast<std::size_t>(index)];
    const auto& group = assets_.groups[static_cast<std::size_t>(r.group)];
    for (int c = 0; c < 3; ++c)
        dac_[static_cast<std::size_t>(group.last)][static_cast<std::size_t>(c)] =
            u8_of(r.current[c] >> 4);
    gradient(group.first, group.last);
    for (int c = 0; c < 3; ++c)
        r.current[c] += r.delta[c];
}

ui::screen_action old_ending_screen::update(ui::screen_context& ctx) {
    const bool key = ctx.input.any_pressed();
    if (!started_) {
        started_ = true;
        ctx.play(cues::ending_start);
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
        const int clock =
            static_cast<int>(static_cast<long long>(ticks_) * clock_scale / clock_div);
        // A key ends only a scene with words under it, and only once they have been set; without
        // them the scene plays to its end.
        bool leave = key && !narration_.empty() && scene_steps_ > narration_from_step + 1;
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
        const int due =
            static_cast<int>(static_cast<long long>(step_clock_) * clock_scale * 2 / clock_div) / 3;
        while (steps_ < due && (phase_ == phase::planet_in || phase_ == phase::planet_out)) {
            ++steps_;
            move_stars();
            compose();
            if (!out) {
                if (planet_y_ - 1 <= planet_stop) {
                    // The outcome's tune plays first, and the colours wait for its end (at most a
                    // minute).
                    ctx.play(cues::ending_outcome[static_cast<std::size_t>(
                        std::clamp(assets_.variant, 0, 2))]);
                    phase_ = phase::tune;
                    ticks_ = 0;
                } else {
                    --planet_y_;
                }
            } else {
                if ((key_seen_ && planet_y_ < 0) || planet_y_ - 1 <= planet_gone)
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
        auto& pass = pass_[pass_index_];
        // One group a tick (the original waits for the screen to take each colour change).
        const int n = static_cast<int>(pass.size());
        if (n == 0) {
            end_fades();
            break;
        }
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
            planet_y_ = planet_stop;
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
        const int clock =
            static_cast<int>(static_cast<long long>(step_clock_) * clock_scale / clock_div);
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
        return assets_.title ? ui::screen_action::restart(assets_.title())
                             : ui::screen_action::pop();
    }
    return ui::screen_action::none();
}

void old_ending_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    std::array<content::rgb, 256> colours;
    for (std::size_t i = 0; i < 256; ++i) {
        const auto c = colour(static_cast<int>(i));
        colours[i] = content::palette::from_vga6(static_cast<std::uint8_t>(c[0]),
                                                 static_cast<std::uint8_t>(c[1]),
                                                 static_cast<std::uint8_t>(c[2]));
    }
    r.set_palette(0, colours);
    r.clear(0, 0);
    content::image shot;
    shot.width = width, shot.height = height;
    shot.pixels = picture_;
    r.draw_sprite({}, 0, 0, shot);
    if (phase_ == phase::scene && scene_steps_ >= narration_from_step && !narration_.empty()) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(text_pen);
        for (std::size_t i = 0; i < narration_.size(); ++i)
            r.draw_text({}, assets_.font, style, 0, narration_y_[i], narration_[i]);
    }
    if (phase_ == phase::closing_in || phase_ == phase::closing_wait) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(text_pen);
        r.draw_text({}, assets_.title_font, style, closing_title_x, 1, assets_.page.closing_title);
        r.draw_text({}, assets_.font, style, 0, closing_line_y, assets_.page.closing_line);
    }
    if (phase_ == phase::page_in || phase_ == phase::page_wait || phase_ == phase::page_out) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(text_pen);
        for (std::size_t i = 0; i < lines_.size(); ++i)
            r.draw_text({}, assets_.font, style, 0, line_y_[i], lines_[i]);
    }
}

} // namespace starspeed::games::common
