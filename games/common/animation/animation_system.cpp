#include "games/common/animation/animation_system.h"

#include "core/words.h"

namespace starspeed::games::animation {

using core::errc;
using core::fail;

animation_system::animation_system(core::byte_vector program) : program_(std::move(program)) {
    stack_.reserve(stack_depth);
}

namespace {

constexpr std::uint16_t wrap16(int v) {
    return static_cast<std::uint16_t>(v);
}

} // namespace

core::result<control_status> animation_system::run_control() {
    auto byte_at = [&](std::size_t off) -> int {
        return off < program_.size() ? program_[off] : -1;
    };
    auto word_at = [&](std::size_t off) -> int {
        return off + 1 < program_.size() ? program_[off] | program_[off + 1] << 8 : -1;
    };
    auto pop = [&]() -> core::result<std::int16_t> {
        if (stack_.empty())
            return fail(errc::invalid,
                        core::tr("animation_system.animation_control_script_pops_empty"));
        const auto v = stack_.back();
        stack_.pop_back();
        return v;
    };
    auto push = [&](std::int16_t v) -> core::result<void> {
        if (stack_.size() >= stack_depth)
            return fail(errc::invalid,
                        core::tr("animation_system.animation_control_script_stack_overflow"));
        stack_.push_back(v);
        return {};
    };
#define POP(var)                                                                                   \
    auto var##_r = pop();                                                                          \
    if (!var##_r)                                                                                  \
        return std::unexpected(var##_r.error());                                                   \
    const std::int16_t var = *var##_r;

    while (!finished_) {
        if (waiting_) {
            const std::uint16_t remaining = wait_;
            wait_ = wrap16(wait_ - 1);
            if (remaining != 0)
                return control_status::waiting;
            waiting_ = false;
            continue;
        }
        const int op_byte = byte_at(pc_);
        if (op_byte < 0)
            return fail(errc::invalid,
                        core::tr("animation_system.animation_control_script_runs_past"));
        int advance = 1;
        switch (static_cast<control_op>(op_byte)) {
        case control_op::spawn: {
            if (stack_.size() < 7)
                return fail(errc::invalid,
                            core::tr("animation_system.animation_spawn_needs_seven_values"));
            const std::size_t d = stack_.size();
            std::int16_t actor_number = stack_[d - 6];
            if (actor_number == -1) { // pick a free actor; the last one if all are busy
                int n = 1;
                for (; n <= max_actors; ++n) {
                    if (!actors_[static_cast<std::size_t>(n - 1)].active)
                        break;
                }
                actor_number = static_cast<std::int16_t>(n > max_actors ? max_actors : n);
            }
            if (actor_number > 0 && actor_number <= max_actors) {
                // Only these fields are set; the rest (current cel, loop counters) are
                // left as the actor's previous use left them, as in the original.
                actor& a = actors_[static_cast<std::size_t>(actor_number - 1)];
                a.active = true;
                a.hidden = false;
                a.parent = stack_[d - 5] - 1;
                a.origin_x = stack_[d - 4];
                a.origin_y = stack_[d - 3];
                if (a.parent == -2) {
                    a.x = a.origin_x;
                    a.y = a.origin_y;
                } else {
                    a.x = a.y = 0;
                }
                a.loop_depth = 0;
                a.base_rate = a.rate = static_cast<std::uint16_t>(stack_[d - 2]);
                a.phase = 0xFF;
                a.script_start = a.pc = static_cast<std::uint16_t>(stack_[d - 7]);
                a.transparent = stack_[d - 1] != 0;
            }
            stack_.resize(d - 7);
            break;
        }
        case control_op::release:
        case control_op::hide: {
            POP(n);
            if (n > 0 && n <= max_actors) {
                actor& a = actors_[static_cast<std::size_t>(n - 1)];
                if (static_cast<control_op>(op_byte) == control_op::release)
                    a.active = false;
                else
                    a.hidden = true;
            }
            break;
        }
        case control_op::wait: {
            POP(ticks);
            wait_ = static_cast<std::uint16_t>(ticks);
            waiting_ = true;
            break;
        }
        case control_op::raise_event: {
            POP(value);
            if (events_.size() >= event_capacity)
                return fail(errc::invalid,
                            core::tr("animation_system.animation_too_many_events_queued"));
            events_.push_back(value);
            break;
        }
        case control_op::push: {
            const int w = word_at(pc_ + 2);
            if (w < 0 || byte_at(pc_ + 1) < 0)
                return fail(errc::invalid,
                            core::tr("animation_system.animation_control_script_runs_past"));
            std::int16_t v = static_cast<std::int16_t>(w);
            if (byte_at(pc_ + 1) != 0) {
                if (w >= variable_count)
                    return fail(errc::invalid,
                                core::tr("animation_system.animation_variable_index_out_range"));
                v = variables_[static_cast<std::size_t>(w)];
            }
            if (auto r = push(v); !r)
                return std::unexpected(r.error());
            advance = 4;
            break;
        }
        case control_op::pop_variable: {
            const int w = word_at(pc_ + 1);
            if (w < 0)
                return fail(errc::invalid,
                            core::tr("animation_system.animation_control_script_runs_past"));
            POP(v);
            if (static_cast<std::int16_t>(w) >= 0 &&
                static_cast<std::int16_t>(w) < variable_count) {
                variables_[static_cast<std::size_t>(w)] = v;
            }
            advance = 3;
            break;
        }
        case control_op::dup: {
            if (stack_.empty())
                return fail(errc::invalid,
                            core::tr("animation_system.animation_dup_on_empty_stack"));
            if (auto r = push(stack_.back()); !r)
                return std::unexpected(r.error());
            break;
        }
        case control_op::equal:
        case control_op::not_equal:
        case control_op::greater:
        case control_op::less:
        case control_op::greater_equal:
        case control_op::less_equal:
        case control_op::add:
        case control_op::subtract:
        case control_op::multiply:
        case control_op::divide: {
            POP(b);
            POP(a);
            std::int16_t r = 0;
            switch (static_cast<control_op>(op_byte)) {
            case control_op::equal:
                r = a == b;
                break;
            case control_op::not_equal:
                r = a != b;
                break;
            case control_op::greater:
                r = a > b;
                break;
            case control_op::less:
                r = a < b;
                break;
            case control_op::greater_equal:
                r = a >= b;
                break;
            case control_op::less_equal:
                r = a <= b;
                break;
            case control_op::add:
                r = static_cast<std::int16_t>(a + b);
                break;
            case control_op::subtract:
                r = static_cast<std::int16_t>(a - b);
                break;
            case control_op::multiply:
                r = static_cast<std::int16_t>(static_cast<std::int32_t>(a) * b);
                break;
            default:
                if (b == 0 || (b == -1 && a == -0x8000))
                    return fail(errc::invalid,
                                core::tr("animation_system.animation_divide_overflow"));
                r = static_cast<std::int16_t>(a / b);
                break;
            }
            stack_.push_back(r);
            break;
        }
        case control_op::jump_if: {
            const int target = word_at(pc_ + 1);
            if (target < 0)
                return fail(errc::invalid,
                            core::tr("animation_system.animation_control_script_runs_past"));
            POP(v);
            pc_ = v != 0 ? static_cast<std::uint16_t>(target) : wrap16(pc_ + 3);
            continue;
        }
        case control_op::jump: {
            const int target = word_at(pc_ + 1);
            if (target < 0)
                return fail(errc::invalid,
                            core::tr("animation_system.animation_control_script_runs_past"));
            pc_ = static_cast<std::uint16_t>(target);
            continue;
        }
        case control_op::halt:
            return control_status::waiting;
        case control_op::end:
            finished_ = true;
            continue;
        case control_op::ret: {
            POP(address);
            pc_ = static_cast<std::uint16_t>(address);
            continue;
        }
        case control_op::call: {
            const int target = word_at(pc_ + 1);
            if (target < 0)
                return fail(errc::invalid,
                            core::tr("animation_system.animation_control_script_runs_past"));
            if (auto r = push(static_cast<std::int16_t>(pc_ + 3)); !r)
                return std::unexpected(r.error());
            pc_ = static_cast<std::uint16_t>(target);
            continue;
        }
        default:
            return fail(errc::invalid, core::tr("animation_system.animation_bad_control_opcode",
                                                {std::to_string(op_byte)}));
        }
        pc_ = wrap16(pc_ + advance);
    }
#undef POP
    return control_status::finished;
}

core::result<void> animation_system::step_actor(int index) {
    actor& a = actors_[static_cast<std::size_t>(index)];
    if (!a.active)
        return {};
    a.phase = static_cast<std::int16_t>(a.phase + static_cast<std::int16_t>(a.rate));
    if (a.phase <= 0xFF)
        return {};
    a.phase = static_cast<std::int16_t>(a.phase - 0xFF);

    auto word = [&](int k) -> int {
        const std::size_t off = static_cast<std::size_t>(a.pc) + static_cast<std::size_t>(k);
        return off + 1 < program_.size() ? program_[off] | program_[off + 1] << 8 : 0;
    };
    // An actor script can loop forever without showing or pausing; the original would hang.
    // Bound the work per phase so a corrupt script is an error instead.
    for (int budget = 0; budget < 100000; ++budget) {
        if (a.pc >= program_.size())
            return fail(errc::invalid,
                        core::tr("animation_system.animation_actor_script_runs_past"));
        const int op = static_cast<std::int8_t>(program_[a.pc]);
        switch (static_cast<actor_op>(op)) {
        case actor_op::show:
            a.cel = static_cast<std::uint8_t>(word(1) & 0xFF);
            a.pc = wrap16(a.pc + 2);
            return {};
        case actor_op::set_position:
            a.x = static_cast<std::int16_t>(word(1));
            a.y = static_cast<std::int16_t>(word(3));
            a.pc = wrap16(a.pc + 5);
            break;
        case actor_op::move:
            a.x = static_cast<std::int16_t>(a.x + static_cast<std::int16_t>(word(1)));
            a.y = static_cast<std::int16_t>(a.y + static_cast<std::int16_t>(word(3)));
            a.pc = wrap16(a.pc + 5);
            break;
        case actor_op::set_rate:
            a.rate = static_cast<std::uint16_t>(word(1));
            a.pc = wrap16(a.pc + 3);
            break;
        case actor_op::change_rate:
            a.rate = wrap16(a.rate + word(1));
            a.pc = wrap16(a.pc + 3);
            break;
        case actor_op::loop_start:
            if (a.loop_depth >= max_loop_depth)
                return fail(errc::invalid,
                            core::tr("animation_system.animation_loops_nested_too_deeply"));
            a.loop_counters[static_cast<std::size_t>(a.loop_depth++)] =
                static_cast<std::uint16_t>(word(1));
            a.pc = wrap16(a.pc + 3);
            break;
        case actor_op::loop_end: {
            if (a.loop_depth <= 0)
                return fail(errc::invalid,
                            core::tr("animation_system.animation_loop_end_without_loop"));
            auto& counter = a.loop_counters[static_cast<std::size_t>(a.loop_depth - 1)];
            counter = wrap16(counter - 1);
            if (counter != 0) {
                a.pc = static_cast<std::uint16_t>(word(1));
            } else {
                --a.loop_depth;
                a.pc = wrap16(a.pc + 3);
            }
            break;
        }
        case actor_op::restart:
            if (a.parent == -2)
                a.x = a.origin_x, a.y = a.origin_y;
            else
                a.x = 0, a.y = 0;
            a.rate = a.base_rate;
            a.phase = 0xFF;
            [[fallthrough]];
        case actor_op::rewind:
            a.loop_depth = 0;
            a.pc = a.script_start;
            break;
        case actor_op::pause:
            return {};
        case actor_op::deactivate:
            a.active = false;
            return {};
        default:
            return fail(errc::invalid, core::tr("animation_system.animation_bad_actor_opcode",
                                                {std::to_string(op)}));
        }
    }
    return fail(errc::invalid, core::tr("animation_system.animation_actor_script_never_yields"));
}

core::result<void> animation_system::advance_actors() {
    for (int i = 0; i < max_actors; ++i) {
        if (auto r = step_actor(i); !r)
            return r;
    }
    return {};
}

void animation_system::unhide_all() {
    for (auto& a : actors_) {
        if (a.active)
            a.hidden = false;
    }
}

void animation_system::place_actor(const actor& a, int& x, int& y) const {
    x = y = 0;
    if (a.parent == -2) {
        x = a.x;
        y = a.y;
    } else if (a.parent >= 0 && a.parent < max_actors &&
               actors_[static_cast<std::size_t>(a.parent)].active) {
        const actor& p = actors_[static_cast<std::size_t>(a.parent)];
        x = static_cast<std::int16_t>(p.x + a.origin_x + a.x);
        y = static_cast<std::int16_t>(p.y + a.origin_y + a.y);
    }
}

std::vector<placed_cel> animation_system::visible() const {
    std::vector<placed_cel> out;
    for (int i = 0; i < max_actors; ++i) {
        const actor& a = actors_[static_cast<std::size_t>(i)];
        if (!a.active || a.hidden || a.cel == 0xFF)
            continue;
        placed_cel p;
        p.actor = i;
        p.cel = a.cel;
        place_actor(a, p.x, p.y);
        p.transparent = a.transparent;
        out.push_back(p);
    }
    return out;
}

std::vector<placed_cel> animation_system::hidden() const {
    std::vector<placed_cel> out;
    for (int i = 0; i < max_actors; ++i) {
        const actor& a = actors_[static_cast<std::size_t>(i)];
        if (!a.active || !a.hidden || a.cel == 0xFF)
            continue;
        placed_cel p;
        p.actor = i;
        p.cel = a.cel;
        place_actor(a, p.x, p.y);
        p.transparent = a.transparent;
        out.push_back(p);
    }
    return out;
}

std::vector<std::int16_t> animation_system::take_events() {
    std::vector<std::int16_t> out(events_.rbegin(), events_.rend());
    events_.clear();
    return out;
}

} // namespace starspeed::games::animation
