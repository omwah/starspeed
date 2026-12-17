// The screen of a 3D scene (see the header).
#include "games/common/scene3d/scene3d_screen.h"

#include "core/frame_stages.h"
#include "games/common/audio/cue_names.h"
#include "games/common/screens/cinematic_camera.h"
#include "render/renderer.h"

#include <algorithm>
#include <charconv>
#include <span>
#include <utility>

namespace starspeed::games::scene3d {

// ---- the model sets -------------------------------------------------------------------------------

core::result<found_model> model_table::find(std::string_view set, std::string_view entry) {
    const std::string named(set);
    auto at = places_.find(named);
    std::shared_ptr<const formats::model_catalog> catalog;
    if (at == places_.end()) {
        catalog = from_.catalog ? from_.catalog(set) : nullptr;
        if (!catalog)
            return core::fail(core::errc::not_found, "the game has no model set \"" + named + "\"");
        if (catalogs_.size() >= 256)
            return core::fail(core::errc::invalid,
                              "a scene's bodies are of 256 model sets at most (a technical "
                              "ceiling)");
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
    if (object < 0 || static_cast<std::size_t>(object) >= catalog->objects.size() ||
        object > 127 || catalog->objects[static_cast<std::size_t>(object)].detail.empty())
        return core::fail(core::errc::not_found,
                          "the model set \"" + named + "\" has no mesh \"" + std::string(entry) +
                              "\"");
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

model_finder model_table::finder() {
    return [this](std::string_view set, std::string_view entry) { return find(set, entry); };
}

// ---- the screen -----------------------------------------------------------------------------------

namespace {

/// How long the sounds a scene leaves playing take to fall silent as it ends: a short fade.
constexpr double end_fade_seconds = 0.1;

/// The first of the palette's entries that are the toolkit's own colours.
constexpr std::size_t toolkit_first = 240;

} // namespace

screen::screen(assets a)
    : assets_(std::move(a)), name_("scene3d." + assets_.script->name()),
      painter_(present::make_painter(assets_.presentation, *assets_.trig)),
      compositor_(assets_.layout, true), view_(*painter_, compositor_) {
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
    sky_.scatter({std::max(l.sky.stars, 1), l.sky.seed, l.sky.bright, l.sky.band,
                  sky_entry_count_});
    dust_.scatter({std::max(l.dust.count, 1), l.sky.seed + 1, l.dust.box, l.dust.near,
                   l.dust.trail, dust_entry_count_});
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
            if (const auto voice = ctx.start_voice(order.cue); voice != 0) {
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
        case sound_order::kind::music:
            ctx.play(order.cue == "stop" ? cues::silence : std::string_view(order.cue));
            break;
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
    if (dust_placed_)
        dust_.advance(now[0] - dust_at_[0], now[1] - dust_at_[1], now[2] - dust_at_[2]);
    dust_at_ = now;
    dust_placed_ = true;
}

ui::screen_action screen::finish(ui::screen_context& ctx, bool skipped) {
    over_ = true;
    skipped_ = skipped;
    // Its sounds stop (those the scripts' handlers ask for afterwards are theirs), the tune as it
    // says, and the colours are those it found.
    for (const auto& order : assets_.scene->take_sounds())
        if (order.what == sound_order::kind::music)
            ctx.play(order.cue == "stop" ? cues::silence : std::string_view(order.cue));
    stop_voices(sound_ ? sound_ : ctx.sound, end_fade_seconds);
    if (assets_.script->options().music_stops_after)
        ctx.play(cues::silence);
    if (found_palette_)
        ctx.renderer.set_palette(
            0, std::span<const content::rgb>(found_palette_->colors.data(), 256));
    flush_log();
    if (assets_.ended)
        assets_.ended(skipped);
    return ui::screen_action::pop();
}

ui::screen_action screen::update(ui::screen_context& ctx) {
    if (over_)
        return ui::screen_action::pop();
    auto& scene = *assets_.scene;
    auto& script = *assets_.script;
    if (!begun_) {
        begun_ = true;
        if (assets_.began)
            assets_.began();
        const auto& music = script.options().music;
        if (music == "silence")
            ctx.play(cues::silence);
        else if (music != "keep")
            ctx.play(music);
    } else if (skip_pressed(ctx)) {
        script.skipped(scene);
        return finish(ctx, true);
    }
    if (scene.finished()) {
        script.ended(scene);
        return finish(ctx, false);
    }
    if (scene.due()) {
        const auto ran = script.resume(scene);
        if (ran == scene_script::state::failed) {
            // (An error ends the scene, and runs nothing of the script's: the mod stays on.)
            return finish(ctx, false);
        }
        if (ran == scene_script::state::finished || scene.finished()) {
            script.ended(scene);
            return finish(ctx, false);
        }
    }
    scene.settle();
    move_dust();
    play_sounds(ctx);
    flush_log();
    scene.advance();
    return ui::screen_action::none();
}

void screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    auto& scene = *assets_.scene;
    auto& fight = scene.bodies().fight();
    const auto& l = assets_.layout;
    const int across = l.space.width, down = l.space.height;
    // The colours: the bodies' over those it found, the toolkit's kept (240 to 255), the sky's.
    if (!found_palette_)
        found_palette_ = r.palette();
    content::palette colours = *found_palette_;
    if (assets_.palette)
        std::copy_n(assets_.palette->colors.begin(), 240, colours.colors.begin());
    r.set_palette(0, std::span<const content::rgb>(colours.colors.data(), 256));
    // (The painter's table of catalogues grows as the script names sets.)
    screens::wide_view_assets view;
    view.catalogs = assets_.models->catalogs();
    view.layout = &assets_.layout;
    view.presentation = assets_.presentation;
    view_.set_assets(std::move(view));
    view_.apply_sky_colours(r);
    // A fade of an indexed picture is the palette's, toward the colour.
    const auto& faded = scene.fading();
    const int amount = faded ? faded->amount(scene.shown_tick()) : 0;
    content::rgb toward{0, 0, 0};
    if (faded && faded->colour == fade::to::white)
        toward = {255, 255, 255};
    else if (faded && faded->colour == fade::to::entry)
        toward = r.palette().colors[static_cast<std::size_t>(faded->entry & 0xFF)];
    const bool layered = assets_.presentation && assets_.presentation->draws_meshes();

    core::stage_scope world(core::stage::world);
    r.clear(0, 0);
    compositor_.clear();
    const int focal = screens::cinematic_focal(scene.fov(), across);
    fight.set_free_eye(scene.eye());
    const space3d::view_window window{0, 0, across - 1, down - 1, across / 2, down / 2, focal};
    if (scene.stars() || scene.dust()) {
        screens::wide_sky_layers layers;
        if (scene.stars())
            layers.sky = &sky_;
        if (scene.dust())
            layers.dust = &dust_;
        layers.sky_colours = std::span(sky_entries_).first(static_cast<std::size_t>(sky_entry_count_));
        layers.dust_colours =
            std::span(dust_entries_).first(static_cast<std::size_t>(dust_entry_count_));
        view_.draw_sky(fight, 0, layers, 0, 0, across, down, focal);
    }
    const auto seen = view_.look(fight, 0, window, {}, false, false, nullptr);
    present::view3d view3d;
    view3d.colours = &colours_;
    view3d.wide_pixels = l.square_models;
    view3d.window = window;
    view3d.camera = fight.view_camera(0);
    present::paint_target target{compositor_.picture().data(), compositor_.width()};
    if (layered) {
        const int per_unit = std::max(1, assets_.presentation->pixels_per_unit(l.space));
        mesh_layer_.start(across * per_unit, down * per_unit);
        target.rgba = mesh_layer_.pixels();
        target.width = across * per_unit;
        target.height = down * per_unit;
        target.per_unit = per_unit;
        target.layer = &mesh_layer_;
    }
    view_.draw_objects(fight, 0, view3d, target,
                       {seen.seen, seen.beams, seen.ray ? &*seen.ray : nullptr, seen.glare},
                       window, 0, false);
    compositor_.show(r);
    world.end();
    if (layered) {
        const core::stage_scope blending(core::stage::layer_blend);
        r.place_layer({}, 0, 0, across, down, mesh_layer_);
    }

    // Over the picture: in the scene's space, put in the picture's.
    const auto& space = assets_.space;
    const auto sx = [&](int x) {
        return space.width > 0 && space.width != across ? x * across / space.width : x;
    };
    const auto sy = [&](int y) {
        return space.height > 0 && space.height != down ? y * down / space.height : y;
    };
    for (const auto* o : scene.overlays(scene.shown_tick())) {
        switch (o->what) {
        case overlay::kind::caption: {
            const auto& font =
                o->font == "small" && ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
            render::text_style style;
            style.fg = static_cast<render::color_index>(o->colour & 0xFF);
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
            if (const auto picture = assets_.picture ? assets_.picture(o->text) : nullptr)
                r.draw_sprite({}, sx(o->x), sy(o->y), *picture);
            break;
        case overlay::kind::rect:
            r.fill_rect({}, {static_cast<render::color_index>(o->colour & 0xFF)},
                        {sx(o->x), sy(o->y), sx(o->x + o->w) - sx(o->x), sy(o->y + o->h) - sy(o->y)});
            break;
        }
    }

    // The fade: a cover of the colour as clear as the fade is far from it; on a picture of the
    // palette's colours alone (no meshes, nothing clear), the palette itself, toward the colour.
    if (amount <= 0)
        return;
    if (layered) {
        // (A layer of its own, laid over the whole frame as it stands: the meshes' too.)
        const int per_unit = std::max(1, assets_.presentation->pixels_per_unit(l.space));
        fade_layer_.start(across * per_unit, down * per_unit);
        const auto alpha = static_cast<std::uint8_t>(std::min(255, amount * 255 / 256));
        if (auto* pixel = fade_layer_.pixels())
            for (std::size_t i = 0, n = static_cast<std::size_t>(fade_layer_.width()) *
                                        static_cast<std::size_t>(fade_layer_.height());
                 i < n; ++i, pixel += 4)
                pixel[0] = toward.r, pixel[1] = toward.g, pixel[2] = toward.b, pixel[3] = alpha;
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
