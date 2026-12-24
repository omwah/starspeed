#include "games/common/benchmark/run.h"

#include "core/fnv.h"
#include "games/common/benchmark/stats.h"
#include "games/common/present/presentation.h"
#include "games/common/replay.h"
#include "render/two_plane_renderer.h"
#include "sim/display_clock.h"
#include "sim/schedule.h"
#include "sim/simulation.h"
#include "sim/world.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <numeric>

namespace starspeed::games::benchmark {
namespace {

std::uint64_t steady_ns() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

enum class pass_kind { check, timed, stages };

/// What a pass left behind.
struct pass_result {
    std::vector<double> frame_ms;
    std::vector<double> tick_ms;
    core::stage_totals stages;
    std::uint64_t ticks = 0;
    std::uint64_t state = 0, picture = 0;
    /// What each frame drawn was given to draw, by its number.
    std::map<int, core::submitted_counts> drawn;
    std::optional<core::submitted_counts> at_expected;
    bool smoothable = false;
    bool stopped = false; ///< at `run_options::stop_after_ms`
    bool expected = true; ///< everything `expect` asked for was so
    int compared = 0;     ///< the hashes of `expect` compared
    std::vector<expectation> seen;
};

/// The session of a pass, its screens taken off before it goes.
struct pass_session {
    std::unique_ptr<session> held;
    ~pass_session() {
        if (held)
            while (!held->screens().empty())
                held->screens().pop();
    }
};

/// A recording's input as this run's picture takes it: a pointer's place is kept in the pixels of
/// the picture the game names for itself, and is moved to the same unit of the screen's space in
/// the picture measured.
input::input_event placed(input::input_event event, session& run, const run_options& options) {
    if (event.type != input::input_event::kind::pointer || options.own_width <= 0 ||
        options.own_height <= 0)
        return event;
    const auto space = run.screens().layout();
    const auto per_unit = [&space](int w, int h) {
        return std::clamp(present::pixels_per_unit_filling(w, h, space), 1,
                          render::two_plane_renderer::max_pixels_per_unit);
    };
    const int from = per_unit(options.own_width, options.own_height);
    const int to = per_unit(options.width, options.height);
    event.x = scaled_place(event.x, from, to);
    event.y = scaled_place(event.y, from, to);
    return event;
}

/// A picture made: its size, or why there is none.
struct shown {
    int width = 0, height = 0;
    std::string error;
};

shown show(session& run, const stage_host& host, std::int32_t sub_tick) {
    shown out;
    if (host.show) {
        out.error = host.show(run, sub_tick, out.width, out.height);
    } else {
        const auto& picture = run.draw(sub_tick);
        out.width = picture.width;
        out.height = picture.height;
    }
    return out;
}

/// Why the picture is not the one asked for.
std::string wrong_size(session& run, const shown& picture, const run_options& options) {
    const auto space = run.screens().layout();
    const auto asked = std::to_string(options.width) + "x" + std::to_string(options.height);
    return "the screen is laid out in " + std::to_string(space.width) + "x" +
           std::to_string(space.height) + " units and drawn " + std::to_string(picture.width) +
           "x" + std::to_string(picture.height) + ", which does not fill " + asked +
           " with whole pixels to a unit: this size cannot be measured";
}

/// The most times the first picture is drawn to warm up.
constexpr int most_warming = 1000;

/// Whether frame `i` of `frames` is drawn where every `every`th is.
constexpr bool drawn_frame(int i, int frames, int every) {
    return every <= 1 || i == 1 || i == frames || i % every == 0;
}

std::string play(const sequence& seq, stage_host& host, const run_options& options, pass_kind kind,
                 const std::function<std::uint64_t()>& now, pass_result& out) {
    pass_session pass;
    std::string why;
    pass.held = host.start(why);
    if (!pass.held)
        return why.empty() ? "it cannot be started" : why;
    session& run = *pass.held;
    headless_run hashes(run, host.state);

    bool running = true;
    std::uint64_t tick = 0;
    std::size_t step = 0;
    sim::world world{core::sim_clock{options.tick_rate}};
    sim::schedule schedule;
    ext::event_bus own_events;
    bool timing = false;
    std::optional<std::uint64_t> asked;
    std::string unshown; ///< why a picture could not be made at an expected tick
    schedule.add("screens", [&](sim::world&) {
        if (!running)
            return;
        if (options.recording) {
            const auto& steps = options.recording->steps;
            for (; step < steps.size() && steps[step].tick <= tick; ++step)
                if (steps[step].type == input::recorded_step::kind::input)
                    run.feed(placed(steps[step].event, run, options));
        }
        run.take_pointer_place();
        const std::uint64_t began = timing ? now() : 0;
        running = run.tick() && !run.screens().empty();
        if (timing)
            out.tick_ms.push_back(static_cast<double>(now() - began) / 1e6);
        if (running && host.after_tick)
            host.after_tick(run);
        if (host.beat)
            host.beat();
        // (With nobody there, a scene that waits for the player waits for ever.)
        if (running && !seq.answers && !options.recording && run.screens().top()->asks_player()) {
            asked = tick;
            running = false;
        }
        if (running && kind == pass_kind::check)
            for (const auto& e : seq.expect) {
                if (e.tick != tick)
                    continue;
                expectation found{tick, "", "", {}, {}, {}};
                if (!e.state.empty()) {
                    found.state = core::hash_text(hashes.state_hash());
                    ++out.compared;
                    out.expected = out.expected && found.state == e.state;
                }
                if (seq.draw) {
                    core::take_submitted();
                    if (!e.picture.empty() && options.hash_pictures) {
                        found.picture = core::hash_text(hashes.picture_hash());
                        if (options.judge_pictures) {
                            ++out.compared;
                            out.expected = out.expected && found.picture == e.picture;
                        }
                    } else if (const auto made = show(run, host, 65536); !made.error.empty()) {
                        unshown = made.error;
                        running = false;
                    }
                    const auto counts = core::take_submitted();
                    out.smoothable = out.smoothable || counts.smoothable;
                    if (!out.at_expected)
                        out.at_expected = counts;
                    found.bodies = counts.bodies;
                    found.draws = counts.draws;
                    found.triangles = counts.triangles;
                    for (const auto& [wanted, got] :
                         {std::pair{e.bodies, counts.bodies}, std::pair{e.draws, counts.draws},
                          std::pair{e.triangles, counts.triangles}})
                        if (wanted) {
                            ++out.compared;
                            out.expected = out.expected && *wanted == got;
                        }
                }
                out.seen.push_back(std::move(found));
            }
        ++tick;
    });
    sim::simulation simulation(world, schedule, host.events ? *host.events : own_events);
    const auto ended = [&] {
        if (!unshown.empty())
            return unshown;
        if (asked)
            return "it waits for the player at tick " + std::to_string(*asked) +
                   ", and nobody is there: give it 'answers'";
        return "it ended at tick " + std::to_string(tick) + ", before the measured part was over";
    };
    for (std::uint64_t i = 0; i < seq.skip_ticks && running; ++i)
        simulation.step();
    if (!running)
        return ended();

    sim::display_clock clock(simulation, options.between_ticks);
    clock.start(0);
    out.frame_ms.reserve(static_cast<std::size_t>(seq.frames));
    timing = kind == pass_kind::timed;
    const int every = kind == pass_kind::check   ? options.check_every
                      : kind == pass_kind::timed ? options.timed_every
                                                 : options.stage_every;
    std::uint64_t last = now();
    const int frames =
        options.most_frames > 0 ? std::min(options.most_frames, seq.frames) : seq.frames;
    double taken = 0;
    for (int i = 1; i <= frames && !out.stopped; ++i) {
        // (Where not every frame is drawn, a frame's time is from before its own ticks: the ticks
        // of the frames passed over are no part of it.)
        const std::uint64_t frame_began = every > 1 ? now() : 0;
        clock.pass(static_cast<std::uint64_t>(i) * 1'000'000'000 / pictures_a_second);
        if (!running)
            return ended();
        if (host.beat)
            host.beat();
        if (!seq.draw || !drawn_frame(i, frames, every))
            continue;
        // (The first picture is drawn once before it is timed: what a picture is first drawn with,
        // the models and textures sent to the GPU among it, is no part of a frame's time. Where
        // the GPU draws, it is drawn on and on for a moment, so that the GPU is at its pace.)
        std::uint64_t warming = 0;
        if (i == 1) {
            const std::uint64_t began = now();
            if (const auto made = show(run, host, clock.sub_tick()); !made.error.empty())
                return made.error;
            if (kind != pass_kind::check)
                for (int n = 1; n < most_warming && now() - began < options.warm_ns; ++n) {
                    if (const auto made = show(run, host, clock.sub_tick()); !made.error.empty())
                        return made.error;
                    if (host.beat)
                        host.beat();
                }
            warming = now() - began;
            if (host.idle)
                (void)host.idle(); // (it is in the warming's time)
        }
        core::take_submitted();
        if (kind == pass_kind::stages)
            core::stages_begin();
        const auto picture = show(run, host, clock.sub_tick());
        if (kind == pass_kind::stages)
            out.stages += core::stages_end();
        const auto counts = core::take_submitted();
        out.smoothable = out.smoothable || counts.smoothable;
        out.drawn.emplace(i, counts);
        if (!picture.error.empty())
            return picture.error;
        if (picture.width != options.width || picture.height != options.height)
            return wrong_size(run, picture, options);
        const std::uint64_t at = now();
        const std::uint64_t waited = host.idle ? host.idle() : 0;
        out.frame_ms.push_back(
            static_cast<double>(at - (every > 1 ? frame_began : last) - warming - waited) / 1e6);
        last = at;
        taken += out.frame_ms.back();
        out.stopped = options.stop_after_ms > 0 && taken >= options.stop_after_ms;
    }
    out.ticks = static_cast<std::uint64_t>(clock.ticks());
    out.state = hashes.state_hash();
    if (options.hash_pictures && seq.draw)
        out.picture = hashes.picture_hash();
    return {};
}

} // namespace

std::vector<window_pass> measure_window(const sequence& seq, stage_host& host,
                                        const window_hooks& window, const run_options& options) {
    const std::function<std::uint64_t()> now = options.now_ns ? options.now_ns : steady_ns;
    std::vector<window_pass> out;
    {
        // (As in `measure`: what a game makes once is made before the first pass.)
        pass_session first;
        std::string why;
        first.held = host.start(why);
    }
    for (const bool vsync : {false, true}) {
        window_pass& made = out.emplace_back();
        made.vsync = vsync;
        made.as_asked = window.set_vsync(vsync);
        pass_result played;
        made.error = play(seq, host, options, pass_kind::timed, now, played);
        if (!made.error.empty())
            break;
        made.frame_ms = std::move(played.frame_ms);
        made.stopped = played.stopped;
        const bool whole =
            !played.stopped && (options.most_frames <= 0 || options.most_frames >= seq.frames);
        made.state_hash = whole ? played.state : 0;
        // (The last picture presented over and over costs next to nothing: what holds these
        // presents up is the display. So it is asked whether VSync took effect with it on, too,
        // where a slow path's own pictures tell nothing.)
        constexpr int probes = 60;
        std::vector<double> presents;
        std::uint64_t last = now();
        for (int i = 0; i < probes && made.error.empty(); ++i) {
            made.error = window.again();
            const std::uint64_t at = now();
            presents.push_back(static_cast<double>(at - last) / 1e6);
            last = at;
        }
        if (!made.error.empty())
            break;
        // (Asked once pictures have been shown: a window not yet on a display may be told
        // another's rate.)
        const double refresh_ms = window.refresh_ms ? window.refresh_ms() : 0;
        made.checked = refresh_ms > 0;
        made.took_effect = !made.checked ? made.as_asked
                           : vsync       ? made.as_asked && paced_by_display(presents, refresh_ms)
                                         : !paced_by_display(presents, refresh_ms);
    }
    return out;
}

measured measure(const sequence& seq, stage_host& host, const run_options& options) {
    const std::function<std::uint64_t()> now = options.now_ns ? options.now_ns : steady_ns;
    measured out;
    out.frames_per_pass = seq.frames;
    if (options.recording && options.recording->end < seq.skip_ticks) {
        out.error = "the recording ends before the measured part begins";
        return out;
    }
    const std::uint64_t faults = host.faults ? host.faults() : 0;

    // (What a game makes once, the first time it is asked for, is made before the first pass: a
    // practice fight's ship, say, which draws on the random stream only as it is made. Every pass
    // then starts alike.)
    {
        pass_session first;
        std::string why;
        first.held = host.start(why);
    }
    pass_result check;
    out.error = play(seq, host, options, pass_kind::check, now, check);
    if (!out.error.empty())
        return out;
    out.ticks_per_pass = check.ticks;
    if (options.recording && options.recording->end < seq.skip_ticks + check.ticks) {
        out.error = "the recording ends at tick " + std::to_string(options.recording->end) +
                    ", before the measured part does";
        return out;
    }
    for (const auto& e : seq.expect)
        if (e.tick >= seq.skip_ticks + check.ticks) {
            out.error = "'expect' names tick " + std::to_string(e.tick) +
                        ", and the run ends before it (after tick " +
                        std::to_string(seq.skip_ticks + check.ticks - 1) + ")";
            return out;
        }
    if (seq.draw) {
        out.width = options.width;
        out.height = options.height;
    }
    out.state_hash = check.state;
    out.seen = check.seen;
    out.drawn = check.at_expected     ? *check.at_expected
                : check.drawn.empty() ? core::submitted_counts{}
                                      : check.drawn.rbegin()->second;
    out.drawn_every = options.timed_every;
    out.drawn.smoothable = check.smoothable;
    bool differs = !check.expected;
    const auto same = [&](const pass_result& p) {
        differs = differs || p.state != check.state || p.picture != check.picture ||
                  p.ticks != check.ticks;
        // (A frame two passes both drew was given the same to draw in both.)
        for (const auto& [frame, counts] : p.drawn) {
            const auto found = check.drawn.find(frame);
            differs = differs || (found != check.drawn.end() && !(found->second == counts));
        }
        out.drawn.smoothable = out.drawn.smoothable || p.smoothable;
    };

    double seconds = 0;
    int passes = 0;
    while (another_pass(options.rules, passes, seconds)) {
        pass_result timed;
        const std::uint64_t began = now();
        out.error = play(seq, host, options, pass_kind::timed, now, timed);
        if (!out.error.empty())
            return out;
        same(timed);
        // (What draws nothing has no frame times: the whole pass is counted.)
        seconds += seq.draw
                       ? std::accumulate(timed.frame_ms.begin(), timed.frame_ms.end(), 0.0) / 1000.0
                       : static_cast<double>(now() - began) / 1e9;
        if (seq.draw)
            out.pass_frame_ms.push_back(std::move(timed.frame_ms));
        out.tick_ms.insert(out.tick_ms.end(), timed.tick_ms.begin(), timed.tick_ms.end());
        ++passes;
    }
    out.time_limit = passes < options.rules.min_passes;

    if (seq.draw && options.stage_timers) {
        pass_result staged;
        out.error = play(seq, host, options, pass_kind::stages, now, staged);
        if (!out.error.empty())
            return out;
        same(staged);
        const double total = std::accumulate(staged.frame_ms.begin(), staged.frame_ms.end(), 0.0);
        const auto frames = static_cast<int>(staged.frame_ms.size());
        out.stages = stage_pass{staged.stages, total / std::max(1, frames), frames};
    }

    out.content = differs ? "differs" : check.compared > 0 ? "ok" : "unchecked";
    out.faulted = host.faults && host.faults() != faults;
    return out;
}

} // namespace starspeed::games::benchmark
