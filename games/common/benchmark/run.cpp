#include "games/common/benchmark/run.h"

#include "core/fnv.h"
#include "games/common/replay.h"
#include "sim/display_clock.h"
#include "sim/schedule.h"
#include "sim/simulation.h"
#include "sim/world.h"

#include <algorithm>
#include <chrono>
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
    bool expected = true; ///< everything `expect` asked for was so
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

/// Why the picture is not the one asked for.
std::string wrong_size(session& run, const content::image& picture, const run_options& options) {
    const auto space = run.screens().layout();
    const auto asked = std::to_string(options.width) + "x" + std::to_string(options.height);
    return "the screen is laid out in " + std::to_string(space.width) + "x" +
           std::to_string(space.height) + " units and drawn " + std::to_string(picture.width) +
           "x" + std::to_string(picture.height) + ", which does not fill " + asked +
           " with whole pixels to a unit: this size cannot be measured";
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
    schedule.add("screens", [&](sim::world&) {
        if (!running)
            return;
        if (options.recording) {
            const auto& steps = options.recording->steps;
            for (; step < steps.size() && steps[step].tick <= tick; ++step)
                if (steps[step].type == input::recorded_step::kind::input)
                    run.feed(steps[step].event);
        }
        run.take_pointer_place();
        const std::uint64_t began = timing ? now() : 0;
        running = run.tick() && !run.screens().empty();
        if (timing)
            out.tick_ms.push_back(static_cast<double>(now() - began) / 1e6);
        if (running && host.after_tick)
            host.after_tick(run);
        if (running && kind == pass_kind::check)
            for (const auto& e : seq.expect) {
                if (e.tick != tick)
                    continue;
                if (!e.state.empty() && core::hash_text(hashes.state_hash()) != e.state)
                    out.expected = false;
                if (!e.picture.empty() && options.hash_pictures &&
                    core::hash_text(hashes.picture_hash()) != e.picture)
                    out.expected = false;
            }
        ++tick;
    });
    sim::simulation simulation(world, schedule, host.events ? *host.events : own_events);
    const auto ended = [&] {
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
    std::uint64_t last = now();
    for (int i = 1; i <= seq.frames; ++i) {
        clock.pass(static_cast<std::uint64_t>(i) * 1'000'000'000 / pictures_a_second);
        if (!running)
            return ended();
        if (!seq.draw)
            continue;
        if (kind == pass_kind::stages)
            core::stages_begin();
        const auto& picture = run.draw(clock.sub_tick());
        if (kind == pass_kind::stages)
            out.stages += core::stages_end();
        if (picture.width != options.width || picture.height != options.height)
            return wrong_size(run, picture, options);
        const std::uint64_t at = now();
        out.frame_ms.push_back(static_cast<double>(at - last) / 1e6);
        last = at;
    }
    out.ticks = static_cast<std::uint64_t>(clock.ticks());
    out.state = hashes.state_hash();
    if (options.hash_pictures && seq.draw)
        out.picture = hashes.picture_hash();
    return {};
}

} // namespace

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
    if (seq.draw) {
        out.width = options.width;
        out.height = options.height;
    }
    bool differs = !check.expected;
    const auto same = [&](const pass_result& p) {
        differs = differs || p.state != check.state || p.picture != check.picture ||
                  p.ticks != check.ticks;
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

    if (seq.draw) {
        pass_result staged;
        out.error = play(seq, host, options, pass_kind::stages, now, staged);
        if (!out.error.empty())
            return out;
        same(staged);
        const double total = std::accumulate(staged.frame_ms.begin(), staged.frame_ms.end(), 0.0);
        out.stages = stage_pass{staged.stages, total / static_cast<double>(seq.frames)};
    }

    out.content = differs ? "differs" : seq.expect.empty() ? "unchecked" : "ok";
    out.faulted = host.faults && host.faults() != faults;
    return out;
}

} // namespace starspeed::games::benchmark
