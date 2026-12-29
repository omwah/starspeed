#include "games/common/animation/sprite.h"

#include <algorithm>
#include <cstddef>
#include <semaphore>
#include <system_error>
#include <thread>

namespace starspeed::games::animation {

late_frames::~late_frames() {
    dropped_ = true;
    if (beside_.valid())
        beside_.wait();
}

const std::vector<sprite_frame>& late_frames::get() const {
    std::call_once(once_, [this] {
        made_ = make_();
        make_ = nullptr; // (with the file it holds)
    });
    return made_;
}

void late_frames::begin() const {
    if (begun_.exchange(true))
        return;
    // (A few at once, as a sheet that is being unpacked takes much memory.)
    static std::counting_semaphore<> places(
        std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 4));
    try {
        beside_ = std::async(std::launch::async, [this] {
            places.acquire();
            try {
                if (!dropped_)
                    get();
            } catch (...) {
                // (No memory for it now: whoever draws it tries again.)
            }
            places.release();
        });
    } catch (const std::system_error&) {
        // (No thread is to be had: they are made as they are drawn.)
    }
}

const sprite_frame& sprite_sheet::drawn(int frame) const {
    return (late ? late->get() : frames)[static_cast<std::size_t>(frame)];
}

void sprite_sheet::begin_pictures() const {
    if (late)
        late->begin();
    for (const auto& layer : layers)
        if (layer.sheet)
            layer.sheet->begin_pictures();
}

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
    const auto& seen = sheet.drawn(frame);
    const auto& p = seen.picture;
    const int px = col - seen.part_x, py = row - seen.part_y;
    if (!p.valid() || px < 0 || py < 0 || px >= p.width || py >= p.height)
        return false;
    const auto at = static_cast<std::size_t>(py) * static_cast<std::size_t>(p.width) +
                    static_cast<std::size_t>(px);
    return p.format == content::pixel_format::rgba8 ? p.pixels[at * 4 + 3] >= 128
                                                    : p.pixels[at] != 0;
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

void take_full_colour(sprite_frame& f, const content::image& sheet, const content::image* mask) {
    const auto wide = static_cast<std::size_t>(sheet.width);
    const auto at = [&](int x, int y) {
        return static_cast<std::size_t>(f.y + y) * wide + static_cast<std::size_t>(f.x + x);
    };
    int left = f.w, right = -1, top = f.h, bottom = -1;
    for (int y = 0; y < f.h; ++y) {
        const std::uint8_t* const row = &sheet.pixels[at(0, y) * 4];
        const auto drawn = [&](int x) { return row[static_cast<std::size_t>(x) * 4 + 3] != 0; };
        int a = 0, b = f.w - 1;
        while (a < f.w && !drawn(a))
            ++a;
        if (a == f.w)
            continue;
        while (!drawn(b))
            --b;
        left = std::min(left, a), right = std::max(right, b);
        top = std::min(top, y), bottom = y;
    }
    f.picture = {};
    f.picture.format = content::pixel_format::rgba8;
    f.dye_mask = {};
    f.part_x = f.part_y = 0;
    if (right < 0)
        return;
    f.part_x = left, f.part_y = top;
    f.picture.width = right - left + 1, f.picture.height = bottom - top + 1;
    const auto row_bytes = static_cast<std::size_t>(f.picture.width) * 4;
    f.picture.pixels.reserve(row_bytes * static_cast<std::size_t>(f.picture.height));
    for (int y = top; y <= bottom; ++y) {
        const std::uint8_t* const row = &sheet.pixels[at(left, y) * 4];
        f.picture.pixels.insert(f.picture.pixels.end(), row, row + row_bytes);
    }
    if (!mask)
        return;
    f.dye_mask.width = f.picture.width, f.dye_mask.height = f.picture.height;
    for (int y = top; y <= bottom; ++y) {
        const std::uint8_t* const row = &mask->pixels[at(left, y)];
        f.dye_mask.pixels.insert(f.dye_mask.pixels.end(), row, row + f.picture.width);
    }
}

content::image whole_cut(const sprite_frame& f) {
    content::image out;
    out.format = content::pixel_format::rgba8;
    out.width = f.w, out.height = f.h;
    out.pixels.assign(static_cast<std::size_t>(f.w) * static_cast<std::size_t>(f.h) * 4, 0);
    const auto row_bytes = static_cast<std::ptrdiff_t>(f.picture.width) * 4;
    for (int y = 0; y < f.picture.height; ++y)
        std::copy_n(f.picture.pixels.begin() + y * row_bytes, row_bytes,
                    out.pixels.begin() +
                        (static_cast<std::ptrdiff_t>(f.part_y + y) * f.w + f.part_x) * 4);
    return out;
}

int sprite_speaker::talk_ticks(int letters) const {
    const long long ticks =
        static_cast<long long>(least) + static_cast<long long>(per_letter) * std::max(letters, 0);
    return static_cast<int>(std::clamp<long long>(ticks, least, std::max(least, most)));
}

} // namespace starspeed::games::animation
