#pragma once

#include <cstdint>

namespace starspeed::core {

/// Source of the game's random numbers.
///
/// This is an overridable service: mods can substitute or decorate it. All
/// game rules draw randomness through this interface so that runs are
/// reproducible from a seed.
class rng {
public:
    virtual ~rng() = default;

    virtual void seed(std::uint32_t s) = 0;

    /// A uniformly distributed value in [0, 32767].
    virtual std::uint16_t next15() = 0;

    /// A value in [0, n) for n > 0: the original's `(next15 * n) >> 15`.
    /// Not exactly uniform for n that do not divide 32768, which is part of
    /// matching the original's results.
    virtual std::uint16_t below(std::int16_t n);
};

/// The generator the original used: the Microsoft C runtime's `rand()`.
/// A 32-bit linear congruential generator (state * 214013 + 2531011) whose
/// output is bits 16..30 of the state.
class msc_lcg final : public rng {
public:
    explicit msc_lcg(std::uint32_t s = 1) noexcept : state_(s) {}
    void seed(std::uint32_t s) override { state_ = s; }
    std::uint16_t next15() override;

private:
    std::uint32_t state_;
};

}  // namespace starspeed::core
