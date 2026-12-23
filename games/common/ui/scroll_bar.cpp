#include "games/common/ui/scroll_bar.h"

#include <algorithm>

namespace starspeed::games::ui {

namespace {

constexpr int narrowest = 5, widest = 15;

render::pen pen_of(int colour) {
    return {static_cast<render::color_index>(colour), render::color_op::replace};
}

/// An arrow's head as wide as `box`, in the middle of its height.
void draw_head(render::renderer& r, const render::rect& box, bool up, int colour) {
    if (colour < 0)
        return;
    const int rows = std::min((box.w + 1) / 2, box.h), top = box.y + (box.h - rows) / 2;
    for (int i = 0; i < rows; ++i) {
        const int half = up ? i : rows - 1 - i;
        r.fill_rect({}, pen_of(colour), {box.x + box.w / 2 - half, top + i, 2 * half + 1, 1});
    }
}

} // namespace

render::rect scroll_bar::track() const {
    const int gap = std::max(1, area.w / 5);
    return {area.x, area.y + head() + gap, area.w, std::max(0, area.h - 2 * (head() + gap))};
}

render::rect scroll_thumb(const render::rect& track, int first, int shown, int count) {
    const int least = std::max(2, track.w / 2);
    if (count <= shown || shown < 1 || track.h <= least)
        return {track.x, track.y, 0, 0};
    const int most_first = count - shown, at = std::clamp(first, 0, most_first);
    const auto part = [&](int of) {
        return static_cast<int>(static_cast<long long>(track.h) * of / count);
    };
    const int high = std::clamp(part(shown), least, track.h - 1), room = track.h - high;
    // (At an end only with that end of the list shown, where there is a unit to tell it by.)
    int down = static_cast<int>(static_cast<long long>(room) * at / most_first);
    if (at > 0 && at < most_first && room >= 2)
        down = std::clamp(down, 1, room - 1);
    // (Narrower than the arrows, and in the middle with them.)
    const int wide = std::max(1, (track.w / 2) | 1);
    return {track.x + (track.w - wide) / 2, track.y + down, wide, high};
}

render::rect scroll_bar::thumb() const {
    return scroll_thumb(track(), first, shown, count);
}

bool scroll_bar::on(int x, int y) const {
    return needed() && x >= area.x - reach && x < area.x + area.w + reach && y >= area.y - reach &&
           y < area.y + area.h + reach;
}

int scroll_bar::press(int x, int y) const {
    if (!on(x, y))
        return 0;
    if (y < area.y + head() + reach)
        return above() ? -1 : 0;
    if (y >= area.y + area.h - head() - reach)
        return below() ? 1 : 0;
    const auto t = thumb();
    if (t.h == 0)
        return 0;
    return y < t.y ? -2 : y >= t.y + t.h ? 2 : 0;
}

void draw_scroll_track(render::renderer& r, const render::rect& track, int first, int shown,
                       int count, const scroll_bar_look& look) {
    const auto t = scroll_thumb(track, first, shown, count);
    if (t.h == 0)
        return;
    if (look.dim >= 0)
        r.fill_rect({}, pen_of(look.dim), {track.x + track.w / 2, track.y, 1, track.h});
    r.fill_rect({}, pen_of(look.bright), t);
}

void scroll_bar::draw(render::renderer& r, const scroll_bar_look& look) const {
    if (!needed())
        return;
    draw_head(r, up(), true, above() ? look.bright : look.dim);
    draw_head(r, down(), false, below() ? look.bright : look.dim);
    draw_scroll_track(r, track(), first, shown, count, look);
}

int scroll_bar_width(int step, int room) {
    const int wanted = std::clamp((step * 2 / 3) | 1, narrowest, widest);
    return room >= narrowest ? std::min(wanted, (room - 1) | 1) : wanted;
}

render::rect scroll_bar_beside(int text_right, int window_right, int y, int h, int step) {
    const int room = window_right - text_right, w = scroll_bar_width(step, room);
    const int x = room > w ? text_right + (room - w + 1) / 2 : window_right - w - (room < w);
    return {x, y, w, h};
}

} // namespace starspeed::games::ui
