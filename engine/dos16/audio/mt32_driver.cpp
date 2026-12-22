#include "dos16/audio/mt32_driver.h"

namespace starspeed::audio {

namespace {
/// A sound effect of this driver takes up to four voices; its tunes without a beat take more.
constexpr int tune_voices = 5;
} // namespace

struct mt32_driver::impl {
    impl(midi_sink& s, std::chrono::nanoseconds period) : synth(s), period(period) {}
    midi_sink& synth;
    std::chrono::nanoseconds period;
    std::unique_ptr<mt32_sequencer> sequencer;
    sound_scripts scripts;
    mt32_layout layout;
    int until_skip = frames_per_skip;
    bool music = true, effects = true;
};

mt32_driver::mt32_driver(std::unique_ptr<impl> i) : i_(std::move(i)) {}
mt32_driver::~mt32_driver() = default;

std::unique_ptr<mt32_driver> mt32_driver::create(std::span<const std::uint8_t> driver_file,
                                                 const mt32_layout& layout, sound_scripts scripts,
                                                 midi_sink& synth, std::chrono::nanoseconds tick_period,
                                                 std::string& error) {
    auto i = std::make_unique<impl>(synth, tick_period);
    i->scripts = scripts, i->layout = layout;
    i->sequencer = mt32_sequencer::create(driver_file, layout, std::move(scripts), synth, error);
    if (!i->sequencer)
        return nullptr;
    i->sequencer->init();
    return std::unique_ptr<mt32_driver>(new mt32_driver(std::move(i)));
}

cue_kind mt32_driver::kind(const sound_scripts& scripts, const mt32_layout& layout, int effect) {
    return kind_of_cue(scripts, layout.silence, effect, tune_voices);
}

void mt32_driver::set_enabled(bool music, bool effects) { i_->music = music, i_->effects = effects; }

void mt32_driver::play(int effect, int argument) {
    const auto kind = mt32_driver::kind(i_->scripts, i_->layout, effect);
    if ((kind == cue_kind::music && !i_->music) || (kind == cue_kind::effect && !i_->effects))
        return;
    i_->sequencer->play(effect, argument);
}

void mt32_driver::stop() { i_->sequencer->stop(); }

void mt32_driver::tick() {
    auto& d = *i_;
    d.synth.advance(d.period);
    // The frame interrupt comes every tick, but one in seven the game drops, the driver with it.
    if (--d.until_skip <= 0)
        d.until_skip = frames_per_skip;
    else
        d.sequencer->tick();
}

int mt32_driver::effects() const { return i_->layout.effects; }

int mt32_driver::driver_ticks() const { return i_->sequencer->ticks(); }

} // namespace starspeed::audio
