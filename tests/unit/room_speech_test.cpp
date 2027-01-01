// Speech in rooms: words said over the objects that say them (timed by their letters, the object
// playing its talk tag meanwhile, the speech-skip key), the choice strip at the bottom of the room,
// and a talk shown in the room: its words over the object that speaks for it and its offers in the
// strip, or on the talk's own page where the player asked for talks as menus. The director alone,
// then small-trade's lamp wheel and a copy of it whose rules' plate opens Pell's talk, through
// their real screens.
#include "games/common/campaign/campaign.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/ui.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/supply/sprite_json.h"
#include "input/recording.h"
#include "render/indexed_renderer.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace fs = std::filesystem;

const fs::path source = STARSPEED_SOURCE_DIR;
const fs::path example = source / "packs/examples/small-trade";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// A sprite of three frames, 4 x 4, its origin at (2, 3) and its point `head` at (1, 0): `idle`
/// (frame 0, for ever), `talk` (frames 1 and 2, 2 ticks each, for ever) and `wave` (frame 2, once).
std::shared_ptr<const animation::sprite_sheet> speaker_sheet() {
    auto read = supply::read_sprite(
        R"({"format": 1, "sheet": "s.png", "frames": [
            {"cut": [0, 0, 4, 4], "origin": [2, 3], "ticks": 1},
            {"cut": [4, 0, 4, 4], "origin": [2, 3], "ticks": 2},
            {"cut": [8, 0, 4, 4], "origin": [2, 3], "ticks": 2}],
          "tags": {"idle": {"from": 0, "to": 0}, "talk": {"from": 1, "to": 2},
                   "wave": {"from": 2, "to": 2, "repeat": 1}},
          "points": {"head": {"at": [1, 0]}}})",
        "sprites/pell.json",
        [](const std::string&) -> core::result<content::image> {
            content::image i;
            i.width = 12, i.height = 4;
            i.pixels.assign(48, 7);
            i.pal.emplace();
            return i;
        },
        {});
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return std::make_shared<const animation::sprite_sheet>(std::move(*read));
}

std::unique_ptr<room::director> director_with_speaker() {
    room::room_setup s;
    s.space = {64, 48};
    s.sprite = [sheet = speaker_sheet()](const std::string& name)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> {
        if (name == "pell")
            return sheet;
        return core::fail(core::errc::not_found, "no sprite " + name);
    };
    auto d = std::make_unique<room::director>(std::move(s));
    auto pell =
        room::read_object(nlohmann::json::parse(
                              R"({"id": "pell", "name": "Pell", "sprite": "pell", "at": [20, 30],
                "states": {"idle": {"tag": "idle"}, "busy": {"tag": "wave"}}})"),
                          "test", "the object");
    EXPECT_TRUE(pell);
    EXPECT_TRUE(d->add(*pell));
    return d;
}

std::string tag_of(const room::director& d, int object) {
    return std::string(d.at(object).figure->tag());
}

} // namespace

// ---- where the menu of a choice stands ----------------------------------------------------------

namespace {

/// A script that does nothing: the test puts up the words and the choice.
class still_script final : public room::room_script {
public:
    room::room_options said{};
    const std::string& name() const override { return name_; }
    const room::room_options& options() const override { return said; }
    state begin(room::director&) override { return state::running; }
    state run(room::director&) override { return state::running; }
    state click(room::director&, int, bool&) override { return state::running; }
    state frame_events(room::director&, const std::vector<std::pair<int, std::string>>&) override {
        return state::running;
    }
    state traded(room::director&, int, std::string_view, int) override { return state::running; }
    state skip(room::director&) override { return state::running; }
    bool blocking() const override { return true; }
    void left(room::director&) override {}
    void drop() override {}

private:
    std::string name_ = "still";
};

/// A font whose letters are `w` wide and `h` high.
content::font letters(int w, int h) {
    content::font font;
    font.first_char = 32, font.glyph_count = 95;
    font.height = h, font.fixed_width = w;
    font.glyphs.assign(
        95, std::vector<std::uint8_t>(static_cast<std::size_t>(h * ((w + 7) / 8)), 0xC0));
    return font;
}

/// A room `w` by `h` in which the thing at `who` asks something, three answers up; its words are
/// drawn `scale` times as large as the screen's font, whose letters are `size` times the usual.
struct asking_room {
    content::font font;
    input::bindings keys = ui::default_bindings();
    input::input_state in{keys};
    render::indexed_renderer r;
    ui::theme colours;
    ui::screen_context ctx{r, in, font, colours, 9};
    std::shared_ptr<still_script> script = std::make_shared<still_script>();
    std::unique_ptr<room::screen> shown;
    asking_room(int w, int h, const std::string& who, std::string strip_font = {},
                std::string hint = {}, bool menu_first = false, room::words_scale scale = {},
                int size = 1)
        : font(letters(size * (h / 60), size * (h / 45))), r({w, h}) {
        ui::install_ui_palette(r);
        script->said.leave_hint = std::move(hint);
        room::room_setup s;
        s.space = {w, h};
        auto d = std::make_unique<room::director>(std::move(s));
        auto made = room::read_object(
            nlohmann::json::parse(R"({"id": "who", "name": "Who", "area": {"box": )" + who + "}}"),
            "test", "the object");
        EXPECT_TRUE(made) << (made ? "" : made.error().message);
        EXPECT_TRUE(d->add(*made));
        room::choice_up up;
        up.answers = {"ANSWER", "TWO", "THREE"}, up.numbers = {1, 2, 3}, up.fallback = 1;
        up.look.kind = ui::box_kind::answers;
        up.look.font = std::move(strip_font);
        room::line said;
        said.object = 0;
        said.text = "WHICH OF THESE WILL IT BE?";
        EXPECT_TRUE(d->put_choice(up, said));
        room::screen::assets a;
        a.room = std::move(d);
        a.script = script;
        a.words = scale;
        a.font = [h](std::string_view) {
            return std::make_shared<const content::font>(letters(h / 20, h / 15));
        };
        shown = std::make_unique<room::screen>(std::move(a));
        ctx.layout = shown->layout();
        r.begin_frame(ctx.layout);
        if (menu_first) // (as at the choice's first tick, before anything is drawn)
            shown->strip_drawn(ctx);
        shown->draw(ctx);
    }
    render::rect menu() const { return shown->strip_drawn(ctx)->area; }
};

} // namespace

TEST(room_speech, the_menu_of_a_choice_stands_clear_of_the_face_of_who_asks) {
    for (const int k : {1, 2, 3}) { // (640 by 360, 1280 by 720, 1920 by 1080)
        const int w = 640 * k, h = 360 * k;
        SCOPED_TRACE(w);
        const auto box = [&](int x, int y, int bw, int bh) {
            return "[" + std::to_string(x * k) + ", " + std::to_string(y * k) + ", " +
                   std::to_string(bw * k) + ", " + std::to_string(bh * k) + "]";
        };
        const auto clear = [&](const render::rect& m, int x, int bw) {
            return m.x + m.w <= x * k || m.x >= (x + bw) * k;
        };
        const auto inside = [&](const render::rect& m) {
            return m.x >= 0 && m.y >= h / 2 && m.x + m.w <= w && m.y + m.h <= h;
        };
        // Up the room: in the middle, and as wide as its answers, not as the room.
        const auto middle = asking_room(w, h, box(290, 60, 60, 120)).menu();
        EXPECT_TRUE(inside(middle));
        EXPECT_NEAR(middle.x + middle.w / 2, w / 2, 1);
        EXPECT_LT(middle.w, w / 3);
        // In the middle of the foot of the room: at the left.
        const auto left = asking_room(w, h, box(290, 290, 60, 70)).menu();
        EXPECT_TRUE(inside(left));
        EXPECT_LT(left.x, w / 20);
        EXPECT_TRUE(clear(left, 290, 60));
        // From the left to the middle: at the right.
        const auto right = asking_room(w, h, box(50, 290, 300, 70)).menu();
        EXPECT_TRUE(inside(right));
        EXPECT_GT(right.x + right.w, w - w / 20);
        EXPECT_TRUE(clear(right, 50, 300));
    }
}

TEST(room_speech, the_words_keep_their_own_font_where_the_menu_of_a_choice_has_another) {
    const std::string who = "[580, 200, 120, 240]";
    asking_room plain(1280, 720, who), other(1280, 720, who, "big");
    const auto words = [](const asking_room& a) {
        return a.shown->speech_look(a.r, a.font, a.colours, a.shown->room().lines().front()).area;
    };
    EXPECT_EQ(words(plain).w, words(other).w);
    EXPECT_EQ(words(plain).h, words(other).h);
    EXPECT_GT(other.menu().h, plain.menu().h);
    // The menu settled before the words are first drawn measures them so too.
    asking_room first(1280, 720, who, "big", {}, true);
    EXPECT_EQ(words(first).w, words(plain).w);
    EXPECT_EQ(words(first).h, words(plain).h);
}

TEST(room_speech, the_menu_of_a_choice_is_as_large_as_the_rooms_words) {
    // Words drawn at twice the font's size are laid out as those of a font twice as large.
    const std::string who = "[580, 200, 120, 240]";
    for (const bool menu_first : {false, true}) {
        SCOPED_TRACE(menu_first);
        asking_room small(1280, 720, who, {}, {}, menu_first);
        asking_room full(1280, 720, who, {}, {}, menu_first, {2, 1});
        asking_room like(1280, 720, who, {}, {}, menu_first, {}, 2);
        const auto same = [](const render::rect& a, const render::rect& b) {
            EXPECT_EQ(a.x, b.x);
            EXPECT_EQ(a.y, b.y);
            EXPECT_EQ(a.w, b.w);
            EXPECT_EQ(a.h, b.h);
        };
        same(full.menu(), like.menu());
        EXPECT_GT(full.menu().w, small.menu().w * 3 / 2);
        EXPECT_GT(full.menu().h, small.menu().h * 3 / 2);
        const auto said = [](const asking_room& a) {
            return a.shown->speech_look(a.r, a.font, a.colours, a.shown->room().lines().front())
                .area;
        };
        EXPECT_EQ(said(full).w, said(like).w) << "the words measured for the menu's place";
        EXPECT_EQ(said(full).h, said(like).h);
        // And its letters are drawn so: rows of the second answer's words, a button not chosen.
        const auto drawn = [](asking_room& a) {
            const int words = ui::theme_in({}, a.r.palette()).find("button_text")->second;
            const auto band = a.shown->strip_drawn(a.ctx)->band(1);
            int rows = 0;
            for (int y = band.y + 1; y < band.y + band.h - 1; ++y) {
                bool lit = false;
                for (int x = band.x + 1; x < band.x + band.w - 1; ++x)
                    lit = lit || a.r.get_pixel({}, x, y) == words;
                rows += lit;
            }
            return rows;
        };
        EXPECT_GT(drawn(small), 0);
        EXPECT_EQ(drawn(full), 2 * drawn(small));
    }
}

TEST(room_speech, the_menu_of_a_choice_stands_over_the_small_line_at_the_foot_whatever_its_font) {
    const std::string who = "[580, 60, 120, 240]";
    for (const char* font : {"", "big"}) {
        asking_room a(1280, 720, who, font, "Leave");
        const int high = std::max(a.ctx.line_height, a.font.rows_in_units());
        const int line = 720 - high - high / 2;
        const auto menu = a.menu();
        EXPECT_LT(menu.y + menu.h, line) << font;
        EXPECT_GT(menu.y + menu.h, line - 60) << font;
    }
}

// ---- the director -------------------------------------------------------------------------------

TEST(room_speech, words_are_said_for_seventy_ticks_and_four_a_letter_at_the_most_1400) {
    EXPECT_EQ(room::speaking_ticks(0), 70);
    EXPECT_EQ(room::speaking_ticks(-3), 70);
    EXPECT_EQ(room::speaking_ticks(10), 110);
    EXPECT_EQ(room::speaking_ticks(332), 1398);
    EXPECT_EQ(room::speaking_ticks(1000000), 1400);
}

TEST(room_speech, an_object_talks_while_its_words_are_said_then_plays_its_state_again) {
    auto d = director_with_speaker();
    const int pell = d->find("pell");
    // (Its words stand over its sprite's head: the point (1, 0) of its frame, from its origin.)
    EXPECT_EQ(d->speaker_place(pell), (std::pair{19, 27}));
    room::line said;
    said.object = pell;
    said.text = "Ten a pull.";
    said.tag = "talk";
    said.until = d->tick() + 20;
    said.talk_until = d->tick() + 6;
    said.waited = true;
    const auto id = d->say(said);
    ASSERT_TRUE(id);
    EXPECT_EQ(tag_of(*d, pell), "talk");
    EXPECT_TRUE(d->line_up(*id));
    for (int t = 0; t < 6; ++t)
        d->step();
    EXPECT_EQ(tag_of(*d, pell), "idle") << "it has talked as long as its letters take";
    EXPECT_TRUE(d->line_up(*id)) << "its words stay their time";
    for (int t = 6; t < 20; ++t)
        d->step();
    EXPECT_FALSE(d->line_up(*id));
    EXPECT_EQ(d->take_line_end(*id), false) << "they ran their time";
    EXPECT_EQ(d->take_line_end(*id), std::nullopt) << "taken once";
    // New words of the same object take the place of its old ones; a state the script puts it in
    // meanwhile is left as it is as it stops talking.
    said.until = -1;
    said.talk_until = d->tick() + 100;
    const auto first = d->say(said);
    const auto second = d->say(said);
    ASSERT_TRUE(first && second);
    EXPECT_FALSE(d->line_up(*first));
    EXPECT_EQ(d->take_line_end(*first), false);
    EXPECT_EQ(d->lines().size(), 1u);
    ASSERT_TRUE(d->set_state(pell, "busy"));
    d->unsay(*second);
    EXPECT_EQ(tag_of(*d, pell), "wave");
    EXPECT_EQ(d->at(pell).state, "busy");
}

TEST(room_speech, the_speech_skip_key_ends_only_the_words_a_blocking_thread_waits_on) {
    auto d = director_with_speaker();
    room::line waited;
    waited.object = d->find("pell");
    waited.text = "Wait for it.";
    waited.skippable = waited.waited = true;
    room::line aside;
    aside.at = std::pair{40, 10};
    aside.text = "(the lamps hum)";
    const auto a = d->say(waited);
    const auto b = d->say(aside);
    ASSERT_TRUE(a && b);
    EXPECT_TRUE(d->skip_lines());
    EXPECT_FALSE(d->line_up(*a));
    EXPECT_TRUE(d->line_up(*b));
    EXPECT_EQ(d->take_line_end(*a), true) << "skipped";
    EXPECT_FALSE(d->skip_lines()) << "nothing more to skip";
    d->unsay_all();
    EXPECT_TRUE(d->lines().empty());
}

TEST(room_speech, a_choice_goes_with_its_question_and_its_timeout_takes_its_default) {
    auto d = director_with_speaker();
    room::choice_up up;
    up.name = "again";
    up.answers = {"Yes.", "No."};
    up.numbers = {1, 3};
    up.fallback = 3;
    up.until = d->tick() + 5;
    room::line question;
    question.object = d->find("pell");
    question.text = "Again?";
    const auto serial = d->put_choice(up, question);
    ASSERT_TRUE(serial);
    ASSERT_TRUE(d->choice());
    EXPECT_EQ(d->choice()->shown_as(3), 1);
    EXPECT_EQ(d->choice()->shown_as(2), -1);
    ASSERT_EQ(d->lines().size(), 1u);
    for (int t = 0; t < 4; ++t)
        d->step();
    EXPECT_TRUE(d->choice());
    d->step();
    EXPECT_FALSE(d->choice()) << "its timeout took the default";
    EXPECT_TRUE(d->lines().empty()) << "its question went with it";
    EXPECT_EQ(d->take_answer(*serial), 3);
    EXPECT_EQ(d->take_answer(*serial), std::nullopt);
    EXPECT_EQ(d->take_answers_told(), (std::vector<std::pair<std::string, int>>{{"again", 3}}));
    // A talk's offers are told by the talk, not as a room's choice.
    up.talk = true;
    up.name.clear();
    const auto talk = d->put_choice(up, std::nullopt);
    ASSERT_TRUE(talk);
    d->answer(1);
    EXPECT_EQ(d->take_answer(*talk), 1);
    EXPECT_TRUE(d->take_answers_told().empty());
}

TEST(room_speech, words_said_up_at_once_have_a_technical_ceiling) {
    auto d = director_with_speaker();
    room::line said;
    said.at = std::pair{0, 0};
    said.text = "x";
    for (int i = 0; i < room::ceilings::lines; ++i)
        ASSERT_TRUE(d->say(said)) << i;
    const auto past = d->say(said);
    ASSERT_FALSE(past);
    EXPECT_NE(past.error().message.find("more than 4096 words said up at once (a technical "
                                        "ceiling)"),
              std::string::npos)
        << past.error().message;
}

// ---- small-trade, through its screens -----------------------------------------------------------

namespace {

/// The pixels of the picture a place of the room (in its units) is at: two to a unit.
std::pair<int, int> pixels_of(int x, int y) {
    return {x * 2, y * 2};
}

/// A copy of small-trade whose lamp wheel shows Pell's talk (species 2), said by the wheel, as the
/// plate of its rules is clicked.
fs::path talking_copy(const std::string& name) {
    const fs::path dir = test_files::temp_root() / ("room_speech_" + name) / "small-trade";
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    fs::copy(example, dir, fs::copy_options::recursive);
    auto script = text_of(dir / "scripts/wheel.lua");
    const std::string opening = "ss.room(\"lamp_wheel\", function(r, args)";
    const auto at = script.find(opening);
    EXPECT_NE(at, std::string::npos);
    script.replace(at, opening.size(),
                   "ss.room(\"lamp_wheel\", { talks = { pell = { by = \"wheel\", species = 2 } } "
                   "}, function(r, args)");
    const std::string rules = "  function rules:on_click()\n";
    const auto r = script.find(rules);
    EXPECT_NE(r, std::string::npos);
    script.insert(r + rules.size(),
                  "    r.talk(\"pell\")\n    say(\"Pell has gone.\")\n    do return end\n");
    std::ofstream(dir / "scripts/wheel.lua", std::ios::binary) << script;
    return dir;
}

/// A pack played as the launcher plays it, by its recording `recording` (of small-trade's) to its
/// tick `until`, with the seed it says.
struct speech_run {
    long_ebb_tests::long_ebb_run run;
    std::optional<headless_run> walk;
    std::string failure; ///< why the last room left ended (empty: it was left)
    speech_run(const std::string& name, const fs::path& pack, const std::string& recording,
               std::uint64_t until, bool menus = false)
        : run(test_files::temp_root() / ("room_speech_saves_" + name), pack.string()) {
        const auto file = example / "recordings" / recording;
        auto played = input::parse_recording(text_of(file), file.string());
        EXPECT_TRUE(played) << played.error().message;
        if (!played)
            return;
        std::erase_if(played->steps,
                      [&](const input::recorded_step& s) { return s.tick >= until; });
        played->end = until;
        run.request.intro = played->intro;
        EXPECT_TRUE(run.start());
        if (!run.session)
            return;
        run.game->set_room_done([this](const room::screen& s) { failure = s.failure(); });
        if (menus)
            run.preferences->change([](settings::settings& s) { s.video.talks_as_menus = true; });
        run.host->random().seed(played->seed);
        walk.emplace(*run.session, [this] { return run.game->state_hash(); });
        EXPECT_TRUE(walk->play(*played));
    }
    room::screen* room() const {
        if (!run.session)
            return nullptr;
        for (std::size_t i = run.session->screens().size(); i-- > 0;)
            if (auto* const found = dynamic_cast<room::screen*>(run.session->screens().at(i)))
                return found;
        return nullptr;
    }
    void point(int x, int y) {
        const auto [px, py] = pixels_of(x, y);
        walk->feed({input::input_event::kind::pointer, {}, false, px - 2, py - 2});
        walk->run_ticks(1);
        walk->feed({input::input_event::kind::pointer, {}, false, px, py});
        walk->run_ticks(1);
    }
    void click() {
        walk->feed(long_ebb_tests::key("mouse:left", true));
        walk->feed(long_ebb_tests::key("mouse:left", false));
        walk->run_ticks(2);
    }
    /// Enters the lamp wheel's room from the page of Quay (the recording's tick 140), as a
    /// script's request would: no talk is open under it.
    room::screen* enter() {
        std::string why;
        auto made = run.game->make_room("lamp_wheel", "", why);
        EXPECT_TRUE(made) << why;
        if (!made)
            return nullptr;
        run.session->screens().push(std::move(made));
        walk->run_ticks(2);
        return room();
    }
};

/// The talk a room shows, where one is shown in it.
const screens::conversation_screen* talk_in(const room::screen& room) {
    return dynamic_cast<const screens::conversation_screen*>(room.talk());
}

} // namespace

TEST(room_speech, the_wheel_says_how_a_pull_came_out_and_the_speech_skip_key_ends_its_words) {
    // (The recording to the tick before its first words are skipped: the reels have stopped and
    // the wheel says so.)
    speech_run w("skip", example, "wheel.input", 450);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    const int wheel = room->room().find("wheel");
    ASSERT_EQ(room->room().lines().size(), 1u);
    const auto said = room->room().lines()[0];
    EXPECT_EQ(said.object, wheel);
    EXPECT_EQ(said.text, "No match. The wheel keeps the token.");
    EXPECT_TRUE(said.tag.empty()) << "the wheel's sprite has no talk tag";
    // Its box stands over the wheel, inside the room, as wide as its words need.
    const auto& font = w.run.session->font();
    const auto look = room->speech_look(w.run.session->renderer(), font, {}, said);
    const auto bounds = room->room().bounds(wheel);
    ASSERT_TRUE(bounds);
    EXPECT_LT(look.area.y + look.area.h, bounds->y + 1);
    EXPECT_LT(look.area.x, bounds->x + bounds->w / 2);
    EXPECT_GT(look.area.x + look.area.w, bounds->x + bounds->w / 2);
    EXPECT_LE(look.area.w, 256);
    // Return, the speech-skip key, ends them; the handler goes on as the lights go out.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    EXPECT_TRUE(room->room().lines().empty());
    EXPECT_TRUE(room->blocked());
}

TEST(room_speech, the_wheel_offers_another_pull_and_escape_leaves_the_room_at_its_choice) {
    speech_run w("escape", example, "wheel.input", 500);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    for (int t = 0; t < 200 && !room->room().choice(); ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_TRUE(room->room().choice());
    EXPECT_EQ(room->room().choice()->name, "again");
    // The mouse over an answer chooses it; Escape leaves the room however it is.
    w.point(320, 318);
    EXPECT_EQ(room->strip_chosen(), 0);
    w.point(320, 340);
    EXPECT_EQ(room->strip_chosen(), 1);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    EXPECT_EQ(w.walk->screen_name(), "talk");
}

TEST(room_speech, a_talk_in_a_room_says_its_words_over_its_speaker_and_offers_them_in_the_strip) {
    const auto pack = talking_copy("presented");
    speech_run w("presented", pack, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "system_view");
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr);
    const int wheel = room->room().find("wheel");
    // The plate of the rules opens Pell's talk: shown in the room, the screens' stack as it was.
    w.point(235, 135);
    w.click();
    ASSERT_NE(talk_in(*room), nullptr);
    EXPECT_TRUE(talk_in(*room)->presented());
    EXPECT_EQ(w.walk->screen_name(), "room.lamp_wheel");
    EXPECT_TRUE(room->blocked());
    // Pell's first words, over the wheel, the speaker's name over them; the node's offers in the
    // strip.
    ASSERT_TRUE(room->room().choice());
    EXPECT_TRUE(room->room().choice()->talk);
    EXPECT_EQ(room->room().choice()->answers, talk_in(*room)->offers());
    ASSERT_EQ(room->room().lines().size(), 1u);
    EXPECT_EQ(room->room().lines()[0].object, wheel);
    EXPECT_FALSE(room->room().lines()[0].speaker.empty());
    EXPECT_FALSE(room->room().lines()[0].text.empty());
    const auto first_state = talk_in(*room)->runner().current()->id;
    // Return takes the offer chosen: the talk goes on to its next node, shown the same way.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_NE(talk_in(*room), nullptr);
    EXPECT_NE(talk_in(*room)->runner().current()->id, first_state);
    ASSERT_TRUE(room->room().choice());
    EXPECT_EQ(room->room().choice()->answers, talk_in(*room)->offers());
    // The talk's trade opens the trade page over the room; leaving it comes back to the talk.
    const auto offers = talk_in(*room)->offers();
    const int trade = static_cast<int>(offers.size()) - 2;
    for (int i = 0; i < trade; ++i)
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:down"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    EXPECT_EQ(w.walk->screen_name(), "trade");
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    for (int t = 0; t < 10 && w.walk->screen_name() != "room.lamp_wheel"; ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_EQ(w.walk->screen_name(), "room.lamp_wheel");
    ASSERT_NE(talk_in(*room), nullptr);
    // Its last offer ends it: the words and the strip go, and the handler goes on.
    ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_TRUE(room->room().choice());
    const int last = static_cast<int>(room->room().choice()->answers.size()) - 1;
    for (int i = room->strip_chosen(); i < last; ++i)
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:down"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    EXPECT_EQ(talk_in(*room), nullptr);
    EXPECT_FALSE(room->room().choice());
    ASSERT_TRUE(w.walk->run_ticks(2));
    EXPECT_FALSE(room->blocked());
    ASSERT_FALSE(room->room().captions().empty());
    EXPECT_EQ(room->room().captions().back().text, "Pell has gone.");
    EXPECT_EQ(w.walk->screen_name(), "room.lamp_wheel");
}

TEST(room_speech, a_talk_in_a_room_or_on_its_own_page_over_it_does_the_state_it_ends_in) {
    for (const bool menus : {false, true}) {
        SCOPED_TRACE(menus);
        const auto pack = talking_copy(menus ? "ends_page" : "ends");
        auto graph = nlohmann::json::parse(text_of(pack / "dialog/quayfolk.json"));
        graph["states"]["first"]["continue"] = "sold";
        graph["states"]["hub"]["list"][0]["target"] = "sold";
        graph["states"]["sold"] = {{"end", true},
                                   {"on_enter", {{{"var", "quay.sold"}, {"add", 1}}}},
                                   {"actions", {"trade"}}};
        std::ofstream(pack / "dialog/quayfolk.json", std::ios::binary) << graph.dump();
        speech_run w(menus ? "ends_page" : "ends", pack, "talk.input", 140, menus);
        ASSERT_TRUE(w.walk);
        ASSERT_NE(w.enter(), nullptr) << w.failure;
        w.point(235, 135);
        w.click();
        for (int i = 0; i < 20 && w.walk->screen_name() != "trade"; ++i)
            if (auto* const page =
                    dynamic_cast<screens::conversation_screen*>(w.run.session->screens().top())) {
                page->pick(0);
                ASSERT_TRUE(w.walk->run_ticks(8));
            } else {
                ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
            }
        ASSERT_EQ(w.walk->screen_name(), "trade") << w.failure;
        EXPECT_EQ(w.run.game->mod_variables()->at("quay.sold"), 1);
        // The trade page left, the room is there, its talk over and its handler gone on.
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
        for (int t = 0; t < 10 && w.walk->screen_name() != "room.lamp_wheel"; ++t)
            ASSERT_TRUE(w.walk->run_ticks(1));
        ASSERT_EQ(w.walk->screen_name(), "room.lamp_wheel") << w.failure;
        ASSERT_TRUE(w.walk->run_ticks(3));
        auto* const room = w.room();
        ASSERT_NE(room, nullptr);
        EXPECT_EQ(talk_in(*room), nullptr);
        ASSERT_FALSE(room->room().captions().empty());
        EXPECT_EQ(room->room().captions().back().text, "Pell has gone.");
        EXPECT_EQ(w.run.game->mod_variables()->at("quay.sold"), 1);
    }
}

TEST(room_speech, a_conversation_of_a_name_is_shown_in_a_room_with_speakers_and_a_scripts_answers) {
    const auto pack = talking_copy("named");
    const auto write = [&](const char* file, const std::string& text) {
        std::ofstream(pack / file, std::ios::binary) << text;
    };
    auto list = nlohmann::json::parse(text_of(pack / "dialog/conversations.json"));
    list.push_back(
        {{"name", "ferrykeeper"}, {"graph", "ferrykeeper"}, {"bin", "words/ferrykeeper.json"}});
    write("dialog/conversations.json", list.dump());
    write("words/ferrykeeper.json", R"({"speaker": "The ferry keeper", "labels": ["Leave"],
        "nodes": [{"prose": "The crossing is {fee} marks."},
                  {"prose": "Dear enough.", "right": ["Leave"]},
                  {"prose": "Choose.", "right": ["Leave"]}]})");
    write("dialog/ferrykeeper.json", R"({"bin": "words/ferrykeeper.json",
        "inserts": {"fee": {"var": "quay.fee", "thousands": true}},
        "speakers": {"rules": "{pilot} aside {fee}"}, "start": [{"state": "fee"}],
        "states": {
          "fee": {"node": 0, "on_enter": [{"var": "quay.fee", "set": 12500}], "continue": "aside"},
          "aside": {"node": 1, "speaker": "rules", "goes_on": 30, "continue": "choose"},
          "choose": {"node": 2, "list": [{"from": "mod.small-trade.berths:12", "target": "fee"}],
                     "choices": [{"target": "$end"}]}}})");
    auto script = text_of(pack / "scripts/wheel.lua");
    const std::string whose = "species = 2";
    const auto at = script.find(whose);
    ASSERT_NE(at, std::string::npos);
    script.replace(at, whose.size(), "talk = \"ferrykeeper\"");
    script += R"(
ss.answers("mod.small-trade.berths", function(ask)
  local out = {}
  for i = 1, tonumber(ask.arg) do out[i] = {text = ask.talk .. " berth " .. i} end
  out[#out].target = "$end"
  return out
end)
)";
    write("scripts/wheel.lua", script);

    speech_run w("named", pack, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr) << w.failure;
    w.point(235, 135);
    w.click();
    ASSERT_NE(talk_in(*room), nullptr) << w.failure;
    ASSERT_EQ(room->room().lines().size(), 1u);
    EXPECT_EQ(room->room().lines()[0].object, room->room().find("wheel"));
    EXPECT_EQ(room->room().lines()[0].speaker, "The ferry keeper");
    EXPECT_EQ(room->room().lines()[0].text, "The crossing is 12,500 marks.");
    // The next words are another's, and go on by themselves: no answers are offered.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_EQ(talk_in(*room)->runner().current()->id, "aside");
    ASSERT_EQ(room->room().lines().size(), 1u);
    EXPECT_EQ(room->room().lines()[0].object, room->room().find("rules"));
    EXPECT_TRUE(room->room().lines()[0].speaker.ends_with(" aside 12,500"))
        << room->room().lines()[0].speaker;
    EXPECT_FALSE(room->room().choice());
    ASSERT_TRUE(w.walk->run_ticks(40));
    ASSERT_EQ(talk_in(*room)->runner().current()->id, "choose");
    ASSERT_TRUE(room->room().choice());
    const auto answers = room->room().choice()->answers;
    ASSERT_EQ(answers.size(), 13u) << "the script's twelve, and the button";
    EXPECT_EQ(answers[0], "ferrykeeper berth 1");
    EXPECT_EQ(answers[11], "ferrykeeper berth 12");
    // The speech-skip key goes on before the time is over.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_EQ(talk_in(*room)->runner().current()->id, "aside");
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_EQ(talk_in(*room)->runner().current()->id, "choose");
    // The last of the script's answers ends the talk.
    for (int i = room->strip_chosen(); i < 11; ++i)
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:down"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    EXPECT_EQ(talk_in(*room), nullptr);
    auto* const vars = w.run.game->mod_variables();
    ASSERT_NE(vars, nullptr);
    EXPECT_EQ((*vars)["talk.ferrykeeper.met"], 1);

    // The same talk on its own page, asked for by its name.
    hooks::screen_args args;
    args.texts["name"] = "ferrykeeper";
    const auto page = w.run.game->make_named("talk", args);
    const auto* const talk = dynamic_cast<const screens::conversation_screen*>(page.get());
    ASSERT_NE(talk, nullptr);
    EXPECT_EQ(talk->speaker_now(), "The ferry keeper");
    args.texts["name"] = "nobody";
    EXPECT_EQ(w.run.game->make_named("talk", args), nullptr);
}

TEST(room_speech, one_conversation_is_had_with_several_and_its_script_draws_in_the_room) {
    for (const bool menus : {false, true}) {
        const std::string name = menus ? "several_menus" : "several";
        const auto pack = talking_copy(name);
        const auto write = [&](const char* file, const std::string& text) {
            std::ofstream(pack / file, std::ios::binary) << text;
        };
        auto list = nlohmann::json::parse(text_of(pack / "dialog/conversations.json"));
        list.push_back({{"name", "hand"}, {"graph", "hand"}, {"bin", "words/hand.json"}});
        write("dialog/conversations.json", list.dump());
        write("words/hand.json", R"({"speaker": "{who}", "labels": ["One.", "Two.", "Leave"],
            "nodes": [{"prose": "I am {who}.", "right": ["Leave"]}]})");
        write("dialog/hand.json", R"({"bin": "words/hand.json",
            "inserts": {"who": "talk.with.name"},
            "start": [{"when": [{"var": "talk.with", "op": "==", "value": "rules"}],
                       "state": "rules"}, {"state": "other"}],
            "states": {
              "rules": {"node": 0, "entry": 1, "list": [{"text": 0, "target": "$end"},
                        {"text": 1, "target": "$end", "actions": ["mod.small-trade.ring"]}],
                        "choices": [{"target": "$end"}]},
              "other": {"node": 0, "list": [{"from": "mod.small-trade.more", "target": "$end"}],
                        "choices": [{"target": "$end"}]}}})");
        auto script = text_of(pack / "scripts/wheel.lua");
        const auto replace = [&](const std::string& was, const std::string& is) {
            const auto at = script.find(was);
            ASSERT_NE(at, std::string::npos) << was;
            script.replace(at, was.size(), is);
        };
        replace("by = \"wheel\", species = 2", "talk = \"hand\"");
        replace("    r.talk(\"pell\")\n",
                "    held = r\n    r.talk(\"pell\", {by = \"rules\"})\n"
                "    r.talk(\"pell\", {by = \"wheel\", name = \"Tam\"})\n");
        script += R"(
ss.action("mod.small-trade.ring", function()
  held.caption{text = "A bell rings."}
  return {handled = true, follow_up = ""}
end)
ss.answers("mod.small-trade.more", function()
  held.say_background{text = "Ask away.", at = {300, 40}}
  return {{text = "More."}}
end)
)";
        write("scripts/wheel.lua", script);

        speech_run w(name, pack, "talk.input", 140, menus);
        ASSERT_TRUE(w.walk);
        auto* const room = w.enter();
        ASSERT_NE(room, nullptr) << w.failure;
        w.point(235, 135);
        w.click();
        const auto talk = [&]() -> const screens::conversation_screen* {
            return menus ? dynamic_cast<const screens::conversation_screen*>(
                               w.run.session->screens().top())
                         : talk_in(*room);
        };
        const auto captioned = [&] {
            return std::ranges::any_of(room->room().captions(),
                                       [](const auto& one) { return one.text == "A bell rings."; });
        };
        ASSERT_NE(talk(), nullptr) << w.failure;
        EXPECT_EQ(talk()->speaker_now(), "The wheel's rules");
        if (!menus) {
            ASSERT_EQ(room->room().lines().size(), 1u);
            EXPECT_EQ(room->room().lines()[0].speaker, "The wheel's rules");
            EXPECT_EQ(room->room().lines()[0].text, "I am The wheel's rules.");
            EXPECT_EQ(room->strip_chosen(), 1) << "the state's 'entry'";
            ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
        } else {
            dynamic_cast<screens::conversation_screen*>(w.run.session->screens().top())->pick(1);
            ASSERT_TRUE(w.walk->run_ticks(8));
        }
        // The action drew in the room, and its script goes on: the next is had with another, and
        // its answers' function may use the room's calls too.
        ASSERT_NE(talk(), nullptr) << w.failure;
        EXPECT_EQ(talk()->speaker_now(), "Tam");
        EXPECT_EQ(talk()->offers().front(), "More.");
        EXPECT_TRUE(captioned());
        if (menus) {
            dynamic_cast<screens::conversation_screen*>(w.run.session->screens().top())->pick(0);
            ASSERT_TRUE(w.walk->run_ticks(8));
        } else {
            ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
        }
        EXPECT_EQ(talk(), nullptr);
        EXPECT_EQ(w.failure, "");
        EXPECT_EQ(room->room().captions().back().text, "Pell has gone.");
    }
}

TEST(room_speech, a_talks_action_opens_a_room_leaves_its_own_or_fails_and_the_game_goes_on) {
    for (const auto& [menus, asks] :
         {std::pair{false, "leave()"}, {true, "leave()"}, {false, "wait(5)"}, {true, "wait(5)"}}) {
        SCOPED_TRACE(asks);
        SCOPED_TRACE(menus);
        const std::string name = std::string(menus ? "menus_" : "action_") + std::string(asks, 4);
        const auto pack = talking_copy(name);
        const auto write = [&](const char* file, const std::string& text) {
            std::ofstream(pack / file, std::ios::binary) << text;
        };
        auto list = nlohmann::json::parse(text_of(pack / "dialog/conversations.json"));
        list.push_back({{"name", "hand"}, {"graph", "hand"}, {"bin", "words/hand.json"}});
        write("dialog/conversations.json", list.dump());
        write("words/hand.json", R"({"speaker": "{who}", "labels": ["Store.", "Ring.", "Leave."],
            "nodes": [{"prose": "I am {who}."}]})");
        write("dialog/hand.json", R"({"bin": "words/hand.json",
            "inserts": {"who": "talk.with.name"}, "start": [{"state": "ask"}],
            "states": {"ask": {"node": 0, "list": [
              {"text": 0, "target": "ask", "actions": ["room:store_room", "mod.small-trade.ring"]},
              {"text": 1, "target": "ask", "actions": ["mod.small-trade.ring"]},
              {"text": 2, "target": ")" +
                                      std::string(menus ? "$end" : "ask") + R"(",
               "actions": ["mod.small-trade.go"]}]}}})");
        auto script = text_of(pack / "scripts/wheel.lua");
        const auto replace = [&](const std::string& was, const std::string& is) {
            const auto at = script.find(was);
            ASSERT_NE(at, std::string::npos) << was;
            script.replace(at, was.size(), is);
        };
        replace("by = \"wheel\", species = 2", "by = \"wheel\", talk = \"hand\"");
        replace("    r.talk(\"pell\")\n", "    held = r\n    r.talk(\"pell\")\n");
        script += R"(
ss.action("mod.small-trade.ring", function()
  rung = (rung or 0) + 1
  held.caption{text = "Bell " .. rung}
  return {handled = true, follow_up = ""}
end)
ss.action("mod.small-trade.go", function()
  held.)" + std::string(asks) +
                  R"(
  return {handled = true, follow_up = ""}
end)
)";
        write("scripts/wheel.lua", script);

        speech_run w(name, pack, "talk.input", 140, menus);
        ASSERT_TRUE(w.walk);
        auto* const room = w.enter();
        ASSERT_NE(room, nullptr) << w.failure;
        w.point(235, 135);
        w.click();
        const auto pick = [&](int answer) {
            if (menus) {
                auto* const page =
                    dynamic_cast<screens::conversation_screen*>(w.run.session->screens().top());
                ASSERT_NE(page, nullptr);
                page->pick(answer);
                ASSERT_TRUE(w.walk->run_ticks(8));
                return;
            }
            for (int i = room->strip_chosen(); i < answer; ++i)
                ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:down"));
            ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
        };
        const auto rung = [&](const std::string& words) {
            return std::ranges::any_of(room->room().captions(),
                                       [&](const auto& one) { return one.text == words; });
        };
        // Another room opens over the talk; the action after it still draws in the talk's own.
        pick(0);
        ASSERT_TRUE(w.walk->run_ticks(2));
        ASSERT_EQ(w.walk->screen_name(), "room.store_room");
        EXPECT_TRUE(rung("Bell 1"));
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
        for (int t = 0; t < 10 && w.walk->screen_name() == "room.store_room"; ++t)
            ASSERT_TRUE(w.walk->run_ticks(1));
        ASSERT_NE(w.walk->screen_name(), "room.store_room");
        ASSERT_TRUE(w.walk->run_ticks(2));
        pick(1);
        EXPECT_TRUE(rung("Bell 2")) << "the room under is the one shown again";
        // One may leave the room, and the talk shown in it then ends; one that would wait is an
        // error of the script's, which closes the room. The game goes on either way.
        pick(2);
        for (int t = 0; t < 20 && w.room(); ++t)
            ASSERT_TRUE(w.walk->run_ticks(1));
        EXPECT_EQ(w.room(), nullptr);
        EXPECT_EQ(w.failure.empty(), std::string(asks) == "leave()") << w.failure;
        ASSERT_TRUE(w.walk->run_ticks(5));
        auto* const vars = w.run.game->mod_variables();
        ASSERT_NE(vars, nullptr);
        EXPECT_EQ((*vars)["talk.hand.met"], 1) << "the talk has ended";
    }
}

TEST(room_speech, talks_as_menus_shows_a_rooms_talk_on_its_own_page_over_the_room) {
    const auto pack = talking_copy("menus");
    speech_run w("menus", pack, "talk.input", 140, true);
    ASSERT_TRUE(w.walk);
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr);
    w.point(235, 135);
    w.click();
    EXPECT_EQ(w.walk->screen_name(), "talk");
    EXPECT_TRUE(room->talk_on_page());
    EXPECT_EQ(room->talk(), nullptr);
    auto* const page = dynamic_cast<screens::conversation_screen*>(w.run.session->screens().top());
    ASSERT_NE(page, nullptr);
    EXPECT_FALSE(page->presented());
    // Talked to its end, the room comes back, and its handler goes on.
    for (int t = 0; t < 20 && w.walk->screen_name() == "talk"; ++t) {
        page->pick(page->offers().empty() ? 0 : page->offers().size() - 1);
        ASSERT_TRUE(w.walk->run_ticks(8));
    }
    ASSERT_EQ(w.walk->screen_name(), "room.lamp_wheel");
    ASSERT_TRUE(w.walk->run_ticks(2));
    EXPECT_FALSE(room->talk_on_page());
    EXPECT_FALSE(room->blocked());
    EXPECT_EQ(room->room().captions().back().text, "Pell has gone.");
}

TEST(room_speech, the_pause_menu_over_a_talk_in_a_room_says_why_no_game_is_saved_there) {
    // (The room could itself be saved: no fleet is near, and the game's own rule allows it.)
    const auto pack = talking_copy("why");
    auto script = text_of(pack / "scripts/wheel.lua");
    const std::string talk = "    r.talk(\"pell\")\n";
    ASSERT_NE(script.find(talk), std::string::npos);
    script.insert(script.find(talk), "    r.hold()\n");
    std::ofstream(pack / "scripts/wheel.lua", std::ios::binary) << script;
    for (const bool menus : {true, false}) {
        SCOPED_TRACE(menus);
        speech_run w("why", pack, "talk.input", 140, menus);
        ASSERT_TRUE(w.walk);
        ASSERT_NE(w.enter(), nullptr);
        w.point(235, 135);
        w.click();
        ASSERT_EQ(w.walk->screen_name(), menus ? "talk" : "room.lamp_wheel");
        EXPECT_EQ(w.run.game->room_save_refusal(), "");
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
        const auto* const menu =
            dynamic_cast<screens::cockpit_menu_screen*>(w.run.session->screens().top());
        ASSERT_NE(menu, nullptr) << w.walk->screen_name();
        ASSERT_TRUE(menu->items().at(1).dim);
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:down"));
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
        EXPECT_EQ(menu->note(), menus ? "No game is saved while this page is open."
                                      : "The game cannot be saved at this moment.");
    }
}

TEST(room_speech, a_room_entered_from_a_talk_opens_no_talk_over_it) {
    const auto pack = talking_copy("nested");
    speech_run w("nested", pack, "wheel.input", 300);
    ASSERT_TRUE(w.walk);
    ASSERT_NE(w.room(), nullptr);
    w.point(235, 135);
    w.click();
    EXPECT_EQ(w.walk->screen_name(), "talk") << "the room has ended";
    EXPECT_NE(w.failure.find("r.talk(\"pell\"): a talk is open already"), std::string::npos)
        << w.failure;
}

TEST(room_speech, a_talk_in_a_game_that_leaves_talks_out_says_so_as_the_room_closes) {
    for (const bool menus : {false, true}) {
        SCOPED_TRACE(menus);
        const auto pack = talking_copy("left_out");
        auto manifest = text_of(pack / "game.toml");
        const std::string talks = "\"talks\", ";
        ASSERT_NE(manifest.find(talks), std::string::npos);
        manifest.erase(manifest.find(talks), talks.size());
        std::ofstream(pack / "game.toml", std::ios::binary) << manifest;
        speech_run w("left_out", pack, "talk.input", 140, menus);
        ASSERT_TRUE(w.walk);
        ASSERT_NE(w.enter(), nullptr);
        w.point(235, 135);
        testing::internal::CaptureStderr();
        w.click();
        const auto told = testing::internal::GetCapturedStderr();
        EXPECT_EQ(w.room(), nullptr) << "the room has ended";
        EXPECT_NE(w.failure.find("'subsystems' in game.toml leaves out \"talks\""),
                  std::string::npos)
            << w.failure;
        EXPECT_NE(told.find("the room 'lamp_wheel' was closed"), std::string::npos) << told;
        EXPECT_NE(told.find("Add \"talks\" to that list"), std::string::npos) << told;
    }
}

namespace {

/// A copy of small-flight with its room taken out: a game without rooms.
fs::path flight_without_rooms() {
    const fs::path pack = test_files::temp_root() / "room_speech_no_rooms" / "small-flight";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(source / "packs/examples/small-flight", pack, fs::copy_options::recursive);
    // (Its one room is the depot's: the script that registers it, the port that opens it and
    // its set file go.)
    std::ofstream(pack / "scripts/depot.lua", std::ios::binary) << "\n";
    fs::remove(pack / "rules/ports.json");
    fs::remove_all(pack / "rooms");
    return pack;
}

} // namespace

TEST(room_speech, the_display_settings_offer_talks_as_menus_only_in_a_game_with_rooms) {
    for (const bool rooms : {true, false}) {
        const fs::path pack = rooms ? example : flight_without_rooms();
        // (No saves: the main menu's Load game is passed over, and Settings is the next line.)
        const auto saves = test_files::temp_root() / "room_speech_settings";
        fs::remove_all(saves);
        long_ebb_tests::long_ebb_run run(saves, pack.string());
        run.request.intro = 0;
        ASSERT_TRUE(run.start());
        headless_run walk(*run.session);
        ASSERT_TRUE(walk.run_ticks(3));
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
        ASSERT_EQ(walk.screen_name(), "settings") << pack;
        for (int i = 0; i < 3; ++i)
            ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
        const auto* const menu =
            dynamic_cast<const screens::cockpit_menu_screen*>(run.session->screens().top());
        ASSERT_NE(menu, nullptr);
        int at = -1;
        for (std::size_t i = 0; i < menu->items().size(); ++i)
            if (menu->items()[i].label == "Talks as menus: Off")
                at = static_cast<int>(i);
        if (!rooms) {
            EXPECT_EQ(at, -1);
            continue;
        }
        ASSERT_GE(at, 0);
        for (int i = 0; i < at; ++i)
            ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
        EXPECT_FALSE(run.preferences->values().video.talks_as_menus);
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
        EXPECT_TRUE(run.preferences->values().video.talks_as_menus);
    }
}

// ---- what a script may not hold the room to ----------------------------------------------------

TEST(room_speech, a_text_is_held_to_its_bytes_as_well_as_its_letters) {
    // (Bytes that begin no letter: one letter and ten million of them is no text of one letter.)
    EXPECT_FALSE(room::letters_within("x" + std::string(10'000'000, '\x80'), 4000));
    std::string four;
    for (int i = 0; i < 4000; ++i)
        four += "\xF0\x9F\x98\x80"; // (a letter of four bytes)
    EXPECT_TRUE(room::letters_within(four, 4000));
    EXPECT_FALSE(room::letters_within(four + "\x80", 4000));
    EXPECT_EQ(room::text_ceiling(), "4000 letters (and 16000 bytes)");
    // All the words said up at once, and a choice's answers all together: 1 MiB each.
    auto d = director_with_speaker();
    room::line said;
    said.at = std::pair{0, 0};
    said.text = std::string(16000, 'x');
    int made = 0;
    while (d->say(said))
        ++made;
    EXPECT_EQ(made, static_cast<int>(room::ceilings::said_bytes / 16000));
    const auto past = d->say(said);
    ASSERT_FALSE(past);
    EXPECT_NE(past.error().message.find("more than 1048576 bytes all told (a technical ceiling)"),
              std::string::npos)
        << past.error().message;
    d->unsay_all();
    EXPECT_TRUE(d->say(said)) << "the words gone, their bytes are free again";
    room::choice_up up;
    up.answers.assign(70, std::string(16000, 'y'));
    for (int i = 1; i <= 70; ++i)
        up.numbers.push_back(i);
    up.fallback = 1;
    EXPECT_FALSE(d->put_choice(up, std::nullopt));
    up.answers.resize(60);
    up.numbers.resize(60);
    EXPECT_TRUE(d->put_choice(up, std::nullopt));
}

TEST(room_speech, a_scripts_choice_is_told_by_its_number_among_the_scripts_not_the_talks) {
    auto d = director_with_speaker();
    room::choice_up offers;
    offers.answers = {"Go on"};
    offers.numbers = {1};
    offers.talk = true;
    ASSERT_TRUE(d->put_choice(offers, std::nullopt));
    d->answer(1);
    room::choice_up asked;
    asked.answers = {"Yes.", "No."};
    asked.numbers = {1, 2};
    asked.fallback = 2;
    ASSERT_TRUE(d->put_choice(asked, std::nullopt));
    d->answer(2);
    EXPECT_EQ(d->take_answers_told(), (std::vector<std::pair<std::string, int>>{{"1", 2}}));
}

namespace {

/// A copy of small-trade whose wheel's room function runs `body` first, registered with
/// `options` (with a comma after it, or empty), and whose rules' plate runs `click`.
fs::path script_copy(const std::string& name, const std::string& options, const std::string& body,
                     const std::string& click = "") {
    const fs::path dir = test_files::temp_root() / ("room_speech_script_" + name) / "small-trade";
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    fs::copy(example, dir, fs::copy_options::recursive);
    auto script = text_of(dir / "scripts/wheel.lua");
    const std::string opening = "ss.room(\"lamp_wheel\", function(r, args)";
    const auto at = script.find(opening);
    EXPECT_NE(at, std::string::npos);
    script.replace(at, opening.size(),
                   "ss.room(\"lamp_wheel\", " + options + " function(r, args)\n" + body + "\n");
    if (!click.empty()) {
        const std::string rules = "  function rules:on_click()\n";
        const auto r = script.find(rules);
        EXPECT_NE(r, std::string::npos);
        script.insert(r + rules.size(), click + "\n    do return end\n");
    }
    std::ofstream(dir / "scripts/wheel.lua", std::ios::binary) << script;
    return dir;
}

} // namespace

TEST(room_speech, a_long_text_is_refused_naming_its_ceiling_before_it_is_copied) {
    for (const auto& [call, says] : std::vector<std::pair<std::string, std::string>>{
             {"r.say({at = {1, 1}, text = big})", "r.say: 'text' must be 1 to 4000 letters"},
             {"r.say({at = {1, 1}, text = ''})", "r.say: 'text' must be 1 to 4000 letters"},
             {"r.say_background({at = {1, 1}, text = 'x', speaker = big})",
              "r.say_background: 'speaker' must be 1 to"},
             {"r.caption({text = big})", "r.caption: 'text' must be 0 to 4000 letters"},
             {"r.object('wheel'):set_name(big)", "o:set_name: a name (nil: none, not pointed at) "
                                                 "must be 1 to"},
             {"r.choice({answers = {'a', big}, default = 1})", "r.choice: answer 2 must be 1 to"},
             {"r.choice({answers = {''}, default = 1})", "r.choice: answer 1 must be 1 to"},
             {"r.choice({answers = {{text = big}}, default = 1})", "r.choice: 'text' must be 1 to"},
             {"r.choice({answers = {'a'}, default = 1, words = big, at = {1, 1}})",
              "r.choice: 'words' must be 1 to"},
             {"local a = {} for i = 1, 100 do a[i] = string.rep('\\240\\159\\152\\128', 4000) end "
              "r.choice({answers = a, default = 1})",
              "r.choice: the answers come to more than 1048576 bytes all told (a technical "
              "ceiling)"}}) {
        const auto pack =
            script_copy("refused", "",
                        "local big = 'x' .. string.rep('\\128', 20000000)\n"
                        "local ok, why = pcall(function() " +
                            call +
                            " end)\n"
                            "r.caption({text = tostring(why):sub(1, 300), x = 0, y = 0})\n"
                            "big = nil");
        speech_run w("refused", pack, "talk.input", 140);
        ASSERT_TRUE(w.walk);
        auto* const room = w.enter();
        ASSERT_NE(room, nullptr) << call << ": " << w.failure;
        ASSERT_FALSE(room->room().captions().empty()) << call;
        // (The first caption, the script's own tokens' after it.)
        const auto& told = room->room().captions().front().text;
        EXPECT_NE(told.find(says), std::string::npos) << call << ": " << told;
        EXPECT_LE(told.size(), 300u);
    }
}

TEST(room_speech, a_script_gives_the_colour_of_words_as_an_entry_as_numbers_or_by_its_name) {
    const auto pack = script_copy(
        "colours", "",
        "r.caption({text = 'a', colour = 'gold'})\n"
        "r.caption({text = 'b', colour = {151, 71, 82 / 2}})\n"
        "r.caption({text = 'c', colour = 480 / 2})\n"
        "for _, wrong in ipairs({'tin', 256, 1.5, {1, 2}, {1, 2, 300}, true}) do\n"
        "  local ok, why = pcall(r.caption, {text = 'x', colour = wrong})\n"
        "  r.caption({text = tostring(ok) .. ' ' .. tostring(why)})\n"
        "end\n"
        "r.say_background({at = {1, 1}, text = 'x', colour = 'gold', box = {panel = 'gold'}})");
    std::ofstream(pack / "colours.json") << R"({"named_colours": {"gold": [240, 201, 61]}})";
    speech_run w("colours", pack, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr) << w.failure;
    const auto gold = ui::own_colour({240, 201, 61});
    const auto& said = room->room().captions();
    ASSERT_GE(said.size(), 9u);
    EXPECT_EQ(said[0].colour, gold);
    EXPECT_EQ(said[1].colour, ui::own_colour({151, 71, 41}));
    EXPECT_EQ(said[2].colour, 240);
    for (std::size_t i = 3; i < 9; ++i) {
        EXPECT_TRUE(said[i].text.starts_with("false ")) << said[i].text;
        EXPECT_NE(said[i].text.find("r.caption: 'colour'"), std::string::npos) << said[i].text;
    }
    ASSERT_FALSE(room->room().lines().empty());
    EXPECT_EQ(room->room().lines().front().look.colour, gold);
    EXPECT_EQ(room->room().lines().front().look.panel, gold);
    const auto& shown = w.run.session->draw();
    const auto is_gold = [&shown](std::size_t at) {
        return shown.pixels[at] == 240 && shown.pixels[at + 1] == 201 && shown.pixels[at + 2] == 61;
    };
    ASSERT_EQ(shown.format, content::pixel_format::rgba8);
    bool found = false;
    for (std::size_t at = 0; at < shown.pixels.size() && !found; at += 4)
        found = is_gold(at);
    EXPECT_TRUE(found);
}

TEST(room_speech, many_long_words_are_measured_once_and_drawn_in_bounded_time) {
    // (Nearly a mebibyte of words: 1000 lines of 1000 letters, and a dozen of 4000 letters with
    // no space in a box one unit wide.)
    const auto pack = script_copy(
        "draw", "",
        "for i = 1, 1000 do r.say_background({at = {i % 600, 100}, text = string.rep('ab ', 333) "
        ".. 'x'}) end\n"
        "for i = 1, 12 do r.say_background({at = {100, 100}, text = string.rep('x', 4000), "
        "box = {w = 1}}) end");
    speech_run w("draw", pack, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr) << w.failure;
    ASSERT_EQ(room->room().lines().size(), 1012u) << w.failure;
    // (Counted, not timed: how long it takes, and a ratio of two such times, say how loaded the
    // machine is and how the program was compiled.)
    const auto before = ui::texts_wrapped(), letters = ui::letters_measured();
    w.run.session->draw();
    const auto measured = ui::letters_measured() - letters;
    const auto after_first = ui::texts_wrapped();
    EXPECT_GE(after_first - before, 1012u) << "each line of words is wrapped as it comes up";
    for (int i = 0; i < 3; ++i)
        w.run.session->draw();
    EXPECT_EQ(ui::texts_wrapped(), after_first)
        << "the words are not wrapped again at each picture";
    // (A line is measured again with each word added to it, and a word cut into lines by halving:
    // some times the letters said. The twelve words of 4000 letters alone would come to 96 million,
    // were what is left of each measured for every line cut from it.)
    const std::uint64_t said = 1000 * 1000 + 12 * 4000;
    EXPECT_GE(measured, said);
    EXPECT_LT(measured, 30 * said) << "wrapping costs about the length of the words";
    // A box's own height or width never takes it out of the room.
    const auto pack_high = script_copy(
        "high", "", "r.say_background({at = {600, 350}, text = 'x', box = {w = 4000, h = 4000}})");
    speech_run h("high", pack_high, "talk.input", 140);
    auto* const high = h.enter();
    ASSERT_NE(high, nullptr) << h.failure;
    ASSERT_EQ(high->room().lines().size(), 1u);
    const auto look = high->speech_look(h.run.session->renderer(), h.run.session->font(), {},
                                        high->room().lines()[0]);
    EXPECT_GE(look.area.x, 0);
    EXPECT_GE(look.area.y, 0);
    EXPECT_LE(look.area.x + look.area.w, 640);
    EXPECT_LE(look.area.y + look.area.h, 360);
}

TEST(room_speech, pages_are_turned_and_held_as_the_room_runs_not_as_it_is_drawn) {
    const auto pack = script_copy(
        "pages", "", "r.say({at = {300, 200}, text = string.rep('words ', 120), ticks = 100000})");
    speech_run w("pages", pack, "talk.input", 140);
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr) << w.failure;
    ASSERT_EQ(room->room().lines().size(), 1u);
    const auto id = room->room().lines()[0].id;
    for (int i = 0; i < 40; ++i)
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:right"));
    const int last = room->words_page(id);
    EXPECT_GT(last, 0);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:left"));
    EXPECT_EQ(room->words_page(id), last - 1) << "held at the last page, one back is one back";
}

namespace {

/// A room whose wheel asks something in words of more than one page, with `answers` to choose from.
struct long_question {
    speech_run w;
    room::screen* room = nullptr;
    std::int64_t id = 0;
    long_question(const std::string& name, const std::string& answers, const char* layer = "")
        : w(name,
            script_copy(
                name, "",
                "local n = r.choice({name = 'long', by = 'wheel', default = 1, answers = {" +
                    answers + "}, words = string.rep('words ', 120)})"),
            "talk.input", 140) {
        if (*layer)
            w.run.preferences->change([&](settings::settings& s) { s.controls.flight = layer; });
        room = w.enter();
        if (room && !room->room().lines().empty())
            id = room->room().lines()[0].id;
    }
    int page() const { return room->words_page(id); }
    bool press(const char* code) { return long_ebb_tests::press(*w.walk, code); }
    render::rect box() const {
        return room
            ->speech_look(w.run.session->renderer(), w.run.session->font(), {},
                          room->room().lines()[0])
            .area;
    }
};

} // namespace

TEST(room_speech, a_long_question_is_read_to_its_end_with_every_control_a_player_has) {
    for (const char* layer : {"original", "quick"}) {
        long_question q(std::string("long_") + layer, "'One', 'Two', 'Three'", layer);
        ASSERT_NE(q.room, nullptr) << q.w.failure;
        ASSERT_NE(q.id, 0);
        ASSERT_TRUE(q.room->room().choice());
        // (The pointer away from the words and the answers, then over the answers.)
        for (const auto& [x, y] : {std::pair{4, 4}, std::pair{320, 330}}) {
            q.w.point(x, y);
            const int chosen = q.room->strip_chosen();
            for (const auto& [on, back] :
                 {std::pair{"key:right", "key:left"}, std::pair{"key:pagedown", "key:pageup"},
                  std::pair{"mouse:wheel_down", "mouse:wheel_up"},
                  std::pair{"pad:dpad_right", "pad:dpad_left"}}) {
                ASSERT_EQ(q.page(), 0) << layer << ' ' << on;
                ASSERT_TRUE(q.press(on));
                EXPECT_EQ(q.page(), 1) << layer << ' ' << on;
                ASSERT_TRUE(q.press(back));
                EXPECT_EQ(q.page(), 0) << layer << ' ' << back;
            }
            EXPECT_EQ(q.room->strip_chosen(), chosen) << "the wheel turns the words' pages";
        }
        // A click on the words shows the next page, and one on the count's left arrow the last.
        const auto box = q.box();
        q.w.point(box.x + box.w / 2, box.y + box.h / 3);
        q.w.click();
        EXPECT_EQ(q.page(), 1);
        const auto count =
            q.w.run.session->renderer().text_width(q.w.run.session->font(), "<  2/9  >");
        q.w.point(box.x + box.w - count, box.y + box.h - 8);
        q.w.click();
        EXPECT_EQ(q.page(), 0);
        // None of it answers, and an answer among several is taken from any page.
        ASSERT_TRUE(q.room->room().choice());
        ASSERT_TRUE(q.press("key:return"));
        EXPECT_FALSE(q.room->room().choice());
    }
}

TEST(room_speech, the_one_answer_there_is_goes_through_the_pages_first) {
    long_question q("one_answer", "'Go on'");
    ASSERT_NE(q.room, nullptr) << q.w.failure;
    int presses = 0;
    for (; q.room->room().choice() && presses < 50; ++presses) {
        EXPECT_EQ(q.page(), presses);
        ASSERT_TRUE(q.press("key:return"));
    }
    EXPECT_GT(presses, 1) << "the words have more than one page";
    EXPECT_LT(presses, 50);
}

TEST(room_speech, the_speech_skip_key_shows_the_rest_of_long_words_before_it_ends_them) {
    const auto pack =
        script_copy("skip_pages", "", "r.say({by = 'wheel', text = string.rep('words ', 120)})");
    speech_run w("skip_pages", pack, "talk.input", 140);
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr) << w.failure;
    ASSERT_EQ(room->room().lines().size(), 1u);
    const auto id = room->room().lines()[0].id;
    int presses = 0;
    for (; room->room().line_up(id) && presses < 50; ++presses) {
        EXPECT_EQ(room->words_page(id), presses);
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:space"));
    }
    EXPECT_GT(presses, 1);
    EXPECT_LT(presses, 50);
}

TEST(room_speech, leaving_a_room_in_the_middle_of_its_talk_ends_the_talk) {
    const auto pack = talking_copy("leave");
    {
        auto script = text_of(pack / "scripts/wheel.lua");
        script += "\nss.on(\"talk_left\", function(e) ss.vars.add(\"left\", 1) end)\n"
                  "ss.on(\"talk_closed\", function(e) ss.vars.add(\"closed\", 1) end)\n";
        std::ofstream(pack / "scripts/wheel.lua", std::ios::binary) << script;
    }
    speech_run w("leave", pack, "talk.input", 140);
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr);
    w.point(235, 135);
    w.click();
    ASSERT_NE(talk_in(*room), nullptr);
    auto* const vars = w.run.game->mod_variables();
    ASSERT_NE(vars, nullptr);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    EXPECT_EQ(w.walk->screen_name(), "system_view");
    EXPECT_EQ((*vars)["mod.small-trade.left"], 1);
    EXPECT_EQ((*vars)["mod.small-trade.closed"], 1) << "the talk ended as a talk does";
}

TEST(room_speech, nothing_is_saved_while_a_room_is_in_the_stack) {
    const auto pack = talking_copy("saves");
    std::ofstream(pack / "rules/saving.json", std::ios::binary)
        << R"({"checkpoints": ["chart", "system_view", "talk", "trade"]})";
    speech_run w("saves", pack, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    EXPECT_TRUE(w.run.game->may_save_on("trade"));
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr);
    // (The talk shown in the room opens the trade page over it: no save is taken there.)
    w.point(235, 135);
    w.click();
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    const auto offers = talk_in(*room)->offers();
    for (int i = 0; i < static_cast<int>(offers.size()) - 2; ++i)
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:down"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_EQ(w.walk->screen_name(), "trade");
    EXPECT_FALSE(w.run.game->may_save_on("trade"));
    ASSERT_TRUE(long_ebb_tests::press_with(*w.walk, "key:left_alt", "key:g"));
    EXPECT_EQ(w.walk->screen_name(), "trade") << "no save dialog";
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    ASSERT_EQ(w.walk->screen_name(), "system_view");
    EXPECT_TRUE(w.run.game->may_save_on("system_view")) << "the room gone, saves come back";
}

TEST(room_speech, a_talk_a_room_shows_enters_a_room_over_it_and_goes_on_as_that_is_left) {
    const auto pack = talking_copy("nest");
    speech_run w("nest", pack, "talk.input", 140, true);
    auto* const room = w.enter();
    ASSERT_NE(room, nullptr);
    w.point(235, 135);
    w.click();
    ASSERT_EQ(w.walk->screen_name(), "talk");
    // (Go on, then the line that would enter the lamp wheel.)
    for (int round = 0; round < 2 && w.walk->screen_name() == "talk"; ++round) {
        auto* const page =
            dynamic_cast<screens::conversation_screen*>(w.run.session->screens().top());
        ASSERT_NE(page, nullptr);
        std::size_t pick = 0;
        const auto offers = page->offers();
        for (std::size_t i = 0; i < offers.size(); ++i)
            if (offers[i].find("wheel") != std::string::npos)
                pick = i;
        page->pick(pick);
        ASSERT_TRUE(w.walk->run_ticks(20));
    }
    int rooms = 0;
    for (std::size_t i = 0; i < w.run.session->screens().size(); ++i)
        rooms += dynamic_cast<room::screen*>(w.run.session->screens().at(i)) != nullptr;
    EXPECT_EQ(rooms, 2);
    ASSERT_EQ(w.walk->screen_name(), "room.lamp_wheel");
    // The room on top is left by its key: the talk is there again, over the first room.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    EXPECT_EQ(w.walk->screen_name(), "talk");
    EXPECT_EQ(w.room(), room);
}
