// The mouth of one who speaks a line: when it moves and when it is shut.
#include "games/common/animation/speech.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <string>

using namespace starspeed::games::animation;

namespace {

spoken_line line_of(const std::string& text, int a_second = said_a_second) {
    spoken_line out;
    out.sounds = std::make_shared<const std::vector<mouth_sound>>(sounds_of(text));
    out.begun = 100;
    out.a_second = a_second;
    return out;
}

double most(const mouth_shape& m) {
    return std::max({m.open, m.wide, m.round});
}

/// The widest the mouth is at any tick from `from` up to `to`.
double widest(const spoken_line& line, std::int64_t from, std::int64_t to) {
    double out = 0;
    for (auto t = from; t <= to; ++t)
        out = std::max(out, most(mouth_at(line, static_cast<double>(t))));
    return out;
}

} // namespace

TEST(speech, a_mouth_moves_while_its_line_is_said_and_is_shut_before_and_after) {
    const std::string text = "Good morning, all of you.";
    const auto line = line_of(text);
    const auto lasts = ticks_to_say(letters_in(text), line.a_second, line.ticks_per_second);
    EXPECT_TRUE(mouth_at(line, 99).shut());
    EXPECT_TRUE(mouth_at(line, 100).shut());
    EXPECT_GT(widest(line, 101, 100 + lasts / 2), 0.5);
    EXPECT_GT(widest(line, 100 + lasts / 2, 100 + lasts), 0.5);
    EXPECT_TRUE(mouth_at(line, static_cast<double>(100 + lasts)).shut());
    // It goes smoothly: no jump from a tick to the next.
    for (auto t = 99; t <= 101 + lasts; ++t) {
        const auto a = mouth_at(line, t), b = mouth_at(line, t + 1);
        EXPECT_LT(std::abs(a.open - b.open) + std::abs(a.wide - b.wide) +
                      std::abs(a.round - b.round),
                  0.7)
            << t;
    }
}

TEST(speech, the_mouth_goes_by_the_letters_in_any_alphabet) {
    EXPECT_GT(mouth_at(line_of("aaaaaaaa"), 100 + 12).open, 0.1);
    EXPECT_EQ(widest(line_of("......, ... !"), 100, 200), 0) << "signs alone say nothing";
    EXPECT_EQ(letters_in("\xd0\x9f\xd1\x80\xd0\xb8"), 3);
    EXPECT_GT(widest(line_of("\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82"), 100, 200), 0.2);
    EXPECT_EQ(widest(line_of(""), 0, 200), 0);
    EXPECT_EQ(widest(spoken_line{}, 0, 200), 0);
    // Bytes that are no letters, and one cut short at the end, are read without harm.
    EXPECT_LE(sounds_of("\x80\xff\xfe\xe2\x82").size(), 5u);
}

TEST(speech, a_line_broken_off_shuts_the_mouth_in_a_moment) {
    auto line = line_of("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    std::int64_t open = 100;
    while (most(mouth_at(line, static_cast<double>(open))) < 0.5)
        ++open;
    line.ended = open;
    EXPECT_GT(most(mouth_at(line, static_cast<double>(open) + 1)), 0);
    EXPECT_TRUE(mouth_at(line, static_cast<double>(open) + 6).shut());
}
