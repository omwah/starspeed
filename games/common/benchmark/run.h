#pragma once
// Playing a sequence and timing its frames. Frame `i` (from 1) is drawn at i/60 of a second of
// the game's own time, whatever the machine does, so every machine runs the same ticks for the
// same frames; only the time each takes is read from the machine.

#include "core/frame_stages.h"
#include "ext/event_bus.h"
#include "games/common/benchmark/sequence_json.h"
#include "games/common/session.h"
#include "input/recording.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::benchmark {

/// The pictures a second the frames are drawn at, in the game's time.
inline constexpr std::uint64_t pictures_a_second = 60;

/// How often a sequence's timed passes are run: at least `min_passes`, until `min_seconds` are
/// measured, at most `max_passes`; after `max_seconds` measured no new pass starts.
struct pass_rules {
    int min_passes = 3;
    double min_seconds = 10;
    int max_passes = 20;
    double max_seconds = 120;
};
inline constexpr pass_rules quick_rules{1, 0, 1, 120};

/// Whether another timed pass starts after `done` of them that measured `seconds`.
constexpr bool another_pass(const pass_rules& rules, int done, double seconds) {
    if (done == 0)
        return true;
    if (done >= rules.max_passes || seconds >= rules.max_seconds)
        return false;
    return done < rules.min_passes || seconds < rules.min_seconds;
}

/// What the program that runs a sequence gives the run.
struct stage_host {
    /// A new session with the sequence's screens on it, the random stream started again; null with
    /// `why` set where there can be none. Called once for each pass, after the last one's session
    /// has gone.
    std::function<std::unique_ptr<session>(std::string& why)> start;
    /// Called after each tick (to close a page opened over a room, say); may be empty.
    std::function<void(session&)> after_tick;
    /// A hash of the game's state (the screens aside); may be empty.
    std::function<std::uint64_t()> state;
    /// A count that moves when what draws fails and something else draws in its place; may be
    /// empty.
    std::function<std::uint64_t()> faults;
    /// Makes the picture of the session as it stands, hands it on and tells its size, in place of
    /// `session::draw` (empty: that). Why it could not, else empty.
    std::function<std::string(session&, std::int32_t sub_tick, int& width, int& height)> show;
    /// The nanoseconds `show` has spent waiting, and not presenting, since this was last asked:
    /// no part of a picture's time. May be empty.
    std::function<std::uint64_t()> idle;
    /// Told that the run goes on, after each tick and each picture; may be empty.
    std::function<void()> beat;
    /// Where the ticks are told of, as in the game's own loop (not owned).
    ext::event_bus* events = nullptr;
};

struct run_options {
    pass_rules rules;
    int width = 1920, height = 1080; ///< the picture every frame must be
    /// The picture the game names for itself, in whose pixels a recording keeps the pointer's
    /// places (0: the same as `width` x `height`).
    int own_width = 0, own_height = 0;
    bool between_ticks = true;  ///< smooth motion
    bool hash_pictures = false; ///< the software path at the size the game names
    bool judge_pictures = true; ///< compared with `expect`'s: not where the edges are smoothed
    bool stage_timers = true;   ///< run the pass with stage timers
    int tick_rate = 70;
    /// The pictures drawn of the frames: every one of 1, else the first, the last and every Nth.
    /// The ticks of every frame are run whatever these say. Of the pass that checks (which also
    /// draws each tick `expect` names), of the timed passes and of the pass with stage timers.
    int check_every = 1, timed_every = 1, stage_every = 1;
    /// How long the first picture is drawn over and over, untimed, before a timed pass or the
    /// pass with stage timers: what a GPU raises its clock in (0: the once every pass has).
    std::uint64_t warm_ns = 0;
    /// Above 0: a pass runs this many of the sequence's frames at most.
    int most_frames = 0;
    /// Above 0: a pass ends once its frames have taken this long.
    double stop_after_ms = 0;
    const input::recording* recording = nullptr; ///< a replay's input
    /// The machine's clock in nanoseconds; empty: the steady clock.
    std::function<std::uint64_t()> now_ns;
};

/// The pass that was run with the stage timers on.
struct stage_pass {
    core::stage_totals totals;
    double frame_ms_mean = 0;
    int frames = 0; ///< drawn
};

struct measured {
    std::string error; ///< why the sequence failed (empty: it did not)
    int width = 0, height = 0;
    int frames_per_pass = 0;
    std::uint64_t ticks_per_pass = 0;
    std::vector<std::vector<double>> pass_frame_ms; ///< empty for a sequence that draws nothing
    std::vector<double> tick_ms;                    ///< every tick of the timed passes
    std::optional<stage_pass> stages;
    int drawn_every = 1; ///< `run_options::timed_every`
    /// What the picture at the first tick `expect` names was given to draw, else the last frame's.
    core::submitted_counts drawn;
    /// "differs" where the passes did not agree or something expected was not so; "ok" where
    /// something expected was compared and was so; else "unchecked".
    std::string content = "unchecked";
    std::uint64_t state_hash = 0; ///< the game's state at the end of a pass
    /// For each tick `expect` names, what was found there: what its author copies into the file.
    std::vector<expectation> seen;
    bool time_limit = false; ///< the passes stopped short of the least asked for
    bool faulted = false;    ///< `stage_host::faults` moved
};

/// The ticks `frames` measured frames run at `tick_rate` ticks a second.
constexpr std::uint64_t measured_ticks(int frames, int tick_rate) {
    return static_cast<std::uint64_t>(frames) * static_cast<std::uint64_t>(tick_rate) /
           pictures_a_second;
}

/// A place of a picture of `from_per_unit` pixels a unit in one of `to_per_unit`.
constexpr int scaled_place(int at, int from_per_unit, int to_per_unit) {
    const long long n = static_cast<long long>(at) * to_per_unit;
    return static_cast<int>(n >= 0 ? n / from_per_unit
                                   : -((-n + from_per_unit - 1) / from_per_unit));
}

/// What a run in a window needs of the window.
struct window_hooks {
    /// Presents wait for the display's refresh, or do not: whether they do as asked.
    std::function<bool(bool on)> set_vsync;
    /// Presents the last picture again; why it could not, else empty.
    std::function<std::string()> again;
    /// The window's display's refresh, asked after a pass has shown pictures (0: not known; may
    /// be empty, which is the same).
    std::function<double()> refresh_ms;
};

/// One pass of a sequence presented in a window.
struct window_pass {
    bool vsync = false;    ///< what was asked for
    bool as_asked = false; ///< the presents were set so
    /// Whether it took effect: with VSync off, the display did not pace the pictures; with it on,
    /// each picture waited for a refresh. With the refresh not known, `as_asked`.
    bool took_effect = false;
    bool checked = false;         ///< the refresh was known, so `took_effect` was found out
    std::vector<double> frame_ms; ///< from one picture handed over to the next
    bool stopped = false;         ///< at `run_options::stop_after_ms`, short of the end
    std::uint64_t state_hash = 0; ///< the game's state at the end of a pass that reached it
    std::string error;            ///< why it has no figures (empty: it has)
};

/// Plays `seq` in a window, presented by `host.show`: once with VSync off and once with it on.
/// Nothing is checked against `expect`: the run without a window does that.
std::vector<window_pass> measure_window(const sequence& seq, stage_host& host,
                                        const window_hooks& window, const run_options& options);

/// Plays `seq`: an untimed pass that warms everything and checks what is expected, the timed
/// passes, and a pass with the stage timers on.
measured measure(const sequence& seq, stage_host& host, const run_options& options);

} // namespace starspeed::games::benchmark
