#pragma once

#include "core/bytes.h"
#include "core/error.h"

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::games::animation {

constexpr int max_actors = 50;
constexpr int variable_count = 0x33; ///< script variables, set by the game and read by scripts
constexpr int stack_depth = 100;
constexpr int event_capacity = 30;
constexpr int max_loop_depth = 5;

/// How the control script stopped.
enum class control_status {
    waiting,  ///< it is waiting (a delay, or halted): call again next tick
    finished, ///< it reached its end instruction
};

/// Opcodes of the control script, a stack machine. Instructions are one byte,
/// followed by operands where noted (little-endian words).
enum class control_op : std::uint8_t {
    spawn = 0x00,        ///< pops 7: script, actor, parent, x, y, rate, transparent
    release = 0x01,      ///< pops an actor number and frees it
    wait = 0x02,         ///< pops a tick count and waits that many calls
    raise_event = 0x03,  ///< pops a value and queues it for the game
    hide = 0x04,         ///< pops an actor number and hides it
    push = 0x05,         ///< `05 kind word`: pushes the word, or variable[word] if kind != 0
    pop_variable = 0x06, ///< `06 word`: pops into variable[word]
    dup = 0x07,
    equal = 0x08,
    not_equal = 0x09,
    greater = 0x0A,
    less = 0x0B,
    greater_equal = 0x0C,
    less_equal = 0x0D,
    add = 0x0E,
    subtract = 0x0F,
    multiply = 0x10,
    divide = 0x11,
    jump_if = 0x12, ///< `12 word`: pops; jumps if non-zero
    jump = 0x13,    ///< `13 word`
    halt = 0x14,    ///< stops here for good (the instruction repeats)
    end = 0x15,
    ret = 0x16,  ///< pops a return address
    call = 0x17, ///< `17 word`: pushes the return address and jumps
};

/// Opcodes of an actor's own script.
enum class actor_op : std::uint8_t {
    show = 0x0,         ///< `00 cel`: show a cel, then wait for the next phase
    set_position = 0x1, ///< `01 x y`
    move = 0x2,         ///< `02 dx dy`
    set_rate = 0x3,     ///< `03 rate`
    change_rate = 0x4,  ///< `04 delta`
    loop_start = 0x5,   ///< `05 count`
    loop_end = 0x6,     ///< `06 target`: loops back until the counter runs out
    restart = 0x7,      ///< position, rate and phase reset, then rewind
    rewind = 0x8,       ///< go back to the start of the script
    pause = 0x9,        ///< stop for this phase
    deactivate = 0xA,
};

/// One animated object.
struct actor {
    bool active = false;
    bool hidden = false;
    /// -2: positioned absolutely; >= 0: the index of the actor it hangs from;
    /// -1: no usable parent (such an actor sits at the origin).
    int parent = -2;
    std::int16_t origin_x = 0, origin_y = 0;
    std::int16_t x = 0, y = 0;
    std::uint16_t base_rate = 0;
    std::uint16_t rate = 0;
    std::int16_t phase = 0; ///< the script advances when this passes 0xFF
    std::array<std::uint16_t, max_loop_depth> loop_counters{};
    int loop_depth = 0;
    std::uint16_t script_start = 0;
    std::uint16_t pc = 0;
    bool transparent = false; ///< draw with transparency (index 0 clear)
    std::uint8_t cel = 0xFF;  ///< current cel; 0xFF means none
};

/// What to draw for a visible actor.
struct placed_cel {
    int actor = 0;
    std::uint8_t cel = 0;
    int x = 0, y = 0;
    bool transparent = false;
};

/// The animation interpreter behind the `.PAN` files: up to 50 actors, each
/// running its own script, steered by one control script that spawns them,
/// waits, and passes events to the game.
///
/// The program is the file's control data: the control script starts at
/// offset 0 and actor scripts live in the same block, addressed by offset.
class animation_system {
public:
    explicit animation_system(core::byte_vector program);

    /// Runs the control script until it waits or ends.
    core::result<control_status> run_control();

    /// One tick: each active actor's phase advances and its script runs when it wraps.
    core::result<void> advance_actors();

    /// Clears every actor's hidden flag.
    void unhide_all();

    /// The actors to draw now (active, not hidden, with a cel), in actor order.
    std::vector<placed_cel> visible() const;

    /// The actors the control script has just hidden (active, hidden, with a cel). The original
    /// draws these into the background for good (and shows them again from the next tick on).
    std::vector<placed_cel> hidden() const;

    /// Values the control script raised since the last call, in the order
    /// the game receives them (the most recent first).
    std::vector<std::int16_t> take_events();

    // Script variables and inspection.
    void set_variable(int index, std::int16_t value) {
        variables_.at(static_cast<std::size_t>(index)) = value;
    }
    std::int16_t variable(int index) const {
        return variables_.at(static_cast<std::size_t>(index));
    }
    const std::array<actor, max_actors>& actors() const { return actors_; }
    const std::vector<std::int16_t>& stack() const { return stack_; }
    std::uint16_t control_pc() const { return pc_; }
    /// Number of events raised and not yet taken.
    std::size_t events_pending() const { return events_.size(); }
    bool finished() const { return finished_; }

private:
    core::result<void> step_actor(int index);
    void place_actor(const actor& a, int& x, int& y) const;

    core::byte_vector program_;
    std::array<actor, max_actors> actors_{};
    std::array<std::int16_t, variable_count> variables_{};
    std::vector<std::int16_t> stack_;
    std::vector<std::int16_t> events_;
    std::uint16_t pc_ = 0;
    std::uint16_t wait_ = 0;
    bool waiting_ = false;
    bool finished_ = false;
};

} // namespace starspeed::games::animation
