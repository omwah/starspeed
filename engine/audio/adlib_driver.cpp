#include "audio/adlib_driver.h"

namespace starspeed::audio {

namespace {

/// The ratio of the fast clock to the frame clock, and how many frames the game lets go by for each
/// one it skips (the display is 70 Hz, the game 60).
constexpr int fast_ratio = 4;
constexpr int frames_per_skip = 7;

class synth_port final : public opl_port {
public:
    explicit synth_port(opl_synth& s) : synth_(s) {}
    void write(std::uint8_t reg, std::uint8_t value) override { synth_.write(reg, value); }

private:
    opl_synth& synth_;
};

} // namespace

struct adlib_driver::impl {
    explicit impl(opl_synth& s, std::chrono::nanoseconds period) : synth(s), port(s), period(period) {}
    opl_synth& synth;
    synth_port port;
    std::chrono::nanoseconds period;
    std::unique_ptr<adlib_sequencer> sequencer;
    bool fast = false;
    int until_skip = frames_per_skip;
    int driver_ticks = 0;
    sound_scripts scripts;
    sequencer_layout layout;
    bool music = true, effects = true;

    void obey(int request) {
        if (request > 0)
            fast = true;
        else if (request < 0)
            fast = false;
    }
};

adlib_driver::adlib_driver(std::unique_ptr<impl> i) : i_(std::move(i)) {}
adlib_driver::~adlib_driver() = default;

std::unique_ptr<adlib_driver>
adlib_driver::create(std::span<const std::uint8_t> driver_file, const sequencer_layout& layout,
                     sound_scripts scripts, opl_synth& synth, std::chrono::nanoseconds tick_period,
                     std::string& error) {
    auto i = std::make_unique<impl>(synth, tick_period);
    i->scripts = scripts, i->layout = layout;
    i->sequencer = adlib_sequencer::create(driver_file, layout, std::move(scripts), i->port, error);
    if (!i->sequencer)
        return nullptr;
    i->sequencer->init();
    return std::unique_ptr<adlib_driver>(new adlib_driver(std::move(i)));
}

bool adlib_driver::closing_tune_done() const { return !i_->music || i_->sequencer->closing(); }

void adlib_driver::set_enabled(bool music, bool effects) { i_->music = music, i_->effects = effects; }

void adlib_driver::play(int effect, int argument) {
    const auto kind = kind_of_cue(i_->scripts, i_->layout, effect);
    if ((kind == cue_kind::music && !i_->music) || (kind == cue_kind::effect && !i_->effects))
        return;
    i_->sequencer->play(effect, argument);
}

void adlib_driver::stop() {
    i_->obey(i_->sequencer->stop());
}

void adlib_driver::tick() {
    auto& d = *i_;
    // The frame interrupt comes every tick, but one in seven the game drops, the driver with it.
    const bool skipped = --d.until_skip <= 0;
    if (skipped)
        d.until_skip = frames_per_skip;
    if (d.fast) {
        // Four interrupts to the frame: the frame's own work is on the last of them, and the fast
        // clock moves the random-pitch voices on each.
        for (int k = 0; k < fast_ratio; ++k) {
            d.synth.advance(d.period / fast_ratio);
            if (k == fast_ratio - 1 && !skipped) {
                ++d.driver_ticks;
                d.obey(d.sequencer->tick());
            }
            d.sequencer->fast_tick();
        }
        return;
    }
    d.synth.advance(d.period);
    if (!skipped) {
        ++d.driver_ticks;
        d.obey(d.sequencer->tick());
    }
}

int adlib_driver::driver_ticks() const {
    return i_->driver_ticks;
}

} // namespace starspeed::audio
