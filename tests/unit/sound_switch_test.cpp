#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "audio/sound_switch.h"

using namespace starspeed::audio;

namespace {

/// A driver and synthesiser that write down what happens to them.
struct noted_synth : audio_source {
    std::vector<std::string>& log;
    std::string name;
    std::int16_t value;
    noted_synth(std::vector<std::string>& log, std::string name, std::int16_t value)
        : log(log), name(std::move(name)), value(value) {}
    ~noted_synth() override { log.push_back(name + " synth gone"); }
    void render(std::span<std::int16_t> frames, int) override {
        for (auto& s : frames)
            s = value;
    }
};

struct noted_driver : sound_driver {
    std::vector<std::string>& log;
    std::string name;
    noted_driver(std::vector<std::string>& log, std::string name) : log(log), name(std::move(name)) {}
    ~noted_driver() override { log.push_back(name + " driver gone"); }
    void play(int effect, int) override { log.push_back(name + " play " + std::to_string(effect)); }
    void stop() override { log.push_back(name + " stop"); }
    void set_enabled(bool music, bool effects) override {
        log.push_back(name + " enabled " + std::to_string(music) + std::to_string(effects));
    }
    void tick() override { log.push_back(name + " tick"); }
    bool closing_tune_done() const override { return false; }
};

sound_device device(std::vector<std::string>& log, const std::string& name, std::int16_t value) {
    return {std::make_shared<noted_synth>(log, name, value), std::make_unique<noted_driver>(log, name)};
}

} // namespace

TEST(sound_switch, is_silent_without_a_device) {
    sound_switch s;
    s.play(2);
    s.tick();
    s.stop();
    EXPECT_TRUE(s.closing_tune_done());
    std::vector<std::int16_t> out(8, 7);
    s.render(out, 44100);
    EXPECT_EQ(out, std::vector<std::int16_t>(8, 0));
    EXPECT_FALSE(s.has_device());
}

TEST(sound_switch, passes_to_the_device_in_use_and_lets_the_old_one_go) {
    std::vector<std::string> log;
    sound_switch s;
    s.set_enabled(false, true);
    s.use(device(log, "a", 1));
    s.play(3);
    s.tick();
    EXPECT_FALSE(s.closing_tune_done());
    EXPECT_EQ(log, (std::vector<std::string>{"a enabled 01", "a play 3", "a tick"}));
    log.clear();
    s.use(device(log, "b", 2));
    // The new one is told the player's choice, plays nothing by itself, and the old driver goes before its synthesiser.
    EXPECT_EQ(log, (std::vector<std::string>{"b enabled 01", "a driver gone", "a synth gone"}));
    std::vector<std::int16_t> out(4);
    s.render(out, 44100);
    EXPECT_EQ(out, std::vector<std::int16_t>(4, 2));
}
