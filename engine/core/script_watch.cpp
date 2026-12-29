#include "core/script_watch.h"

#include "core/words.h"

#include <atomic>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <system_error>
#include <utility>

namespace starspeed::core {

namespace {
using clock = std::chrono::steady_clock;

std::atomic<std::uint64_t> tool_limit{0};
std::atomic<bool> limit_reached{false};

/// The one `script_stop` there is.
struct stopping {
    script_stop::question asked;
    clock::time_point last;
    bool stopped = false;
};
stopping& now() {
    static stopping one;
    return one;
}
} // namespace

void set_tool_script_limit(std::uint64_t instructions) {
    tool_limit = instructions;
}

std::uint64_t tool_script_limit() {
    return tool_limit;
}

bool tool_script_limit_reached() {
    return limit_reached;
}

void note_tool_script_limit_reached() {
    limit_reached = true;
}

std::optional<std::uint64_t> script_limit_of(std::string_view text) {
    std::uint64_t out = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    if (error != std::errc() || end != text.data() + text.size())
        return std::nullopt;
    return out;
}

std::uint64_t tool_script_limit_for(const std::optional<std::uint64_t>& given) {
    if (given)
        return *given;
    const char* const variable = std::getenv("STARSPEED_SCRIPT_LIMIT");
    if (!variable || !*variable)
        return default_tool_script_limit;
    const auto said = script_limit_of(variable);
    if (!said)
        std::fputs(tr("script_watch.variable", {variable}).c_str(), stderr);
    return said.value_or(default_tool_script_limit);
}

script_stop::script_stop(question asked) {
    now() = {std::move(asked), {}, false};
}

script_stop::~script_stop() {
    now() = {};
}

bool script_stop::stopped() {
    return now().stopped;
}

bool script_stop::look(clock::time_point began) {
    auto& one = now();
    if (!one.asked || one.stopped)
        return one.stopped;
    const auto at = clock::now();
    if (at - began < std::chrono::milliseconds(100) ||
        at - one.last < std::chrono::milliseconds(50))
        return false;
    one.last = at;
    one.stopped = one.asked(at - began);
    return one.stopped;
}

} // namespace starspeed::core
