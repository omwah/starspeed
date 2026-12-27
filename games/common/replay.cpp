#include "games/common/replay.h"

#include "core/fnv.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace starspeed::games {

void headless_run::feed(const input::input_event& event) {
    if (recorder_)
        recorder_->note(ticks_, event);
    session_->feed(event);
}

bool headless_run::tick() {
    // (As the launcher does before each step: a screen that asks for the pointer to be put
    // somewhere has it there.)
    session_->take_pointer_place();
    const bool running = session_->tick();
    ++ticks_;
    if (stop_ && stop_()) {
        stopped_ = true;
        return false;
    }
    return running;
}

bool headless_run::run_ticks(std::uint64_t n) {
    for (std::uint64_t i = 0; i < n; ++i)
        if (!tick())
            return false;
    return true;
}

bool headless_run::play(const input::recording& recording) {
    // (From the first step of what is given, whatever was played before.)
    next_step_ = 0;
    ended_ = false;
    diverged_.reset();
    return play_to(recording, recording.end);
}

bool headless_run::play_to(const input::recording& recording, std::uint64_t until) {
    const auto& steps = recording.steps;
    until = std::min(until, recording.end);
    for (;;) {
        // What happens at this tick comes before the tick itself.
        for (; next_step_ < steps.size() && steps[next_step_].tick <= ticks_; ++next_step_) {
            const auto& step = steps[next_step_];
            if (step.type == input::recorded_step::kind::mark) {
                mark(step.mark);
            } else if (step.type == input::recorded_step::kind::input) {
                auto event = step.event;
                if (event.type == input::input_event::kind::pointer)
                    event.x *= pointer_times_, event.y *= pointer_times_;
                feed(event);
            } else if (step.hash != check_hash(*session_, game_state_)) {
                diverged_ = ticks_;
                return false;
            }
        }
        // (A game that ends at the recording's last tick has its last check looked at still.)
        if (ended_)
            return false;
        if (ticks_ >= until)
            return true;
        ended_ = !tick();
        if (ended_ && (stopped_ || ticks_ < recording.end))
            return false;
        if (ended_ && next_step_ >= steps.size())
            return false;
    }
}

bool headless_run::mark(const std::string& name) {
    if (!input::valid_mark_name(name))
        return false;
    marks_.push_back({name, ticks_, state_hash()});
    if (hash_pictures_)
        picture_marks_.push_back({name, ticks_, picture_hash()});
    if (recorder_)
        recorder_->mark(ticks_, name);
    return true;
}

std::string headless_run::screen_name() const {
    const auto* top = session_->screens().top();
    return top ? std::string(top->name()) : std::string();
}

std::uint64_t headless_run::state_hash() const {
    core::fnv1a hash;
    for (const auto& name : session_->screens().names())
        hash.add(name);
    if (game_state_)
        hash.add_number(game_state_());
    return hash.value();
}

std::uint64_t headless_run::picture_hash() {
    const auto& shown = session_->draw();
    core::fnv1a hash;
    hash.add_number(static_cast<std::uint64_t>(shown.width));
    hash.add_number(static_cast<std::uint64_t>(shown.height));
    hash.add(shown.pixels.data(), shown.pixels.size() * sizeof(shown.pixels[0]));
    if (shown.pal)
        for (const auto& colour : shown.pal->colors) {
            hash.add_byte(colour.r);
            hash.add_byte(colour.g);
            hash.add_byte(colour.b);
        }
    return hash.value();
}

std::uint64_t check_hash(session& run, const std::function<std::uint64_t()>& game_state) {
    core::fnv1a hash;
    const auto& stack = run.screens();
    for (std::size_t i = 0; i < stack.size(); ++i) {
        hash.add(std::string(stack.at(i)->name()));
        hash.add_number(stack.at(i)->run_hash());
    }
    if (game_state)
        hash.add_number(game_state());
    return hash.value();
}

std::string marks_text(const std::vector<state_mark>& marks) {
    std::string out;
    for (const auto& m : marks)
        out += m.name + ' ' + std::to_string(m.tick) + ' ' + core::hash_text(m.hash) + '\n';
    return out;
}

} // namespace starspeed::games
