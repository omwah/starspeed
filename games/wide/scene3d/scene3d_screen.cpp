// The screen of a 3D scene (see the header).
#include "games/wide/scene3d/scene3d_screen.h"

#include "core/frame_stages.h"
#include "core/words.h"
#include "games/common/audio/cue_names.h"
#include "games/common/flight/projection.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/space3d/view.h"
#include "games/common/ui/colour_places.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/scene3d/scene3d_hold.h"
#include "games/wide/scene3d/scene3d_poses.h"
#include "games/wide/screens/cinematic_camera.h"
#include "games/wide/screens/dust_between.h"
#include "games/wide/screens/fight_view_wide.h"
#include "games/wide/screens/free_input.h"
#include "games/wide/screens/photo.h"
#include "games/wide/screens/real_turns.h"
#include "games/wide/screens/wide_marks.h"
#include "render/renderer.h"
#include "render/surface.h"

#include <algorithm>
#include <charconv>
#include <numbers>
#include <span>
#include <utility>

namespace starspeed::games::scene3d {

// ---- the model sets
// -------------------------------------------------------------------------------

core::result<found_model> model_table::find(std::string_view set, std::string_view entry) {
    const std::string named(set);
    auto at = places_.find(named);
    std::shared_ptr<const formats::model_catalog> catalog;
    if (at == places_.end()) {
        catalog = from_.catalog ? from_.catalog(set) : nullptr;
        if (!catalog) {
            if (const auto why = from_.fault ? from_.fault(set) : std::string(); !why.empty())
                return core::fail(core::errc::bad_format,
                                  core::tr("scene3d_screen.model_set_cannot_read", {named, why}));
            return core::fail(core::errc::not_found,
                              core::tr("scene3d_screen.game_has_no_model_set", {named}));
        }
        if (catalogs_.size() >= 256)
            return core::fail(core::errc::invalid,
                              core::tr("scene3d_screen.scenes_bodies_256_model_sets"));
    } else {
        catalog = catalogs_[static_cast<std::size_t>(at->second)];
    }
    const auto names = from_.names ? from_.names(set) : std::vector<std::pair<std::string, int>>{};
    int object = -1, radius = 40;
    for (std::size_t i = 0; i < names.size(); ++i)
        if (names[i].first == entry) {
            object = static_cast<int>(i);
            radius = std::max(1, names[i].second);
        }
    if (object < 0) {
        int number = -1;
        const auto* end = entry.data() + entry.size();
        if (const auto read = std::from_chars(entry.data(), end, number);
            read.ec != std::errc{} || read.ptr != end)
            number = -1;
        object = number;
        if (object >= 0 && static_cast<std::size_t>(object) < names.size())
            radius = std::max(1, names[static_cast<std::size_t>(object)].second);
    }
    if (object < 0 || static_cast<std::size_t>(object) >= catalog->objects.size() || object > 127 ||
        catalog->objects[static_cast<std::size_t>(object)].detail.empty())
        return core::fail(core::errc::not_found, core::tr("scene3d_screen.model_set_has_no_mesh",
                                                          {named, std::string(entry)}));
    if (at == places_.end()) {
        at = places_.emplace(named, static_cast<int>(catalogs_.size())).first;
        catalogs_.push_back(std::move(catalog));
    }
    return found_model{static_cast<std::uint16_t>(at->second << 8 | object), radius};
}

std::vector<const formats::model_catalog*> model_table::catalogs() const {
    std::vector<const formats::model_catalog*> out;
    for (const auto& c : catalogs_)
        out.push_back(c.get());
    return out;
}

core::result<std::shared_ptr<const supply::model_moves>>
model_table::moves(std::string_view set, std::string_view entry) {
    const std::string named = std::string(set) + ":" + std::string(entry);
    auto at = moves_.find(named);
    if (at == moves_.end()) {
        auto read = from_.moves ? from_.moves(set, entry)
                                : core::result<std::shared_ptr<const supply::model_moves>>(
                                      std::make_shared<const supply::model_moves>());
        at = moves_.emplace(named, std::move(read)).first;
    }
    return at->second;
}

model_finder model_table::finder() {
    return [this](std::string_view set, std::string_view entry) { return find(set, entry); };
}

screens::cockpit_layout::plain_place cockpit_plain_place(const screens::cockpit_layout& layout) {
    auto p = layout.plain;
    const int w = layout.space.width, h = layout.space.height;
    // (A place a layout gives is in its own space's units already, as a fight reads it; only the
    // one left as it comes, which is the 320x200 game's, is carried into another space.)
    if ((w == 320 && h == 200) || w <= 0 || h <= 0 ||
        !(p == screens::cockpit_layout::plain_place{}))
        return p;
    p.view_w = p.view_w * w / 320, p.text_x = p.text_x * w / 320;
    p.view_h = p.view_h * h / 200, p.banner_y = p.banner_y * h / 200;
    for (auto& line : p.lines)
        line = line * h / 200;
    return p;
}

// ---- the screen
// -----------------------------------------------------------------------------------

namespace {

/// How long the sounds a scene leaves playing take to fall silent as it ends: a short fade.
constexpr double end_fade_seconds = 0.1;

/// The first of the palette's entries that are the toolkit's own colours.
constexpr std::size_t toolkit_first = 240;

/// What a cockpit's readings show in place of the ship's: its hull and shields, and its lamps (as
/// a fight has them, the lamp of the window looked out of, where the script gives none).
screens::cockpit_panel::shown_instead
instead_of(const cockpit_readings& readings, const screens::cockpit_layout& layout, int window) {
    screens::cockpit_panel::shown_instead instead;
    instead.hull = readings.hull;
    if (readings.shields)
        instead.shield_front = (*readings.shields)[0], instead.shield_back = (*readings.shields)[1];
    std::vector<int> lamps;
    if (readings.lamps)
        for (const bool lit : *readings.lamps)
            lamps.push_back(lit ? 1 : 0);
    else
        for (int i = 0; i < layout.indicator_count; ++i)
            lamps.push_back(layout.indicators[static_cast<std::size_t>(i)].index == window ? 1 : 0);
    instead.lamps = std::move(lamps);
    return instead;
}

/// What the compass of a cockpit's readings shows, in the compass dial's units.
screens::compass_reading compass_of(const cockpit_readings& readings) {
    screens::compass_reading out;
    if (!readings.compass)
        return out;
    const auto& c = *readings.compass;
    out.chosen = true;
    out.bearing = ((c.bearing % 360 + 360) % 360) * 65536 / 360;
    out.elevation = std::clamp(c.elevation, -90, 90) * 16384 / 90;
    out.in_sight = c.in_sight;
    out.name = c.name;
    return out;
}

} // namespace

screen::screen(assets a)
    : assets_(std::move(a)), name_("scene3d." + assets_.script->name()),
      painter_(present::make_painter(assets_.presentation, *assets_.trig)),
      compositor_(assets_.layout, true), view_(*painter_, compositor_) {
    scheme_ = ui::scheme_finder(assets_.menu_scheme);
    const auto& l = assets_.layout;
    for (int i = 0; i < 256; ++i)
        colours_[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    // The sky's and the dust's colours: the layout's, or a few greys of the toolkit's.
    const auto resolve = [](const screens::layer_colours& own,
                            std::array<std::uint8_t, screens::layer_colours::most>& to,
                            int& count) {
        if (own.count > 0) {
            to = own.entries, count = own.count;
            return;
        }
        to = {248, 249, 250, 251, 255}, count = 5;
    };
    resolve(l.sky.colours, sky_entries_, sky_entry_count_);
    if (l.dust.colours.count > 0)
        resolve(l.dust.colours, dust_entries_, dust_entry_count_);
    else
        dust_entries_ = sky_entries_, dust_entry_count_ = sky_entry_count_;
    sky_.scatter(
        {std::max(l.sky.stars, 1), l.sky.seed, l.sky.bright, l.sky.band, sky_entry_count_});
    dust_.scatter({std::max(l.dust.count, 1), l.sky.seed + 1, l.dust.box, l.dust.near, l.dust.trail,
                   dust_entry_count_});
    // The blows and the blasts, with the pack's effects and their sprites.
    const auto& effects = assets_.scene->setup().effects;
    blows_.set_effects(effects);
    blows_.set_art(assets_.effects.sprites);
    bursts_.set_effects(effects);
    bursts_.set_art(assets_.effects.sprites);
}

screen::~screen() {
    // (Gone with a game left, or with the program: what it started stops. The launcher lets the
    // screens go before the sound's player.)
    stop_voices(sound_, end_fade_seconds);
    if (!over_ && assets_.script)
        assets_.script->drop();
}

void screen::stop_voices(audio::cue_player* sound, double seconds) {
    if (sound)
        for (const auto& [handle, voice] : voices_)
            sound->stop_voice(voice, seconds);
    voices_.clear();
}

bool screen::skip_pressed(const ui::screen_context& ctx) const {
    switch (assets_.script->options().skip) {
    case scene_options::skip_by::escape:
        return ctx.input.pressed("ui.back");
    case scene_options::skip_by::any:
        return ctx.input.pressed("ui.back") || ctx.input.any_pressed() ||
               ctx.input.pressed("ui.select");
    case scene_options::skip_by::none:
        return false;
    }
    return false;
}

void screen::play_sounds(ui::screen_context& ctx) {
    const int rate = std::max(1, assets_.scene->bodies().ticks_per_second());
    for (auto& order : assets_.scene->take_sounds()) {
        switch (order.what) {
        case sound_order::kind::start:
            if (order.cue.empty())
                break; // (a name the game has no sound of)
            if (const auto voice =
                    ctx.start_voice(order.cue, static_cast<double>(order.fade_ticks) / rate);
                voice != 0) {
                voices_[order.handle] = voice;
                sound_ = ctx.sound;
            }
            break;
        case sound_order::kind::stop:
            if (const auto at = voices_.find(order.handle); at != voices_.end()) {
                ctx.stop_voice(at->second, static_cast<double>(order.fade_ticks) / rate);
                voices_.erase(at);
            }
            break;
        case sound_order::kind::music: {
            const double seconds = static_cast<double>(order.fade_ticks) / rate;
            if (order.cue != "stop")
                ctx.play(order.cue, seconds);
            else if (seconds > 0)
                ctx.fade_music(seconds);
            else
                ctx.play(cues::silence);
            break;
        }
        }
    }
    // (A voice that has ended by itself is let go.)
    for (auto at = voices_.begin(); at != voices_.end();)
        at = ctx.sound && !ctx.voice_playing(at->second) ? voices_.erase(at) : std::next(at);
}

void screen::flush_log() {
    if (!assets_.scene->logging())
        return;
    for (const auto& line : assets_.scene->take_log())
        if (assets_.log)
            assets_.log("scene3d " + assets_.script->name() + ": " + line);
}

void screen::move_dust() {
    const auto& eye = assets_.scene->eye();
    const std::array<int, 3> now{eye.at.x >> 8, eye.at.y >> 8, eye.at.z >> 8};
    // (In the drive the specks go by the faster, as the cockpit's do: at the layout's pace for
    // the drive at its full rush, in step with the rush.)
    const auto& l = assets_.layout;
    int pace = 100;
    if (l.dust.drive_speed > 100)
        pace +=
            (l.dust.drive_speed - 100) * assets_.scene->drive_level(assets_.scene->tick()) / 100;
    if (dust_placed_) {
        // (In 64 bits: a camera placed far off times a fast pace is more than an int holds. The
        // specks go round in their box, so how far they went past it does not matter.)
        const auto went = [&](int k) {
            return static_cast<int>(std::int64_t{now[k] - dust_at_[k]} * pace / 100 % (1 << 24));
        };
        dust_.advance(went(0), went(1), went(2));
    }
    dust_pace_ = pace;
    dust_at_ = now;
    dust_placed_ = true;
}

std::optional<std::array<std::int32_t, 3>> screen::drive_way(int looked_out) const {
    const auto& scene = *assets_.scene;
    const auto& bodies = scene.bodies();
    // The body the drive goes along, or the one looked out of: the way it went in its last tick
    // (where the stars stream from its motion, as the layout says, and it moved), else its nose.
    // With neither, the way the view looks.
    const int along = scene.drive_along() >= 0 ? scene.drive_along() : looked_out;
    std::array<std::int64_t, 3> way{};
    if (along >= 0) {
        const auto went = bodies.went(along);
        const auto& facing = bodies.facing(along);
        if (assets_.layout.sky.streak_from_motion && (went.x != 0 || went.y != 0 || went.z != 0))
            way = {went.x, went.y, went.z};
        else
            way = {facing[1], facing[4], facing[7]};
    } else {
        const auto& facing = scene.eye().facing;
        way = {facing[1], facing[4], facing[7]};
    }
    // (Brought to a size the painter takes, the way kept.)
    const std::int64_t most = std::max({std::abs(way[0]), std::abs(way[1]), std::abs(way[2])});
    if (most == 0)
        return std::nullopt;
    constexpr std::int64_t size = std::int64_t{1} << 20;
    return std::array<std::int32_t, 3>{static_cast<std::int32_t>(way[0] * size / most),
                                       static_cast<std::int32_t>(way[1] * size / most),
                                       static_cast<std::int32_t>(way[2] * size / most)};
}

ui::screen_action screen::finish(ui::screen_context& ctx, bool skipped) {
    over_ = true;
    skipped_ = skipped;
    // (An error of its `on_skip` or `on_end` is one of the script's too.)
    if (failure_.empty())
        failure_ = assets_.script->error();
    // Its sounds stop (those the scripts' handlers ask for afterwards are theirs), the tune as it
    // says, and the colours are those it found.
    for (const auto& order : assets_.scene->take_sounds())
        if (order.what == sound_order::kind::music)
            ctx.play(order.cue == "stop" ? cues::silence : std::string_view(order.cue));
    stop_voices(sound_ ? sound_ : ctx.sound, end_fade_seconds);
    if (assets_.script->options().music_stops_after)
        ctx.play(cues::silence);
    if (found_palette_)
        ctx.renderer.set_palette(0,
                                 std::span<const content::rgb>(found_palette_->colors.data(), 256));
    flush_log();
    if (assets_.ended)
        assets_.ended(skipped);
    if (assets_.done)
        assets_.done(*this);
    return ui::screen_action::pop();
}

// ---- words and choices
// -----------------------------------------------------------------------------

int screen::across(int x) const {
    const int space = assets_.space.width, picture = assets_.layout.space.width;
    return space > 0 && space != picture
               ? static_cast<int>(static_cast<long long>(x) * picture / space)
               : x;
}

int screen::down(int y) const {
    const int space = assets_.space.height, picture = assets_.layout.space.height;
    return space > 0 && space != picture
               ? static_cast<int>(static_cast<long long>(y) * picture / space)
               : y;
}

const content::font& screen::font_of(const ui::screen_context& ctx, const std::string& name) {
    if (name.empty() || !assets_.font)
        return ctx.font;
    auto at = fonts_.find(name);
    if (at == fonts_.end())
        at = fonts_.emplace(name, assets_.font(name)).first;
    return at->second ? *at->second : ctx.font;
}

screen::box_base screen::base_of(const content::font& font, const ui::theme&) const {
    // (The measures of the default talk page for the body font, in the picture's units, as the
    // font is drawn in them; the words along the bottom, tall enough for a speaker's name and
    // three lines, the answers over them.)
    box_base b;
    const auto& picture = assets_.layout.space;
    b.text = std::max(1, font.rows_in_units());
    const int gap = picture.height >= 300 ? std::max(2, b.text / 4) : 1;
    b.row = b.text + gap;
    b.margin = std::max(6, picture.height / 40);
    b.pad = std::max(3, b.row / 3);
    b.button_h = b.row + 4;
    b.step = b.button_h + 2;
    const int h = 2 * b.pad + 4 * b.row;
    b.words = {b.margin, picture.height - b.margin - h, picture.width - 2 * b.margin, h};
    return b;
}

void screen::place_colours(render::renderer& r) {
    places_now_ = nullptr;
    if (r.draws_own_colours()) // (which draws them as they are)
        return;
    const auto& scene = *assets_.scene;
    std::vector<int> colours;
    const auto take = [&](ui::box_record look) {
        for (const int* const colour : ui::colours_of(look))
            colours.push_back(*colour);
    };
    std::bitset<256> used;
    for (const auto* o : scene.overlays(scene.shown_tick())) {
        if (o->what != overlay::kind::picture)
            colours.push_back(o->colour);
        else if (const auto picture = assets_.picture ? assets_.picture(o->text) : nullptr)
            used |= ui::entries_used(*picture);
    }
    for (const auto* said : scene.sayings(scene.shown_tick()))
        take(said->look);
    if (scene.choice())
        take(scene.choice()->look);
    if (std::ranges::none_of(colours, ui::is_own_colour))
        return;
    // (Asked of the renderer, which has the meshes still to draw: a pixel read would have them
    // drawn here and now. The stars' by name, so that the colours stay where they are as stars come
    // and go.)
    used |= r.entries_shown();
    for (int i = 0; i < sky_entry_count_; ++i)
        used.set(sky_entries_[static_cast<std::size_t>(i)]);
    for (int i = 0; i < dust_entry_count_; ++i)
        used.set(dust_entries_[static_cast<std::size_t>(i)]);
    places_now_ = &places_.in(r.palette(), used, std::move(colours));
    places_now_->show_over(r);
}

ui::box_record screen::in_picture(ui::box_record r) const {
    for (int* const colour : ui::colours_of(r))
        *colour = entry_of(*colour);
    // (Places and sizes are the scene's space's; a length as long in the picture.)
    const auto put = [](std::optional<int>& v, auto&& f) {
        if (v)
            v = f(*v);
    };
    put(r.x, [this](int v) { return across(v); });
    put(r.w, [this](int v) { return across(v); });
    put(r.width, [this](int v) { return across(v); });
    for (auto* v : {&r.y, &r.h, &r.step, &r.button_h, &r.bar_top, &r.bar_height, &r.padding})
        put(*v, [this](int u) { return down(u); });
    if (r.step && r.button_h)
        r.step = std::max(*r.step, *r.button_h);
    if (r.button_h)
        r.button_h = std::max(1, *r.button_h);
    if (r.step)
        r.step = std::max(1, *r.step);
    return r;
}

render::rect screen::words_area(const box_base& b) const {
    ui::words_box_look words;
    words.area = b.words;
    if (const auto* own = assets_.scene->boxes().find("words");
        own && own->kind == ui::box_kind::words)
        words = ui::apply(words, in_picture(*own));
    return words.area;
}

ui::words_box_look screen::words_look(const saying& said, const content::font& font,
                                      const ui::theme& colours) const {
    const auto b = base_of(font, colours);
    ui::words_box_look look;
    look.area = b.words;
    look.pad = b.pad, look.row = b.row, look.text = b.text;
    look.colour = colours.text.number(), look.speaker_colour = colours.highlight.number();
    look.pages_colour = colours.dim.number();
    look.panel = colours.panel.number(), look.frame = colours.frame.number();
    // (A line for the speaker's name only where there is one.)
    look.speaker = !said.speaker.empty();
    return ui::apply(look, in_picture(said.look));
}

ui::answer_list_look screen::answers_look(const choice_up& choice, const content::font& font,
                                          const ui::theme& colours) const {
    const auto b = base_of(font, colours);
    // (Over the words box, wherever the scene puts it.)
    const auto words = words_area(b);
    ui::answer_list_look look;
    // (As wide as the answers need, two thirds of the picture at the widest: a longer one goes on
    // in a second line. At the left, where the words begin.)
    look.x = b.margin;
    look.w = std::min(b.words.w, std::max(assets_.layout.space.width * 2 / 3, 200));
    look.rows = std::clamp(static_cast<int>(choice.answers.size()), 1, 4);
    look.button_h = b.button_h, look.step = b.step, look.pad = b.pad, look.text = b.text;
    look.row = b.row, look.inset = std::max(2, b.pad / 2);
    look.colour = colours.text.number(), look.dim = colours.dim.number();
    look.highlight = colours.highlight.number(),
    look.highlight_text = colours.highlight_text.number();
    look.button = colours.button.number(), look.frame = colours.frame.number();
    look.foot = words.y - b.margin;
    // (As many rows as there is room for over the words, the others scrolled to.)
    look.most_h = std::max(1, words.y - 2 * b.margin);
    look = ui::apply(look, in_picture(choice.look));
    if (look.most_h == 0) // (a corner or rows of the box's own: no further than the picture)
        look.most_h = std::max(1, look.foot ? *look.foot : assets_.layout.space.height - look.y);
    // (With a corner and no width of its own, no further than the picture's margin.)
    if (choice.look.x && !choice.look.w)
        look.w = std::clamp(assets_.layout.space.width - b.margin - look.x, 1, look.w);
    look.least_w = std::min(10 * b.text, look.w);
    return look;
}

screen::menu_window screen::menu_window_of(const choice_up& choice, int selected,
                                           const content::font& font,
                                           const ui::theme& colours) const {
    const auto b = base_of(font, colours);
    const auto words = words_area(b);
    menu_window w;
    auto& look = w.look;
    look.x = 2 * b.margin, look.width = b.words.w - 2 * b.margin, look.step = b.row;
    look.colours = colours;
    // (As wide as its lines need, where the box gives no width.)
    if (menu_widest_ > 0)
        look.width = std::min(look.width, std::max(menu_widest_ + 2 * b.pad, 10 * b.text));
    look = ui::apply(look, in_picture(choice.look));
    look.step = std::max(1, look.step);
    if (choice.look.x && !choice.look.width)
        look.width = std::clamp(assets_.layout.space.width - b.margin - look.x, 1, look.width);
    // (As many lines as there is room for, over the words or under the box's top; the others
    // scrolled to, the chosen one always shown.)
    const int count = static_cast<int>(choice.answers.size());
    const int room =
        choice.look.y ? assets_.layout.space.height - b.margin - look.y : words.y - 2 * b.margin;
    w.rows = std::clamp(room / look.step, 1, std::max(1, count));
    if (!choice.look.y)
        look.y = words.y - b.margin - w.rows * look.step;
    // (The lines shown move only as far as the chosen one needs.)
    w.first = menu_first_;
    if (selected < w.first)
        w.first = selected;
    if (selected >= w.first + w.rows)
        w.first = selected + 1 - w.rows;
    w.first = std::clamp(w.first, 0, std::max(0, count - w.rows));
    return w;
}

ui::scroll_bar screen::menu_bar(const menu_window& w, int count) const {
    // (Beside the lines, at their right.)
    const int wide = ui::scroll_bar_width(w.look.step, 0);
    const int x = std::min(w.look.x + w.look.width + 2, assets_.layout.space.width - wide);
    const auto top = w.look.bar_of(0), last = w.look.bar_of(w.rows - 1);
    return {{x, top.y, wide, last.y + last.h - top.y}, w.first, w.rows, count};
}

ui::menu_list_look screen::menu_look(const choice_up& choice, const content::font& font,
                                     const ui::theme& colours) const {
    return menu_window_of(choice, menu_list_.selected(), font, colours).look;
}

int screen::pages_of(const ui::screen_context& ctx, const saying& said) {
    const auto& font = font_of(ctx, said.look.font);
    return ui::words_box::pages(ctx.renderer, font, words_look(said, font, ctx.colors), said.text);
}

bool screen::wheel_is_the_answers(const ui::screen_context& ctx) {
    const auto& up = assets_.scene->choice();
    if (!up)
        return false;
    show_choice(ctx);
    const auto& in = ctx.input;
    const auto& font = font_of(ctx, up->look.font);
    if (up->look.kind == ui::box_kind::menu) {
        const auto w = menu_window_of(*up, menu_list_.selected(), font, ctx.colors);
        const auto top = w.look.bar_of(0), last = w.look.bar_of(w.rows - 1);
        return menu_bar(w, static_cast<int>(menu_list_.items().size())).needed() &&
               ui::inside({top.x, top.y, top.w, last.y + last.h - top.y}, in.pointer_x(),
                          in.pointer_y());
    }
    const auto at = answers_placed(ctx.renderer, *up, font, ctx.colors);
    return at.bar.needed() && ui::inside(at.area, in.pointer_x(), in.pointer_y());
}

bool screen::pages_take_input(const ui::screen_context& ctx) {
    const auto& in = ctx.input;
    const bool keys = in.pressed("ui.left") || in.pressed("ui.right") ||
                      in.code_pressed("key:pageup") || in.code_pressed("key:pagedown");
    const bool click = in.code_pressed("mouse:left");
    const bool wheel = ui::list_notches(in) != 0;
    if (!keys && !click && !wheel)
        return false;
    auto& scene = *assets_.scene;
    for (const auto* said : scene.sayings(scene.tick())) {
        const int pages = pages_of(ctx, *said);
        if (pages <= 1)
            continue;
        if (keys || (wheel && !wheel_is_the_answers(ctx)))
            return true;
        // (Asked of a copy: `turn_pages` turns the box itself.)
        const auto& font = font_of(ctx, said->look.font);
        auto box = words_shown(*said).box;
        if (click &&
            box.point(in, ctx.renderer, font, words_look(*said, font, ctx.colors), pages, false))
            return true;
    }
    return false;
}

screen::words_state& screen::words_shown(const saying& said) {
    auto& state = words_[said.box];
    if (state.serial != said.serial) {
        state.serial = said.serial;
        state.box.first_page();
    }
    return state;
}

bool screen::next_page(const ui::screen_context& ctx) {
    auto& scene = *assets_.scene;
    bool turned = false;
    for (const auto* said : scene.sayings(scene.tick())) {
        if (words_shown(*said).box.go_on(pages_of(ctx, *said)))
            turned = true;
    }
    return turned;
}

void screen::show_choice(const ui::screen_context& ctx) {
    const auto& up = assets_.scene->choice();
    if (!up || up->serial == choice_shown_)
        return;
    choice_shown_ = up->serial;
    std::vector<ui::menu::item> items;
    for (const auto& words : up->answers)
        items.push_back({words, true});
    // (The default answer is the one chosen as it comes up.)
    const int chosen = std::max(0, up->shown_as(up->fallback));
    if (up->look.kind == ui::box_kind::menu) {
        menu_list_.set_items(std::move(items));
        menu_list_.select(chosen);
        menu_first_ = 0, menu_widest_ = 0;
        const auto& font = font_of(ctx, up->look.font);
        for (const auto& item : menu_list_.items())
            menu_widest_ = std::max(menu_widest_, ctx.renderer.text_width(font, item.label));
    } else {
        answer_list_.set_items(std::move(items));
        answer_list_.select(chosen);
    }
}

void screen::answer_choice(ui::screen_context& ctx) {
    auto& scene = *assets_.scene;
    show_choice(ctx);
    const auto& up = *scene.choice();
    const auto number_of = [&](int shown) {
        return shown >= 0 && static_cast<std::size_t>(shown) < up.numbers.size()
                   ? up.numbers[static_cast<std::size_t>(shown)]
                   : up.fallback;
    };
    // (The one answer there is goes on through the pages of the words first.)
    const auto take = [&](int shown) {
        if (up.answers.size() != 1 || !next_page(ctx))
            scene.answer(number_of(shown));
    };
    if (assets_.answers) {
        // (No player: the next answer given, or the default where there is none, or it is not
        // shown.)
        int number = up.fallback;
        if (answered_ < assets_.answers->size()) {
            const int given = (*assets_.answers)[answered_++];
            if (up.shown_as(given) >= 0)
                number = given;
            else
                scene.note("the answer " + std::to_string(given) + " is not shown: the default");
        }
        choices_met_.push_back({up.name, up.numbers, up.fallback, number});
        scene.answer(number);
        return;
    }
    const auto& in = ctx.input;
    if (in.pressed("ui.back")) {
        scene.answer(up.fallback);
        return;
    }
    const auto& font = font_of(ctx, up.look.font);
    if (up.look.kind == ui::box_kind::menu) {
        // (The lines shown, as a list of their own for the pointer: what it chooses there is
        // chosen in the whole list. The wheel moves three lines.)
        const int count = static_cast<int>(menu_list_.items().size());
        const auto w = menu_window_of(up, menu_list_.selected(), font, ctx.colors);
        ui::menu_list shown;
        shown.set_items(std::vector<ui::menu::item>(menu_list_.items().begin() + w.first,
                                                    menu_list_.items().begin() +
                                                        std::min(count, w.first + w.rows)));
        shown.select(menu_list_.selected() - w.first);
        menu_first_ = w.first;
        // (A click on the scroll bar moves the choice as a notch of the wheel does, or a page.)
        if (const auto bar = menu_bar(w, count);
            in.code_pressed("mouse:left") && bar.on(in.pointer_x(), in.pointer_y())) {
            const int press = bar.press(in.pointer_x(), in.pointer_y());
            const int by = press == 2 || press == -2 ? press / 2 * w.rows : press * 3;
            menu_list_.select(std::clamp(menu_list_.selected() + by, 0, count - 1));
            menu_first_ = menu_window_of(up, menu_list_.selected(), font, ctx.colors).first;
            return;
        }
        const auto pointed = shown.point(in, w.look);
        if (shown.selected() != menu_list_.selected() - w.first)
            menu_list_.select(w.first + shown.selected());
        if (pointed.clicked) {
            if (pointed.line)
                take(w.first + *pointed.line);
            return;
        }
        if (const int notches = ui::list_notches(in); notches != 0)
            menu_list_.select(
                std::clamp(menu_list_.selected() + 3 * notches, 0, std::max(0, count - 1)));
        const bool chosen = menu_list_.handle(in) == ui::menu::result::chosen;
        menu_first_ = menu_window_of(up, menu_list_.selected(), font, ctx.colors).first;
        if (chosen)
            take(menu_list_.selected());
        return;
    }
    int chosen = -1;
    if (answer_list_.point(in, answers_placed(ctx.renderer, up, font, ctx.colors), chosen)) {
        if (chosen >= 0)
            take(chosen);
        return;
    }
    if (answer_list_.handle(in) == ui::menu::result::chosen)
        take(answer_list_.selected());
}

void screen::press_key(ui::screen_context& ctx) {
    auto& scene = *assets_.scene;
    if (assets_.answers) {
        scene.press_key();
        return;
    }
    const auto& in = ctx.input;
    // (What turns the pages of words that have more than one goes on with nothing.)
    if (((in.any_pressed() && !in.pressed("ui.back")) || in.code_pressed("mouse:left")) &&
        !pages_take_input(ctx))
        scene.press_key();
}

void screen::turn_pages(ui::screen_context& ctx) {
    auto& scene = *assets_.scene;
    for (const auto* said : scene.sayings(scene.tick())) {
        auto& state = words_shown(*said);
        state.box.handle(ctx.input);
        const auto& font = font_of(ctx, said->look.font);
        const int pages = pages_of(ctx, *said);
        state.box.point(ctx.input, ctx.renderer, font, words_look(*said, font, ctx.colors), pages,
                        !wheel_is_the_answers(ctx));
        state.box.hold(pages);
    }
}

void screen::draw_boxes(ui::screen_context& ctx) {
    auto& scene = *assets_.scene;
    const auto hint = ui::page_hint_for(ctx.input);
    for (const auto* said : scene.sayings(scene.shown_tick())) {
        auto& state = words_shown(*said);
        const auto& font = font_of(ctx, said->look.font);
        state.box.draw(ctx.renderer, font, words_look(*said, font, ctx.colors), said->speaker,
                       std::string_view(said->text), &hint,
                       scene.letters_shown(*said, scene.shown_tick()));
    }
    const auto& up = scene.choice();
    if (!up)
        return;
    show_choice(ctx);
    const auto& font = font_of(ctx, up->look.font);
    if (up->look.kind == ui::box_kind::menu) {
        const int count = static_cast<int>(menu_list_.items().size());
        const auto w = menu_window_of(*up, menu_list_.selected(), font, ctx.colors);
        ui::menu_list shown;
        shown.set_items(std::vector<ui::menu::item>(menu_list_.items().begin() + w.first,
                                                    menu_list_.items().begin() +
                                                        std::min(count, w.first + w.rows)));
        shown.select(menu_list_.selected() - w.first);
        shown.draw(ctx.renderer, font, w.look);
        menu_bar(w, count).draw(ctx.renderer,
                                {w.look.colours.highlight.number(), w.look.colours.dim.number()});
    } else {
        // (As the interface's controls are drawn, in the game's scheme; the box's own colours over
        // it.)
        auto at = answers_placed(ctx.renderer, *up, font, ctx.colors);
        const auto& palette = ctx.renderer.palette();
        at.look = ui::recoloured(ui::dressed(at.look, scheme_.in(ctx.renderer)),
                                 in_picture(up->look), palette);
        answer_list_.draw(ctx.renderer, font, at);
    }
}

// ---- photo mode ---------------------------------------------------------------------------------

const screens::free_camera* screen::photo_camera() const {
    return photo_ ? &photo_->camera : nullptr;
}

std::vector<screens::camera_hull> screen::photo_hulls() const {
    const auto& bodies = assets_.scene->bodies();
    std::vector<screens::camera_hull> hulls;
    const auto held = [](std::int64_t v) {
        return static_cast<std::int32_t>(std::clamp<std::int64_t>(v, -(1 << 30), 1 << 30));
    };
    for (int slot = 0; slot < bodies.slots(); ++slot) {
        if (!bodies.shown(slot) || !bodies.solid(slot))
            continue;
        const auto at = bodies.at(slot);
        hulls.push_back({{held(at.x), held(at.y), held(at.z)},
                         bodies.facing(slot),
                         bodies.hull(slot),
                         bodies.radius(slot),
                         false});
    }
    return hulls;
}

void screen::enter_photo() {
    auto& scene = *assets_.scene;
    auto& fight = scene.bodies().fight();
    auto p = std::make_unique<photo_state>();
    p->eye_before = fight.free_eye();
    const auto hulls = photo_hulls();
    const int body = scene.viewing_cockpit() >= 0 && scene.cockpit(scene.viewing_cockpit())
                         ? scene.cockpit_body()
                         : -1;
    if (body >= 0) {
        // (From a cockpit: beside the body looked out of.)
        const auto at = fight.world_ref().bodies[static_cast<std::size_t>(body)].at;
        p->anchor = at;
        p->viewer = body;
        p->camera.start_beside(scene.bodies().facing(body), scene.bodies().radius(body));
    } else {
        // From the scene's camera, about the body nearest to it (where one is near).
        const auto eye = scene.eye();
        p->anchor = eye.at;
        p->viewer = eye.viewer;
        std::int64_t nearest = std::int64_t{40000} * 256;
        for (const auto& hull : hulls) {
            const auto away = static_cast<std::int64_t>(combat::wide::length(
                {std::int64_t{hull.at.x} - eye.at.x, std::int64_t{hull.at.y} - eye.at.y,
                 std::int64_t{hull.at.z} - eye.at.z}));
            if (away < nearest)
                nearest = away, p->anchor = hull.at;
        }
        p->camera.start(eye, p->anchor, scene.fov());
    }
    p->camera.step({}, p->anchor, hulls, scene.bodies().ticks_per_second());
    photo_ = std::move(p);
    screens::show_name(photo_banner_, assets_.views->banner, assets_.camera_choice.get(),
                       core::tr(screens::photo_mode_name));
}

void screen::leave_photo() {
    auto& scene = *assets_.scene;
    if (photo_->held)
        scene.bodies() = std::move(*photo_->held), emitters_ = std::move(photo_->trails);
    auto& fight = scene.bodies().fight();
    if (photo_->eye_before)
        fight.set_free_eye(*photo_->eye_before);
    else
        fight.clear_free_eye();
    photo_.reset();
    photo_banner_.hide();
}

ui::screen_action screen::photo_update(ui::screen_context& ctx) {
    const auto& in = ctx.input;
    if (in.pressed("camera.leave") || in.pressed("flight.cinematic_next")) {
        leave_photo();
        return ui::screen_action::none();
    }
    photo_banner_.step();
    auto& bodies = assets_.scene->bodies();
    photo_->step_held = in.down("camera.step") ? photo_->step_held + 1 : 0;
    if (in.pressed("camera.step") || (photo_->step_held > screens::photo_step_wait &&
                                      photo_->step_held % screens::photo_step_every == 0)) {
        if (!photo_->held)
            photo_->held.emplace(bodies), photo_->trails = emitters_;
        bodies.step(bodies.stepped() + 1);
        ++photo_->stepped;
        if (emitters_)
            emitters_->note(*assets_.scene, assets_.scene->shown_tick() + photo_->stepped);
    }
    const auto& chosen = *assets_.camera_choice;
    photo_->camera.step(screens::read_free_camera(in, photo_->camera.fov(),
                                                  bodies.ticks_per_second(), chosen.mouse_speed,
                                                  chosen.airplane),
                        photo_->anchor, photo_hulls(), bodies.ticks_per_second());
    if (in.pressed("camera.save")) {
        const int shown =
            assets_.presentation ? assets_.presentation->pixels_per_unit(assets_.layout.space) : 1;
        picture_per_unit_ = screens::save_pixels_per_unit(shown, assets_.layout.space);
        const auto picture =
            screens::picture_at(ctx, assets_.layout.space, picture_per_unit_,
                                [this](ui::screen_context& to_file) { draw(to_file); });
        picture_per_unit_ = 0;
        screens::keep_photo(chosen, picture, photo_banner_, assets_.views->banner);
    }
    return ui::screen_action::none();
}

ui::screen_action screen::update(ui::screen_context& ctx) {
    if (over_)
        return ui::screen_action::pop();
    if (photo_)
        return photo_update(ctx);
    if (begun_ && ctx.input.pressed("flight.cinematic_next") &&
        screens::free_camera_offered(assets_.views.get(), assets_.camera_choice.get())) {
        enter_photo();
        return ui::screen_action::none();
    }
    auto& scene = *assets_.scene;
    auto& script = *assets_.script;
    if (between_on_)
        between_.keep(scene);
    if (!begun_) {
        begun_ = true;
        if (assets_.began)
            assets_.began();
        const auto& music = script.options().music;
        if (music == "silence")
            ctx.play(cues::silence);
        else if (music != "keep")
            ctx.play(music);
    } else if (scene.choice()) {
        // (At a choice, Escape takes its default whatever skips the scene.)
        met_input_ = true;
        if (assets_.answers || !pages_take_input(ctx))
            answer_choice(ctx);
    } else if (skip_pressed(ctx) && !pages_take_input(ctx)) {
        script.skipped(scene);
        return finish(ctx, true);
    } else if (scene.waiting().what == wait::kind::key) {
        met_input_ = true;
        press_key(ctx);
    }
    if (begun_)
        turn_pages(ctx);
    // (What has had its time, and the answers taken told, before the script goes on.)
    scene.time_out();
    for (const auto& taken : scene.take_answers())
        if (assets_.chose)
            assets_.chose(taken.choice, taken.answer);
    if (scene.finished()) {
        script.ended(scene);
        return finish(ctx, false);
    }
    // (An error ends the scene, and runs nothing of the script's: the mod stays on.)
    const auto failed = [&] {
        failure_ = script.error();
        if (failure_.empty())
            failure_ = core::tr("scene3d_screen.script_failed");
        return finish(ctx, false);
    };
    scene.reach_marks();
    if (!scene.reached().empty() && !script.marked(scene))
        return failed();
    if (scene.finished()) {
        script.ended(scene);
        return finish(ctx, false);
    }
    if (scene.due()) {
        const auto ran = script.resume(scene);
        if (ran == scene_script::state::failed)
            return failed();
        if (ran == scene_script::state::finished || scene.finished()) {
            script.ended(scene);
            return finish(ctx, false);
        }
    }
    scene.settle();
    move_dust();
    if (!scene.setup().particles.empty()) {
        if (!emitters_)
            emitters_.emplace(scene);
        // (What gives them off may be in a hand.)
        const held_in_place held(scene, static_cast<double>(scene.tick()));
        emitters_->note(scene, scene.tick());
    }
    // The cockpits' blinking colours move on each tick, their glow and the sight each frame; the
    // blows' and the blasts' effects each frame too.
    const bool frame = scene.tick() % 4 == 0;
    show_blows(frame);
    if (frame)
        ++frames_;
    target_spin_ = static_cast<std::uint16_t>(target_spin_ + 0x80);
    for (auto& [number, made] : panels_)
        if (made && made->panel) {
            made->panel->tick();
            if (frame)
                made->panel->frame();
        }
    play_sounds(ctx);
    show_choice(ctx);
    flush_log();
    scene.advance();
    return ui::screen_action::none();
}

// ---- blows, blasts and glows --------------------------------------------------------------------

bool screen::asks_player() const {
    const auto& scene = *assets_.scene;
    return !over_ && (scene.choice().has_value() || scene.waiting().what == wait::kind::key);
}

bool screen::blows_shown() const {
    return assets_.effects.blows && blows_.has_effects() &&
           (!assets_.effects.blows_on || *assets_.effects.blows_on);
}

void screen::show_blows(bool frame) {
    auto& scene = *assets_.scene;
    auto& bodies = scene.bodies();
    const auto& world = bodies.fight().world_ref();
    const auto* effects = scene.effects();
    if (frame) {
        // The blasts of the frame, for the bursts the pack's effects show in their place (where
        // each is, how it goes on, and how large its body was), as a fight's frame has them.
        if (effects && effects->given && !effects->destroyed.empty()) {
            std::vector<screens::burst_effects::blast> blasts;
            for (int i = 0; i < world.count; ++i) {
                const auto& b = world.bodies[static_cast<std::size_t>(i)];
                if (b.state() != 0x8000)
                    continue;
                const auto went = bodies.went(i);
                const auto frame_of = [](std::int64_t v) {
                    return static_cast<std::int32_t>(
                        std::clamp<std::int64_t>(4 * v, INT32_MIN, INT32_MAX));
                };
                blasts.push_back({i,
                                  b.timer,
                                  {b.at.x, b.at.y, b.at.z},
                                  {frame_of(went.x), frame_of(went.y), frame_of(went.z)},
                                  b.radius});
            }
            bursts_.step(blasts);
        }
        if (blows_shown())
            blows_.step();
    }
    const bool shows = blows_shown();
    if (!shows) {
        blows_.clear();
        marked_ = -1;
    }
    // (A body that has gone leaves its blows' effects where they were, and the marks of its
    // glass with it: what takes its slot after takes none of them.)
    for (const auto& [slot, serial] : struck_) {
        if (bodies.serial(slot) == serial)
            continue;
        for (auto& it : blows_.items())
            if (it.victim == slot)
                it.victim = -1;
        if (marked_ == slot) {
            auto kept = std::move(blows_.items());
            blows_.clear();
            blows_.items() = std::move(kept);
            marked_ = -1;
        }
    }
    for (const auto& blow : scene.take_blows()) {
        const int victim = blow.strike.victim;
        if (!shows || victim < 0 || victim >= world.count)
            continue;
        const auto& at = world.bodies[static_cast<std::size_t>(victim)].at;
        blows_.add(blow.strike, {at.x, at.y, at.z});
        // A blow on the hull of a body a cockpit of the scene looks out of marks that cockpit's
        // window, from the side it came to (as a fight marks the ship's glass).
        const auto& id = bodies.id_of(victim);
        bool has_cockpit = false;
        for (int c = 0; const auto* record = scene.cockpit(c); ++c)
            has_cockpit = has_cockpit || record->of == id;
        if (!has_cockpit || !effects)
            continue;
        // (Counted as a blow on the cabin, where the pack names one; else as one elsewhere. With
        // no damage given, one mark's worth.)
        const auto& v = effects->viewport;
        auto on_glass = blow.strike;
        on_glass.victim = 0;
        on_glass.ours = true;
        on_glass.box = v.cabin_box;
        on_glass.damage =
            blow.damage        ? *blow.damage
            : v.cabin_box >= 0 ? v.damage_per_mark
            : v.other_per_mille > 0
                ? (v.damage_per_mark * 1000 + v.other_per_mille - 1) / v.other_per_mille
                : 0;
        // (The glass is one body's: the marks of another's before are let go.)
        if (marked_ >= 0 && marked_ != victim && on_glass.what == combat::strike::result::hull &&
            on_glass.damage > 0) {
            auto kept = blows_.items();
            blows_.clear();
            blows_.items() = std::move(kept);
            marked_ = -1;
        }
        if (blows_.mark_window(on_glass) > 0)
            marked_ = victim;
    }
    // (What was struck carries its marks along while they last.)
    struck_.clear();
    for (auto& it : blows_.items()) {
        if (it.victim < 0)
            continue;
        struck_[it.victim] = bodies.serial(it.victim);
        const auto& b = world.bodies[static_cast<std::size_t>(it.victim)];
        if (b.state() != 0)
            it.where = {b.at.x + it.offset[0], b.at.y + it.offset[1], b.at.z + it.offset[2]};
    }
    if (marked_ >= 0)
        struck_[marked_] = bodies.serial(marked_);
}

std::pair<int, int> screen::cockpit_shake() const {
    const auto& scene = *assets_.scene;
    const auto at = scene.shown_tick();
    const int size = scene.blow(at) * std::max(0, assets_.effects.shake_most) / 256;
    if (size <= 0)
        return {0, 0};
    return screens::cockpit_compositor::shake_offset(scene.shake_frames(at), size, 1, 1);
}

std::optional<std::array<double, 2>>
screen::on_picture(const std::array<std::int64_t, 3>& at) const {
    const auto& fight = assets_.scene->bodies().fight();
    const auto from = fight.world_ref().view_eye_at(0);
    const std::array<std::int64_t, 3> place{at[0] * 256 - from.x, at[1] * 256 - from.y,
                                            at[2] * 256 - from.z};
    std::array<std::int32_t, 3> d{};
    for (std::size_t k = 0; k < 3; ++k)
        d[k] =
            static_cast<std::int32_t>(std::clamp<std::int64_t>(place[k] >> 8, -(1 << 30), 1 << 30));
    // (Projected sixteen times as large, so that a share of a pixel is kept.)
    constexpr int fine = 16;
    const int across = assets_.layout.space.width, down = assets_.layout.space.height;
    const int focal = screens::cinematic_focal(assets_.scene->fov(), across);
    const auto p =
        flight::project_point_wide(fight.view_projection(0), d[0], d[1], d[2], across * fine / 2,
                                   down * fine / 2, focal * fine, assets_.layout.square_models);
    if (!p.in_front)
        return std::nullopt;
    return std::array<double, 2>{static_cast<double>(p.x) / (across * fine),
                                 static_cast<double>(p.y) / (down * fine)};
}

void screen::draw_glows(render::renderer& r, int eye, const space3d::view_window& window) {
    auto& scene = *assets_.scene;
    const auto& glows = scene.setup().glows;
    if (glows.empty())
        return;
    auto& bodies = scene.bodies();
    const auto& fight = bodies.fight();
    const auto& world = fight.world_ref();
    const auto from = world.view_eye_at(eye);
    const auto camera = fight.view_projection(eye);
    const bool square = assets_.layout.square_models;
    const bool inside = scene.cockpit_body() >= 0;
    const int across = window.right - window.left + 1;
    for (int slot = 0; slot < world.count; ++slot) {
        const int level = scene.glow_of(slot);
        // (Not the body looked out of: its glows are behind the eye.)
        if (level <= 0 || !bodies.shown(slot) || (inside && slot == eye))
            continue;
        const auto& b = world.bodies[static_cast<std::size_t>(slot)];
        for (const auto& g : glows) {
            const auto at = combat::wide::rotate(b.facing, {std::int64_t{g.at.x} * 256,
                                                            std::int64_t{g.at.y} * 256,
                                                            std::int64_t{g.at.z} * 256});
            std::array<std::int32_t, 3> d{};
            const std::array<std::int64_t, 3> place{b.at.x + at.x - from.x, b.at.y + at.y - from.y,
                                                    b.at.z + at.z - from.z};
            for (std::size_t k = 0; k < 3; ++k)
                d[k] = static_cast<std::int32_t>(
                    std::clamp<std::int64_t>(place[k] >> 8, -(1 << 30), 1 << 30));
            const auto p = flight::project_point_wide(camera, d[0], d[1], d[2], window.centre_x,
                                                      window.centre_y, window.focal, square);
            if (!p.in_front)
                continue;
            const auto ahead = std::max<std::int64_t>(
                1, flight::camera_vector(camera, d[0], d[1], d[2]).ahead >> 16);
            // As large as the throttle (a glow that is not the throttle's: whole), a pixel at
            // the least.
            const std::int64_t units = std::int64_t{g.radius} * (g.throttle ? level : 100) / 100;
            const int size = static_cast<int>(
                std::clamp<std::int64_t>(units * (window.focal / 2) / ahead, 0, across));
            for (int dy = -size; dy <= size; ++dy) {
                const int y = p.y + dy;
                if (y < window.top || y > window.bottom)
                    continue;
                int half = 0;
                while ((half + 1) * (half + 1) + dy * dy <= size * size)
                    ++half;
                const int left = std::max(window.left, p.x - half);
                const int right = std::min(window.right, p.x + half);
                if (left <= right)
                    r.fill_rect({}, {render::ink(g.colour)}, {left, y, right - left + 1, 1});
            }
        }
    }
}

const present::mesh_model* screen::burn_of(int level, int phase, const content::palette& palette) {
    const auto& glows = assets_.scene->setup().glows;
    std::vector<std::array<std::uint8_t, 3>> colours;
    colours.reserve(glows.size());
    for (const auto& g : glows) {
        const auto& c = ui::rgb_in(palette, g.colour);
        colours.push_back({c.r, c.g, c.b});
    }
    auto& made = burns_[{level, phase}];
    if (!made.mesh)
        made.mesh = std::make_unique<present::mesh_model>();
    else if (made.colours == colours)
        return made.mesh.get();
    // (Made again in its place: a painter that drew it before sees that it changed.)
    *made.mesh = screens::drive_burn(glows, level, phase, colours);
    const auto& look = assets_.scene->setup().burn_glow;
    made.mesh->glows = look.look;
    if (look.each_lamp)
        present::glow_each_lamp(*made.mesh);
    made.colours = std::move(colours);
    return made.mesh.get();
}

std::shared_ptr<const combat::ship_model> screen::ship_of(const cockpit_record& cockpit) {
    const auto which = static_cast<std::size_t>(cockpit.new_ship ? 1 : 0);
    if (!std::exchange(ships_asked_[which], true) && assets_.cockpit.ship)
        ships_[which] = assets_.cockpit.ship(cockpit.new_ship);
    return ships_[which];
}

screen::cockpit_panel_of* screen::panel_of(int cockpit, const content::palette& colours) {
    const auto at = panels_.find(cockpit);
    if (at != panels_.end())
        return at->second ? &*at->second : nullptr;
    auto& made = panels_[cockpit];
    const auto* record = assets_.scene->cockpit(cockpit);
    if (!record || record->layout == cockpit_record::layout_kind::none ||
        record->layout == cockpit_record::layout_kind::craft || !assets_.cockpit.panel)
        return nullptr;
    auto art = assets_.cockpit.panel(*record);
    if (!art || art->layout.space.width != assets_.layout.space.width ||
        art->layout.space.height != assets_.layout.space.height)
        return nullptr;
    // (The picture brings its colours 0 to 191, as the cockpit has them, under the ships'.)
    cockpit_panel_of shown;
    shown.colours = colours;
    if (art->picture && art->picture->pal)
        std::copy_n(art->picture->pal->colors.begin(), 192, shown.colours.colors.begin());
    shown.panel = std::make_unique<screens::cockpit_panel>(std::move(*art), shown.colours);
    made = std::move(shown);
    return &*made;
}

int screen::cockpit_focal(const cockpit_record& cockpit, const screens::cockpit_layout& layout,
                          int across) {
    if (cockpit.fov > 0)
        return screens::cinematic_focal(cockpit.fov, across);
    // (A view as wide as the layout's window has the layout's focal length; a wider one has it
    // longer, in proportion, so that it shows the same field of view.)
    if (layout.focal == 256 || layout.window.w <= 0)
        return layout.focal;
    return static_cast<int>((static_cast<long long>(layout.focal) * across + layout.window.w / 2) /
                            layout.window.w);
}

const screens::cockpit_layout::missile_place&
screen::craft_place(const cockpit_record& cockpit) const {
    const auto* own = assets_.layout.craft_of(cockpit.craft);
    return own && cockpit.craft >= 0 ? own->place : assets_.layout.missile;
}

const screen::assets::cockpit_art::craft_pictures*
screen::craft_art(const cockpit_record& cockpit) const {
    const auto& crafts = assets_.layout.crafts;
    for (std::size_t i = 0; i < crafts.size() && i < assets_.cockpit.crafts.size(); ++i)
        if (cockpit.craft >= 0 && crafts[i].craft == cockpit.craft)
            return &assets_.cockpit.crafts[i];
    return nullptr;
}

void screen::draw_target_display(const screens::cockpit_layout& layout, int target,
                                 present::paint_target paint) {
    auto& fight = assets_.scene->bodies().fight();
    if (!fight.world_ref().env().math)
        return;
    const auto shown = screens::show_target_wide(fight, target, target_spin_);
    const auto* catalog = view_.assets().catalog_of(shown.model);
    const std::size_t object = shown.model & 0x7F;
    if (!catalog || object >= catalog->objects.size() || catalog->objects[object].detail.empty())
        return;
    // The display looks down on the target from a slant, as the cockpit's does.
    const auto& d = layout.display;
    present::view3d display;
    display.colours = &colours_;
    display.wide_pixels = layout.square_models;
    display.camera = space3d::rotation_zyx(*assets_.trig, 0, 0x1000, 0);
    display.real_camera = screens::real_rotation_zyx(0, 0x1000, 0);
    display.window = {d.x,
                      d.y,
                      d.x + d.w - 1,
                      d.y + d.h - 1,
                      d.x + (d.w - 1) / 2,
                      d.y + d.h / 2,
                      layout.display_focal};
    auto model = present::object_of(*catalog, object);
    model.y = shown.y, model.z = shown.z;
    model.orientation = space3d::object_orientation(*assets_.trig, shown.heading, 0, 0);
    model.real_orientation = screens::real_object_orientation(shown.heading, 0, 0);
    model.animation = shown.animation;
    model.lit = shown.lit;
    model.lamps = lamp_levels_of(target);
    const auto pose = pose_of(assets_.scene->bodies(), target, shown_at_);
    if (pose)
        model.pose = &*pose;
    painter_->begin(display, paint);
    painter_->draw(model);
    painter_->end();
}

void screen::draw_view_label(ui::screen_context& ctx, const screens::cockpit_layout& l,
                             const cockpit_readings& readings, int x, int y) {
    if (readings.label.empty())
        return;
    const int colour = l.view_label.colour >= 0 ? l.view_label.colour : l.message.colour;
    int shown = colour;
    if (readings.label_dim)
        shown = l.view_label.dim_colour >= 0
                    ? l.view_label.dim_colour
                    : screens::nearest_darker_entry(ctx.renderer.palette(), colour, l.glow_first,
                                                    l.glow_first + flight::palette_cycle::length,
                                                    l.blink);
    render::text_style st;
    st.fg = render::ink(shown);
    const auto& small = ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
    ctx.renderer.draw_text({}, l.view_label.font == 1 ? ctx.font : small, st, x, y, readings.label);
}

void screen::draw_craft_hud(ui::screen_context& ctx, const cockpit_record& cockpit,
                            const cockpit_readings& readings, int eye,
                            const space3d::view_window& window, const combat::ship_model* ship) {
    auto& r = ctx.renderer;
    auto& fight = assets_.scene->bodies().fight();
    const auto& l = assets_.layout;
    const auto& place = craft_place(cockpit);
    const int w = window.right + 1, h = window.bottom + 1;
    // The frame of a craft that has one (a canopy's struts) is over the view.
    if (const auto* art = craft_art(cockpit); art && art->frame) {
        if (art->frame->format == content::pixel_format::rgba8)
            frames_kept_.draw(r, *art->frame, {0, 0, l.space.width, l.space.height},
                              {.how = screens::picture_look::fit::stretch});
        else
            r.draw_sprite({}, 0, 0, *art->frame);
    }
    screens::draw_sight(r, {}, (w + 1) / 2, (h + 1) / 2, false, frames_, l.sight_colour);
    if (place.show_radar) {
        flight::radar radar(screens::with_layout_ranges(l, assets_.cockpit.radar));
        radar.set_pace(assets_.cockpit.pace_percent);
        radar.set_field(screens::radar_drawing_w(l), screens::radar_drawing_h(l));
        if (ship)
            radar.set_reach(ship->radar_reach());
        screens::radar_field field(r, place.radar_x, place.radar_y, radar.field_width(),
                                   radar.field_height(),
                                   place.radar_w > 0 ? place.radar_w : radar.field_width(),
                                   place.radar_h > 0 ? place.radar_h : radar.field_height());
        radar.draw_rings(field);
        if (assets_.cockpit.math) {
            auto marks = view_.radar_marks(fight, eye, -1, radar, &l);
            std::stable_partition(marks.begin(), marks.end(),
                                  [](const auto& c) { return c.box_colour < 0; });
            const auto camera = fight.projection(eye);
            for (const auto& c : marks)
                radar.draw_contact_wide(field, *assets_.cockpit.math, camera, c);
        }
    }
    // (As far from the corner as the cockpit's is from its window's.)
    draw_view_label(ctx, l, readings, screens::view_label_x(l) - l.window.x,
                    screens::view_label_y(l) - l.window.y);
}

void screen::draw_cockpit_hud(ui::screen_context& ctx, const cockpit_record& cockpit,
                              const cockpit_readings& readings,
                              const screens::cockpit_layout& layout, int eye,
                              const space3d::view_window& window, const present::view3d& view3d,
                              const combat::ship_model* ship) {
    auto& r = ctx.renderer;
    auto& scene = *assets_.scene;
    auto& fight = scene.bodies().fight();
    const auto hud = scene.shown_hud();
    const int w = window.right - window.left + 1, h = window.bottom - window.top + 1;
    const auto& small = ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
    render::text_style lettering;
    lettering.fg = layout.message.colour;
    if (hud == cockpit_record::hud_kind::plain) {
        // The plain view's sight in its middle, and its lines under it.
        screens::draw_sight(r, {}, w / 2, h / 2, false, frames_, layout.sight_colour);
        const auto p = cockpit_plain_place(layout);
        r.draw_text(
            {}, ctx.font, lettering, p.text_x, p.view_h + p.lines[0],
            core::tr("scene3d_screen.speed_hull", {std::to_string(readings.speed),
                                                   std::to_string(readings.hull.value_or(100))}));
        if (!readings.message.empty())
            r.draw_text({}, ctx.font, lettering, p.text_x, p.view_h + p.lines[1], readings.message);
        return;
    }
    render::view in_view;
    in_view.origin_x = window.left, in_view.origin_y = window.top;
    in_view.max_x = w - 1, in_view.max_y = h - 1;
    // The target: a body of the scene that is shown, and not the one looked out of.
    int target = readings.target.empty() ? -1 : scene.bodies().slot_of(readings.target);
    if (target == eye || (target >= 0 && !scene.bodies().shown(target)))
        target = -1;
    const auto sight = [&] {
        screens::draw_sight(r, {}, window.left + (w + 1) / 2, window.top + (h + 1) / 2, false,
                            frames_, layout.sight_colour);
    };
    // (The flight path marker is first: the target's mark and the sight are over it.)
    if (const auto& going = readings.flight_path;
        going && *going != std::remove_cvref_t<decltype(*going)>{} && layout.flight_path.shown) {
        const auto v = flight::camera_vector(
            fight.view_projection(eye), static_cast<std::int32_t>((*going)[0]),
            static_cast<std::int32_t>((*going)[1]), static_cast<std::int32_t>((*going)[2]));
        screens::draw_flight_path(r, in_view,
                                  screens::place_flight_path(v, w, h, window.focal,
                                                             layout.square_models,
                                                             layout.flight_path.inset),
                                  layout.flight_path);
    }
    const auto& mark = layout.target_mark;
    if (!mark.shown)
        sight();
    if (target >= 0) {
        const auto d = fight.view_from_eye(eye, target);
        if (mark.shown) {
            // (Sized by what its mesh covers of the view, as a fight's mark is.)
            std::optional<present::seen_extent> covered;
            const auto& body = fight.world_ref().bodies[static_cast<std::size_t>(target)];
            const std::size_t object = body.model & 0x7F;
            if (const auto* catalog = view_.assets().catalog_of(body.model);
                catalog && object < catalog->objects.size() &&
                !catalog->objects[object].detail.empty()) {
                auto model = present::object_of(*catalog, object);
                model.x = d[0], model.y = d[2], model.z = -d[1];
                const auto facing = screens::drawn_facing(body, {});
                model.orientation = combat::orientation_of(facing);
                model.real_orientation = screens::real_orientation_of(facing);
                covered = painter_->extent_of(view3d, model);
                if (covered)
                    covered->x -= window.left, covered->y -= window.top;
            }
            const auto seen = flight::camera_vector(fight.view_projection(eye), d[0], d[1], d[2]);
            screens::draw_target_mark(r, in_view,
                                      screens::place_target_mark(seen, body.radius, covered, w, h,
                                                                 window.focal, layout.square_models,
                                                                 mark),
                                      mark.colour, mark.arrow);
        } else if (assets_.cockpit.bracket) {
            screens::draw_bracket_wide(r, in_view, *assets_.cockpit.bracket,
                                       fight.view_projection(eye), d[0], d[1], d[2], w / 2, h / 2,
                                       window.focal, layout.square_models);
        }
    }
    if (mark.shown)
        sight();
    // The target's hull, as a bar over the radar and the display.
    if (target >= 0)
        screens::draw_hull_bar(r, 100, 2 * (100 - std::clamp(readings.target_hull, 0, 100)),
                               layout.hull_bar);
    // The radar: the scene's bodies, as a fight's radar marks them, from the body's own axes.
    flight::radar radar(screens::with_layout_ranges(layout, assets_.cockpit.radar));
    radar.set_pace(assets_.cockpit.pace_percent);
    radar.set_field(screens::radar_drawing_w(layout), screens::radar_drawing_h(layout));
    if (ship)
        radar.set_reach(ship->radar_reach());
    screens::radar_field field(r, layout.radar.x, layout.radar.y, radar.field_width(),
                               radar.field_height(), layout.radar.w, layout.radar.h);
    radar.draw_rings(field);
    if (assets_.cockpit.math) {
        auto marks = view_.radar_marks(fight, eye, target, radar, &layout);
        std::stable_partition(marks.begin(), marks.end(),
                              [](const auto& c) { return c.box_colour < 0; });
        const auto camera = fight.projection(eye);
        for (const auto& c : marks)
            radar.draw_contact_wide(field, *assets_.cockpit.math, camera, c);
    }
    // The dials' plates: a gauge's words for its reading, a compass's idle words.
    if (layout.dial_count > 0) {
        const auto instead = instead_of(readings, layout, cockpit.window);
        const auto compass = compass_of(readings);
        const auto states =
            screens::dial_states(layout, ship, readings.fuel, readings.speed, compass);
        for (int i = 0; i < layout.dial_count; ++i) {
            const auto& d = layout.dials[static_cast<std::size_t>(i)];
            auto state = states[static_cast<std::size_t>(i)];
            if (d.what != screens::cockpit_dial::kind::compass)
                state.reading = instead.reading(d.source, d.full, state.reading);
            if (!d.plate.has || !state.fitted)
                continue;
            const bool gauge = d.what != screens::cockpit_dial::kind::compass;
            const std::string words = gauge ? screens::gauge_plate_words(d, state.reading)
                                      : compass.chosen ? compass.name
                                                       : std::string(d.idle_words());
            if (words.empty())
                continue;
            render::text_style st;
            st.fg = gauge && d.plate.warn_at >= 0 && state.reading <= d.plate.warn_at
                        ? d.plate.warn_colour
                    : gauge || compass.chosen ? d.plate.colour
                                              : d.plate.dim_colour;
            const int x =
                d.plate.centred ? (d.plate.w - r.text_width(small, words)) / 2 : d.plate.text.x;
            r.draw_text({}, small, st, d.plate.at.x + x, d.plate.at.y + d.plate.text.y, words);
        }
    }
    // The line under the view, centred in the bar.
    if (!readings.message.empty()) {
        const int width = r.text_width(small, readings.message);
        r.draw_text({}, small, lettering,
                    layout.message.text_x + (layout.message.clear.w - width) / 2,
                    layout.message.text_y, readings.message);
    }
    draw_view_label(ctx, layout, readings, screens::view_label_x(layout),
                    screens::view_label_y(layout));
}

settings::lights_choice screen::lighting_level() const {
    return screens::lights_level(assets_.lighting.has_value(), assets_.lights.get(),
                                 assets_.presentation);
}

std::vector<render::lamp> screen::lamps_of_scene(int eye, const content::palette& palette) const {
    auto& scene = *assets_.scene;
    auto& bodies = scene.bodies();
    const auto& world = bodies.fight().world_ref();
    screens::lamp_gatherer lamps(world.view_eye_at(eye), assets_.lighting->lamps);
    const auto& glows = scene.setup().glows;
    std::vector<render::lamp> of_system;
    for (int slot = 0; slot < world.count; ++slot) {
        if (!bodies.shown(slot))
            continue;
        const auto& b = world.bodies[static_cast<std::size_t>(slot)];
        if (const auto* own = scene.system_lamps_of(slot)) {
            const auto its =
                screens::lamps_of_scenery(b, *own, world.view_eye_at(eye), assets_.lighting->lamps);
            of_system.insert(of_system.end(), its.begin(), its.end());
            continue;
        }
        if (bodies.blast(slot)) {
            lamps.add_blast(b);
            continue;
        }
        if (bodies.shot(slot)) {
            lamps.add_shot(b);
            continue;
        }
        if (const auto* own = scene.lamps_of(slot)) {
            const auto level = [&scene, slot](const std::string& id) {
                return scene.light_of(slot, id);
            };
            const bool fixed = std::ranges::any_of(
                *own, [](const supply::model_light& lamp) { return !lamp.node.empty(); });
            const auto parts = fixed ? carried_of(scene, slot, shown_at_) : nullptr;
            lamps.add_model(b, parts ? carried_lamps(*own, *parts) : *own, level);
        }
        // The drive's flame: one lamp behind the glows, as bright as they burn, in the colour of
        // the first.
        const int burn = scene.glow_of(slot);
        if (burn <= 0 || glows.empty())
            continue;
        std::array<double, 3> middle{};
        double radius = 0;
        for (const auto& g : glows) {
            middle[0] += g.at.x, middle[1] += g.at.y, middle[2] += g.at.z;
            radius = std::max(radius, static_cast<double>(g.radius));
        }
        for (auto& part : middle)
            part /= static_cast<double>(glows.size());
        const auto& c = ui::rgb_in(palette, glows.front().colour);
        const float share = static_cast<float>(burn) / 100.0f;
        lamps.add(screens::point_of(b, middle[0], middle[1] - 3 * radius, middle[2]),
                  {c.r, c.g, c.b},
                  static_cast<float>(radius * std::sqrt(static_cast<double>(glows.size())) * 14),
                  1.5f * share);
    }
    // The blows just struck: a flash where each struck, gone in a few frames.
    if (blows_shown())
        for (const auto& item : blows_.items())
            lamps.add_blow(item.where, item.age);
    auto all = lamps.take();
    all.insert(all.end(), of_system.begin(), of_system.end());
    return all;
}

std::vector<present::view_particle> screen::particles_of_scene(int eye, std::int32_t part) const {
    const auto level = lighting_level();
    if (!emitters_ || level == settings::lights_choice::off)
        return {};
    const auto& scene = *assets_.scene;
    const double density = screens::particle_density(*assets_.lighting, level);
    return emitters_->at(shown_at(part), scene.bodies().fight().world_ref().view_eye_at(eye),
                         density, 2 * screens::most_particles(level));
}

double screen::shown_at(std::int32_t part) const {
    const double now =
        static_cast<double>(assets_.scene->shown_tick() + (photo_ ? photo_->stepped : 0));
    return between_on_ && !photo_ && part >= 0 && part < 65536 ? now + part / 65536.0 - 1 : now;
}

present::lamp_levels screen::lamp_levels_of(int slot) const {
    const auto& scene = *assets_.scene;
    present::lamp_levels out;
    if (const auto* const lamps = scene.lamps_of(slot))
        for (std::size_t k = 0; k < lamps->size() && k < out.down.size(); ++k)
            out.down[k] = static_cast<std::uint8_t>(
                100 - std::clamp(scene.light_of(slot, (*lamps)[k].id), 0, 100));
    return out;
}

void screen::draw_beads(int slot, const present::draw_object& drawn,
                        present::model_painter& painter) {
    auto& scene = *assets_.scene;
    const auto* const lamps = scene.lamps_of(slot);
    if (!lamps)
        return;
    std::unique_ptr<present::carried_parts> parts;
    bool looked = false;
    for (const auto& lamp : *lamps) {
        const auto* const bead = beads_.bead(lamp, scene.light_of(slot, lamp.id));
        if (!bead)
            continue;
        std::array<float, 3> moved{};
        if (!lamp.node.empty()) {
            if (!std::exchange(looked, true))
                parts = carried_of(scene, slot, shown_at_);
            if (const auto carry = parts ? parts->of(lamp.node) : std::nullopt) {
                const auto to = carry->place(lamp.at);
                for (std::size_t k = 0; k < 3; ++k)
                    moved[k] = to[k] - lamp.at[k];
            }
        }
        screens::draw_with(painter, drawn, *bead, moved);
    }
}

std::optional<render::sun_light> screen::sun_of(int eye, std::span<const screens::seen_wide> seen) {
    const auto level = lighting_level();
    if (level == settings::lights_choice::off)
        return std::nullopt;
    const auto& bodies = assets_.scene->bodies();
    screens::placed_bodies placed;
    if (const auto* const system = assets_.scene->system_look())
        placed = {&system->bodies, &system->sky, &bodies.scenery_shown(), &bodies.sky_index()};
    if (!sun_.find(placed, *assets_.lighting, seen))
        return std::nullopt;
    return sun_.light(*assets_.lighting, level, bodies.fight().world_ref().view_eye_at(eye));
}

std::optional<float> screen::sun_reaching(const screens::seen_wide& item) const {
    if (!assets_.lighting)
        return std::nullopt;
    if (!item.scenery) {
        // (A shot and a blast are light themselves: no shadow falls on them or from them.)
        if (item.how == screens::seen_object::as::explosion ||
            assets_.scene->bodies().shot(item.index))
            return std::nullopt;
        const auto& model = assets_.scene->bodies().model_of(item.index);
        if (!model.empty() && std::ranges::find(assets_.lighting->own_light, model) !=
                                  assets_.lighting->own_light.end())
            return std::nullopt;
    }
    return sun_.reaching(item);
}

void screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    auto& scene = *assets_.scene;
    auto& fight = scene.bodies().fight();
    const auto& l = assets_.layout;
    const int across = l.space.width, down = l.space.height;
    // (A video's frame between two ticks: the bodies and the camera part of the way, until the
    // picture is made.)
    const between::picture part(between_on_ ? &between_ : nullptr, scene, ctx.sub_tick);
    // (What is held, where the pose of this moment has it.)
    shown_at_ = shown_at(ctx.sub_tick);
    const held_in_place held(scene, shown_at_);
    const auto& eye_now = part.seen().eye;
    const int fov_now = part.seen().fov;
    // The colours: the bodies' over those it found, the toolkit's kept (240 to 255), the sky's; in
    // a cockpit with its picture, the picture's under the ships'.
    if (!found_palette_)
        found_palette_ = r.palette();
    content::palette colours = *found_palette_;
    if (assets_.palette)
        std::copy_n(assets_.palette->colors.begin(), 240, colours.colors.begin());
    const int cockpit = scene.viewing_cockpit();
    // (Photo mode looks from its own camera: no cockpit, words or fade is in its picture.)
    const auto* record = photo_ ? nullptr : scene.cockpit(cockpit);
    const auto hud = scene.shown_hud();
    const int eye = record ? scene.cockpit_body() : 0;
    // The pixels to a unit meshes are drawn at.
    const auto mesh_per_unit = [this, &l] {
        return picture_per_unit_ > 0 ? picture_per_unit_
                                     : std::max(1, assets_.presentation->pixels_per_unit(l.space));
    };
    // (A cockpit with a layout has it whatever is over its view: its focal length, its plain
    // view and its colours of the sight and the lines are its own.)
    cockpit_panel_of* made = record && eye >= 0 ? panel_of(cockpit, colours) : nullptr;
    cockpit_panel_of* panel = hud == cockpit_record::hud_kind::layout ? made : nullptr;
    // (A craft's panel is shown in the cockpit's colours, as a fight shows it.)
    const bool craft = record && eye >= 0 && hud == cockpit_record::hud_kind::layout &&
                       record->layout == cockpit_record::layout_kind::craft;
    if (panel)
        colours = panel->colours;
    else if (craft && assets_.cockpit.colours)
        std::copy_n(assets_.cockpit.colours->colors.begin(), 192, colours.colors.begin());
    r.set_palette(0, std::span<const content::rgb>(colours.colors.data(), 256));
    // (The painter's table of catalogues grows as the script names sets.)
    screens::wide_view_assets view;
    view.catalogs = assets_.models->catalogs();
    view.layout = &assets_.layout;
    view.presentation = assets_.presentation;
    // (The bodies of a star system the scene is set in, as a flight there draws them.)
    if (const auto* system = scene.system_look()) {
        view.scenery_bodies = &system->bodies;
        view.scenery_sky = &system->sky;
        view.scenery_index = &scene.bodies().scenery_shown();
        view.sky_index = &scene.bodies().sky_index();
    }
    // (The bursts of the blasts, and a struck shield as the box over each of its body's boxes.)
    view.bursts = &bursts_;
    view.shield_box = assets_.effects.shield_box.get();
    view.boxes_of = [d = assets_.scene.get()](int index) -> const std::vector<combat::hit_box>* {
        const auto& boxes = d->bodies().boxes(index);
        return boxes.empty() ? nullptr : &boxes;
    };
    view.sunlit = [this](const screens::seen_wide& item) { return sun_reaching(item); };
    view.lamps = [this](const screens::seen_wide& item) { return lamp_levels_of(item.index); };
    view.pose = [this](const screens::seen_wide& item) {
        return pose_of(assets_.scene->bodies(), item.index, shown_at_);
    };
    view_.set_assets(std::move(view));
    view_.apply_sky_colours(r);
    if (panel) {
        panel->panel->apply_colours(r);
        if (const auto& f = panel->panel->layout().flight_path; f.shown && f.has_rgb) {
            const content::rgb colour{f.rgb[0], f.rgb[1], f.rgb[2]};
            r.set_palette(f.colour, std::span<const content::rgb>(&colour, 1));
        }
    }
    // A fade of an indexed picture is the palette's, toward the colour.
    const auto& faded = scene.fading();
    const int amount = faded && !photo_ ? faded->amount(scene.shown_tick()) : 0;
    content::rgb toward{0, 0, 0};
    if (faded && faded->colour == fade::to::white)
        toward = {255, 255, 255};
    else if (faded && faded->colour == fade::to::entry)
        toward = ui::rgb_in(r.palette(), faded->entry);
    const bool layered = assets_.presentation && assets_.presentation->draws_meshes();

    // Where the world is seen from, and through what part of the picture: a camera's view fills
    // it; a cockpit's is its layout's window, the plain view's top left, or all of it.
    const auto& own = made ? made->panel->layout() : l;
    const cockpit_readings no_readings;
    const auto* readings = record ? scene.readings(cockpit) : nullptr;
    if (!readings)
        readings = &no_readings;
    const auto ship = record ? ship_of(*record) : nullptr;
    int left = 0, top = 0, wide = across, high = down, focal = 0;
    if (record && eye >= 0) {
        if (hud == cockpit_record::hud_kind::layout && panel)
            left = own.window.x, top = own.window.y, wide = own.window.w, high = own.window.h;
        else if (craft)
            high = craft_place(*record).view_h;
        else if (hud == cockpit_record::hud_kind::plain)
            wide = cockpit_plain_place(own).view_w, high = cockpit_plain_place(own).view_h;
        focal = cockpit_focal(*record, own, wide);
    } else if (photo_) {
        fight.set_free_eye(photo_->camera.eye(photo_->anchor, photo_->viewer));
        focal = screens::cinematic_focal(photo_->camera.fov(), across);
    } else {
        fight.set_free_eye(eye_now);
        focal = screens::cinematic_focal(fov_now, across);
    }

    core::stage_scope world(core::stage::world);
    r.clear(0, 0);
    compositor_.clear();
    if (panel) {
        // The cockpit's picture, its instruments as the script has them, the view cleared.
        screens::instrument_readings in;
        in.model = ship.get();
        in.ship = ship ? ship->systems() : nullptr;
        in.fuel = readings->fuel;
        in.missiles = readings->missiles;
        in.speed = readings->speed;
        in.gun_wait = readings->gun_wait;
        if (readings->throttle)
            in.throttle = screens::throttle_reading{*readings->throttle, false};
        const auto instead = instead_of(*readings, own, record->window);
        if (ship)
            panel->panel->refresh_lights(*ship);
        in.compass = compass_of(*readings);
        const auto& composed = panel->panel->compose(in, instead);
        auto& picture = compositor_.picture();
        std::copy_n(composed.begin(), std::min(composed.size(), picture.size()), picture.begin());
    }
    // A craft's panel: the craft's own, or the missile's, under its view.
    const auto* craft_pictures = craft ? craft_art(*record) : nullptr;
    const auto* craft_panel = craft_pictures && craft_pictures->panel ? craft_pictures->panel.get()
                              : craft ? assets_.cockpit.missile_panel.get()
                                      : nullptr;
    screens::cockpit_view* under = panel ? &panel->panel->view() : nullptr;
    if (craft_panel) {
        const auto& place = craft_place(*record);
        const auto [made_view, fresh] = craft_views_.try_emplace(cockpit);
        if (fresh)
            made_view->second = screens::cockpit_view(
                craft_pictures && craft_pictures->panel ? craft_pictures->view
                                                        : assets_.cockpit.missile_view,
                craft_pictures && craft_pictures->panel ? craft_pictures->panel
                                                        : assets_.cockpit.missile_panel,
                {0, 0, l.space.width, place.view_h}, {});
        under = &made_view->second;
        under->begin();
        compositor_.start_missile_panel(craft_panel->pixels, false, &place, under->alone());
    }
    const bool looked_out = record && eye >= 0;
    const space3d::view_window window{left,
                                      top,
                                      left + wide - 1,
                                      top + high - 1,
                                      looked_out ? (2 * left + wide - 1) / 2 : across / 2,
                                      looked_out ? (2 * top + high - 1) / 2 : down / 2,
                                      focal};
    drawn_in_ =
        world_window{left, top, wide, high, window.centre_x, window.centre_y, focal, across, down};
    if (scene.stars() || (scene.dust() && !photo_)) {
        screens::wide_sky_layers layers;
        if (scene.stars())
            layers.sky = &sky_;
        if (scene.dust() && !photo_)
            layers.dust = &dust_;
        if (between_on_ && dust_placed_) {
            // (The specks are seen from where the camera is drawn, not where they were moved to.)
            const std::array<std::int32_t, 3> from{eye_now.at.x, eye_now.at.y, eye_now.at.z};
            layers.dust_shift = screens::dust_shift_between(
                dust_at_, {from[0] >> 8, from[1] >> 8, from[2] >> 8}, {}, 0, dust_pace_);
            for (std::size_t k = 0; k < 3; ++k)
                layers.dust_beyond[k] = from[k] - (from[k] >> 8) * 256;
        }
        layers.sky_colours =
            std::span(sky_entries_).first(static_cast<std::size_t>(sky_entry_count_));
        layers.dust_colours =
            std::span(dust_entries_).first(static_cast<std::size_t>(dust_entry_count_));
        // The drive's rush: the stars drawn out as the cockpit draws them in the drive at that
        // share of its full rush, streaming from the way the body it goes along goes.
        if (const int rush = scene.drive_level(scene.shown_tick()); rush > 0) {
            layers.streak_percent = std::max(0, l.streak_light) * rush / 100;
            layers.going = drive_way(record && eye >= 0 ? eye : -1);
        }
        view_.draw_sky(fight, eye >= 0 ? eye : 0, layers, left, top, wide, high, focal);
    }
    present::view3d view3d;
    view3d.colours = &colours_;
    view3d.wide_pixels = l.square_models;
    view3d.window = window;
    if (record && eye < 0) {
        // (The body looked out of has been taken out: nothing is seen but the sky.)
        compositor_.show(r, under);
        world.end();
    } else {
        const int from = eye >= 0 ? eye : 0;
        // (A beam to the body looked out of comes to the foot of its view.)
        auto& world_now = fight.world_ref();
        const int viewpoint = std::exchange(world_now.viewpoint, from);
        // (Each body is placed with its parts of a unit from the eye, at every tick: the camera
        // is aimed at a body's fine place, and a body placed at whole units would stand off that
        // aim by what the rounding leaves, a different amount at every tick. A body far off, as
        // a ship 30,000 units long seen from 90,000 is, would shake by a twentieth of a pixel
        // to and fro, and every one of its edges with it.)
        auto seen = view_.look(fight, from, window, {}, false, true, nullptr);
        world_now.viewpoint = viewpoint;
        // A blast is the next of its models each frame, of the set the game's own ships are of.
        for (auto& item : seen.seen)
            if (item.how == screens::seen_object::as::explosion)
                item.model = static_cast<std::uint16_t>(
                    (world_now.bodies[static_cast<std::size_t>(item.index)].model & 0xFF00) |
                    (item.model & 0xFF));
        view3d.camera = fight.view_camera(from);
        view3d.real_camera = screens::real_view_camera(fight, from);
        const auto lit_at = layered ? lighting_level() : settings::lights_choice::off;
        if (layered)
            view3d.sun = sun_of(from, seen.seen);
        if (lit_at != settings::lights_choice::off) {
            screens::light_view(view3d, *assets_.lighting, lit_at,
                                lamps_of_scene(from, r.palette()));
            view3d.particles = particles_of_scene(from, ctx.sub_tick);
            view3d.most_particles = screens::most_particles(lit_at);
            view3d.keep_depths = !(bursts_.items().empty() && blows_.items().empty());
        }
        present::paint_target target{compositor_.picture().data(), compositor_.width()};
        if (layered) {
            const int per_unit = mesh_per_unit();
            // (Several samples a pixel where the player asked for smooth edges; what is drawn under
            // and over the meshes, the stars, words and pictures, is not of the layer.)
            core::note_smoothable();
            mesh_layer_.start(across * per_unit, down * per_unit,
                              picture_per_unit_ > 0 ? 4
                              : assets_.antialias   ? *assets_.antialias
                                                    : 1);
            target.rgba = mesh_layer_.pixels();
            target.width = across * per_unit;
            target.height = down * per_unit;
            target.per_unit = per_unit;
            target.layer = &mesh_layer_;
        }
        // The drive's burns, each drawn with its body, in its place and turned as it is, as a
        // mesh in the same pass: the bodies nearer than a burn hide it, the body's own hull among
        // them. (Not the body looked out of: its burn is behind the eye.)
        screens::wide_view_painter::body_drawn burns;
        const bool beads = lit_at != settings::lights_choice::off && !scene.setup().looks.empty();
        if (layered && (!scene.setup().glows.empty() || beads)) {
            const bool inside = scene.cockpit_body() >= 0;
            const int phase = screens::drive_burn_phase(scene.shown_tick());
            const auto& palette = r.palette();
            burns = [this, &scene, &palette, phase, inside, from,
                     beads](const screens::seen_wide& item, const present::draw_object& drawn,
                            present::model_painter& painter) {
                const int slot = item.index;
                // (A body blown up burns no more, and its lamps are out.)
                if (item.how == screens::seen_object::as::explosion ||
                    !scene.bodies().shown(slot) || (inside && slot == from))
                    return;
                // A mesh of the body's own, drawn in its place in its own colours.
                const auto with = [&](const present::mesh_model* mesh) {
                    if (mesh)
                        screens::draw_with(painter, drawn, *mesh);
                };
                if (const int level = scene.glow_of(slot);
                    level > 0 && !scene.setup().glows.empty())
                    with(burn_of(level, phase, palette));
                if (beads)
                    draw_beads(slot, drawn, painter);
            };
        }
        view_.draw_objects(fight, from, view3d, target,
                           {seen.seen, seen.beams, seen.ray ? &*seen.ray : nullptr, seen.glare},
                           window, 0, false, burns ? &burns : nullptr);
        hulls_.take(painter_->take_depths());
        // The target turning in the panel's display.
        if (panel && !readings->target.empty())
            if (const int shown = scene.bodies().slot_of(readings->target);
                shown >= 0 && shown != eye && scene.bodies().shown(shown))
                draw_target_display(own, shown, target);
        // A craft's instruments: its hull, speed and charge as pieces risen, the ship's bars dark
        // as its systems are.
        if (craft_panel) {
            const auto& place = craft_place(*record);
            std::vector<screens::cockpit_compositor::dark_place> dark;
            if (ship)
                for (const auto& bar : screens::dark_bars(assets_.cockpit.gauge_bars, *ship))
                    dark.push_back({bar.x, bar.y, bar.w, bar.h});
            const int rise = place.piece_rise;
            const int whole = place.speed_full > 0 ? place.speed_full : 200;
            const long long speed = place.speed_full > 0 ? std::clamp(readings->speed, 0, whole)
                                                         : std::max(readings->speed, 0);
            screens::cockpit_compositor::craft_readings pieces;
            pieces.hull_rise = std::clamp(readings->hull.value_or(100), 0, 100) * rise / 100;
            pieces.speed_rise = static_cast<int>(std::min<long long>(speed * rise / whole, 0x7FFF));
            pieces.charge_rise = std::clamp(readings->charge, 0, 100) * rise / 100;
            compositor_.missile_gauges(*craft_panel, dark, pieces, &place, under);
        }
        compositor_.show(r, under);
        world.end();
        if (layered) {
            const core::stage_scope blending(core::stage::layer_blend);
            r.place_layer({}, 0, 0, across, down, mesh_layer_);
        }
        // What the blows and the blasts did, and the glows, over the bodies (and their meshes);
        // the marks on the window of the body looked out of, over all of it.
        const auto eye_at = world_now.view_eye_at(from);
        const auto camera = fight.view_projection(from);
        bursts_.draw(r, {eye_at.x, eye_at.y, eye_at.z}, camera, window, l.square_models, nullptr,
                     false, &hulls_);
        if (blows_shown() && !(photo_ && photo_->held))
            blows_.draw_flash(r, {eye_at.x, eye_at.y, eye_at.z}, camera, window, l.square_models,
                              false, &hulls_);
        hulls_.clear();
        if (!layered)
            draw_glows(r, from, window);
        if (looked_out && eye == marked_ && blows_shown())
            blows_.draw_window(r, window);
    }
    if (craft)
        draw_craft_hud(ctx, *record, *readings, eye, window, ship.get());
    else if (looked_out && hud != cockpit_record::hud_kind::none)
        draw_cockpit_hud(ctx, *record, *readings, own, eye, window, view3d, ship.get());
    // A shake moves the whole picture out of a cockpit, as a blow on the ship moves a fight's
    // (the cameras shake by themselves).
    if (looked_out)
        if (const auto [dx, dy] = cockpit_shake(); dx != 0 || dy != 0)
            screens::cockpit_compositor::shake2d(r, l.space, dx, dy);

    // Over the picture: in the scene's space, put in the picture's.
    const auto& space = assets_.space;
    const auto sx = [&](int x) {
        return space.width > 0 && space.width != across ? x * across / space.width : x;
    };
    const auto sy = [&](int y) {
        return space.height > 0 && space.height != down ? y * down / space.height : y;
    };
    if (photo_) {
        if (picture_per_unit_ == 0)
            screens::draw_name(ctx, photo_banner_, assets_.views->banner, ctx.colors.text.number());
        return;
    }
    place_colours(r);
    for (const auto* o : scene.overlays(scene.shown_tick())) {
        switch (o->what) {
        case overlay::kind::caption: {
            const auto& font =
                o->font == "small" && ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
            render::text_style style;
            style.fg = render::ink(entry_of(o->colour));
            int x = sx(o->x);
            const int width = r.text_width(font, o->text);
            if (o->align == 1)
                x -= width / 2;
            else if (o->align == 2)
                x -= width;
            r.draw_text({}, font, style, x, sy(o->y), o->text);
            break;
        }
        case overlay::kind::picture:
            if (const auto picture = assets_.picture ? assets_.picture(o->text) : nullptr) {
                // (A display of 256 colours shows one in full colour in the nearest of them.)
                if (picture->format == content::pixel_format::rgba8 && !r.draws_full_colour())
                    r.draw_sprite({}, sx(o->x), sy(o->y),
                                  overlays_kept_.entries_of(*picture, r.palette()));
                else
                    r.draw_sprite({}, sx(o->x), sy(o->y), *picture);
            }
            break;
        case overlay::kind::rect:
            r.fill_rect(
                {}, {render::ink(entry_of(o->colour))},
                {sx(o->x), sy(o->y), sx(o->x + o->w) - sx(o->x), sy(o->y + o->h) - sy(o->y)});
            break;
        }
    }

    // The words and the choice, over all of it.
    draw_boxes(ctx);

    // The fade: a cover of the colour as clear as the fade is far from it; on a picture
    // of the palette's colours alone (no meshes, nothing clear, no cockpit in full colour, no words
    // in colours of their own), the palette itself, toward the colour.
    if (amount <= 0)
        return;
    if (layered || r.draws_own_colours() || (panel && panel->panel->view().seen_on(r))) {
        // (A layer of its own, laid over the whole frame as it stands: the meshes' too.)
        const int per_unit = std::max(1, r.pixels_per_unit());
        fade_layer_.start(across * per_unit, down * per_unit);
        // (Laid on with `fill`, so that a GPU drawing the frame takes these pixels as they are:
        // the layer has no passes for it to draw.)
        const auto alpha = static_cast<std::uint8_t>(std::min(255, amount * 255 / 256));
        fade_layer_.fill({toward.r, toward.g, toward.b, alpha});
        const core::stage_scope blending(core::stage::layer_blend);
        r.place_layer({}, 0, 0, across, down, fade_layer_);
        return;
    }
    // (The toolkit's entries, 240 to 255, are left as they are: a screen put over the scene, such
    // as the question of Alt-Q, is drawn in them.)
    content::palette ramp = r.palette();
    for (std::size_t i = 0; i < toolkit_first; ++i) {
        auto& c = ramp.colors[i];
        c.r = static_cast<std::uint8_t>(c.r + (toward.r - c.r) * amount / 256);
        c.g = static_cast<std::uint8_t>(c.g + (toward.g - c.g) * amount / 256);
        c.b = static_cast<std::uint8_t>(c.b + (toward.b - c.b) * amount / 256);
    }
    r.set_palette(0, std::span<const content::rgb>(ramp.colors.data(), toolkit_first));
}

} // namespace starspeed::games::scene3d
