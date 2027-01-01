#include "games/wide/supply/flight_moves_json.h"

#include "core/words.h"
#include "games/common/sequence/front_json.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <set>
#include <string_view>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

/// The longest time and the farthest slide: what is worked out from them stays a whole number.
constexpr std::int64_t most_ticks = 2147483647, most_slide = 1000000, most_degrees = 100000;

std::string listed(const auto& names) {
    std::string out;
    for (const auto& one : names)
        out += (out.empty() ? "'" : ", '") + std::string(one) + "'";
    return out;
}

/// Reads one movement of a list.
class move_reader {
public:
    move_reader(const json& in, std::string where) : in_(in), where_(std::move(where)) {}

    core::result<flight_move> read() {
        if (!in_.is_object())
            return wrong("flight_moves.must_object");
        if (const bool clip = in_.contains("clip"); clip == in_.contains("part"))
            return wrong("flight_moves.clip_or_part");
        for (const auto& [key, value] : in_.items())
            if (!known(key))
                return wrong(in_.contains("clip") ? "flight_moves.not_key_clip"
                                                  : "flight_moves.not_key_part",
                             key);
        auto ok = in_.contains("clip") ? clip() : part();
        if (ok)
            ok = when();
        if (ok)
            ok = hangs_together();
        if (!ok)
            return std::unexpected(ok.error());
        return out_;
    }

private:
    std::unexpected<core::error> wrong(std::string_view why, const std::string& first = {},
                                       const std::string& second = {},
                                       const std::string& third = {}) const {
        return core::fail(core::errc::invalid, core::tr(why, {where_, first, second, third}));
    }

    bool known(const std::string& key) const {
        const auto any = [&key](std::initializer_list<std::string_view> keys) {
            return std::ranges::find(keys, key) != keys.end();
        };
        return any({"id", "on", "while", "hold", "above"}) ||
               (in_.contains("clip") ? any({"clip", "loop", "speed", "blend"})
                                     : any({"part", "turn", "slide", "spin", "ticks", "ease"}));
    }

    core::result<void> named(const char* key, std::string& out) const {
        if (!in_.contains(key))
            return {};
        const auto& v = in_.at(key);
        if (!v.is_string() || v.get<std::string>().empty())
            return wrong("flight_moves.must_name", key);
        out = v.get<std::string>();
        return {};
    }

    core::result<void> whole(const char* key, std::int64_t low, std::int64_t high,
                             std::int64_t& out) const {
        if (!in_.contains(key))
            return {};
        const auto& v = in_.at(key);
        if (!sequence::whole_between(v, low, high))
            return wrong("flight_moves.must_whole", key, std::to_string(low), std::to_string(high));
        out = v.get<std::int64_t>();
        return {};
    }

    /// Three numbers, each times `by`.
    core::result<void> three(const char* key, std::int64_t most, std::int64_t by,
                             std::array<std::int64_t, 3>& out) const {
        if (!in_.contains(key))
            return {};
        const auto& v = in_.at(key);
        const bool fits =
            v.is_array() && v.size() == 3 && std::ranges::all_of(v, [&](const json& n) {
                return by == 1 ? sequence::whole_between(n, -most, most)
                               : n.is_number() &&
                                     std::abs(n.get<double>()) <= static_cast<double>(most);
            });
        if (!fits)
            return wrong(by == 1 ? "flight_moves.must_three_degrees"
                                 : "flight_moves.must_three_units",
                         key, std::to_string(most));
        for (std::size_t k = 0; k < 3; ++k)
            out[k] = by == 1 ? v[k].get<std::int64_t>()
                             : std::llround(v[k].get<double>() * static_cast<double>(by));
        return {};
    }

    core::result<void> clip() {
        if (auto ok = named("clip", out_.clip); !ok)
            return ok;
        out_.loop = !in_.contains("on") && !in_.contains("while"); // (it goes on and on)
        if (in_.contains("loop")) {
            if (!in_.at("loop").is_boolean())
                return wrong("flight_moves.loop_must_true_false");
            out_.loop = in_.at("loop").get<bool>();
        }
        std::int64_t speed = out_.speed;
        if (auto ok = whole("speed", -most_degrees, most_degrees, speed); !ok)
            return ok;
        if (speed == 0)
            return wrong("flight_moves.speed_not_0");
        out_.speed = static_cast<int>(speed);
        return whole("blend", 0, most_ticks, out_.blend);
    }

    core::result<void> part() {
        if (auto ok = named("part", out_.part); !ok)
            return ok;
        const bool moved = in_.contains("turn") || in_.contains("slide");
        if (moved == in_.contains("spin"))
            return wrong("flight_moves.part_turn_or_spin");
        if (auto ok = three("turn", most_degrees, 1, out_.turn); !ok)
            return ok;
        if (auto ok = three("slide", most_slide, 256, out_.slide); !ok)
            return ok;
        if (auto ok = three("spin", most_degrees, 1, out_.spin); !ok)
            return ok;
        if (!moved && !out_.spins())
            return wrong("flight_moves.spin_not_0");
        if (!moved && (in_.contains("ticks") || in_.contains("ease")))
            return wrong("flight_moves.spin_has_no_ticks");
        if (auto ok = whole("ticks", 0, most_ticks, out_.ticks); !ok)
            return ok;
        std::string ease(move_ease_names[0]);
        if (auto ok = named("ease", ease); !ok)
            return ok;
        const auto found = std::ranges::find(move_ease_names, ease);
        if (found == move_ease_names.end())
            return wrong("flight_moves.no_such_ease", ease, listed(move_ease_names));
        out_.ease = static_cast<move_ease>(found - move_ease_names.begin());
        return {};
    }

    core::result<void> when() {
        if (auto ok = named("id", out_.id); !ok)
            return ok;
        const bool on = in_.contains("on"), during = in_.contains("while");
        if (on && during)
            return wrong("flight_moves.on_and_while");
        std::int64_t hold = -1, above = out_.above;
        if (auto ok = whole("hold", 0, most_ticks, hold); !ok)
            return ok;
        if (auto ok = whole("above", 0, 100, above); !ok)
            return ok;
        if (hold >= 0 && !on)
            return wrong("flight_moves.hold_without_on");
        if (hold >= 0)
            out_.hold = hold;
        out_.above = static_cast<int>(above);
        if (on || during) {
            std::string cue;
            if (auto ok = named(on ? "on" : "while", cue); !ok)
                return ok;
            const auto found = std::ranges::find(flight_cue_names, cue);
            const auto named_cue = static_cast<flight_cue>(found - flight_cue_names.begin());
            if (found == flight_cue_names.end() || (during && !lasts(named_cue)))
                return wrong(
                    on ? "flight_moves.no_such_event" : "flight_moves.no_such_state", cue,
                    on ? listed(flight_cue_names)
                       : listed(std::span(flight_cue_names)
                                    .first(static_cast<std::size_t>(flight_cue::script) + 1)));
            out_.how = on ? flight_move::when::on : flight_move::when::during;
            out_.cue = named_cue;
        }
        if (in_.contains("above") &&
            (out_.how == flight_move::when::always || out_.cue != flight_cue::damaged))
            return wrong("flight_moves.above_without_damaged");
        return {};
    }

    /// What of it goes with what.
    core::result<void> hangs_together() const {
        using when = flight_move::when;
        if (out_.how != when::always && out_.cue == flight_cue::script && out_.id.empty())
            return wrong("flight_moves.script_needs_id");
        if (!out_.part.empty() && !out_.spins() && out_.how == when::always)
            return wrong("flight_moves.turn_needs_when");
        if (out_.how == when::on && !out_.hold && (out_.loop || out_.spins()))
            return wrong("flight_moves.endless_needs_hold");
        // (A clip that stays and goes back the way it came has nothing to come in from.)
        if (in_.contains("blend") && !out_.loop && (out_.how != when::on || out_.hold))
            return wrong("flight_moves.blend_for_nothing");
        return {};
    }

    const json& in_;
    std::string where_;
    flight_move out_;
};

} // namespace

core::result<void> read_flight_moves(const json& in, std::vector<flight_move>& out,
                                     const std::string& here) {
    if (!in.is_array())
        return core::fail(core::errc::invalid, core::tr("flight_moves.must_list", {here}));
    std::set<std::string> ids;
    for (const auto& one : in) {
        const auto where = here + ": moves: " + std::to_string(out.size() + 1);
        auto read = move_reader(one, where).read();
        if (!read)
            return std::unexpected(read.error());
        if (!read->id.empty() && !ids.insert(read->id).second)
            return core::fail(core::errc::invalid,
                              core::tr("flight_moves.id_twice", {where, read->id}));
        out.push_back(std::move(*read));
    }
    return {};
}

void give_flight_moves(const std::vector<flight_move>& moves, const std::string& model,
                       model_moves& out) {
    std::vector<std::string> cannot;
    for (std::size_t n = 0; n < moves.size(); ++n) {
        const auto& one = moves[n];
        const bool clip = !one.clip.empty();
        if (clip ? out.clip_of(one.clip) != nullptr : out.has_part(one.part)) {
            out.flight.push_back(one);
            continue;
        }
        cannot.push_back(core::tr("flight_moves.model_cannot", {std::to_string(n + 1), model}) +
                         " " +
                         not_of_model(out, "'" + model + "'", clip ? one.clip : one.part,
                                      clip ? moved_kind::clip : moved_kind::part) +
                         ".");
    }
    out.left_out.insert(out.left_out.end(), cannot.begin(), cannot.end());
}

} // namespace starspeed::games::supply
