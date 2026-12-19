#include "games/common/animation/sprite.h"

#include <algorithm>
#include <cstddef>

namespace starspeed::games::animation {

int sprite_sheet::tag_index(std::string_view name) const {
    const auto found = std::ranges::lower_bound(tags, name, {}, &sprite_tag::name);
    return found != tags.end() && found->name == name ? static_cast<int>(found - tags.begin()) : -1;
}

std::optional<std::pair<int, int>> sprite_sheet::point(std::string_view name, int frame) const {
    const auto found = std::ranges::lower_bound(points, name, {}, &sprite_point::name);
    if (found == points.end() || found->name != name)
        return std::nullopt;
    for (const auto& run : found->runs)
        if (frame >= run.from && frame <= run.to)
            return std::pair{run.x, run.y};
    return std::nullopt;
}

bool sprite_hits(const sprite_sheet& sheet, int frame, bool flipped, int x, int y) {
    if (frame < 0 || static_cast<std::size_t>(frame) >= sheet.frames.size())
        return false;
    const auto& f = sheet.frames[static_cast<std::size_t>(frame)];
    // (The pixel of the cut under the point: a flipped frame's columns run from its right.)
    const int col = flipped ? f.w - 1 - (x + (f.w - 1 - f.origin_x)) : x + f.origin_x;
    const int row = y + f.origin_y;
    if (col < 0 || row < 0 || col >= f.w || row >= f.h)
        return false;
    if (sheet.hit == sprite_hit::box)
        return true;
    const auto& p = f.picture;
    if (p.format != content::pixel_format::indexed8 || !p.valid() || col >= p.width ||
        row >= p.height)
        return false;
    return p.pixels[static_cast<std::size_t>(row) * static_cast<std::size_t>(p.width) +
                    static_cast<std::size_t>(col)] != 0;
}

bool sprite_player::flipped() const {
    return sheet_ && tag_ >= 0 && sheet_->tags[static_cast<std::size_t>(tag_)].mirrored;
}

bool sprite_player::play(std::string_view name) {
    return sheet_ && play(sheet_->tag_index(name));
}

bool sprite_player::play(int index) {
    if (!sheet_ || index < 0 || static_cast<std::size_t>(index) >= sheet_->tags.size())
        return false;
    const auto& t = sheet_->tags[static_cast<std::size_t>(index)];
    tag_ = index;
    passes_ = 0;
    finished_ = false;
    const bool backward = t.direction == sprite_direction::reverse ||
                          t.direction == sprite_direction::pingpong_reverse;
    way_ = backward ? -1 : 1;
    enter(backward ? t.to : t.from);
    return true;
}

void sprite_player::enter(int frame) {
    frame_ = frame;
    tick_in_frame_ = 0;
    const auto& t = sheet_->tags[static_cast<std::size_t>(tag_)];
    for (const auto& e : t.events)
        if (e.frame == frame)
            events_.push_back(e.name);
}

void sprite_player::step() {
    events_.clear();
    looped_ = false;
    ended_ = false;
    if (!sheet_ || tag_ < 0 || finished_)
        return;
    if (++tick_in_frame_ < sheet_->frames[static_cast<std::size_t>(frame_)].ticks)
        return;
    advance();
}

void sprite_player::advance() {
    const auto& t = sheet_->tags[static_cast<std::size_t>(tag_)];
    int next = frame_ + way_;
    if (next >= t.from && next <= t.to) {
        enter(next);
        return;
    }
    // A pass has ended.
    passes_ = std::min(passes_ + 1, 1 << 30); // (a tag that plays on for ever counts no further)
    if (t.repeat > 0 && passes_ >= t.repeat) {
        ended_ = true;
        if (const int then = sheet_->tag_index(t.next); then >= 0) {
            play(then);
            return;
        }
        finished_ = true;
        tick_in_frame_ = 0;
        return;
    }
    looped_ = true;
    switch (t.direction) {
    case sprite_direction::forward:
        next = t.from;
        break;
    case sprite_direction::reverse:
        next = t.to;
        break;
    case sprite_direction::pingpong:
    case sprite_direction::pingpong_reverse:
        way_ = -way_;
        next = std::clamp(frame_ + way_, t.from, t.to);
        break;
    }
    enter(next);
}

int sprite_speaker::talk_ticks(int letters) const {
    const long long ticks =
        static_cast<long long>(least) + static_cast<long long>(per_letter) * std::max(letters, 0);
    return static_cast<int>(std::clamp<long long>(ticks, least, std::max(least, most)));
}

} // namespace starspeed::games::animation
