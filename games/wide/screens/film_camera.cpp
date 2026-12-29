// A recording's camera: its file, and a take made into it (see the header).
#include "games/wide/screens/film_camera.h"

#include "core/words.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <system_error>

namespace starspeed::games::screens {

using core::errc;
using core::fail;

namespace {

using i64 = std::int64_t;

/// How far a tick of a take may be from the even move between two keys: half a unit, an eighth of
/// a thousandth of a turn.
constexpr i64 place_slack = 128;
constexpr std::int32_t turn_slack = 8 << 16;
/// The most ticks one even move is made of (five seconds).
constexpr std::uint64_t longest_move = 350;

std::int32_t turned(std::int32_t from, std::int32_t to, std::int32_t part) {
    // (The shorter way round.)
    const auto way = static_cast<std::int32_t>(static_cast<std::uint32_t>(to) -
                                               static_cast<std::uint32_t>(from));
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(from) +
                                     static_cast<std::uint32_t>(i64{way} * part / 65536));
}

/// The share of the way from `from` to `to` that `tick` is, in 65536ths.
std::int32_t share(std::uint64_t from, std::uint64_t tick, std::uint64_t to) {
    return to > from ? static_cast<std::int32_t>((tick - from) * 65536 / (to - from)) : 65536;
}

bool near(const free_camera::pose& a, const free_camera::pose& b) {
    const auto off = [](std::int32_t x, std::int32_t y) {
        return std::abs(i64{static_cast<std::int32_t>(static_cast<std::uint32_t>(x) -
                                                      static_cast<std::uint32_t>(y))});
    };
    return std::llabs(a.offset.x - b.offset.x) <= place_slack &&
           std::llabs(a.offset.y - b.offset.y) <= place_slack &&
           std::llabs(a.offset.z - b.offset.z) <= place_slack && off(a.yaw, b.yaw) <= turn_slack &&
           off(a.pitch, b.pitch) <= turn_slack && off(a.roll, b.roll) <= turn_slack &&
           a.fov == b.fov;
}

/// An angle as the file writes it: 65536ths of a turn, -32768 to 32767.
int written(std::int32_t angle) {
    return static_cast<std::int16_t>((static_cast<std::uint32_t>(angle) + 0x8000u) >> 16);
}

std::int32_t read_angle(long long n) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(n) << 16);
}

} // namespace

free_camera::pose camera_between(const free_camera::pose& a, const free_camera::pose& b,
                                 std::int32_t part) {
    part = std::clamp(part, 0, 65536);
    free_camera::pose out = b;
    const auto along = [part](i64 x, i64 y) { return x + (y - x) * part / 65536; };
    out.offset = {along(a.offset.x, b.offset.x), along(a.offset.y, b.offset.y),
                  along(a.offset.z, b.offset.z)};
    out.yaw = turned(a.yaw, b.yaw, part);
    out.pitch = turned(a.pitch, b.pitch, part);
    out.roll = turned(a.roll, b.roll, part);
    out.fov = static_cast<int>(a.fov + (i64{b.fov - a.fov} * part + 32768) / 65536);
    return out;
}

std::optional<free_camera::pose> camera_path::at(std::uint64_t tick) const {
    const auto next = std::upper_bound(keys.begin(), keys.end(), tick,
                                       [](std::uint64_t t, const key& k) { return t < k.tick; });
    if (next == keys.begin())
        return std::nullopt;
    const auto& last = *(next - 1);
    if (last.how == key::kind::game)
        return std::nullopt;
    if (next == keys.end() || next->how != key::kind::to)
        return last.pose;
    return camera_between(last.pose, next->pose, share(last.tick, tick, next->tick));
}

bool camera_path::jumps_at(std::uint64_t tick) const {
    const auto at = std::lower_bound(keys.begin(), keys.end(), tick,
                                     [](const key& k, std::uint64_t t) { return k.tick < t; });
    return at != keys.end() && at->tick == tick && at->how != key::kind::to;
}

std::string camera_path::text() const {
    std::string out = "starspeed-camera 1\n"; // (the file's first line, which `read` asks for)
    for (const auto& k : keys) {
        out += std::to_string(k.tick);
        if (k.how == key::kind::game) {
            out += " game\n";
            continue;
        }
        const auto& p = k.pose;
        out += k.how == key::kind::cut ? " cut" : " to";
        for (const long long n :
             {static_cast<long long>(p.offset.x), static_cast<long long>(p.offset.y),
              static_cast<long long>(p.offset.z), static_cast<long long>(written(p.yaw)),
              static_cast<long long>(written(p.pitch)), static_cast<long long>(written(p.roll)),
              static_cast<long long>(p.fov)})
            out += ' ' + std::to_string(n);
        // (Said on each cut, so that a key taken out leaves the others as they were.)
        if (k.how == key::kind::cut) {
            out += " level";
            for (const auto n : p.basis)
                out += ' ' + std::to_string(n);
        }
        out += '\n';
    }
    return out;
}

core::result<camera_path> camera_path::parse(std::string_view text, const std::string& what) {
    camera_path out;
    if (text.size() > most_bytes)
        return fail(errc::invalid, core::tr("film_camera.larger_than_camera_file_can", {what}));
    bool headed = false;
    int line_number = 0;
    combat::wide::mat level = combat::wide::identity();
    bool on = false; ///< the camera is on after the keys read
    const auto bad = [&](const std::string& why) {
        return fail(errc::bad_format,
                    core::tr("film_camera.line", {what, std::to_string(line_number), why}));
    };
    for (std::size_t at = 0; at < text.size();) {
        const auto end = text.find('\n', at);
        auto line =
            text.substr(at, end == std::string_view::npos ? std::string_view::npos : end - at);
        at = end == std::string_view::npos ? text.size() : end + 1;
        ++line_number;
        line = line.substr(0, line.find('#'));
        std::vector<std::string_view> w;
        for (std::size_t i = 0; i < line.size();) {
            const auto from = line.find_first_not_of(" \t\r", i);
            if (from == std::string_view::npos)
                break;
            i = std::min(line.find_first_of(" \t\r", from), line.size());
            w.push_back(line.substr(from, i - from));
        }
        if (w.empty())
            continue;
        if (!headed) {
            if (w.size() != 2 || w[0] != "starspeed-camera" || w[1] != "1")
                return bad(core::tr("film_camera.not_camera_file_first_line"));
            headed = true;
            continue;
        }
        const auto number = [](std::string_view word, long long low, long long high, long long& n) {
            const auto* const last = word.data() + word.size();
            const auto r = std::from_chars(word.data(), last, n);
            return r.ec == std::errc() && r.ptr == last && n >= low && n <= high;
        };
        long long tick = 0;
        if (w.size() < 2 || !number(w[0], 0, 100'000'000, tick) ||
            (w[1] != "cut" && w[1] != "to" && w[1] != "game"))
            return bad(core::tr("film_camera.key_tick_then_cut_game"));
        key k;
        k.tick = static_cast<std::uint64_t>(tick);
        if (!out.keys.empty() && k.tick <= out.keys.back().tick)
            return bad(core::tr("film_camera.each_key_has_later_tick"));
        if (out.keys.size() >= most_keys)
            return bad(core::tr("film_camera.camera_file_has_most_200000"));
        if (w[1] == "game") {
            if (w.size() != 2)
                return bad(core::tr("film_camera.game_takes_nothing_after"));
            on = false;
        } else {
            k.how = w[1] == "cut" ? key::kind::cut : key::kind::to;
            if (k.how == key::kind::to && !on)
                return bad(core::tr("film_camera.moves_on_from_cut_above"));
            const bool levelled = k.how == key::kind::cut && w.size() == 19 && w[9] == "level";
            long long n[7] = {}, m[9] = {};
            constexpr long long far = 1ll << 40;
            bool fine = w.size() == 9 || levelled;
            for (int i = 0; fine && i < 3; ++i)
                fine = number(w[static_cast<std::size_t>(2 + i)], -far, far, n[i]);
            for (int i = 3; fine && i < 6; ++i)
                fine = number(w[static_cast<std::size_t>(2 + i)], -65536, 65535, n[i]);
            fine = fine && number(w[8], free_camera::longest, free_camera::widest, n[6]);
            for (int i = 0; fine && levelled && i < 9; ++i)
                fine = number(w[static_cast<std::size_t>(10 + i)], -combat::wide::one,
                              combat::wide::one, m[i]);
            if (!fine)
                return bad(core::tr(
                    "film_camera.takes_three_places_three_angles",
                    {std::string(w[1]), (k.how == key::kind::cut
                                             ? core::tr("film_camera.level_nine_numbers_may_follow")
                                             : ".")}));
            if (k.how == key::kind::cut) {
                level = combat::wide::identity();
                for (int i = 0; levelled && i < 9; ++i)
                    level[static_cast<std::size_t>(i)] = static_cast<std::int32_t>(m[i]);
            }
            k.pose.offset = {n[0], n[1], n[2]};
            k.pose.yaw = read_angle(n[3]);
            k.pose.pitch = read_angle(n[4]);
            k.pose.roll = read_angle(n[5]);
            k.pose.fov = static_cast<int>(n[6]);
            k.pose.basis = level;
            on = true;
        }
        out.keys.push_back(k);
    }
    if (!headed)
        return fail(errc::bad_format,
                    core::tr("film_camera.empty_camera_files_first_line", {what}));
    return out;
}

void camera_take::note(std::uint64_t tick, const std::optional<free_camera::pose>& pose,
                       bool jumped) {
    auto& s = samples_[tick];
    s.jumped = s.jumped || jumped;
    s.pose = pose;
}

bool camera_take::used() const {
    return std::ranges::any_of(samples_, [](const auto& s) { return s.second.pose.has_value(); });
}

camera_path camera_take::path() const {
    using kind = camera_path::key::kind;
    camera_path out;
    std::vector<std::pair<std::uint64_t, free_camera::pose>> run; // since the last key
    bool on = false;
    camera_path::key from;
    // Whether an even move from `from` to (`tick`, `to`) holds every tick of `run`.
    const auto holds = [&](std::uint64_t tick, const free_camera::pose& to) {
        return std::ranges::all_of(run, [&](const auto& s) {
            return near(s.second, camera_between(from.pose, to, share(from.tick, s.first, tick)));
        });
    };
    const auto end_move = [&] {
        if (run.empty())
            return;
        from = {run.back().first, kind::to, run.back().second};
        out.keys.push_back(from);
        run.clear();
    };
    for (const auto& [tick, s] : samples_) {
        if (!s.pose) {
            end_move();
            if (on)
                out.keys.push_back({tick, kind::game, {}});
            on = false;
            continue;
        }
        if (!on || s.jumped || s.pose->basis != from.pose.basis) {
            end_move();
            from = {tick, kind::cut, *s.pose};
            out.keys.push_back(from);
            on = true;
            continue;
        }
        if (!run.empty() && (tick - from.tick > longest_move || !holds(tick, *s.pose)))
            end_move();
        run.emplace_back(tick, *s.pose);
    }
    end_move();
    return out;
}

} // namespace starspeed::games::screens
