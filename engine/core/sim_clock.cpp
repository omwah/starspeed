#include "core/sim_clock.h"

#include <stdexcept>

namespace starspeed::core {

namespace {

constexpr std::int64_t ns_per_second = 1'000'000'000;

/// Rounds num/den to the nearest integer (halves away from zero), den > 0.
constexpr std::int64_t round_div(std::int64_t num, std::int64_t den) noexcept {
    const std::int64_t half = den / 2;
    return num >= 0 ? (num + half) / den : -((-num + half) / den);
}

}  // namespace

sim_clock::sim_clock(std::int64_t rate_hz) : rate_hz_(rate_hz) {
    if (rate_hz <= 0) {
        throw std::invalid_argument("sim_clock: rate must be positive");
    }
}

std::chrono::nanoseconds sim_clock::tick_length() const noexcept {
    return std::chrono::nanoseconds{round_div(ns_per_second, rate_hz_)};
}

std::int64_t sim_clock::scale(std::int64_t num, std::int64_t den) noexcept {
    const std::int64_t ticks = round_div(num, den);
    return (ticks == 0 && num != 0) ? (num > 0 ? 1 : -1) : ticks;
}

}  // namespace starspeed::core
