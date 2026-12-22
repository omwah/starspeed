#include "dos16/audio/opl_synth.h"

#include "ymfm_opl.h"

#include <algorithm>

namespace starspeed::audio {

struct opl_synth::chip {
    ymfm::ymfm_interface intf;
    ymfm::ym3812 fm{intf};
};

opl_synth::opl_synth() : chip_(std::make_unique<chip>()) {
    chip_->fm.reset();
}
opl_synth::~opl_synth() = default;

std::uint32_t opl_synth::native_rate() const {
    return chip_->fm.sample_rate(clock_hz);
}

void opl_synth::reset() {
    std::lock_guard lock(mutex_);
    chip_->fm.reset();
    buffer_.clear();
    read_pos_ = 0;
    phase_ = 0;
    carry_ns_samples_ = 0;
}

void opl_synth::write(std::uint8_t reg, std::uint8_t value) {
    std::lock_guard lock(mutex_);
    chip_->fm.write_address(reg);
    chip_->fm.write_data(value);
}

namespace {

std::int16_t clip(std::int32_t s) {
    return static_cast<std::int16_t>(std::clamp(s, -32768, 32767));
}

} // namespace

void opl_synth::generate(std::span<std::int16_t> out) {
    std::lock_guard lock(mutex_);
    ymfm::ym3812::output_data data;
    for (auto& s : out) {
        chip_->fm.generate(&data, 1);
        s = clip(data.data[0]);
    }
}

void opl_synth::advance(std::chrono::nanoseconds elapsed, std::chrono::milliseconds max_buffered) {
    std::lock_guard lock(mutex_);
    // Native samples = elapsed * clock / (divider * 1e9), tracked as an exact remainder.
    constexpr std::int64_t ns_per_second = 1'000'000'000;
    carry_ns_samples_ += elapsed.count() * clock_hz;
    const std::int64_t unit = static_cast<std::int64_t>(clock_divider) * ns_per_second;
    const std::int64_t samples = carry_ns_samples_ / unit;
    carry_ns_samples_ -= samples * unit;
    if (samples <= 0)
        return;

    // Drop what has been consumed so the buffer does not grow without bound.
    if (read_pos_ > 0) {
        buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(read_pos_));
        read_pos_ = 0;
    }
    const std::size_t limit = static_cast<std::size_t>(native_rate()) *
                              static_cast<std::size_t>(max_buffered.count()) / 1000;
    ymfm::ym3812::output_data data;
    for (std::int64_t i = 0; i < samples; ++i) {
        // The chip keeps running (so envelopes stay in time) even when output is dropped.
        chip_->fm.generate(&data, 1);
        if (buffer_.size() < limit)
            buffer_.push_back(clip(data.data[0]));
    }
}

std::size_t opl_synth::buffered() const {
    std::lock_guard lock(mutex_);
    return buffer_.size() - read_pos_;
}

void opl_synth::render(std::span<std::int16_t> frames, int sample_rate) {
    std::lock_guard lock(mutex_);
    const double step = static_cast<double>(native_rate()) / static_cast<double>(sample_rate);
    for (std::size_t i = 0; i + 1 < frames.size(); i += 2) {
        std::int16_t value = 0;
        if (read_pos_ + 1 < buffer_.size()) {
            const double a = buffer_[read_pos_], b = buffer_[read_pos_ + 1];
            value = static_cast<std::int16_t>(a + (b - a) * phase_);
            phase_ += step;
            const auto whole = static_cast<std::size_t>(phase_);
            read_pos_ += whole;
            phase_ -= static_cast<double>(whole);
        }
        frames[i] = frames[i + 1] = value; // the AdLib is mono
    }
}

} // namespace starspeed::audio
