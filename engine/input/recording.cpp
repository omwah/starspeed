#include "input/recording.h"

#include "core/words.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <string>
#include <system_error>
#include <vector>

namespace starspeed::input {

using core::errc;
using core::fail;

namespace {

/// Splits a line into words.
std::vector<std::string_view> words_of(std::string_view line) {
    std::vector<std::string_view> out;
    std::size_t i = 0;
    const auto blank = [&](char c) { return c == ' ' || c == '\t' || c == '\r'; };
    while (i < line.size()) {
        while (i < line.size() && blank(line[i]))
            ++i;
        const std::size_t from = i;
        while (i < line.size() && !blank(line[i]))
            ++i;
        if (i > from)
            out.push_back(line.substr(from, i - from));
    }
    return out;
}

bool whole_number(std::string_view word, long long& out) {
    const auto* end = word.data() + word.size();
    const auto r = std::from_chars(word.data(), end, out);
    return r.ec == std::errc() && r.ptr == end;
}

/// An input's code: printable, lower case, with a colon, as the platform writes them
/// ("key:space", "pad:dpad_up").
bool valid_code(std::string_view code) {
    if (code.size() < 3 || code.size() > 48 || code.find(':') == std::string_view::npos)
        return false;
    return std::all_of(code.begin(), code.end(),
                       [](char c) { return c > ' ' && c < 0x7f && !(c >= 'A' && c <= 'Z'); });
}

/// Puts the repeats of a held key among the steps being read, as `key_repeat` asks for them.
class key_repeater {
public:
    void set(std::uint64_t delay, std::uint64_t every) {
        delay_ = delay;
        every_ = every;
    }

    /// Adds the repeats due before `tick`. @return false when there are too many steps.
    bool until(std::uint64_t tick, std::vector<recorded_step>& steps) {
        for (; !held_.empty() && next_ < tick; next_ += every_) {
            if (steps.size() >= max_recording_steps)
                return false;
            recorded_step step;
            step.tick = next_;
            step.event.code = held_;
            step.event.pressed = step.event.repeat = true;
            steps.push_back(std::move(step));
        }
        return true;
    }

    /// Takes note of a step of the file's.
    void see(const recorded_step& step) {
        const auto& e = step.event;
        if (every_ == 0 || step.type != recorded_step::kind::input ||
            e.type != input_event::kind::button || e.repeat || !e.code.starts_with("key:") ||
            is_modifier(e.code))
            return;
        if (e.pressed) {
            held_ = e.code;
            next_ = step.tick + delay_;
        } else if (e.code == held_) {
            held_.clear();
        }
    }

private:
    std::uint64_t delay_ = 0, every_ = 0; ///< (0: no key repeats)
    std::uint64_t next_ = 0;
    input_code held_; ///< the key that repeats (empty: none)
};

} // namespace

bool valid_mark_name(std::string_view name) {
    return !name.empty() && name.size() <= max_recorded_name &&
           std::all_of(name.begin(), name.end(), [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' ||
                      c == '-';
           });
}

core::result<recording> parse_recording(std::string_view text, const std::string& what) {
    if (text.size() > max_recording_bytes)
        return fail(errc::invalid, core::tr("recording.recording_too_large", {what}));
    recording out;
    bool headed = false;
    bool ended = false; ///< an `end` line has been read
    int line_number = 0;
    std::size_t at = 0;
    key_repeater repeats;
    const auto too_many = [] {
        return core::tr("recording.too_many_steps_limit", {std::to_string(max_recording_steps)});
    };
    const auto bad = [&](const std::string& why) {
        return fail(errc::bad_format, what + ":" + std::to_string(line_number) + ": " + why);
    };
    while (at <= text.size()) {
        const auto next = text.find('\n', at);
        const auto line =
            text.substr(at, next == std::string_view::npos ? std::string_view::npos : next - at);
        at = next == std::string_view::npos ? text.size() + 1 : next + 1;
        ++line_number;
        const auto w = words_of(line);
        if (w.empty() || w[0].starts_with('#'))
            continue;
        if (!headed) {
            if (w.size() != 2 || w[0] != "starspeed-input")
                return bad(core::tr("recording.not_recording_input_first_line"));
            if (w[1] != "1")
                return fail(errc::unsupported,
                            core::tr("recording.version_recording_format_not_known",
                                     {what, std::to_string(line_number), std::string(w[1])}));
            headed = true;
            continue;
        }
        if (w[0] == "menus") {
            long long n = 0;
            if (w.size() != 2 || !whole_number(w[1], n) || (n != 0 && n != 1))
                return bad(core::tr("recording.menus_0_1_menus_1"));
            out.new_menus = n == 1;
            continue;
        }
        if (w[0] == "map_turns") {
            long long n = 0;
            if (w.size() != 2 || !whole_number(w[1], n) || (n != 0 && n != 1))
                return bad(core::tr("recording.map_turns_0_1_map"));
            out.map_turns = n == 1;
            continue;
        }
        if (w[0] == "key_repeat") {
            long long delay = 0, every = 0;
            if (w.size() != 3 || !whole_number(w[1], delay) || !whole_number(w[2], every) ||
                delay < 1 || delay > max_key_repeat || every < 1 || every > max_key_repeat)
                return bad(core::tr("recording.key_repeat_takes_two_numbers",
                                    {std::to_string(max_key_repeat)}));
            if (!out.steps.empty())
                return bad(core::tr("recording.key_repeat_stands_before_steps"));
            repeats.set(static_cast<std::uint64_t>(delay), static_cast<std::uint64_t>(every));
            continue;
        }
        if (w[0] == "seed" || w[0] == "intro") {
            long long n = 0;
            if (w.size() != 2 || !whole_number(w[1], n))
                return bad(core::tr("recording.takes_one_whole_number", {std::string(w[0])}));
            if (w[0] == "seed") {
                if (n < 0 || n > 0xffffffffll)
                    return bad(core::tr("recording.seed_out_range_0_4294967295"));
                out.seed = static_cast<std::uint32_t>(n);
                out.has_seed = true;
            } else {
                if (n != 0 && n != 1)
                    return bad(core::tr("recording.intro_0_1"));
                out.intro = n == 1;
                out.has_intro = true;
            }
            continue;
        }
        long long tick = 0;
        if (!whole_number(w[0], tick) || tick < 0)
            return bad(core::tr("recording.expected_tick_number_seed_intro"));
        if (tick > static_cast<long long>(max_recording_tick))
            return bad(core::tr("recording.tick_past_limit", {std::to_string(max_recording_tick)}));
        if (w.size() < 2)
            return bad(core::tr("recording.step_needs_kind_after_tick"));
        const auto when = static_cast<std::uint64_t>(tick);
        if (!out.steps.empty() && when < out.steps.back().tick)
            return bad(core::tr("recording.steps_must_order_their_ticks"));
        if (ended && when < out.end)
            return bad(core::tr("recording.line_before_tick_end_line"));
        if (ended && when > out.end)
            return bad(core::tr("recording.step_after_end_lines_tick"));
        if (!repeats.until(when, out.steps))
            return bad(too_many());
        const std::string_view kind = w[1];
        if (kind == "end") {
            if (w.size() != 2)
                return bad(core::tr("recording.end_takes_nothing_after"));
            out.end = when;
            ended = true;
            continue;
        }
        if (out.steps.size() >= max_recording_steps)
            return bad(too_many());
        recorded_step step;
        step.tick = when;
        if (kind == "down" || kind == "up" || kind == "repeat") {
            if (w.size() != 3)
                return bad(core::tr("recording.takes_one_inputs_code", {std::string(kind)}));
            if (!valid_code(w[2]))
                return bad(core::tr("recording.not_inputs_code_such_key", {std::string(w[2])}));
            step.event.type = input_event::kind::button;
            step.event.code = std::string(w[2]);
            step.event.pressed = kind != "up";
            step.event.repeat = kind == "repeat";
        } else if (kind == "pointer" || kind == "stick") {
            long long x = 0, y = 0;
            if (w.size() != 4 || !whole_number(w[2], x) || !whole_number(w[3], y))
                return bad(core::tr("recording.takes_two_whole_numbers", {std::string(kind)}));
            const long long lo = kind == "stick" ? -128 : -65536,
                            hi = kind == "stick" ? 127 : 65536;
            if (x < lo || x > hi || y < lo || y > hi)
                return bad(core::tr("recording.position_must_from",
                                    {std::string(kind), std::to_string(lo), std::to_string(hi)}));
            step.event.type =
                kind == "stick" ? input_event::kind::stick : input_event::kind::pointer;
            step.event.x = static_cast<int>(x);
            step.event.y = static_cast<int>(y);
        } else if (kind == "mark") {
            if (w.size() != 3 || !valid_mark_name(w[2]))
                return bad(core::tr("recording.mark_takes_name_letters_digits",
                                    {std::to_string(max_recorded_name)}));
            step.type = recorded_step::kind::mark;
            step.mark = std::string(w[2]);
        } else if (kind == "check") {
            const auto* const last = w.size() == 3 ? w[2].data() + w[2].size() : nullptr;
            if (w.size() != 3 || w[2].size() != 16 ||
                std::from_chars(w[2].data(), last, step.hash, 16).ptr != last)
                return bad(core::tr("recording.check_takes_hash_16_hex"));
            step.type = recorded_step::kind::check;
        } else
            return bad(core::tr("recording.not_step_down_up_repeat", {std::string(kind)}));
        repeats.see(step);
        out.steps.push_back(std::move(step));
    }
    if (!headed)
        return fail(errc::bad_format,
                    core::tr("recording.empty_first_line_starspeed_input", {what}));
    if (!out.steps.empty())
        out.end = std::max(out.end, out.steps.back().tick);
    return out;
}

std::string recording_text(const recording& r) {
    std::string out = "starspeed-input 1\n";
    if (r.has_seed)
        out += "seed " + std::to_string(r.seed) + "\n";
    if (r.has_intro)
        out += std::string("intro ") + (r.intro ? "1" : "0") + "\n";
    if (r.new_menus)
        out += "menus 1\n";
    if (!r.map_turns)
        out += "map_turns 0\n";
    for (const auto& s : r.steps) {
        out += std::to_string(s.tick) + ' ';
        if (s.type == recorded_step::kind::mark) {
            out += "mark " + s.mark;
        } else if (s.type == recorded_step::kind::check) {
            char digits[17];
            std::snprintf(digits, sizeof digits, "%016llx",
                          static_cast<unsigned long long>(s.hash));
            out += std::string("check ") + digits;
        } else {
            switch (s.event.type) {
            case input_event::kind::button:
                out += std::string(!s.event.pressed ? "up "
                                   : s.event.repeat ? "repeat "
                                                    : "down ") +
                       s.event.code;
                break;
            case input_event::kind::pointer:
                out += "pointer " + std::to_string(s.event.x) + ' ' + std::to_string(s.event.y);
                break;
            case input_event::kind::stick:
                out += "stick " + std::to_string(s.event.x) + ' ' + std::to_string(s.event.y);
                break;
            }
        }
        out += '\n';
    }
    out += std::to_string(r.end) + " end\n";
    return out;
}

void recorder::note(std::uint64_t tick, const input_event& e) {
    recorded_step s;
    s.tick = tick;
    s.event = e;
    rec_.steps.push_back(std::move(s));
}

void recorder::check(std::uint64_t tick, std::uint64_t hash) {
    recorded_step s;
    s.type = recorded_step::kind::check;
    s.tick = tick;
    s.hash = hash;
    rec_.steps.push_back(std::move(s));
}

bool recorder::mark(std::uint64_t tick, const std::string& name) {
    if (!valid_mark_name(name))
        return false;
    recorded_step s;
    s.type = recorded_step::kind::mark;
    s.tick = tick;
    s.mark = name;
    rec_.steps.push_back(std::move(s));
    return true;
}

recording recorder::finish(std::uint64_t tick) const {
    recording out = rec_;
    out.end = std::max(tick, out.steps.empty() ? tick : out.steps.back().tick);
    return out;
}

} // namespace starspeed::input
