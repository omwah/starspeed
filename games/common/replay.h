#pragma once

#include "content/content.h"
#include "games/common/session.h"
#include "input/recording.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games {

/// The state of a run at a named point: the tick it was taken at (ticks done so far) and its hash.
struct state_mark {
    std::string name;
    std::uint64_t tick = 0;
    std::uint64_t hash = 0;
    friend bool operator==(const state_mark&, const state_mark&) = default;
};

/// The hash a recording's `check` lines hold: the screens on display by name, what each holds that
/// the game's state does not (`ui::screen::run_hash`), and the game's state (`game_state`).
std::uint64_t check_hash(session& run, const std::function<std::uint64_t()>& game_state);

/// A run of a game driven in process, with no window and no launcher: input goes in at a tick, the
/// simulation ticks, and the screen on display, a hash of the state and the picture come out. It is
/// what the launcher's `--record` and `--replay` and a game's own tests are built on.
///
/// Time is counted in ticks alone, so the same input given at the same ticks leads to the same
/// state, whatever the speed of the machine.
class headless_run {
public:
    /// Tells a hash of the state the screens do not hold (a campaign's `state_hash`); without it,
    /// a state hash covers the screens on display alone.
    using probe = std::function<std::uint64_t()>;

    /// `run` outlives this object.
    explicit headless_run(session& run, probe game_state = {})
        : session_(&run), game_state_(std::move(game_state)) {}

    /// Has a run stop after any tick at which `stop` says so (for a run that must end the moment
    /// something goes wrong, such as a file nobody declared being asked for). Then `tick` and what
    /// is built on it answer false, and `stopped` is true.
    void stop_when(std::function<bool()> stop) { stop_ = std::move(stop); }
    bool stopped() const { return stopped_; }

    /// Writes down what is fed from now on (null stops). The recorder outlives its use here.
    void record_to(input::recorder* recorder) { recorder_ = recorder; }

    /// Gives the game an input, to be seen by the next tick.
    void feed(const input::input_event& event);
    /// One tick. @return false once the game has ended.
    bool tick();
    /// `n` ticks with no input. @return false if the game ended before they were done.
    bool run_ticks(std::uint64_t n);
    /// Plays a recording from its first step: each step is given at its tick, the marks are taken,
    /// and the run lasts until the recording's end. @return false if the game ended first.
    bool play(const input::recording& recording);
    /// The same as far as `until` ticks done (or the recording's end, if that is first), going on
    /// from where the last call stopped. @return false if the game ended or parted from the
    /// recording first.
    bool play_to(const input::recording& recording, std::uint64_t until);
    /// Has the recording's pointer given `times` as far from the corner: for a run that draws a
    /// picture so many times as wide and high as the one recorded.
    void scale_pointer(int times) { pointer_times_ = times; }
    /// The tick of the first `check` of a recording played that did not come out as recorded
    /// (none: all did). `play` answers false there.
    std::optional<std::uint64_t> diverged_at() const { return diverged_; }
    /// Takes the state's hash now, under `name`. @return false for a name that cannot name a mark.
    /// With `hash_pictures` on, the hash of the picture is taken too (see `picture_marks`).
    bool mark(const std::string& name);
    /// Has each mark also take a hash of the picture then (drawn afresh), kept in `picture_marks`.
    /// A hash of the state does not see the picture, so a change to how a picture is drawn that
    /// should leave it as it was is shown by these and by no other hash.
    void hash_pictures(bool on) { hash_pictures_ = on; }

    /// Ticks done so far.
    std::uint64_t ticks() const { return ticks_; }
    /// The name of the screen on top (empty with none).
    std::string screen_name() const;
    /// The hash of the state now: the names of the screens in order, and the game's state if a
    /// probe was given.
    std::uint64_t state_hash() const;
    /// The picture now (drawn afresh). It lasts until the next draw.
    const content::image& picture() { return session_->draw(); }
    /// A hash of the picture now: its size, pixels and colours.
    std::uint64_t picture_hash();
    /// The marks taken so far, in order.
    const std::vector<state_mark>& marks() const { return marks_; }
    /// The marks again, each with the hash of the picture at it, once `hash_pictures` is on.
    const std::vector<state_mark>& picture_marks() const { return picture_marks_; }

private:
    session* session_;
    probe game_state_;
    input::recorder* recorder_ = nullptr;
    std::function<bool()> stop_;
    bool stopped_ = false;
    std::uint64_t ticks_ = 0;
    std::vector<state_mark> marks_;
    bool hash_pictures_ = false;
    std::vector<state_mark> picture_marks_;
    std::optional<std::uint64_t> diverged_;
    std::size_t next_step_ = 0;
    int pointer_times_ = 1;
    bool ended_ = false;
};

/// The marks (or the picture marks) as text, a line to each: `<name> <tick> <hash in sixteen hex digits>`. A replay writes
/// this, and a test compares it with an earlier run's.
std::string marks_text(const std::vector<state_mark>& marks);

} // namespace starspeed::games
