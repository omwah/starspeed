// The recorded-input format and the replay of it: reading and writing, what is refused, and
// that a run played again from its recording reaches the same state at every mark.
#include "core/fnv.h"
#include "games/common/replay.h"
#include "games/common/session.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/scroll_bar.h"
#include "games/common/ui/ui.h"
#include "input/recording.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

using namespace starspeed;
using input::input_event;

namespace {

/// A screen that keeps a tally of the space bar's presses and shows it as a bar, and puts up
/// another screen on Return.
class tally final : public games::ui::screen {
public:
    std::string_view name() const override { return deep_ ? "tally_over" : "tally"; }
    explicit tally(bool deep = false) : deep_(deep) {}
    games::ui::screen_action update(games::ui::screen_context& ctx) override {
        if (ctx.input.code_pressed("key:space"))
            ++count_;
        count_ += ctx.input.pointer_dx() / 4;
        if (ctx.input.code_pressed("key:return") && !deep_)
            return games::ui::screen_action::push(std::make_unique<tally>(true));
        if (ctx.input.code_pressed("key:q"))
            return games::ui::screen_action::quit();
        return games::ui::screen_action::none();
    }
    void draw(games::ui::screen_context& ctx) override {
        render::view v;
        ctx.renderer.fill_rect(v, {7, render::color_op::replace}, {0, 0, 4 + count_ * 5, 20});
    }
    int count() const { return count_; }

private:
    bool deep_;
    int count_ = 0;
};

/// The game of the tests: a session over a tally, whose count is the state the screens do not show.
struct rig {
    games::session session{{}, games::ui::default_bindings()};
    tally* first = nullptr;
    rig() {
        auto screen = std::make_unique<tally>();
        first = screen.get();
        session.screens().push(std::move(screen));
    }
    games::headless_run::probe probe() {
        return [this] { return static_cast<std::uint64_t>(first->count()); };
    }
};

input_event key(const char* code, bool down) {
    return {input_event::kind::button, code, down, 0, 0};
}

/// The run of a few presses, a mark after them, and a few more.
input::recording a_walk(int presses) {
    input::recorder r;
    r.set_seed(5);
    for (int i = 0; i < presses; ++i) {
        r.note(static_cast<std::uint64_t>(10 + i * 4), key("key:space", true));
        r.note(static_cast<std::uint64_t>(12 + i * 4), key("key:space", false));
    }
    r.mark(30, "after_presses");
    r.note(31, key("key:return", true));
    r.note(32, key("key:return", false));
    r.mark(40, "deeper");
    return r.finish(50);
}

} // namespace

TEST(recording, is_read_back_as_written) {
    input::recorder r;
    r.set_seed(7);
    r.set_intro(false);
    r.note(3, key("key:return", true));
    r.note(4, key("key:return", false));
    r.note(5, {input_event::kind::button, "key:down", true, 0, 0, true});
    r.note(6, {input_event::kind::pointer, "", false, 160, -3});
    r.note(6, {input_event::kind::stick, "", false, 0, -128});
    r.mark(9, "first-menu.1");
    const auto first = r.finish(12);
    const auto text = input::recording_text(first);
    const auto again = input::parse_recording(text, "x");
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(input::recording_text(*again), text);
    EXPECT_EQ(again->seed, 7u);
    EXPECT_TRUE(again->has_intro);
    EXPECT_FALSE(again->intro);
    EXPECT_EQ(again->end, 12u);
    ASSERT_EQ(again->steps.size(), 6u);
    EXPECT_TRUE(again->steps[2].event.repeat);
    EXPECT_EQ(again->steps[3].event.x, 160);
    EXPECT_EQ(again->steps[3].event.y, -3);
    EXPECT_EQ(again->steps[5].mark, "first-menu.1");
    EXPECT_NE(text.find("5 repeat key:down\n"), std::string::npos);
}

TEST(recording, leaves_out_comments_and_blank_lines) {
    const auto read = input::parse_recording(
        "# a walk\n\nstarspeed-input 1\n\n# the first key\n2 down key:a\n3 up key:a\n", "walk.txt");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->steps.size(), 2u);
    EXPECT_EQ(read->end, 3u);
}

TEST(recording, refuses_what_it_does_not_know_and_names_the_line) {
    const auto refused = [](const std::string& text) {
        const auto r = input::parse_recording("starspeed-input 1\n" + text, "f.txt");
        return r ? std::string() : r.error().message;
    };
    EXPECT_NE(refused("2 jump key:a\n").find("f.txt:2:"), std::string::npos);
    EXPECT_NE(refused("2 down\n").find("f.txt:2:"), std::string::npos);
    EXPECT_NE(refused("2 down A\n").find("input's code"), std::string::npos);
    EXPECT_NE(refused("2 down KEY:A\n").find("input's code"), std::string::npos);
    EXPECT_NE(refused("x down key:a\n").find("tick"), std::string::npos);
    EXPECT_NE(refused("-1 down key:a\n").find("tick"), std::string::npos);
    EXPECT_NE(refused("200000000 down key:a\n").find("limit"), std::string::npos);
    EXPECT_NE(refused("5 down key:a\n4 up key:a\n").find("order"), std::string::npos);
    EXPECT_NE(refused("2 stick 0 200\n").find("from -128 to 127"), std::string::npos);
    EXPECT_NE(refused("2 pointer 99999 0\n").find("position"), std::string::npos);
    EXPECT_NE(refused("2 pointer 1\n").find("two whole numbers"), std::string::npos);
    EXPECT_NE(refused("2 mark bad name\n").find("mark"), std::string::npos);
    EXPECT_NE(refused("2 mark bad/name\n").find("mark"), std::string::npos);
    EXPECT_NE(refused("2 mark " + std::string(65, 'a') + "\n").find("mark"), std::string::npos);
    EXPECT_NE(refused("seed -1\n").find("seed"), std::string::npos);
    EXPECT_NE(refused("seed 99999999999\n").find("seed"), std::string::npos);
    EXPECT_NE(refused("intro 2\n").find("intro"), std::string::npos);
    EXPECT_NE(refused("5 end\n4 down key:a\n").find("`end` line"), std::string::npos);
    // (a step after the end line's tick is refused; one at that tick is given)
    EXPECT_NE(refused("5 end\n6 down key:a\n").find("after the `end` line"), std::string::npos);
    EXPECT_TRUE(input::parse_recording("starspeed-input 1\n5 end\n5 down key:a\n", "t"));
    EXPECT_NE(refused("5 end now\n").find("end"), std::string::npos);
}

TEST(recording, refuses_a_file_that_is_not_one) {
    EXPECT_FALSE(input::parse_recording("", "e.txt"));
    EXPECT_FALSE(input::parse_recording("hello\n", "e.txt"));
    const auto later = input::parse_recording("starspeed-input 2\n", "e.txt");
    ASSERT_FALSE(later);
    EXPECT_EQ(later.error().code, core::errc::unsupported);
    EXPECT_NE(later.error().message.find("e.txt:1:"), std::string::npos);
}

TEST(recording, bounds_the_steps_it_reads) {
    std::string text = "starspeed-input 1\n";
    for (std::size_t i = 0; i <= input::max_recording_steps; ++i)
        text += "1 up key:a\n";
    const auto r = input::parse_recording(text, "big.txt");
    ASSERT_FALSE(r);
    EXPECT_NE(r.error().message.find("too many steps"), std::string::npos);
}

TEST(recorder, refuses_a_mark_that_could_not_be_read_back) {
    input::recorder r;
    EXPECT_FALSE(r.mark(1, "has space"));
    EXPECT_FALSE(r.mark(1, ""));
    EXPECT_TRUE(r.mark(1, "fine_1.2-3"));
    EXPECT_EQ(r.finish(1).steps.size(), 1u);
}

TEST(recording, a_check_is_written_and_read_back) {
    input::recorder r;
    r.check(70, 0x00ff00ff12345678ull);
    const auto text = input::recording_text(r.finish(70));
    EXPECT_NE(text.find("70 check 00ff00ff12345678\n"), std::string::npos) << text;
    const auto read = input::parse_recording(text, "c.txt");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->steps[0].hash, 0x00ff00ff12345678ull);
    for (const char* bad : {"2 check\n", "2 check 12\n", "2 check 00ff00ff1234567g\n"})
        EXPECT_FALSE(input::parse_recording(std::string("starspeed-input 1\n") + bad, "c.txt"))
            << bad;
}

TEST(replay, parts_from_a_recording_whose_check_does_not_come_out) {
    rig live;
    games::headless_run run(live.session, live.probe());
    input::recorder recorder;
    run.record_to(&recorder);
    run.run_ticks(5);
    recorder.check(run.ticks(), games::check_hash(live.session, live.probe()));
    run.feed(key("key:space", true));
    run.run_ticks(2);
    run.feed(key("key:space", false));
    run.run_ticks(3);
    recorder.check(run.ticks(), games::check_hash(live.session, live.probe()));
    auto recording = recorder.finish(run.ticks());
    {
        rig again;
        games::headless_run replay(again.session, again.probe());
        EXPECT_TRUE(replay.play(recording));
        EXPECT_FALSE(replay.diverged_at());
    }
    ++recording.steps.back().hash;
    rig again;
    games::headless_run replay(again.session, again.probe());
    for (std::uint64_t t = 1; t < recording.end; ++t)
        ASSERT_TRUE(replay.play_to(recording, t)) << t;
    EXPECT_FALSE(replay.play_to(recording, recording.end));
    EXPECT_EQ(replay.diverged_at(), recording.end);
}

TEST(replay, a_recorded_walk_played_again_gives_the_same_state_at_every_mark) {
    // The walk is recorded as it is played live: input given as it comes, a mark now and then.
    rig live;
    games::headless_run run(live.session, live.probe());
    input::recorder recorder;
    run.record_to(&recorder);
    run.run_ticks(10);
    for (int i = 0; i < 3; ++i) {
        run.feed(key("key:space", true));
        run.run_ticks(2);
        run.feed(key("key:space", false));
        run.run_ticks(2);
    }
    ASSERT_TRUE(run.mark("after_presses"));
    run.feed(key("key:return", true));
    run.tick();
    run.feed(key("key:return", false));
    run.run_ticks(5);
    run.mark("deeper");
    const auto recording = recorder.finish(run.ticks());
    ASSERT_EQ(run.marks().size(), 2u);
    EXPECT_EQ(run.screen_name(), "tally_over");

    // (It goes through its text, as a file would.)
    const auto read = input::parse_recording(input::recording_text(recording), "walk");
    ASSERT_TRUE(read) << read.error().message;

    rig replayed;
    games::headless_run again(replayed.session, replayed.probe());
    ASSERT_TRUE(again.play(*read));
    EXPECT_EQ(again.ticks(), run.ticks());
    EXPECT_EQ(again.marks(), run.marks());
    EXPECT_EQ(games::marks_text(again.marks()), games::marks_text(run.marks()));
    EXPECT_EQ(again.state_hash(), run.state_hash());
    EXPECT_EQ(again.picture_hash(), run.picture_hash());
    EXPECT_EQ(replayed.first->count(), 3);
}

TEST(replay, the_mouses_wheel_is_recorded_and_played_again) {
    // (A tally that counts the notches down, as a list scrolls by them.)
    const auto rolled = [](games::session& session, int& notches) {
        class wheel_tally final : public games::ui::screen {
        public:
            explicit wheel_tally(int& notches) : notches_(notches) {}
            std::string_view name() const override { return "wheel_tally"; }
            games::ui::screen_action update(games::ui::screen_context& ctx) override {
                notches_ += games::ui::list_notches(ctx.input);
                return games::ui::screen_action::none();
            }
            void draw(games::ui::screen_context& ctx) override {
                ctx.renderer.fill_rect({}, {7, render::color_op::replace},
                                       {0, 0, 4 + notches_, 20});
            }

        private:
            int& notches_;
        };
        session.screens().push(std::make_unique<wheel_tally>(notches));
    };
    int live = 0, again = 0;
    games::session first{{}, games::ui::default_bindings()};
    rolled(first, live);
    games::headless_run run(first, [&live] { return static_cast<std::uint64_t>(live); });
    input::recorder recorder;
    run.record_to(&recorder);
    run.run_ticks(3);
    for (const char* code : {"mouse:wheel_down", "mouse:wheel_down", "mouse:wheel_down",
                             "mouse:wheel_up", "mouse:wheel_down"}) {
        run.feed(key(code, true));
        run.feed(key(code, false));
        run.run_ticks(2);
    }
    EXPECT_EQ(live, 3);
    // Three notches before one tick are three, live and played again.
    for (int i = 0; i < 3; ++i)
        run.feed(key("mouse:wheel_down", true)), run.feed(key("mouse:wheel_down", false));
    run.run_ticks(2);
    EXPECT_EQ(live, 6);
    const auto read =
        input::parse_recording(input::recording_text(recorder.finish(run.ticks())), "wheel");
    ASSERT_TRUE(read) << read.error().message;
    games::session second{{}, games::ui::default_bindings()};
    rolled(second, again);
    games::headless_run played(second, [&again] { return static_cast<std::uint64_t>(again); });
    ASSERT_TRUE(played.play(*read));
    EXPECT_EQ(again, 6);
    EXPECT_EQ(played.state_hash(), run.state_hash());
    EXPECT_EQ(played.picture_hash(), run.picture_hash());
}

TEST(replay, a_changed_input_gives_another_hash) {
    rig a, b;
    games::headless_run one(a.session, a.probe()), other(b.session, b.probe());
    ASSERT_TRUE(one.play(a_walk(3)));
    ASSERT_TRUE(other.play(a_walk(4)));
    ASSERT_EQ(one.marks().size(), 2u);
    ASSERT_EQ(other.marks().size(), 2u);
    EXPECT_NE(one.marks()[0].hash, other.marks()[0].hash) << "the extra press is in the state";
    EXPECT_NE(one.marks()[1].hash, other.marks()[1].hash);
}

TEST(replay, a_changed_input_gives_another_picture) {
    const auto presses = [](int n) {
        input::recorder r;
        for (int i = 0; i < n; ++i) {
            r.note(static_cast<std::uint64_t>(2 * i), key("key:space", true));
            r.note(static_cast<std::uint64_t>(2 * i + 1), key("key:space", false));
        }
        return r.finish(10);
    };
    rig a, b, c;
    games::headless_run one(a.session, a.probe()), other(b.session, b.probe()),
        same(c.session, c.probe());
    ASSERT_TRUE(one.play(presses(2)));
    ASSERT_TRUE(other.play(presses(3)));
    ASSERT_TRUE(same.play(presses(2)));
    EXPECT_NE(one.picture_hash(), other.picture_hash());
    EXPECT_EQ(one.picture_hash(), same.picture_hash());
}

TEST(replay, a_key_a_tick_later_gives_another_hash) {
    // The same press, a tick before a mark and a tick after it.
    const auto pressed_at = [](std::uint64_t tick) {
        input::recorder r;
        if (tick > 10)
            r.mark(10, "m");
        r.note(tick, key("key:space", true));
        r.note(tick + 1, key("key:space", false));
        if (tick < 10)
            r.mark(10, "m");
        return r.finish(14);
    };
    rig a, b;
    games::headless_run one(a.session, a.probe()), other(b.session, b.probe());
    ASSERT_TRUE(one.play(pressed_at(8)));
    ASSERT_TRUE(other.play(pressed_at(11)));
    EXPECT_NE(one.marks()[0].hash, other.marks()[0].hash);
    EXPECT_EQ(a.first->count(), b.first->count()) << "(both were pressed once by the end)";
}

TEST(replay, marks_a_run_the_same_each_time) {
    rig a, b;
    games::headless_run one(a.session, a.probe()), other(b.session, b.probe());
    ASSERT_TRUE(one.play(a_walk(2)));
    ASSERT_TRUE(other.play(a_walk(2)));
    EXPECT_EQ(one.marks(), other.marks());
    EXPECT_EQ(one.marks()[0].name, "after_presses");
    EXPECT_EQ(one.marks()[0].tick, 30u);
    EXPECT_EQ(one.marks()[1].tick, 40u);
}

TEST(replay, takes_the_picture_at_each_mark_when_asked_to) {
    rig a, b, c;
    games::headless_run plain(a.session, a.probe()), pictured(b.session, b.probe()),
        again(c.session, c.probe());
    pictured.hash_pictures(true);
    again.hash_pictures(true);
    ASSERT_TRUE(plain.play(a_walk(3)));
    ASSERT_TRUE(pictured.play(a_walk(3)));
    ASSERT_TRUE(again.play(a_walk(3)));
    EXPECT_TRUE(plain.picture_marks().empty()) << "not unless asked";
    ASSERT_EQ(pictured.picture_marks().size(), pictured.marks().size());
    ASSERT_EQ(pictured.marks().size(), 2u);
    EXPECT_EQ(pictured.marks(), plain.marks()) << "taking the pictures changes nothing else";
    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_EQ(pictured.picture_marks()[i].name, pictured.marks()[i].name);
        EXPECT_EQ(pictured.picture_marks()[i].tick, pictured.marks()[i].tick);
    }
    EXPECT_EQ(pictured.picture_marks(), again.picture_marks());
    EXPECT_EQ(games::marks_text(pictured.picture_marks()).substr(0, 14), "after_presses ");
}

TEST(replay, hashes_the_screens_without_a_probe) {
    rig a;
    games::headless_run bare(a.session);
    const auto before = bare.state_hash();
    bare.feed(key("key:return", true));
    bare.tick();
    EXPECT_NE(bare.state_hash(), before) << "a screen came up";
    EXPECT_EQ(bare.screen_name(), "tally_over");
}

TEST(replay, a_game_that_ends_stops_the_replay) {
    input::recorder r;
    r.note(2, key("key:q", true));
    rig a;
    games::headless_run run(a.session, a.probe());
    EXPECT_FALSE(run.play(r.finish(20)));
    EXPECT_EQ(run.ticks(), 3u);
}

TEST(replay, can_be_stopped_by_the_caller) {
    rig a;
    games::headless_run run(a.session);
    bool trouble = false;
    run.stop_when([&] { return trouble; });
    EXPECT_TRUE(run.run_ticks(3));
    trouble = true;
    EXPECT_FALSE(run.run_ticks(10));
    EXPECT_TRUE(run.stopped());
    EXPECT_EQ(run.ticks(), 4u);
}

TEST(replay, steps_at_the_end_are_given_but_not_ticked) {
    input::recorder r;
    r.mark(5, "last");
    rig a;
    games::headless_run run(a.session);
    ASSERT_TRUE(run.play(r.finish(5)));
    EXPECT_EQ(run.ticks(), 5u);
    ASSERT_EQ(run.marks().size(), 1u);
    EXPECT_EQ(run.marks()[0].tick, 5u);
}

TEST(fnv, differs_with_the_order_of_what_is_added_and_prints_sixteen_digits) {
    core::fnv1a ab, ba;
    ab.add("a");
    ab.add("b");
    ba.add("b");
    ba.add("a");
    EXPECT_NE(ab.value(), ba.value());
    core::fnv1a joined;
    joined.add("ab");
    EXPECT_NE(ab.value(), joined.value());
    EXPECT_EQ(core::hash_text(0xabc), "0000000000000abc");
    EXPECT_EQ(core::hash_text(0xcbf29ce484222325ull), "cbf29ce484222325");
}

TEST(recording, says_when_the_menus_new_pages_were_on) {
    const auto plain = starspeed::input::parse_recording("starspeed-input 1\n", "old");
    ASSERT_TRUE(plain);
    EXPECT_FALSE(plain->new_menus) << "a recording that does not name them plays on the old pages";
    EXPECT_EQ(starspeed::input::recording_text(*plain).find("menus"), std::string::npos);
    const auto asked = starspeed::input::parse_recording("starspeed-input 1\nmenus 1\n", "new");
    ASSERT_TRUE(asked);
    EXPECT_TRUE(asked->new_menus);
    EXPECT_NE(starspeed::input::recording_text(*asked).find("menus 1\n"), std::string::npos);
    EXPECT_FALSE(starspeed::input::parse_recording("starspeed-input 1\nmenus 2\n", "bad"));
}

TEST(recording, it_says_when_the_star_map_did_not_turn_by_itself) {
    using starspeed::input::parse_recording;
    const auto plain = parse_recording("starspeed-input 1\n", "plain");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_TRUE(plain->map_turns);
    EXPECT_EQ(starspeed::input::recording_text(*plain).find("map_turns"), std::string::npos);
    const auto still = parse_recording("starspeed-input 1\nmap_turns 0\n", "still");
    ASSERT_TRUE(still) << still.error().message;
    EXPECT_FALSE(still->map_turns);
    EXPECT_NE(starspeed::input::recording_text(*still).find("map_turns 0\n"), std::string::npos);
    EXPECT_FALSE(parse_recording("starspeed-input 1\nmap_turns no\n", "bad"));
}

TEST(recording, a_held_key_repeats_as_a_keyboards_does_where_the_file_asks) {
    using starspeed::input::parse_recording;
    const std::string steps = "2 down key:down\n9 down key:left_shift\n14 up key:down\n"
                              "20 down key:a\n26 down key:b\n31 up key:a\n34 end\n";
    const auto repeats = [](const starspeed::input::recording& r) {
        std::string out;
        for (const auto& s : r.steps)
            if (s.event.repeat)
                out += std::to_string(s.tick) + s.event.code.substr(3) + " ";
        return out;
    };
    const auto plain = parse_recording("starspeed-input 1\n" + steps, "plain");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_EQ(repeats(*plain), "") << "an older recording replays as it did";
    const auto held = parse_recording("starspeed-input 1\nkey_repeat 5 3\n" + steps, "held");
    ASSERT_TRUE(held) << held.error().message;
    // (None at 14, 26 or 34: the key goes up, another goes down, the run is over.)
    EXPECT_EQ(repeats(*held), "7:down 10:down 13:down 25:a 31:b ");
    // (Written out again it has its repeats as steps, and is the same run.)
    const auto again = parse_recording(starspeed::input::recording_text(*held), "again");
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(repeats(*again), repeats(*held));
    EXPECT_FALSE(parse_recording("starspeed-input 1\nkey_repeat 5\n", "one"));
    EXPECT_FALSE(parse_recording("starspeed-input 1\nkey_repeat 5 0\n", "zero"));
    // (A key held for the longest run there is does not fill the memory.)
    EXPECT_FALSE(parse_recording("starspeed-input 1\nkey_repeat 1 1\n0 down key:a\n100000000 end\n",
                                 "long"));
}
