#include "core/frame_stages.h"

#include <chrono>
#include <vector>

namespace starspeed::core {

namespace {

std::uint64_t steady_now() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

struct measuring {
    stage_clock clock = steady_now;
    stage_totals totals;
    stage current = stage::screen;
    std::uint64_t since = 0;    ///< when `current` was last entered or resumed
    std::vector<stage> outer;   ///< the stages the open scopes interrupted, innermost last
};

measuring& state() {
    static measuring m;
    return m;
}

/// The time from `since` to now given to the current stage, and now kept as the new `since`.
void settle(measuring& m) {
    const std::uint64_t now = m.clock();
    if (now > m.since)
        m.totals.ns[static_cast<std::size_t>(m.current)] += now - m.since;
    m.since = now;
}

} // namespace

const char* stage_name(stage s) {
    switch (s) {
    case stage::screen: return "screen";
    case stage::world: return "world";
    case stage::mesh_build: return "mesh build";
    case stage::mesh_paint: return "mesh paint";
    case stage::mesh_submit: return "gpu submit";
    case stage::mesh_wait: return "gpu wait";
    case stage::mesh_read: return "read back";
    case stage::mesh_copy: return "layer copy";
    case stage::mesh_glows: return "glows";
    case stage::layer_blend: return "layer blend";
    case stage::composite: return "composite";
    case stage::to_rgba: return "to rgba";
    case stage::upload: return "upload";
    case stage::present: return "present";
    case stage::frame_upload: return "frame upload";
    case stage::frame_compose: return "compose";
    case stage::frame_present: return "gpu present";
    case stage::frame_compare: return "row compare";
    case stage::frame_meshes: return "gpu meshes";
    case stage::count: break;
    }
    return "?";
}

std::uint64_t stage_totals::total() const {
    std::uint64_t sum = 0;
    for (const auto n : ns)
        sum += n;
    return sum;
}

stage_totals& stage_totals::operator+=(const stage_totals& other) {
    for (std::size_t i = 0; i < ns.size(); ++i)
        ns[i] += other.ns[i];
    uploaded += other.uploaded;
    read_back += other.read_back;
    cpu_layers += other.cpu_layers;
    return *this;
}

void set_stage_clock(stage_clock clock) {
    state().clock = clock ? clock : steady_now;
}

void stages_begin() {
    auto& m = state();
    m.totals = {};
    m.current = stage::screen;
    m.outer.clear();
    m.since = m.clock();
    detail::stages_running = true;
}

stage_totals stages_end() {
    auto& m = state();
    if (!detail::stages_running)
        return {};
    settle(m);
    detail::stages_running = false;
    m.outer.clear();
    return m.totals;
}

namespace detail {

void enter_stage(stage s) {
    auto& m = state();
    settle(m);
    m.outer.push_back(m.current);
    m.current = s;
}

void leave_stage() {
    auto& m = state();
    // (A scope left after the picture ended, or one more than were entered, changes nothing.)
    if (!stages_running || m.outer.empty())
        return;
    settle(m);
    m.current = m.outer.back();
    m.outer.pop_back();
}

void add_uploaded(std::uint64_t bytes) {
    state().totals.uploaded += bytes;
}

void add_read_back(std::uint64_t bytes) {
    state().totals.read_back += bytes;
}

void add_cpu_layer() {
    state().totals.cpu_layers += 1;
}

} // namespace detail

} // namespace starspeed::core
