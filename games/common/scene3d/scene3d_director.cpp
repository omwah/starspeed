// What a 3D scene is at each tick (see the header).
#include "games/common/scene3d/scene3d_director.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::scene3d {

int fade::amount(std::int64_t now) const {
    const std::int64_t share = share_of_time(begun, ticks, now);
    const auto part = static_cast<int>(share * 256 / whole_share);
    return out ? part : 256 - part;
}

namespace {

director_setup with_stream(director_setup setup, core::rng* stream) {
    setup.env.rng = stream;
    return setup;
}

} // namespace

director::director(director_setup setup)
    : setup_(with_stream(std::move(setup), &world_rng_)),
      world_(setup_.env, setup_.ticks_per_second),
      rng_(static_cast<std::uint32_t>(setup_.seed)), log_(setup_.log) {
    // (Until the scene shows a camera: from the world's middle, looking ahead.)
    eye_.viewer = 0;
}

core::result<void> director::take_set(const set_record& set) {
    stars_ = set.stars;
    dust_ = set.dust;
    paths_ = set.paths;
    for (const auto& b : set.bodies)
        if (auto made = world_.add(b, setup_.models, tick_); !made)
            return core::fail(core::errc::invalid,
                              "the body \"" + b.id + "\": " + made.error().message);
    for (const auto& c : set.cameras)
        if (auto made = add_camera(c); !made)
            return std::unexpected(made.error());
    return {};
}

void director::set_sky(std::optional<bool> stars, std::optional<bool> dust) {
    if (stars)
        stars_ = *stars;
    if (dust)
        dust_ = *dust;
}

int director::camera_of(std::string_view id) const {
    for (std::size_t i = 0; i < cameras_.size(); ++i)
        if (cameras_[i].id == id)
            return static_cast<int>(i);
    return -1;
}

core::result<int> director::add_camera(camera_record camera) {
    if (camera_of(camera.id) >= 0)
        return core::fail(core::errc::invalid, "there is a camera \"" + camera.id + "\" already");
    if (cameras_.size() >= ceilings::cameras)
        return core::fail(core::errc::invalid, "the scene has " +
                                                   std::to_string(ceilings::cameras) +
                                                   " cameras already (a technical ceiling)");
    cameras_.push_back(std::move(camera));
    return static_cast<int>(cameras_.size()) - 1;
}

const camera_record* director::camera(int number) const {
    return number >= 0 && static_cast<std::size_t>(number) < cameras_.size()
               ? &cameras_[static_cast<std::size_t>(number)]
               : nullptr;
}

void director::view(int number) {
    viewing_ = number;
    cut_ = true;
}

void director::drop_expired() {
    std::erase_if(overlays_, [this](const overlay& o) { return o.until >= 0 && o.until <= tick_; });
}

core::result<int> director::add_overlay(overlay o) {
    drop_expired();
    if (overlays_.size() >= ceilings::overlays)
        return core::fail(core::errc::invalid,
                          "the scene has " + std::to_string(ceilings::overlays) +
                              " captions, pictures and rectangles up already (a technical "
                              "ceiling)");
    o.id = ++overlays_made_;
    overlays_.push_back(std::move(o));
    return overlays_.back().id;
}

void director::clear(int id) {
    if (id == 0)
        overlays_.clear();
    else
        std::erase_if(overlays_, [id](const overlay& o) { return o.id == id; });
}

std::vector<const overlay*> director::overlays(std::int64_t at) const {
    std::vector<const overlay*> out;
    for (const auto& o : overlays_)
        if (o.until < 0 || at < o.until)
            out.push_back(&o);
    std::ranges::stable_sort(out, {}, [](const overlay* o) { return o->layer; });
    return out;
}

void director::set_fade(fade f) {
    f.begun = tick_;
    fade_ = f;
}

core::result<int> director::start_sound(std::string cue) {
    // (Only a sound that plays until it is stopped stays: one that ends by itself, and a name with
    // no sound, are not counted. Told from the game's data, not from what is heard.)
    const bool loops = !cue.empty() && setup_.cue_loops && setup_.cue_loops(cue);
    if (loops && playing_.size() >= ceilings::sounds)
        return core::fail(core::errc::invalid,
                          "the scene has " + std::to_string(ceilings::sounds) +
                              " sounds that loop playing already (a technical ceiling)");
    const int handle = ++sounds_made_;
    if (loops)
        playing_.push_back(handle);
    if (!cue.empty())
        sound_orders_.push_back({sound_order::kind::start, handle, std::move(cue), 0});
    return handle;
}

void director::stop_sound(int handle, std::int64_t fade_ticks) {
    if (handle <= 0 || handle > sounds_made_)
        return;
    // (A sound that loops leaves the count; the screen stops whatever of it still sounds, and a
    // stop of one that has ended, or was stopped, does nothing.)
    if (const auto at = std::ranges::find(playing_, handle); at != playing_.end())
        playing_.erase(at);
    sound_orders_.push_back({sound_order::kind::stop, handle, {}, fade_ticks});
}

void director::music(std::string cue) {
    sound_orders_.push_back({sound_order::kind::music, 0, std::move(cue), 0});
}

std::vector<sound_order> director::take_sounds() {
    return std::exchange(sound_orders_, {});
}

void director::wait_ticks(std::int64_t ticks) {
    wait_ = {wait::kind::ticks, tick_ + std::max<std::int64_t>(1, ticks), -1};
}

void director::wait_body(int slot) {
    wait_ = {wait::kind::body, 0, slot};
}

bool director::due() const {
    switch (wait_.what) {
    case wait::kind::none:
        return true;
    case wait::kind::ticks:
        return tick_ >= wait_.until;
    case wait::kind::body:
        return world_.still(wait_.body, tick_);
    }
    return true;
}

int director::random(int below) {
    return rng_.below(static_cast<std::int16_t>(std::clamp(below, 1, 32767)));
}

void director::settle() {
    world_.step(tick_);
    drop_expired();
    // (The scene's first camera, until one is cut to.)
    if (viewing_ < 0 && !cameras_.empty())
        view(0);
    const auto* shown = camera(viewing_);
    if (!shown) {
        eye_ = {};
        fov_ = 60;
        return;
    }
    if (cut_) {
        camera_.reset(shown->view, static_cast<int>(tick_), world_.ticks_per_second());
        cut_ = false;
    }
    screens::camera_snapshot now;
    now.tick = static_cast<int>(tick_);
    const int of = shown->of.empty() ? -1 : world_.slot_of(shown->of);
    if (of >= 0) {
        const auto at = world_.at(of);
        now.at = {static_cast<std::int32_t>(at.x), static_cast<std::int32_t>(at.y),
                  static_cast<std::int32_t>(at.z)};
        now.facing = world_.facing(of);
    }
    camera_.step(now);
    eye_ = camera_.eye();
    eye_.viewer = 0;
    fov_ = shown->view.fov;
}

void director::note(std::string line) {
    if (log_)
        log_lines_.push_back("tick " + std::to_string(tick_) + ": " + std::move(line));
}

} // namespace starspeed::games::scene3d
