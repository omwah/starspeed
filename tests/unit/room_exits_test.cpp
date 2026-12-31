// Rooms entered by their entries and left by their exits, saved in and loaded back into, the trade
// page over a room, a talk's room_state: and the keys of the Settings for rooms. The set file's
// entries and exits and their refusals, the director's kept state read back (and a saved room
// damaged anywhere, refused and never a crash), a conversation's room_state: read and done, then
// small-trade's lamp hall and Pell's store room through their real screens: the way to the store
// room, Dobb's trade over the room, the save in the room and the load back into it.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence.h"
#include "games/common/sequence/sequence_screen.h"
#include "games/common/ui/control_schemes.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/campaign/wide_campaign.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/room/room_set.h"
#include "games/wide/room/room_state.h"
#include "games/wide/supply/sprite_json.h"
#include "input/recording.h"
#include "render/indexed_renderer.h"
#include "save/save.h"
#include "temp_root.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <random>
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

/// A set file of format 3 with `more` put after its objects (its other keys).
std::string set_with(const std::string& objects, const std::string& more = {}) {
    return R"({"format": 3, "space": [320, 200], "objects": [)" + objects + "]" + more + "}";
}

std::string refusal_of(const std::string& text) {
    const auto read = room::read_set(text, "rooms/test.json");
    return read ? std::string() : read.error().message;
}

/// A sprite of one frame for an actor: every tag an actor's costume needs, on frame 0.
std::shared_ptr<const animation::sprite_sheet> costume() {
    std::string tags;
    for (const auto tag : room::costume_needs)
        tags += std::string(tags.empty() ? "" : ", ") + "\"" + std::string(tag) +
                "\": {\"from\": 0, \"to\": 0}";
    auto read = supply::read_sprite(
        R"({"format": 1, "sheet": "a.png", "frames": [{"cut": [0, 0, 4, 8], "origin": [2, 7],
            "ticks": 1}], "tags": {)" +
            tags + "}}",
        "sprites/a.json",
        [](const std::string&) -> core::result<content::image> {
            content::image i;
            i.width = 4, i.height = 8;
            i.pixels.assign(32, 7);
            i.pal.emplace();
            return i;
        },
        {});
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return std::make_shared<const animation::sprite_sheet>(std::move(*read));
}

/// A director with a hotspot `door`, an object `lamp` of two states and the player's actor
/// `captain`, on a floor, from a set file of format 3 with the entries `left` and `right`.
struct small_room {
    room::room_set set;
    std::unique_ptr<room::director> d;
    small_room() {
        auto read = room::read_set(
            R"({"format": 3, "space": [320, 200],
                "objects": [
                  {"id": "door", "name": "Door", "area": {"box": [0, 50, 30, 100]},
                   "exit": "leave"},
                  {"id": "lamp", "name": "Lamp", "sprite": "a", "at": [160, 120],
                   "states": {"off": {"tag": "stand_s"}, "on": {"tag": "walk_s"}}, "state": "off"}],
                "walkable": [{"outline": [[10, 150], [310, 150], [310, 190], [10, 190]]}],
                "actors": [{"id": "captain", "costume": "a", "at": [160, 170], "player": true}],
                "entries": [{"id": "left", "at": [20, 180], "facing": "e"},
                            {"id": "right", "at": [300, 160]}]})",
            "rooms/small.json");
        EXPECT_TRUE(read) << (read ? "" : read.error().message);
        set = std::move(*read);
        room::room_setup s;
        s.space = {320, 200};
        s.seed = 5;
        s.sprite = [sheet = costume()](const std::string&)
            -> core::result<std::shared_ptr<const animation::sprite_sheet>> { return sheet; };
        d = std::make_unique<room::director>(std::move(s));
        EXPECT_TRUE(d->take_set(set));
    }
};

} // namespace

// ---- the set file -------------------------------------------------------------------------------

TEST(room_exits, a_set_of_format_3_gives_entries_and_exits) {
    small_room r;
    ASSERT_EQ(r.set.entries.size(), 2u);
    EXPECT_EQ(r.set.entries[0].id, "left");
    EXPECT_EQ(r.set.entries[0].x, 20);
    EXPECT_EQ(r.set.entries[0].faces, room::facing::e);
    EXPECT_FALSE(r.set.entries[1].faces) << "as the actor faces";
    ASSERT_NE(r.set.entry("right"), nullptr);
    EXPECT_EQ(r.set.entry("up"), nullptr);
    ASSERT_TRUE(r.set.objects[0].exit);
    EXPECT_TRUE(r.set.objects[0].exit->leave);
    EXPECT_FALSE(r.set.objects[1].exit);
    const auto other =
        room::read_set(set_with(R"({"id": "way", "name": "Way", "area": {"box": [0, 0, 9, 9]},
                                   "exit": {"room": "store_room", "entry": "hall"}})"),
                       "rooms/test.json");
    ASSERT_TRUE(other) << other.error().message;
    EXPECT_EQ(other->objects[0].exit, (room::exit_record{false, "store_room", "hall"}));
}

TEST(room_exits, what_is_wrong_with_entries_and_exits_is_refused_naming_the_place) {
    const std::string hotspot = R"({"id": "way", "name": "Way", "area": {"box": [0, 0, 9, 9]}})";
    const auto with_exit = [&](const std::string& exit) {
        auto one = hotspot;
        one.insert(one.size() - 1, ", \"exit\": " + exit);
        return one;
    };
    std::string many;
    for (int i = 0; i <= room::ceilings::entries; ++i)
        many += std::string(i ? ", " : "") + R"({"id": "e)" + std::to_string(i) +
                R"(", "at": [1, 1]})";
    const std::vector<std::pair<std::string, std::string>> cases{
        {R"({"format": 2, "objects": [)" + with_exit("\"leave\"") + "]}",
         "objects[0] (way): 'exit' came with the set file's format 3"},
        {R"({"format": 2, "entries": [{"id": "a", "at": [1, 1]}]})",
         "'entries' came with the set file's format 3"},
        {set_with(with_exit("\"back\"")), "'exit' must be \"leave\""},
        {set_with(with_exit("{\"entry\": \"a\"}")), "'exit' must be \"leave\""},
        {set_with(with_exit("{\"room\": \"Big\"}")), "'room' must be a name"},
        {set_with(with_exit("{\"room\": \"a\", \"entry\": 3}")), "'entry' must be a name"},
        {set_with(with_exit("{\"room\": \"a\", \"door\": \"b\"}")), "'door'"},
        {set_with("", R"(, "entries": [])"), "'entries' must be a list of 1 to 256"},
        {set_with("", R"(, "entries": [{"id": "a"}])"), "'at' is needed"},
        {set_with("", R"(, "entries": [{"at": [1, 1]}])"), "'id' is needed"},
        {set_with("", R"(, "entries": [{"id": "a", "at": [1, 1]}, {"id": "a", "at": [2, 2]}])"),
         "entries[1]: there is an entry with the id 'a' already"},
        {set_with("", R"(, "entries": [{"id": "a", "at": [1, 1], "facing": "up"}])"),
         "'facing' must be one of"},
        {set_with("", R"(, "entries": [{"id": "a", "at": [1, 99999999]}])"), "'at' must be"},
        {set_with("", R"(, "entries": [{"id": "a", "at": [1, 1], "door": 1}])"), "'door'"},
        {set_with("", R"(, "entries": [)" + many + "]"), "1 to 256 entries"},
    };
    for (const auto& [text, want] : cases) {
        const auto said = refusal_of(text);
        EXPECT_NE(said.find("rooms/test.json"), std::string::npos) << text << "\n" << said;
        EXPECT_NE(said.find(want), std::string::npos)
            << text.substr(0, 200) << "\nsaid: " << said << "\nwanted: " << want;
    }
}

// ---- entering by an entry, and what a saved game keeps of a room ---------------------------------

TEST(room_exits, an_entry_puts_the_players_actor_at_its_place_facing_its_way) {
    small_room r;
    const int captain = r.d->find("captain");
    ASSERT_TRUE(r.d->enter_by(r.set, "left"));
    EXPECT_EQ(r.d->entry(), "left");
    EXPECT_EQ(r.d->at(captain).record.x, 20);
    EXPECT_EQ(r.d->at(captain).record.y, 180);
    EXPECT_EQ(r.d->at(captain).faces, room::facing::e);
    small_room other;
    ASSERT_TRUE(other.d->enter_by(other.set, "right"));
    EXPECT_EQ(other.d->at(captain).faces, room::facing::s) << "as the set file has it";
    const auto none = other.d->enter_by(other.set, "up");
    ASSERT_FALSE(none);
    EXPECT_NE(none.error().message.find("no entry 'up'"), std::string::npos);
}

TEST(room_exits, a_rooms_kept_state_comes_back_as_it_was_and_the_same_numbers_follow) {
    small_room r;
    const int lamp = r.d->find("lamp"), captain = r.d->find("captain"), door = r.d->find("door");
    ASSERT_TRUE(r.d->enter_by(r.set, "left"));
    ASSERT_TRUE(r.d->set_state(lamp, "on"));
    r.d->show(door, false);
    r.d->rename(lamp, "A lit lamp");
    ASSERT_TRUE(r.d->walk(captain, 200, 170, false));
    for (int t = 0; t < 30; ++t)
        r.d->step();
    static_cast<void>(r.d->random(100));
    const auto kept = r.d->kept();
    // (Through the JSON a saved game holds, as written and read back.)
    const auto read = room::kept_from_json(nlohmann::json::parse(room::kept_json(kept).dump()));
    ASSERT_TRUE(read) << read.error().message;
    small_room back;
    back.d->restore(*read);
    EXPECT_TRUE(back.d->restored());
    EXPECT_EQ(back.d->entry(), "left");
    EXPECT_EQ(back.d->tick(), r.d->tick());
    EXPECT_EQ(back.d->at(lamp).state, "on");
    EXPECT_EQ(std::string(back.d->at(lamp).figure->tag()), "walk_s");
    EXPECT_FALSE(back.d->at(door).record.shown);
    EXPECT_EQ(back.d->at(lamp).record.name, "A lit lamp");
    EXPECT_EQ(back.d->at(captain).record.x, r.d->at(captain).record.x);
    EXPECT_EQ(back.d->at(captain).record.y, r.d->at(captain).record.y);
    EXPECT_EQ(back.d->at(captain).faces, r.d->at(captain).faces);
    EXPECT_FALSE(back.d->moving(captain)) << "a walk is not kept: it stands where it was";
    for (int i = 0; i < 20; ++i)
        EXPECT_EQ(back.d->random(1000), r.d->random(1000));
    // An object made after the load, by the script, takes what was kept of it as it is made.
    room::kept_room later;
    later.objects["late"] = {"", false, 40, 41, std::string("Late"), std::nullopt};
    small_room third;
    third.d->restore(later);
    const auto made = third.d->add(*room::read_object(
        nlohmann::json::parse(R"({"id": "late", "name": "Made", "area": {"box": [0, 0, 5, 5]}})"),
        "test", "the object"));
    ASSERT_TRUE(made);
    EXPECT_FALSE(third.d->at(*made).record.shown);
    EXPECT_EQ(third.d->at(*made).record.x, 40);
    EXPECT_EQ(third.d->at(*made).record.name, "Late");
}

TEST(room_exits, every_text_a_room_keeps_is_saved_and_read_back_by_one_rule) {
    // (What a saved game keeps of a room is judged on saving as on loading: what can be written
    // reads back as it was, and what a load would refuse is not saved.)
    std::string longest;
    for (int i = 0; i < room::ceilings::letters; ++i)
        longest += "\xf0\x9f\x98\x80"; // (four bytes a letter: 16000 bytes)
    room::kept_room kept;
    kept.tick = 3;
    kept.entry = "abcdefghijklmnopqrstuvwx"; // (24 letters, a name's most)
    kept.objects["lamp"] = {"abcdefghijklmnopqrstuvwx", true, 1, 2, longest, {}};
    kept.objects["door"] = {"", false, -65536, 65536, std::string("\xc3\xa9 d\xe2\x82\xac"),
                            room::facing::nw};
    const nlohmann::json args{{"words", longest}, {"more", {"\xe2\x82\xac", 1, true}}};
    const nlohmann::json saved{{"name", "abcdefghijklmnopqrstuvwx"},
                               {"args", args},
                               {"state", room::kept_json(kept)}};
    const auto read = common::read_saved_room(nlohmann::json::parse(saved.dump()));
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->name, "abcdefghijklmnopqrstuvwx");
    EXPECT_EQ(nlohmann::json::parse(read->args), args);
    EXPECT_EQ(read->state->entry, kept.entry);
    EXPECT_EQ(read->state->objects.at("lamp").name, longest);
    EXPECT_EQ(read->state->objects.at("lamp").state, "abcdefghijklmnopqrstuvwx");
    EXPECT_EQ(read->state->objects.at("door").name, kept.objects["door"].name);
    // A name of bytes that are no UTF-8 (which o:set_name refuses) cannot be written as JSON: it
    // is written so that reading it refuses it, and so the save is refused, not the load.
    for (const std::string& hostile :
         {std::string(16000, '\x80'), std::string("A\xff lamp"), std::string("\xed\xa0\x80"),
          std::string("\xc0\xaf"), std::string("\xf4\x90\x80\x80"), std::string("\xe2\x82")}) {
        EXPECT_FALSE(room::utf8_text(hostile));
        room::kept_room bad;
        bad.objects["lamp"] = {"", true, 1, 2, hostile, {}};
        std::string text;
        ASSERT_NO_THROW(text = room::kept_json(bad).dump());
        EXPECT_FALSE(room::kept_from_json(nlohmann::json::parse(text)));
        const nlohmann::json whole{{"name", "a"}, {"state", room::kept_json(bad)}};
        EXPECT_FALSE(common::read_saved_room(whole));
    }
    // A name one letter too long, as o:set_name refuses it.
    room::kept_room over;
    over.objects["lamp"] = {"", true, 1, 2, longest + "x", {}};
    EXPECT_FALSE(room::kept_from_json(room::kept_json(over)));
    // A saved tick past what 32 bits hold: a room played for more than a year of ticks.
    for (const long long tick : {2147483648LL, 9223372036854775807LL}) {
        auto j = room::kept_json(kept);
        j["tick"] = tick;
        const auto t = room::kept_from_json(j);
        ASSERT_TRUE(t) << tick << ": " << t.error().message;
        EXPECT_EQ(t->tick, tick);
    }
    auto past = room::kept_json(kept);
    past["tick"] = 9223372036854775808ULL;
    EXPECT_FALSE(room::kept_from_json(past));
}

TEST(room_exits, a_saved_game_too_deep_is_refused_as_it_is_read_and_never_breaks_the_program) {
    const auto deep = [](int n) { return std::string(n, '[') + std::string(n, ']'); };
    EXPECT_TRUE(save::parse_text("{\"a\": " + deep(save::most_nesting - 1) + "}"));
    for (const int n : {save::most_nesting, 100000, 2000000}) {
        const auto read = save::parse_text("{\"a\": " + deep(n) + "}");
        ASSERT_FALSE(read) << n;
        EXPECT_NE(read.error().message.find("256 deep"), std::string::npos)
            << read.error().message;
    }
    // (Brackets in words are no depth.)
    EXPECT_TRUE(save::parse_text("{\"a\": \"" + std::string(5000, '[') + "\\\"[\"}"));
    // A saved room's depth is judged before it is written out to be measured.
    for (const char* key : {"args", "zzz"}) {
        const auto doc = nlohmann::json::parse(
            std::string(R"({"name": "a", "state": {"tick": 0, "random": 1, "objects": {}}, ")") +
                key + "\": " + deep(200000) + "}",
            nullptr, false);
        ASSERT_FALSE(doc.is_discarded());
        const auto read = common::read_saved_room(doc);
        ASSERT_FALSE(read) << key;
        EXPECT_NE(read.error().message.find("deep"), std::string::npos) << read.error().message;
    }
}

TEST(room_exits, a_saved_rooms_state_that_is_wrong_is_refused_naming_the_place) {
    const std::vector<std::pair<std::string, std::string>> cases{
        {R"([])", "it must be an object"},
        {R"({"tick": 0, "random": 1})", "'objects' must be an object"},
        {R"({"tick": -1, "random": 1, "objects": {}})", "'tick' must be"},
        {R"({"tick": 0, "random": 4294967296, "objects": {}})", "'random' must be"},
        {R"({"tick": 0, "random": 1, "objects": {}, "more": 1})", "nothing called 'more'"},
        {R"({"tick": 0, "random": 1, "entry": "Up", "objects": {}})", "'entry' must be"},
        {R"({"tick": 0, "random": 1, "objects": {"A": {}}})", "is not an object's id"},
        {R"({"tick": 0, "random": 1, "objects": {"a": {"at": [1]}}})", ".at must be"},
        {R"({"tick": 0, "random": 1, "objects": {"a": {"at": [1, 1], "shown": 1}}})",
         ".shown must be"},
        {R"({"tick": 0, "random": 1, "objects": {"a": {"at": [1, 1], "state": ""}}})",
         ".state must be"},
        {R"({"tick": 0, "random": 1, "objects": {"a": {"at": [1, 1], "facing": "up"}}})",
         ".facing must be"},
        {R"({"tick": 0, "random": 1, "objects": {"a": {"at": [1, 1], "name": ""}}})",
         ".name must be"},
        {R"({"tick": 0, "random": 1, "objects": {"a": {"at": [1, 1], "size": 2}}})",
         "nothing called 'size'"},
    };
    for (const auto& [text, want] : cases) {
        const auto read = room::kept_from_json(nlohmann::json::parse(text));
        ASSERT_FALSE(read) << text;
        EXPECT_NE(read.error().message.find(want), std::string::npos)
            << text << "\nsaid: " << read.error().message << "\nwanted: " << want;
    }
    // A saved room as a whole: its name, its arguments (not too deep) and its state.
    std::string deep = "1";
    for (int i = 0; i < 80; ++i)
        deep = "[" + deep + "]";
    const std::vector<std::pair<std::string, std::string>> rooms{
        {R"({"name": "Big", "state": {"tick": 0, "random": 1, "objects": {}}})",
         "\"name\" must be"},
        {R"({"name": "a", "args": 3, "state": {"tick": 0, "random": 1, "objects": {}}})",
         "\"args\" must be"},
        {R"({"name": "a", "args": )" + deep +
             R"(, "state": {"tick": 0, "random": 1, "objects": {}}})",
         "deep"},
        {R"({"name": "a"})", "\"state\" is needed"},
        {R"({"name": "a", "state": {}, "more": 1})", "nothing called 'more'"},
        {R"({"name": "a", "args": [")" + std::string(2u << 20, 'x') +
             R"("], "state": {"tick": 0, "random": 1, "objects": {}}})",
         "1 MiB"},
    };
    for (const auto& [text, want] : rooms) {
        const auto read = common::read_saved_room(nlohmann::json::parse(text));
        ASSERT_FALSE(read) << text.substr(0, 120);
        EXPECT_NE(read.error().message.find(want), std::string::npos)
            << text.substr(0, 120) << "\nsaid: " << read.error().message << "\nwanted: " << want;
    }
}

TEST(room_exits, a_saved_room_spoilt_anywhere_is_read_or_refused_and_never_breaks_the_program) {
    small_room r;
    ASSERT_TRUE(r.d->enter_by(r.set, "left"));
    const auto good = nlohmann::json{{"name", "small"},
                                     {"args", {{"from", 3}, {"list", {1, 2, "three"}}}},
                                     {"state", room::kept_json(r.d->kept())}};
    const std::string text = good.dump();
    std::mt19937 chance(20261219);
    const std::string bytes = "{}[]\",:0123456789-.eEtrufalsn \\\x80\xff";
    int read = 0, refused = 0;
    for (int round = 0; round < 3000; ++round) {
        std::string spoilt = text;
        const int changes = 1 + static_cast<int>(chance() % 4);
        for (int c = 0; c < changes && !spoilt.empty(); ++c) {
            const auto at = chance() % spoilt.size();
            switch (chance() % 3) {
            case 0:
                spoilt[at] = bytes[chance() % bytes.size()];
                break;
            case 1:
                spoilt.erase(at, 1 + chance() % 8);
                break;
            default:
                spoilt.insert(at, 1, bytes[chance() % bytes.size()]);
                break;
            }
        }
        const auto doc = nlohmann::json::parse(spoilt, nullptr, false);
        if (doc.is_discarded())
            continue;
        const auto saved = common::read_saved_room(doc);
        if (!saved) {
            ++refused;
            continue;
        }
        ++read;
        // (What is read can be applied to a room whatever it holds.)
        small_room back;
        back.d->restore(*saved->state);
        for (int t = 0; t < 3; ++t)
            back.d->step();
    }
    EXPECT_GT(read, 0);
    EXPECT_GT(refused, 0);
}

// ---- a talk's room_state: -----------------------------------------------------------------------

TEST(room_exits, room_state_reads_each_of_its_forms_and_refuses_the_rest) {
    using kind = room::room_state_action::kind;
    const auto set = room::read_room_state("met=12");
    ASSERT_TRUE(set);
    EXPECT_EQ(set->what, kind::set);
    EXPECT_EQ(set->name, "met");
    EXPECT_EQ(set->number, 12);
    EXPECT_EQ(room::read_room_state("met=-5")->number, -5);
    EXPECT_EQ(room::read_room_state("state:lamp:on")->value, "on");
    EXPECT_EQ(room::read_room_state("show:lamp")->what, kind::show);
    EXPECT_EQ(room::read_room_state("hide:lamp")->what, kind::hide);
    const auto place = room::read_room_state("place:lamp:10,-20");
    ASSERT_TRUE(place);
    EXPECT_EQ(place->x, 10);
    EXPECT_EQ(place->y, -20);
    EXPECT_EQ(room::read_room_state("walk:keeper:30,40")->y, 40);
    EXPECT_EQ(room::read_room_state("walk:keeper:ledger")->value, "ledger");
    EXPECT_EQ(room::read_room_state("face:keeper:nw")->way, room::facing::nw);
    for (const char* wrong :
         {"", "met", "Met=1", "met=", "met=1.5", "met=99999999999", "met=x", "state:lamp",
          "state:Lamp:on", "show:lamp:on", "place:lamp:1", "place:lamp:1,2,3",
          "place:lamp:999999,1", "walk:keeper", "walk:keeper:Ledger", "face:keeper:up",
          "turn:keeper:n", "hide:"}) {
        const auto read = room::read_room_state(wrong);
        EXPECT_FALSE(read) << wrong;
        if (!read) {
            EXPECT_EQ(read.error().message.rfind("room_state:", 0), 0u) << read.error().message;
        }
    }
}

TEST(room_exits, room_state_sets_a_rooms_variable_and_acts_on_its_objects) {
    small_room r;
    std::map<std::string, std::int64_t> vars;
    const int lamp = r.d->find("lamp"), captain = r.d->find("captain"), door = r.d->find("door");
    const auto act = [&](const char* arg) {
        const auto read = room::read_room_state(arg);
        EXPECT_TRUE(read) << arg;
        return room::apply_room_state(*read, *r.d, "small", &vars);
    };
    ASSERT_TRUE(act("met=3"));
    EXPECT_EQ(vars["room.small.met"], 3);
    EXPECT_EQ(room::room_variable("small", "met"), "room.small.met");
    ASSERT_TRUE(act("state:lamp:on"));
    EXPECT_EQ(r.d->at(lamp).state, "on");
    ASSERT_TRUE(act("hide:door"));
    EXPECT_FALSE(r.d->at(door).record.shown);
    ASSERT_TRUE(act("show:door"));
    EXPECT_TRUE(r.d->at(door).record.shown);
    ASSERT_TRUE(act("face:captain:w"));
    EXPECT_EQ(r.d->at(captain).faces, room::facing::w);
    ASSERT_TRUE(act("walk:captain:300,170"));
    EXPECT_TRUE(r.d->moving(captain));
    ASSERT_TRUE(act("place:captain:100,160"));
    EXPECT_FALSE(r.d->moving(captain));
    EXPECT_EQ(r.d->at(captain).record.x, 100);
    // What the room has not, or cannot do, does nothing and says why.
    EXPECT_FALSE(act("state:lamp:dim"));
    EXPECT_FALSE(act("hide:window"));
    EXPECT_FALSE(act("face:lamp:n"));
    EXPECT_FALSE(act("walk:lamp:10,10"));
    EXPECT_FALSE(act("walk:captain:window"));
    const auto read = room::read_room_state("met=1");
    EXPECT_FALSE(room::apply_room_state(*read, *r.d, "small", nullptr)) << "no game";
}

// ---- menus and sequences ------------------------------------------------------------------------

TEST(room_exits, a_menu_line_and_a_sequence_step_enter_a_room_by_an_entry) {
    const auto menus = sequence::read_menus(
        R"({"first": "main", "pages": {"main": {"choices": [
            {"label": "Store", "action": "room", "room": "store_room", "entry": "hall"},
            {"label": "Wheel", "action": "room", "room": "lamp_wheel"}]}}})",
        "menus.json");
    ASSERT_TRUE(menus) << menus.error().message;
    const auto& choices = menus->page("main")->choices;
    EXPECT_EQ(choices[0].what, sequence::menu_choice::action::room);
    EXPECT_EQ(choices[0].target, "store_room");
    EXPECT_EQ(choices[0].entry, "hall");
    EXPECT_TRUE(choices[1].entry.empty());
    for (const auto& [line, want] :
         std::vector<std::pair<std::string, std::string>>{
             {R"({"label": "A", "action": "room"})", "'room'"},
             {R"({"label": "A", "action": "room", "room": "x", "page": "p"})", "takes no 'page'"},
             {R"({"label": "A", "action": "menu", "page": "p", "entry": "e"})",
              "takes no 'entry'"}}) {
        const auto wrong = sequence::read_menus(
            R"({"first": "main", "pages": {"main": {"choices": [)" + line + "]}}}", "menus.json");
        ASSERT_FALSE(wrong) << line;
        EXPECT_NE(wrong.error().message.find(want), std::string::npos) << wrong.error().message;
    }
    const auto steps = sequence::read_sequence(
        R"({"steps": [{"room": "store_room", "entry": "hall"}, {"text": "after"}]})",
        "sequences/s.json");
    ASSERT_TRUE(steps) << steps.error().message;
    EXPECT_EQ(steps->steps[0].what, sequence::step::kind::room);
    EXPECT_EQ(steps->steps[0].entry, "hall");
    // The step enters the room over the sequence, which goes on at the next step as it is left.
    std::vector<std::pair<std::string, std::string>> asked;
    sequence::sequence_screen screen(
        "sequence.s", *steps, nullptr, {},
        [&asked](std::string_view name, std::string_view entry) -> std::unique_ptr<ui::screen> {
            asked.emplace_back(name, entry);
            return nullptr;
        });
    EXPECT_FALSE(screen.finished());
}

// ---- small-trade's rooms through their real screens --------------------------------------------

namespace {

std::pair<int, int> pixels_of(int x, int y) {
    return {x * 2, y * 2};
}

/// small-trade (or a copy) played as the launcher plays it, by its recording `recording` to its
/// tick `until` (none: its end), with the seed it says.
struct store_run {
    long_ebb_tests::long_ebb_run run;
    std::optional<headless_run> walk;
    fs::path saves;
    int rooms_left = 0;
    std::string failure;
    store_run(const std::string& name, const fs::path& pack, const std::string& recording,
              std::optional<std::uint64_t> until = std::nullopt)
        : run(test_files::temp_root() / ("room_exits_" + name), pack.string()),
          saves(test_files::temp_root() / ("room_exits_" + name)) {
        const auto file = example / "recordings" / recording;
        auto played = input::parse_recording(text_of(file), file.string());
        EXPECT_TRUE(played) << played.error().message;
        if (!played)
            return;
        if (until) {
            std::erase_if(played->steps,
                          [&](const input::recorded_step& s) { return s.tick >= *until; });
            played->end = *until;
        }
        run.request.intro = played->intro;
        EXPECT_TRUE(run.start());
        if (!run.session)
            return;
        // (On the menus' pages it was recorded with, as the program replays it.)
        run.preferences->change(
            [&](settings::settings& s) { s.menus.new_pages = played->new_menus; });
        run.game->set_room_done([this](const room::screen& s) {
            ++rooms_left;
            failure = s.failure();
        });
        run.host->random().seed(played->seed);
        walk.emplace(*run.session, [this] { return run.game->state_hash(); });
        EXPECT_TRUE(walk->play(*played));
    }
    room::screen* room() const {
        return run.session ? dynamic_cast<room::screen*>(run.session->screens().top()) : nullptr;
    }
    std::int64_t variable(const std::string& name) const {
        auto* vars = run.game->mod_variables();
        const auto at = vars ? vars->find(name) : decltype(vars->end()){};
        return vars && at != vars->end() ? at->second : 0;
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
    /// Runs until the room on top waits for the player, `ticks` at the most.
    bool to_rest(int ticks = 2000) {
        for (int t = 0; t < ticks; ++t) {
            if (room() && room()->waits_for_player())
                return true;
            if (!walk->run_ticks(1))
                return false;
        }
        return room() && room()->waits_for_player();
    }
    /// Enters `name` by `entry` over what is on display, as a script's request would.
    room::screen* enter(const std::string& name, const std::string& entry = {}) {
        std::string why;
        auto made = run.game->make_room(name, "", why, {entry, 0, nullptr});
        EXPECT_TRUE(made) << why;
        if (!made)
            return nullptr;
        run.session->screens().push(std::move(made));
        walk->run_ticks(2);
        return room();
    }
};

/// A copy of small-trade to change, in a folder of this test's.
fs::path copy_of(const std::string& name) {
    const fs::path dir = test_files::temp_root() / ("room_exits_pack_" + name) / "small-trade";
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    fs::copy(example, dir, fs::copy_options::recursive);
    return dir;
}

void replace_in(const fs::path& file, const std::string& from, const std::string& to) {
    auto text = text_of(file);
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    text.replace(at, from.size(), to);
    std::ofstream(file, std::ios::binary) << text;
}

} // namespace

TEST(room_exits, the_way_at_the_halls_edge_goes_on_to_the_store_room_by_its_entry_and_back) {
    // (store.input to the tick before the way is clicked: the lamp hall is up, from Pell's talk.)
    store_run w("way", example, "store.input", 300);
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "room.lamp_wheel");
    const auto under = w.run.session->screens().size() - 1;
    // The way, a hotspot whose exit names the store room: the captain walks to it, and the room
    // goes on to the store room in the lamp hall's place, the talk still under it.
    w.point(626, 280);
    w.click();
    for (int t = 0; t < 400 && w.walk->screen_name() == "room.lamp_wheel"; ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_EQ(w.walk->screen_name(), "room.store_room");
    EXPECT_EQ(w.run.session->screens().size(), under + 1);
    EXPECT_EQ(w.rooms_left, 1);
    EXPECT_TRUE(w.failure.empty()) << w.failure;
    auto* const store = w.room();
    ASSERT_NE(store, nullptr);
    EXPECT_EQ(store->room().entry(), "hall");
    const int captain = store->room().player();
    EXPECT_EQ(store->room().at(captain).record.x, 100);
    EXPECT_EQ(store->room().at(captain).record.y, 322);
    EXPECT_EQ(store->room().at(captain).faces, room::facing::e);
    // Its doorway goes back to the lamp hall by its entry "store": the captain at the way.
    ASSERT_TRUE(w.to_rest());
    EXPECT_EQ(w.variable("room.store_room.visits"), 1) << "its own variable, kept with the game";
    w.point(88, 190);
    w.click();
    for (int t = 0; t < 400 && w.walk->screen_name() == "room.store_room"; ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_EQ(w.walk->screen_name(), "room.lamp_wheel");
    auto* const hall = w.room();
    ASSERT_NE(hall, nullptr);
    EXPECT_EQ(hall->room().entry(), "store");
    EXPECT_EQ(hall->room().at(hall->room().player()).record.x, 596);
    // Escape leaves the lamp hall for what it was first entered from: Pell's talk.
    ASSERT_TRUE(w.to_rest());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    EXPECT_EQ(w.walk->screen_name(), "talk");
    EXPECT_EQ(w.run.session->screens().size(), under);
}

TEST(room_exits, dobb_trades_over_the_room_and_is_told_of_the_deal) {
    // (store.input to the tick after the trade page is closed: one deal was made.)
    store_run w("trade", example, "store.input", 1062);
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "room.store_room");
    auto* const store = w.room();
    ASSERT_NE(store, nullptr);
    const int keeper = store->room().find("keeper");
    // His on_trade sent him along the counter; the thread goes on with the deals made.
    ASSERT_TRUE(w.walk->run_ticks(2));
    EXPECT_TRUE(store->room().moving(keeper));
    ASSERT_FALSE(store->room().lines().empty());
    EXPECT_EQ(store->room().lines().back().text, "Pleasure doing business.");
}

TEST(room_exits, the_game_is_saved_in_the_store_room_and_loads_back_into_it_as_it_stood) {
    store_run w("save", example, "store.input");
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "room.store_room");
    // The saved game resumes at the page of Quay with the room over it.
    const auto saved = nlohmann::json::parse(text_of(w.saves / "room.json"), nullptr, false);
    ASSERT_FALSE(saved.is_discarded());
    EXPECT_EQ(saved["resume"]["screen"], "system_view");
    EXPECT_EQ(saved["resume"]["room"]["name"], "store_room");
    const auto& kept = saved["resume"]["room"]["state"];
    EXPECT_EQ(kept["entry"], "hall");
    EXPECT_EQ(kept["objects"]["keeper"]["at"], nlohmann::json::array({420, 290}));
    EXPECT_EQ(kept["objects"]["captain"]["at"], nlohmann::json::array({500, 316}));
    // Loaded, the store room stands as it was saved, over the page of Quay; its function ran
    // again (r.loaded) and counted no visit.
    const auto names = w.run.session->screens().names();
    ASSERT_EQ(names.size(), 2u);
    EXPECT_EQ(names[0], "system_view");
    auto* const store = w.room();
    ASSERT_NE(store, nullptr);
    EXPECT_TRUE(store->room().restored());
    EXPECT_EQ(store->room().entry(), "hall");
    const int keeper = store->room().find("keeper");
    EXPECT_EQ(store->room().at(keeper).record.x, 420);
    EXPECT_EQ(store->room().at(keeper).faces, room::facing::w);
    EXPECT_EQ(w.variable("room.store_room.visits"), 1);
    ASSERT_FALSE(store->room().captions().empty());
    EXPECT_EQ(store->room().captions().back().text,
              "Dobb's ledger: the captain has come by 1 time.");
    // Escape leaves it for the page the game resumed at.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    EXPECT_EQ(w.walk->screen_name(), "system_view");
    // The same save loaded again by the game: the same room.
    auto again = w.run.game->load_saved_game(w.saves / "room.json");
    ASSERT_TRUE(again) << again.error().message;
}

TEST(room_exits, a_save_asked_for_while_a_handler_blocks_waits_for_the_room_to_rest) {
    store_run w("held", example, "store.input", 500);
    ASSERT_TRUE(w.walk);
    ASSERT_TRUE(w.to_rest());
    auto* const store = w.room();
    ASSERT_NE(store, nullptr);
    // The shelves: the captain walks there and says what is on them (the handler blocks).
    w.point(272, 150);
    w.click();
    for (int t = 0; t < 400 && !store->blocked(); ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_TRUE(store->blocked());
    EXPECT_FALSE(store->at_rest());
    ASSERT_TRUE(long_ebb_tests::press_with(*w.walk, "key:left_alt", "key:g"));
    EXPECT_EQ(w.walk->screen_name(), "room.store_room") << "no dialog yet";
    EXPECT_TRUE(store->save_held());
    // As the words end, the room is at rest, and the dialog comes up.
    for (int t = 0; t < 600 && w.walk->screen_name() == "room.store_room"; ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_EQ(w.walk->screen_name(), "file_dialog");
}

TEST(room_exits, a_game_that_names_no_room_inside_a_checkpoint_is_not_saved_in_one) {
    const auto pack = copy_of("unsaved");
    std::ofstream(pack / "rules/saving.json", std::ios::binary)
        << R"({"checkpoints": ["chart", "system_view"]})";
    store_run w("unsaved", pack, "store.input", 500);
    ASSERT_TRUE(w.walk);
    ASSERT_TRUE(w.to_rest());
    EXPECT_FALSE(w.run.game->may_save_on("room"));
    ASSERT_TRUE(long_ebb_tests::press_with(*w.walk, "key:left_alt", "key:g"));
    EXPECT_EQ(w.walk->screen_name(), "room.store_room") << "no dialog";
    ASSERT_TRUE(w.walk->run_ticks(5));
    EXPECT_EQ(w.walk->screen_name(), "room.store_room");
    // ... and refuses a saved game made in a room, naming why.
    const auto other = store_run("unsaved_load", example, "store.input");
    const auto file = test_files::temp_root() / "room_exits_unsaved_load" / "room.json";
    ASSERT_TRUE(fs::exists(file));
    const auto loaded = w.run.game->load_saved_game(file);
    ASSERT_FALSE(loaded);
    EXPECT_NE(loaded.error().message.find("\"room\": this game does not resume a room"),
              std::string::npos)
        << loaded.error().message;
}

TEST(room_exits, a_saved_game_whose_room_is_spoilt_is_refused_and_changes_nothing) {
    store_run w("spoilt", example, "store.input");
    ASSERT_TRUE(w.walk);
    const auto good = nlohmann::json::parse(text_of(w.saves / "room.json"));
    const auto before = w.run.game->state_hash();
    const std::vector<std::pair<std::function<void(nlohmann::json&)>, std::string>> spoils{
        {[](nlohmann::json& d) { d["resume"]["room"]["state"]["tick"] = "x"; }, "'tick'"},
        {[](nlohmann::json& d) { d["resume"]["room"]["name"] = 7; }, "\"name\""},
        {[](nlohmann::json& d) { d["resume"]["room"] = nlohmann::json::array(); }, "object"},
        {[](nlohmann::json& d) {
             d["resume"]["room"]["state"]["objects"]["keeper"]["at"] = {1, 99999999};
         },
         ".at must be"},
    };
    for (const auto& [spoil, want] : spoils) {
        auto doc = good;
        spoil(doc);
        const auto file = w.saves / "spoilt.json";
        std::ofstream(file, std::ios::binary) << doc.dump();
        const auto loaded = w.run.game->load_saved_game(file);
        ASSERT_FALSE(loaded) << doc["resume"].dump().substr(0, 200);
        EXPECT_NE(loaded.error().message.find(want), std::string::npos) << loaded.error().message;
        EXPECT_EQ(w.run.game->state_hash(), before) << "a refused load changes nothing";
    }
    // A room the game has no script for is not entered: the game loads at the checkpoint.
    auto doc = good;
    doc["resume"]["room"]["name"] = "no_such_room";
    std::ofstream(w.saves / "gone.json", std::ios::binary) << doc.dump();
    const auto loaded = w.run.game->load_saved_game(w.saves / "gone.json");
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ((*loaded)->name(), "system_view");
}

TEST(room_exits, a_talk_in_the_room_changes_it_by_room_state) {
    // Dobb says Pell's talk (species 2), whose list's first line now changes the store room.
    const auto pack = copy_of("state");
    replace_in(pack / "scripts/wheel.lua", "ss.room(\"store_room\", function(r, args)",
               "ss.room(\"store_room\", { talks = { dobb = { by = \"keeper\", species = 2 } } }, "
               "function(r, args)");
    replace_in(pack / "scripts/wheel.lua", "  function keeper:on_click()\n",
               "  function keeper:on_click()\n    r.talk(\"dobb\")\n    do return end\n");
    replace_in(pack / "dialog/quayfolk.json", R"({"text": 0, "target": "wares"})",
               R"({"text": 0, "target": "wares", "actions": ["room_state:asked=4",
                  "room_state:hide:ledger", "room_state:face:captain:e",
                  "room_state:walk:keeper:420,290"]})");
    store_run w("state", pack, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    auto* const store = w.enter("store_room", "hall");
    ASSERT_NE(store, nullptr);
    ASSERT_TRUE(w.to_rest());
    w.point(520, 250);
    w.click();
    for (int t = 0; t < 600 && !store->talk(); ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_NE(store->talk(), nullptr);
    // Its first node goes on; then the list's first line ("What does the quay want?").
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_TRUE(w.walk->run_ticks(1));
    const auto& d = store->room();
    EXPECT_EQ(w.variable("room.store_room.asked"), 4);
    EXPECT_FALSE(d.at(d.find("ledger")).record.shown);
    EXPECT_EQ(d.at(d.player()).faces, room::facing::e);
    EXPECT_TRUE(d.moving(d.find("keeper")));
    EXPECT_EQ(w.walk->screen_name(), "room.store_room");
}

TEST(room_exits, a_room_visited_opens_over_the_one_that_waits_and_which_is_as_it_was_after) {
    const auto pack = copy_of("visit");
    auto script = text_of(pack / "scripts/wheel.lua");
    script += R"(
ss.room("outer", { set = false }, function(r, args)
  r.set_var("before", 1)
  r.visit("inner", { args = { n = 7 } })
  r.set_var("after", 1)
end)
ss.room("inner", { set = false }, function(r, args)
  r.set_var("given", args.n)
  r.hold()
end)
ss.room("next", { set = false }, function(r, args) end)
ss.room("deep", { set = false }, function(r, args)
  ss.vars.add("deep", 1)
  r.visit("deep")
end)
)";
    std::ofstream(pack / "scripts/wheel.lua", std::ios::binary) << script;
    store_run w("visit", pack, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    const auto under = w.walk->screen_name();
    ASSERT_NE(w.enter("outer"), nullptr);
    ASSERT_TRUE(w.walk->run_ticks(3));
    const auto& screens = w.run.session->screens();
    const auto* const outer = dynamic_cast<const room::screen*>(screens.at(screens.size() - 2));
    ASSERT_NE(outer, nullptr);
    ASSERT_EQ(w.walk->screen_name(), "room.inner");
    EXPECT_EQ(w.variable("room.inner.given"), 7);
    EXPECT_EQ(w.variable("room.outer.before"), 1);
    EXPECT_EQ(w.variable("room.outer.after"), 0);
    EXPECT_FALSE(outer->at_rest());
    EXPECT_FALSE(w.run.game->room_save_refusal().empty()) << "no save in a room over a room";
    // The Pause menu there shows Save game greyed, and says why where it is chosen all the same.
    ASSERT_TRUE(w.to_rest());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    const auto* const menu =
        dynamic_cast<const games::screens::cockpit_menu_screen*>(screens.at(screens.size() - 1));
    ASSERT_NE(menu, nullptr) << w.walk->screen_name();
    ASSERT_GE(menu->items().size(), 3u);
    EXPECT_EQ(menu->items()[1].label, "Save game");
    EXPECT_TRUE(menu->items()[1].dim);
    EXPECT_FALSE(menu->items()[2].dim) << "a game may be loaded";
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:down"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_EQ(w.walk->screen_name(), "pause_menu");
    EXPECT_EQ(menu->note(), w.run.game->room_save_refusal());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    ASSERT_EQ(w.walk->screen_name(), "room.inner");
    // Gone on to another from there, that one takes its place; left, the first goes on.
    w.room()->room().go_to({"next", {}, {}});
    ASSERT_TRUE(w.walk->run_ticks(3));
    ASSERT_EQ(w.walk->screen_name(), "room.next");
    EXPECT_EQ(w.variable("room.outer.after"), 0);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    ASSERT_TRUE(w.walk->run_ticks(2));
    EXPECT_EQ(w.room(), outer);
    EXPECT_EQ(w.variable("room.outer.after"), 1);
    EXPECT_TRUE(outer->at_rest());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    EXPECT_EQ(w.walk->screen_name(), under);
    EXPECT_EQ(w.failure, "");
    // Rooms that visit without end stop at the ceiling: each asks in turn, and ends with an error.
    ASSERT_NE(w.enter("deep"), nullptr);
    ASSERT_TRUE(w.walk->run_ticks(60));
    EXPECT_EQ(w.variable("mod.small-trade.deep"), 8);
    EXPECT_EQ(w.walk->screen_name(), "room.deep");
}

TEST(room_exits, a_rooms_words_and_a_caption_are_in_the_fonts_they_name) {
    const auto pack = copy_of("font");
    auto script = text_of(pack / "scripts/wheel.lua");
    script += R"(
for _, name in ipairs({ "plain", "own", "none" }) do
  ss.room(name, function(r, args)
    r.caption({ text = "iiiiWWWW", x = 0, y = 0, font = args.font })
  end)
end
)";
    std::ofstream(pack / "scripts/wheel.lua", std::ios::binary) << script;
    for (const auto& [name, keys] : std::vector<std::pair<std::string, std::string>>{
             {"plain", R"("format": 1)"},
             {"own", R"("format": 6, "font": "closing")"},
             {"none", R"("format": 6, "font": "nothing")"}})
        std::ofstream(pack / "rooms" / (name + ".json"), std::ios::binary)
            << "{" << keys << R"(, "space": [640, 360]})";
    store_run w("font", pack, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    // What a room shows, where its caption asks for `font` (empty: for none).
    const auto shown = [&w](const std::string& name, const std::string& font) {
        std::string why;
        auto made = w.run.game->make_room(
            name, font.empty() ? "{}" : R"({"font": ")" + font + R"("})", why, {});
        EXPECT_TRUE(made) << why;
        w.run.session->screens().push(std::move(made));
        EXPECT_TRUE(w.walk->run_ticks(2));
        auto pixels = w.run.session->draw(0).pixels;
        EXPECT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
        return pixels;
    };
    const auto plain = shown("plain", "");
    const auto closing = shown("own", "");
    EXPECT_NE(plain, closing);
    EXPECT_EQ(shown("plain", "closing"), closing) << "a caption's own font";
    EXPECT_NE(shown("own", "body"), closing) << "over the room's";
    std::string why;
    EXPECT_FALSE(w.run.game->make_room("none", "{}", why, {}));
    EXPECT_NE(why.find("fonts/nothing.json"), std::string::npos) << why;
}

TEST(room_exits, rooms_that_go_on_at_their_first_tick_stop_at_the_ceiling) {
    const auto pack = copy_of("chain");
    auto script = text_of(pack / "scripts/wheel.lua");
    script += "\nss.room(\"loop\", { set = false }, function(r, args) r.go_to(\"loop\") end)\n";
    std::ofstream(pack / "scripts/wheel.lua", std::ios::binary) << script;
    store_run w("chain", pack, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    const auto under = w.walk->screen_name();
    ASSERT_NE(w.enter("loop"), nullptr);
    ASSERT_TRUE(w.walk->run_ticks(room::ceilings::goes_at_once + 4));
    EXPECT_EQ(w.rooms_left, room::ceilings::goes_at_once + 1);
    EXPECT_EQ(w.walk->screen_name(), under);
}

namespace {

/// A copy of small-flight with its room taken out: a game without rooms.
fs::path flight_without_rooms() {
    const fs::path pack = test_files::temp_root() / "room_exits_no_rooms" / "small-flight";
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

TEST(room_exits, the_keys_of_the_settings_have_a_page_of_the_rooms_only_in_a_game_with_rooms) {
    for (const bool rooms : {true, false}) {
        const fs::path pack = rooms ? example : flight_without_rooms();
        const auto saves = test_files::temp_root() / "room_exits_settings";
        fs::remove_all(saves);
        long_ebb_tests::long_ebb_run run(saves, pack.string());
        run.request.intro = 0;
        ASSERT_TRUE(run.start());
        headless_run walk(*run.session);
        ASSERT_TRUE(walk.run_ticks(3));
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
        ASSERT_EQ(walk.screen_name(), "settings") << pack;
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
        const auto* const menu =
            dynamic_cast<const screens::cockpit_menu_screen*>(run.session->screens().top());
        ASSERT_NE(menu, nullptr);
        int at = -1;
        for (std::size_t i = 0; i < menu->items().size(); ++i)
            if (menu->items()[i].label == "Rooms")
                at = static_cast<int>(i);
        if (!rooms) {
            EXPECT_EQ(at, -1);
            continue;
        }
        ASSERT_GE(at, 0);
        for (int i = 0; i < at; ++i)
            ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
        const auto* const keys =
            dynamic_cast<const screens::cockpit_menu_screen*>(run.session->screens().top());
        ASSERT_NE(keys, nullptr);
        ASSERT_GE(keys->items().size(), 5u) << "four actions and Restore defaults";
        EXPECT_NE(keys->items()[0].label.find("Next thing"), std::string::npos)
            << keys->items()[0].label;
    }
}

TEST(room_exits, a_name_a_script_gives_is_utf8_and_comes_back_whole_through_a_save_and_a_load) {
    // Dobb's name, set by the script as the store room is entered: bytes that are no UTF-8 are
    // refused by o:set_name (the room goes on; pcall), and the longest name there is is saved
    // with the room and comes back after the load whole.
    const auto pack = copy_of("names");
    replace_in(pack / "scripts/wheel.lua", "  local captain = r.player()\n",
               "  local captain = r.player()\n"
               "  local refused = not pcall(function() keeper:set_name(string.rep(\"\\128\", 16000)) "
               "end)\n"
               "  if ss.game.playing() and refused then r.set_var(\"refused\", 1) end\n"
               "  keeper:set_name(string.rep(\"\\240\\159\\152\\128\", 4000))\n");
    store_run w("names", pack, "store.input");
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "room.store_room");
    auto* const store = w.room();
    ASSERT_NE(store, nullptr);
    EXPECT_TRUE(store->room().restored()) << "the recording loaded the game saved in the room";
    EXPECT_EQ(w.variable("room.store_room.refused"), 1);
    std::string longest;
    for (int i = 0; i < room::ceilings::letters; ++i)
        longest += "\xf0\x9f\x98\x80";
    EXPECT_EQ(store->room().at(store->room().find("keeper")).record.name, longest);
    const auto saved = nlohmann::json::parse(text_of(w.saves / "room.json"));
    EXPECT_EQ(saved["resume"]["room"]["state"]["objects"]["keeper"]["name"], longest);
}

TEST(room_exits, a_saved_game_whose_room_goes_too_deep_is_refused_by_the_load) {
    store_run w("deep", example, "store.input");
    ASSERT_TRUE(w.walk);
    const auto good = nlohmann::json::parse(text_of(w.saves / "room.json"));
    const auto before = w.run.game->state_hash();
    for (const std::string where : {"args", "state", "top"}) {
        auto doc = good;
        const std::string marker = "@@DEEP@@";
        if (where == "args")
            doc["resume"]["room"]["args"] = marker;
        else if (where == "state")
            doc["resume"]["room"]["state"]["zz"] = marker;
        else
            doc["zzz"] = marker;
        auto text = doc.dump();
        const auto at = text.find("\"" + marker + "\"");
        ASSERT_NE(at, std::string::npos);
        text.replace(at, marker.size() + 2, std::string(200000, '[') + std::string(200000, ']'));
        std::ofstream(w.saves / "deep.json", std::ios::binary) << text;
        const auto loaded = w.run.game->load_saved_game(w.saves / "deep.json");
        ASSERT_FALSE(loaded) << where;
        EXPECT_NE(loaded.error().message.find("256 deep"), std::string::npos)
            << loaded.error().message;
        EXPECT_EQ(w.run.game->state_hash(), before);
    }
}

TEST(room_exits, a_held_save_is_let_go_as_the_room_is_left_and_by_the_load_key) {
    {
        store_run w("held_left", example, "store.input", 500);
        ASSERT_TRUE(w.walk);
        ASSERT_TRUE(w.to_rest());
        auto* const store = w.room();
        w.point(272, 150);
        w.click();
        for (int t = 0; t < 400 && !store->blocked(); ++t)
            ASSERT_TRUE(w.walk->run_ticks(1));
        ASSERT_TRUE(long_ebb_tests::press_with(*w.walk, "key:left_alt", "key:g"));
        ASSERT_TRUE(store->save_held());
        // Escape leaves the room before it comes to rest: nothing is saved, no dialog comes.
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
        EXPECT_EQ(w.walk->screen_name(), "talk");
        ASSERT_TRUE(w.walk->run_ticks(400));
        EXPECT_NE(w.walk->screen_name(), "file_dialog");
    }
    store_run w("held_load", example, "store.input", 500);
    ASSERT_TRUE(w.walk);
    ASSERT_TRUE(w.to_rest());
    auto* const store = w.room();
    w.point(272, 150);
    w.click();
    for (int t = 0; t < 400 && !store->blocked(); ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_TRUE(long_ebb_tests::press_with(*w.walk, "key:left_alt", "key:g"));
    ASSERT_TRUE(store->save_held());
    // The load key while it is held opens the load dialog, and the save is let go.
    for (int t = 0; t < 600 && !store->at_rest(); ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    ASSERT_TRUE(long_ebb_tests::press_with(*w.walk, "key:left_alt", "key:l"));
    EXPECT_EQ(w.walk->screen_name(), "file_dialog");
    EXPECT_FALSE(store->save_held());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    ASSERT_TRUE(w.walk->run_ticks(10));
    EXPECT_EQ(w.walk->screen_name(), "room.store_room") << "no save dialog after it";
}

TEST(room_exits, the_room_is_not_at_rest_while_the_player_walks_to_something) {
    store_run w("walking", example, "store.input", 500);
    ASSERT_TRUE(w.walk);
    ASSERT_TRUE(w.to_rest());
    auto* const store = w.room();
    // (A click on Dobb: the captain walks to the counter before he is acted on.)
    w.point(442, 250);
    w.click();
    ASSERT_GE(store->pending_act(), 0) << "the ledger: the captain walks to it first";
    EXPECT_FALSE(store->at_rest());
    ASSERT_TRUE(long_ebb_tests::press_with(*w.walk, "key:left_alt", "key:g"));
    EXPECT_EQ(w.walk->screen_name(), "room.store_room");
    EXPECT_TRUE(store->save_held());
}

TEST(room_exits, the_variables_the_program_keeps_for_a_room_are_read_and_never_set) {
    EXPECT_TRUE(room::reserved_room_variable("entered"));
    EXPECT_FALSE(room::reserved_room_variable("visits"));
    const auto read = room::read_room_state("entered=3");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("a variable the program keeps"), std::string::npos);
    room::room_state_action set;
    set.name = "entered";
    small_room r;
    std::map<std::string, std::int64_t> vars;
    EXPECT_FALSE(room::apply_room_state(set, *r.d, "small", &vars));
    EXPECT_TRUE(vars.empty());
    // A script's r.set_var("entered", ...) ends the room with an error naming it.
    const auto pack = copy_of("reserved");
    replace_in(pack / "scripts/wheel.lua", "  function ledger:on_click()\n",
               "  function ledger:on_click()\n    r.set_var(\"entered\", 0)\n");
    store_run w("reserved", pack, "store.input", 500);
    ASSERT_TRUE(w.walk);
    ASSERT_TRUE(w.to_rest());
    const auto entered = w.variable("room.store_room.entered");
    EXPECT_GE(entered, 1);
    w.point(442, 250);
    w.click();
    for (int t = 0; t < 400 && w.walk->screen_name() == "room.store_room"; ++t)
        ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_NE(w.failure.find("'entered' is a variable the program keeps"), std::string::npos)
        << w.failure;
    EXPECT_EQ(w.variable("room.store_room.entered"), entered);
}

TEST(room_exits, a_room_entered_from_a_talk_between_ships_is_never_saved_in) {
    store_run w("between", example, "talk.input", 140);
    ASSERT_TRUE(w.walk);
    {
        std::string why;
        auto room = w.run.game->make_room("store_room", "", why, {"hall", 0, nullptr});
        ASSERT_TRUE(room) << why;
        EXPECT_EQ(w.run.game->room_save_refusal(), "") << "at Quay, from its page";
    }
    // A room entered from a talk between ships is never saved in; Alt+G there says so over it.
    auto* const store = [&] {
        std::string why;
        auto made = w.run.game->make_room("store_room", "", why, {"hall", 0, nullptr, true});
        EXPECT_TRUE(made) << why;
        w.run.session->screens().push(std::move(made));
        return w.room();
    }();
    ASSERT_NE(store, nullptr);
    ASSERT_TRUE(w.to_rest());
    EXPECT_FALSE(w.run.game->room_save_refusal().empty());
    EXPECT_FALSE(w.run.game->may_save_on("room"));
    ASSERT_TRUE(long_ebb_tests::press_with(*w.walk, "key:left_alt", "key:g"));
    EXPECT_EQ(w.walk->screen_name(), "room.store_room");
    EXPECT_FALSE(store->save_held());
    ASSERT_FALSE(store->room().captions().empty());
    EXPECT_EQ(store->room().captions().back().text, w.run.game->room_save_refusal());
}

TEST(room_exits, no_save_is_made_in_a_room_over_a_cockpit_that_holds_a_fight) {
    // small-flight, with a room of its script's and saving in rooms: in a practice fight against
    // the raiders a room is not saved in; in the same game at rest it is.
    const fs::path pack = test_files::temp_root() / "room_exits_pack_fight" / "small-flight";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(source / "packs/examples/small-flight", pack, fs::copy_options::recursive);
    {
        std::ofstream out(pack / "scripts/raiders.lua", std::ios::binary | std::ios::app);
        out << "\nstarspeed.room(\"hold\", { set = false }, function(r, args) end)\n";
    }
    std::ofstream(pack / "rules/saving.json", std::ios::binary)
        << R"({"checkpoints": ["chart", "system_view"], "inside": {"room": "system_view"}})";
    // On a journey (fight.input: the courier sets out from the chart, and raiders drop it out of
    // the drive on the way): no tick of it lets a room be saved in, as none lets the chart be.
    {
        const auto saves = test_files::temp_root() / "room_exits_journey_saves";
        fs::remove_all(saves);
        long_ebb_tests::long_ebb_run run(saves, pack.string());
        const auto file = source / "packs/examples/small-flight/recordings/fight.input";
        auto played = input::parse_recording(text_of(file), file.string());
        ASSERT_TRUE(played);
        run.request.intro = played->intro;
        ASSERT_TRUE(run.start());
        run.host->random().seed(played->seed);
        headless_run walk(*run.session);
        int refused = 0, looked = 0;
        for (const std::uint64_t until : {50, 70, 200, 400, 800, 1200}) {
            auto part = *played;
            std::erase_if(part.steps, [&](const input::recorded_step& step) {
                return step.tick < walk.ticks() || step.tick >= until;
            });
            part.end = until;
            ASSERT_TRUE(walk.play(part)) << until;
            std::string why;
            auto room = run.game->make_room("hold", "", why);
            ASSERT_TRUE(room) << why;
            ++looked;
            const bool refuses = !run.game->room_save_refusal().empty();
            refused += refuses;
            if (until == 50) {
                EXPECT_EQ(walk.screen_name(), "chart");
                EXPECT_FALSE(refuses) << "on the chart, before it sets out";
            }
        }
        EXPECT_EQ(refused, looked - 1) << "every tick looked at after it set out";
    }
    for (const bool fight : {true, false}) {
        const auto saves = test_files::temp_root() / "room_exits_fight_saves";
        fs::remove_all(saves);
        long_ebb_tests::long_ebb_run run(saves, pack.string());
        run.request.intro = 0;
        if (fight)
            run.request.species = 2;
        ASSERT_TRUE(run.start());
        headless_run walk(*run.session);
        ASSERT_TRUE(walk.run_ticks(5));
        if (!fight) {
            // (A new game: its first screen.)
            ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
            ASSERT_TRUE(walk.run_ticks(60));
        }
        std::string why;
        auto room = run.game->make_room("hold", "", why);
        ASSERT_TRUE(room) << why;
        EXPECT_EQ(run.game->room_save_refusal().empty(), !fight)
            << walk.screen_name() << ": " << run.game->room_save_refusal();
    }
}

TEST(room_exits, the_new_pages_keep_their_colours_over_a_cockpit_that_writes_its_lamps) {
    // small-flight's cockpit glows in the entries 246 to 250 and blinks in 251 to 254, which its
    // panel writes on every frame: the Settings' and Pause's colours are kept out of them.
    const auto saves = test_files::temp_root() / "room_exits_page_colours";
    fs::remove_all(saves);
    long_ebb_tests::long_ebb_run run(saves, (source / "packs/examples/small-flight").string());
    run.request.intro = 0;
    ASSERT_TRUE(run.start());
    headless_run walk(*run.session);
    ASSERT_TRUE(walk.run_ticks(3));
    ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
    ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
    ASSERT_EQ(walk.screen_name(), "settings");
    auto* const page = run.session->screens().top();
    render::indexed_renderer r;
    r.begin_frame(page->layout());
    const auto bound = ui::default_bindings();
    input::input_state in{bound};
    ui::theme theme{};
    ui::screen_context ctx{r, in, run.session->font(), theme};
    page->draw(ctx);
    for (const auto& wanted : ui::default_scheme_colours()) {
        EXPECT_TRUE(std::ranges::any_of(r.palette().colors,
                                        [&](const content::rgb& c) {
                                            return c.r == wanted.r && c.g == wanted.g &&
                                                   c.b == wanted.b;
                                        }))
            << int(wanted.r) << ", " << int(wanted.g) << ", " << int(wanted.b);
    }
}

TEST(room_exits, the_new_display_page_stands_the_same_with_a_window_and_without) {
    // small-trade's Display page has few lines of its own, and more in a run with a window: a
    // recording made with a pointer in one must find each line at the same place in the other.
    std::vector<render::rect> without;
    for (const bool window : {false, true}) {
        const auto saves = test_files::temp_root() / "room_exits_display_page";
        fs::remove_all(saves);
        long_ebb_tests::long_ebb_run run(saves, example.string());
        run.request.intro = 0;
        ASSERT_TRUE(run.start());
        if (window) {
            run.preferences->set_graphics([] { return std::string("vulkan, a card"); });
            run.preferences->set_vsync_offered(true);
            run.preferences->set_renderer_started(settings::renderer_choice::automatic);
            run.preferences->set_picture_offered(true, false);
        }
        headless_run walk(*run.session);
        ASSERT_TRUE(walk.run_ticks(3));
        const auto top = [&] {
            return dynamic_cast<const screens::cockpit_menu_screen*>(run.session->screens().top());
        };
        // (Down to the line of this name, and into it.)
        const auto open = [&](const std::string& name) {
            const auto* const menu = top();
            ASSERT_NE(menu, nullptr);
            std::size_t at = 0;
            while (at < menu->items().size() && menu->items()[at].label != name)
                ++at;
            ASSERT_LT(at, menu->items().size()) << name;
            for (std::size_t i = 0; i < at; ++i)
                ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
            ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
            ASSERT_TRUE(walk.run_ticks(3));
        };
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
        ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
        ASSERT_EQ(walk.screen_name(), "settings");
        open("Display");
        const auto* const menu = top();
        ASSERT_NE(menu, nullptr);
        std::vector<render::rect> lines;
        for (const auto& c : menu->controls().placed())
            if (c.shown && c.id.starts_with("page/lines/line"))
                lines.push_back(c.area);
        if (!window) {
            ASSERT_LE(menu->items().size(), 7u) << "a page that is short of itself";
            ASSERT_GE(lines.size(), 3u);
            without = lines;
            continue;
        }
        ASSERT_GT(menu->items().size(), without.size());
        ASSERT_GE(lines.size(), without.size());
        for (std::size_t i = 0; i < without.size(); ++i)
            EXPECT_EQ(lines[i], without[i]) << i;
    }
}

TEST(room_exits, the_display_page_offers_the_lights_of_a_game_that_asks_for_them) {
    for (const bool card : {false, true}) {
        const auto saves = test_files::temp_root() / "room_exits_lights";
        fs::remove_all(saves);
        long_ebb_tests::long_ebb_run run(saves,
                                         (fs::path(STARSPEED_SOURCE_DIR) /
                                          "packs/examples/small-flight")
                                             .string());
        run.request.intro = 0;
        ASSERT_TRUE(run.start());
        run.preferences->set_renderer_started(settings::renderer_choice::automatic);
        run.preferences->set_card(card);
        headless_run walk(*run.session);
        ASSERT_TRUE(walk.run_ticks(3));
        const auto top = [&] {
            return dynamic_cast<const screens::cockpit_menu_screen*>(run.session->screens().top());
        };
        const auto open = [&](const std::string& name) {
            const auto* const menu = top();
            ASSERT_NE(menu, nullptr);
            std::size_t at = 0;
            while (at < menu->items().size() && !menu->items()[at].label.starts_with(name))
                ++at;
            ASSERT_LT(at, menu->items().size()) << name;
            for (std::size_t i = 0; i < at; ++i)
                ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
            ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
            ASSERT_TRUE(walk.run_ticks(3));
        };
        // (small-flight's first page is one it draws itself: the choosing starts below New game.)
        for (const char* key : {"key:down", "key:return"})
            ASSERT_TRUE(long_ebb_tests::press(walk, key));
        ASSERT_TRUE(walk.run_ticks(3));
        ASSERT_EQ(walk.screen_name(), "settings");
        open("Display");
        const auto shown = [&](const std::string& label) {
            const auto* const menu = top();
            if (!menu)
                return false;
            for (const auto& item : menu->items())
                if (item.label == label)
                    return true;
            return false;
        };
        EXPECT_TRUE(shown(card ? "Lights and particles: Medium" : "Lights and particles: Off"));
        EXPECT_TRUE(shown(card ? "Surface detail: On" : "Surface detail: Off"));
        EXPECT_FALSE(shown("See-through glass: On") || shown("See-through glass: Off"))
            << "none of its models has any";
    }
}

TEST(room_exits, settings_have_the_star_maps_line_and_keys_only_in_a_game_whose_chart_is_one) {
    for (const char* page : {"Display", "Keys"}) {
        const auto saves = test_files::temp_root() / "room_exits_star_map";
        fs::remove_all(saves);
        long_ebb_tests::long_ebb_run run(
            saves, (fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight").string());
        run.request.intro = 0;
        ASSERT_TRUE(run.start());
        run.preferences->set_renderer_started(settings::renderer_choice::automatic);
        headless_run walk(*run.session);
        ASSERT_TRUE(walk.run_ticks(3));
        const auto top = [&] {
            return dynamic_cast<const screens::cockpit_menu_screen*>(run.session->screens().top());
        };
        const auto open = [&](const std::string& name) {
            const auto* const menu = top();
            ASSERT_NE(menu, nullptr);
            std::size_t at = 0;
            while (at < menu->items().size() && !menu->items()[at].label.starts_with(name))
                ++at;
            ASSERT_LT(at, menu->items().size()) << name;
            for (std::size_t i = 0; i < at; ++i)
                ASSERT_TRUE(long_ebb_tests::press(walk, "key:down"));
            ASSERT_TRUE(long_ebb_tests::press(walk, "key:return"));
            ASSERT_TRUE(walk.run_ticks(3));
        };
        // (small-flight's first page is one it draws itself: the choosing starts below New game.)
        for (const char* key : {"key:down", "key:return"})
            ASSERT_TRUE(long_ebb_tests::press(walk, key));
        ASSERT_TRUE(walk.run_ticks(3));
        ASSERT_EQ(walk.screen_name(), "settings");
        open(page);
        const auto shown = [&](const std::string& label) {
            const auto* const menu = top();
            if (!menu)
                return false;
            for (const auto& item : menu->items())
                if (item.label == label)
                    return true;
            return false;
        };
        if (std::string(page) == "Display") {
            EXPECT_TRUE(shown("Star map turns by itself: On"));
            continue;
        }
        open("Chart");
        const auto* const keys = top();
        ASSERT_NE(keys, nullptr);
        const auto names = [&](const std::string& start) {
            return std::ranges::any_of(
                keys->items(), [&](const auto& item) { return item.label.starts_with(start); });
        };
        EXPECT_TRUE(names("Turn left"));
        EXPECT_TRUE(names("Stop/start"));
        EXPECT_FALSE(names("Spindrive")) << "the other charts' keys";
    }
    const auto saves = test_files::temp_root() / "room_exits_no_star_map";
    fs::remove_all(saves);
    long_ebb_tests::long_ebb_run other(
        saves, (fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade").string());
    ASSERT_TRUE(other.start());
    EXPECT_FALSE(other.game->star_map_offered()) << "a chart that is a flat map";
}

TEST(room_exits, a_window_whose_glass_is_no_picture_is_refused_in_full_sentences) {
    const auto pack = copy_of("glass");
    replace_in(pack / "rooms/store_room.json", R"("format": 3,)",
               R"("format": 4, "windows": [{"id": "ahead", "wide": 60, "glass": "no_such",
                  "corners": [[10, 10], [50, 10], [50, 30], [10, 30]]}],)");
    store_run w("glass", pack, "store.input", 0);
    ASSERT_TRUE(w.walk);
    std::string why;
    EXPECT_FALSE(w.run.game->make_room("store_room", "", why, {"hall", 0, nullptr}));
    EXPECT_NE(why.find("the window 'ahead': its 'glass' names the picture pictures/no_such.png, "
                       "which the game has not. A picture of the pack is accepted"),
              std::string::npos)
        << why;
}

TEST(room_exits, a_room_that_holds_the_player_skips_then_opens_the_pause_menu_then_lets_go) {
    const auto pack = copy_of("hold");
    auto script = text_of(pack / "scripts/wheel.lua");
    script += R"(
ss.room("cell", { set = false }, function(r)
  if r.loaded() then return end
  r.hold("%s to skip.")
  r.wait(300)
  r.set_var("skipped", r.skipped() and 1 or 0)
  r.hold()
  r.thread(function()
    r.wait(400)
    r.hold(false)
  end)
end)
ss.room("wrong", { set = false }, function(r) r.hold(5) end)
)";
    std::ofstream(pack / "scripts/wheel.lua", std::ios::binary) << script;
    store_run w("hold", pack, "store.input", 500);
    ASSERT_TRUE(w.walk);
    ASSERT_TRUE(w.to_rest());
    // (The room of the recording is left first: a game is saved in one room alone.)
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    while (w.walk->screen_name() == "talk")
        w.run.session->screens().pop();
    const auto under = w.walk->screen_name();
    auto* const cell = w.enter("cell");
    ASSERT_NE(cell, nullptr);
    // Something to skip: the leave key skips it, once, and does not leave.
    EXPECT_TRUE(cell->room().may_skip());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    ASSERT_EQ(w.walk->screen_name(), "room.cell");
    EXPECT_FALSE(cell->room().may_skip());
    ASSERT_TRUE(w.to_rest());
    EXPECT_EQ(w.variable("room.cell.skipped"), 1);
    // Nothing to skip: the leave key opens the Pause menu, whose Save game is had at rest.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    ASSERT_EQ(w.walk->screen_name(), "pause_menu");
    ASSERT_TRUE(w.walk->run_ticks(500)) << "the room waits under the menu";
    EXPECT_TRUE(cell->room().held());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:down"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    ASSERT_TRUE(w.walk->run_ticks(3));
    EXPECT_EQ(w.walk->screen_name(), "file_dialog");
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    ASSERT_TRUE(w.walk->run_ticks(3));
    ASSERT_EQ(w.walk->screen_name(), "room.cell") << "the save is asked for once";
    // Let go, it is left as any room.
    ASSERT_TRUE(w.walk->run_ticks(400));
    EXPECT_FALSE(cell->room().held());
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:escape"));
    EXPECT_EQ(w.walk->screen_name(), under);
    EXPECT_EQ(w.failure, "");
    // What it does not take is refused in words that say what it takes.
    static_cast<void>(w.enter("wrong"));
    EXPECT_NE(w.failure.find("r.hold: takes the words of the skip hint"), std::string::npos)
        << w.failure;
}
