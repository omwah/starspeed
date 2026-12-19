// The screen of a room (see the header).
#include "games/common/room/room_screen.h"

#include "games/common/audio/cue_names.h"
#include "games/common/ui/ui.h"
#include "render/renderer.h"

#include <algorithm>
#include <span>
#include <utility>

namespace starspeed::games::room {

namespace {

/// How long the room's sounds take to fade as it is left.
constexpr double end_fade_seconds = 0.1;
/// The game's clock.
constexpr int ticks_per_second = 70;

} // namespace

screen::screen(assets a) : assets_(std::move(a)), name_("room." + assets_.script->name()) {}

screen::~screen() {
    // (A room that goes with its game, never left, drops its threads and stops its sounds.)
    if (!over_) {
        assets_.script->drop();
        stop_voices(sound_);
    }
}

bool screen::failed(room_script::state s) {
    if (s != room_script::state::failed)
        return false;
    if (failure_.empty())
        failure_ = assets_.script->error();
    if (failure_.empty())
        failure_ = "its script failed";
    return true;
}

void screen::stop_voices(audio::cue_player* sound) {
    if (sound)
        for (const auto& [handle, voice] : voices_)
            sound->stop_voice(voice, end_fade_seconds);
    voices_.clear();
}

ui::screen_action screen::finish(ui::screen_context& ctx) {
    over_ = true;
    auto& d = *assets_.room;
    // (Left by the player or by `r.leave`, its `on_leave` runs; an error runs nothing.)
    if (failure_.empty())
        assets_.script->left(d);
    else
        assets_.script->drop();
    if (failure_.empty() && !assets_.script->error().empty())
        failure_ = assets_.script->error();
    for (const auto& order : d.take_sounds())
        if (order.what == sound_order::kind::music)
            ctx.play(order.cue == "stop" ? cues::silence : std::string_view(order.cue));
    stop_voices(sound_ ? sound_ : ctx.sound);
    if (assets_.script->options().music_stops_after)
        ctx.play(cues::silence);
    if (found_palette_)
        ctx.renderer.set_palette(0,
                                 std::span<const content::rgb>(found_palette_->colors.data(), 256));
    if (assets_.left)
        assets_.left();
    if (assets_.done)
        assets_.done(*this);
    return ui::screen_action::pop();
}

void screen::play_sounds(ui::screen_context& ctx) {
    for (auto& order : assets_.room->take_sounds()) {
        switch (order.what) {
        case sound_order::kind::start:
            if (order.cue.empty())
                break;
            if (const auto voice = ctx.start_voice(order.cue); voice != 0) {
                voices_[order.handle] = voice;
                sound_ = ctx.sound;
            }
            break;
        case sound_order::kind::stop:
            if (const auto at = voices_.find(order.handle); at != voices_.end()) {
                ctx.stop_voice(at->second,
                               static_cast<double>(order.fade_ticks) / ticks_per_second);
                voices_.erase(at);
            }
            break;
        case sound_order::kind::music:
            ctx.play(order.cue == "stop" ? cues::silence : std::string_view(order.cue));
            break;
        }
    }
    // (A voice that has ended by itself is let go.)
    for (auto at = voices_.begin(); at != voices_.end();)
        at = ctx.sound && !ctx.voice_playing(at->second) ? voices_.erase(at) : std::next(at);
}

void screen::act(int index) {
    auto& d = *assets_.room;
    if (index < 0 || index >= d.count() || !d.pointable(index))
        return;
    if (assets_.clicked)
        assets_.clicked(d.at(index).record.id);
    bool taken = false;
    static_cast<void>(failed(assets_.script->click(d, index, taken)));
}

void screen::point(ui::screen_context& ctx) {
    auto& d = *assets_.room;
    const auto& in = ctx.input;
    const auto order = d.key_order();
    // The pointer points at what is under it: tried again at every tick (what is under it moves,
    // hides, shows and changes too), unless the keys chose since it last moved.
    if (in.pointer_dx() != 0 || in.pointer_dy() != 0)
        by_keys_ = false;
    if (!by_keys_)
        pointed_ = d.hit(in.pointer_x(), in.pointer_y());
    // The keys go from one thing to the next (Shift with Tab: back).
    int way = 0;
    if (in.pressed("room.next"))
        way = in.code_down("key:left_shift") || in.code_down("key:right_shift") ? -1 : 1;
    else if (in.pressed("room.previous") || in.pressed("ui.left") || in.pressed("ui.up"))
        way = -1;
    else if (in.pressed("ui.right") || in.pressed("ui.down"))
        way = 1;
    if (way != 0 && !order.empty()) {
        const auto at = std::ranges::find(order, pointed_);
        if (at == order.end()) {
            pointed_ = way > 0 ? order.front() : order.back();
        } else {
            const auto n = static_cast<long long>(order.size());
            const long long next = ((at - order.begin()) + way + n) % n;
            pointed_ = order[static_cast<std::size_t>(next)];
        }
        by_keys_ = true;
    }
    if (!in.pressed("room.act"))
        return;
    if (in.code_pressed("mouse:left")) {
        // (A click acts on what is under the pointer, and on nothing where nothing is.)
        pointed_ = d.hit(in.pointer_x(), in.pointer_y());
        by_keys_ = false;
        act(pointed_);
    } else if (pointed_ >= 0 && d.pointable(pointed_)) {
        act(pointed_);
    } else if (!order.empty()) {
        // (With nothing chosen, the key chooses the first.)
        pointed_ = order.front();
        by_keys_ = true;
    }
}

ui::screen_action screen::update(ui::screen_context& ctx) {
    if (over_)
        return ui::screen_action::pop();
    auto& d = *assets_.room;
    auto& script = *assets_.script;
    if (!begun_) {
        begun_ = true;
        if (assets_.entered)
            assets_.entered();
        const auto& music = script.options().music;
        if (music == "silence")
            ctx.play(cues::silence);
        else if (music != "keep")
            ctx.play(music);
        if (failed(script.begin(d)))
            return finish(ctx);
    } else {
        if (ctx.input.pressed("room.leave") && script.options().leave_by_key)
            return finish(ctx);
        if (failed(script.run(d)))
            return finish(ctx);
    }
    if (!d.leaving() && !script.blocking())
        point(ctx);
    if (!failure_.empty())
        return finish(ctx);
    if (failure_.empty() && !d.fault().empty())
        failure_ = d.fault();
    if (!failure_.empty())
        return finish(ctx);
    if (pointed_ >= 0 && (pointed_ >= d.count() || !d.pointable(pointed_)))
        pointed_ = -1;
    // The names the frames fire: those of the tags begun at this tick, then, the sprites a tick
    // on, those of the frames that come up at the next.
    for (int part = 0; part < 2 && !d.leaving(); ++part) {
        if (part == 1)
            d.step();
        if (const auto events = d.take_events(); !events.empty())
            if (failed(script.frame_events(d, events)))
                return finish(ctx);
        if (!d.fault().empty()) {
            failure_ = d.fault();
            return finish(ctx);
        }
    }
    play_sounds(ctx);
    if (d.leaving())
        return finish(ctx);
    return ui::screen_action::none();
}

void screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& d = *assets_.room;
    if (!found_palette_)
        found_palette_ = r.palette();
    r.clear(0, static_cast<render::color_index>(assets_.colour & 0xFF));
    // The colours: the backdrop's, or else those of the first sprite that has them; the toolkit's
    // over 240 to 255 (the names and the frame are drawn in them).
    if (assets_.backdrop) {
        ui::install_image_palette(r, *assets_.backdrop);
    } else {
        for (int i = 0; i < d.count(); ++i)
            if (const auto& sheet = d.at(i).sheet; sheet && sheet->palette) {
                content::image colours_of;
                colours_of.pal = sheet->palette;
                colours_of.pal_first = sheet->pal_first, colours_of.pal_last = sheet->pal_last;
                ui::install_image_palette(r, colours_of);
                break;
            }
    }
    ui::install_ui_palette(r);
    if (assets_.backdrop)
        r.draw_sprite({}, 0, 0, *assets_.backdrop);
    for (const int i : d.draw_order()) {
        const auto& o = d.at(i);
        if (o.record.shown && o.figure)
            o.figure->draw(r, {}, 0, 0, o.record.x, o.record.y);
    }
    for (const auto& c : d.captions()) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(c.colour & 0xFF);
        int x = c.x;
        const int width = r.text_width(ctx.font, c.text);
        if (c.align == sequence::align::centre)
            x -= width / 2;
        else if (c.align == sequence::align::right)
            x -= width;
        r.draw_text({}, ctx.font, style, x, c.y, c.text);
    }
    // What is pointed at: its name over it, and a frame about it where the keys chose it.
    if (assets_.script->blocking() || pointed_ < 0 || pointed_ >= d.count() ||
        !d.pointable(pointed_))
        return;
    const auto b = d.bounds(pointed_);
    if (!b)
        return;
    const auto& colours = ctx.colors;
    if (by_keys_)
        ui::draw_frame(r, {}, {b->x - 1, b->y - 1, b->w + 2, b->h + 2}, colours.highlight);
    const auto& space = d.setup().space;
    const std::string& text = *d.at(pointed_).record.name;
    const int w = r.text_width(ctx.font, text) + 12;
    const int h = ctx.line_height + 4;
    int x = b->x + b->w / 2 - w / 2;
    int y = b->y - h - 2;
    if (y < 0)
        y = b->y + b->h + 2;
    x = std::clamp(x, 0, std::max(0, space.width - w));
    y = std::clamp(y, 0, std::max(0, space.height - h));
    r.fill_rect({}, {colours.background, render::color_op::replace}, {x, y, w, h});
    ui::draw_frame(r, {}, {x, y, w, h}, colours.frame);
    render::text_style style;
    style.fg = colours.text;
    r.draw_text({}, ctx.font, style, x + 6, y + 2, text);
}

} // namespace starspeed::games::room
