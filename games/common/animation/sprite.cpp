#include "games/common/animation/sprite.h"

#include <algorithm>
#include <cstddef>
#include <semaphore>
#include <system_error>
#include <thread>

namespace starspeed::games::animation {

late_frames::late_frames(std::vector<sprite_frame> frames, opener open)
    : frames_(std::move(frames)), packed_(frames_.size()), open_(std::move(open)) {}

late_frames::~late_frames() {
    dropped_ = true;
    if (beside_.valid())
        beside_.wait();
}

bool late_frames::more() const {
    if (!open_)
        return false;
    const auto take = [this](const std::vector<int>& which, const sprite_frame& made) {
        packed_frame packed;
        packed.made = true;
        packed.about.part_x = made.part_x, packed.about.part_y = made.part_y;
        packed.picture = std::make_shared<const packed_picture>(made.picture);
        if (!made.dye_mask.pixels.empty())
            packed.dye_mask = std::make_shared<const packed_picture>(made.dye_mask);
        for (const int i : which)
            packed_[static_cast<std::size_t>(i)] = packed;
    };
    try {
        if (!source_)
            source_ = open_();
        if (source_->step(take))
            return true;
    } catch (...) {
        source_ = nullptr; // (whoever draws it begins again)
        throw;
    }
    source_ = nullptr;
    open_ = nullptr;
    return false;
}

void late_frames::let_go() const {
    // (With more figures of one sprite than `kept_for`, all that are shown are kept: they would
    // else be unpacked anew at every picture of the game.)
    const auto keep = std::max(kept_for, in_picture_ * 2);
    std::erase_if(shown_, [&](const shown_frame& s) {
        if (asked_ - s.asked <= keep)
            return false;
        auto& gone = frames_[static_cast<std::size_t>(s.frame)];
        std::vector<std::uint8_t>().swap(gone.picture.pixels);
        std::vector<std::uint8_t>().swap(gone.dye_mask.pixels);
        gone.picture.width = gone.picture.height = 0;
        gone.dye_mask.width = gone.dye_mask.height = 0;
        return true;
    });
}

const sprite_frame& late_frames::get(int frame) const {
    auto& out = frames_[static_cast<std::size_t>(frame)];
    ++asked_;
    if (const auto at = std::ranges::find(shown_, frame, &shown_frame::frame); at != shown_.end()) {
        at->asked = asked_;
        return out;
    }
    let_go();
    packed_frame packed;
    {
        ++wanted_;
        const std::lock_guard lock(making_);
        --wanted_;
        wanted_.notify_all();
        auto& one = packed_[static_cast<std::size_t>(frame)];
        while (!one.made && more()) {
        }
        packed = one;
    }
    out.part_x = packed.about.part_x, out.part_y = packed.about.part_y;
    const auto unpack = [](content::image& to, const packed_picture* from) {
        if (!from)
            return;
        to.pixels = from->pixels();
        to.format = from->format();
        to.width = from->width(), to.height = from->height();
    };
    unpack(out.picture, packed.picture.get());
    unpack(out.dye_mask, packed.dye_mask.get());
    shown_.push_back({frame, asked_});
    return out;
}

void late_frames::begin() const {
    // (Each figure of the sprite calls this, and then all are drawn.)
    if (asked_ != picture_from_) {
        in_picture_ = asked_ - picture_from_, picture_from_ = asked_;
        let_go();
    }
    if (begun_.exchange(true))
        return;
    // (A few at once, so that the game is left a processor.)
    static std::counting_semaphore<> places(
        std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 4));
    try {
        beside_ = std::async(std::launch::async, [this] {
            places.acquire();
            try {
                for (bool left = true; left && !dropped_;) {
                    for (int n = wanted_; n > 0; n = wanted_)
                        wanted_.wait(n);
                    const std::lock_guard lock(making_);
                    left = more();
                }
            } catch (...) {
                // (No memory for it now: whoever draws it tries again.)
            }
            places.release();
        });
    } catch (const std::system_error&) {
        // (No thread is to be had: they are made as they are drawn.)
    }
}

std::size_t late_frames::shown_bytes() const {
    std::size_t out = 0;
    for (const auto& f : frames_)
        out += f.picture.pixels.size() + f.dye_mask.pixels.size();
    return out;
}

const sprite_frame& sprite_sheet::drawn(int frame) const {
    return late ? late->get(frame) : frames[static_cast<std::size_t>(frame)];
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

bool sprite_player::go_on_as(int index) {
    if (!sheet_ || tag_ < 0 || index < 0 || static_cast<std::size_t>(index) >= sheet_->tags.size())
        return false;
    const auto& now = sheet_->tags[static_cast<std::size_t>(tag_)];
    const auto& then = sheet_->tags[static_cast<std::size_t>(index)];
    if (now.from != then.from || now.to != then.to || now.direction != then.direction ||
        now.repeat != then.repeat)
        return false;
    tag_ = index;
    return true;
}

int sprite_player::ticks_in_tag() const {
    if (!sheet_ || tag_ < 0)
        return 0;
    const auto& t = sheet_->tags[static_cast<std::size_t>(tag_)];
    const int until = finished_ ? t.to + 1 : frame_;
    int gone = finished_ ? 0 : tick_in_frame_;
    for (int k = t.from; k < until; ++k)
        gone += sheet_->frames[static_cast<std::size_t>(k)].ticks;
    return gone;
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

void take_full_colour(sprite_frame& f, const row_of_pixels& sheet, const row_of_pixels& mask,
                      content::pixel_format mask_format) {
    const auto across = static_cast<std::size_t>(f.x) * 4;
    int left = f.w, right = -1, top = f.h, bottom = -1;
    for (int y = 0; y < f.h; ++y) {
        const std::uint8_t* const row = sheet(f.y + y) + across;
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
    const auto part = static_cast<std::size_t>(f.x + left), wide = f.picture.width * std::size_t{4};
    f.picture.pixels.reserve(wide * static_cast<std::size_t>(f.picture.height));
    for (int y = top; y <= bottom; ++y) {
        const std::uint8_t* const row = sheet(f.y + y) + part * 4;
        f.picture.pixels.insert(f.picture.pixels.end(), row, row + wide);
    }
    if (!mask)
        return;
    f.dye_mask.width = f.picture.width, f.dye_mask.height = f.picture.height;
    f.dye_mask.format = mask_format;
    const auto bytes = static_cast<std::size_t>(f.dye_mask.bytes_per_pixel());
    f.dye_mask.pixels.reserve(f.picture.pixels.size() / 4 * bytes);
    for (int y = top; y <= bottom; ++y) {
        const std::uint8_t* const row = mask(f.y + y) + part * bytes;
        f.dye_mask.pixels.insert(f.dye_mask.pixels.end(), row, row + wide / 4 * bytes);
    }
}

void take_full_colour(sprite_frame& f, const content::image& sheet, const content::image* mask) {
    const auto rows = [](const content::image& of) {
        const auto line = static_cast<std::size_t>(of.width * of.bytes_per_pixel());
        return [&of, line](int y) { return of.pixels.data() + static_cast<std::size_t>(y) * line; };
    };
    take_full_colour(f, rows(sheet), mask ? row_of_pixels(rows(*mask)) : row_of_pixels(),
                     mask ? mask->format : content::pixel_format::indexed8);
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
